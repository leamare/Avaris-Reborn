// The rendezvous server: games keep a connection open here, players ask for one of them, and both learn from each other
// what they need to talk directly. STUN and TURN of libjuice run beside it.
#include "Rendezvous.h"

#include <algorithm>
#include <atomic>
#include <csignal>
#include <cstdarg>
#include <cstdio>
#include <ctime>
#include <map>
#include <memory>
#include <random>
#include <vector>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET FHandle;
typedef WSAPOLLFD FPollHandle;
static const FHandle NoHandle = INVALID_SOCKET;
static void CloseHandleOf(FHandle Handle)			{ closesocket(Handle); }
static bool IsBusy()								{ return WSAGetLastError() == WSAEWOULDBLOCK; }
static void DoNotWait(FHandle Handle)				{ u_long On = 1; ioctlsocket(Handle, FIONBIO, &On); }
static int WaitFor(FPollHandle* Handles, size_t Count, int Time)	{ return WSAPoll(Handles, (ULONG)Count, Time); }
static const int SendFlags = 0;
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
typedef int FHandle;
typedef pollfd FPollHandle;
static const FHandle NoHandle = -1;
static void CloseHandleOf(FHandle Handle)			{ close(Handle); }
static bool IsBusy()								{ return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR; }
static void DoNotWait(FHandle Handle)				{ fcntl(Handle, F_SETFL, fcntl(Handle, F_GETFL) | O_NONBLOCK); }
static int WaitFor(FPollHandle* Handles, size_t Count, int Time)	{ return poll(Handles, Count, Time); }
static const int SendFlags = MSG_NOSIGNAL;
#endif

#include "PeerProtocol.h"
#include "juice/juice.h"

using namespace PeerProtocol;

namespace {

const size_t MaxClients = 4096, MaxPerAddress = 24, MaxGames = 1024, MaxUnsent = 256 * 1024;
const int MaxOffersPerMinute = 12;
const int FirstWordSeconds = 10, GuestSeconds = 90;
// A game that changes its map is away for a moment.
const int AwaySeconds = 30;
const unsigned long RelayLifetime = 12ul * 60 * 60 * 1000;

std::atomic<bool> GEnd{false};

void OnSignal(int)
{
	GEnd = true;
}

// Seconds that never go back.
long Now()
{
#ifdef _WIN32
	return (long)(GetTickCount64() / 1000);
#else
	timespec Time = {};
	clock_gettime(CLOCK_MONOTONIC, &Time);
	return (long)Time.tv_sec;
#endif
}

struct FClient
{
	enum EKind { Unknown, Host, Guest };

	FHandle		Handle = NoHandle;
	EKind		Kind = Unknown;
	std::string	Address, Id;
	FInbox		Inbox;
	std::string	Unsent;
	long		Since = 0, LastHeard = 0;
	int			Number = 0;				// A guest's, for its host.
	bool		bOffered = false;
	bool		bEnding = false;		// Closes as soon as everything is sent.
	bool		bGone = false;
};

struct FGame
{
	FClient*	Host = nullptr;			// NULL while it is away.
	std::string	State;
	long		AwaySince = 0;
};

class FRendezvous
{
public:
	explicit FRendezvous(const FRendezvousOptions& InOptions) : Options(InOptions), Random(std::random_device()()) {}
	~FRendezvous()
	{
		for (const auto& Client : Clients)
			CloseHandleOf(Client->Handle);
		if (Listener != NoHandle)
			CloseHandleOf(Listener);
		if (Ice)
			juice_server_destroy(Ice);
	}

	bool Start();
	void Run();

private:
	FRendezvousOptions						Options;
	FHandle									Listener = NoHandle;
	juice_server_t*							Ice = nullptr;
	std::vector<std::unique_ptr<FClient>>	Clients;
	std::map<std::string, FGame>			Games;
	std::map<std::string, std::vector<long>> Offers;		// When an address made them.
	std::mt19937							Random;
	int										NextNumber = 1;

	void Log(const char* Format, ...) const;
	void Accept();
	void Receive(FClient& Client);
	void Send(FClient& Client, const std::string& Message);
	void Flush(FClient& Client);
	void End(FClient& Client, const char* Word, const char* Text);
	void Handle(FClient& Client, const FMessage& Message);
	void HandleUnknown(FClient& Client, const FMessage& Message);
	void HandleHost(FClient& Client, const FMessage& Message);
	void HandleGuest(FClient& Client, const FMessage& Message);
	void Leave(FClient& Client);
	void CheckTimes();
	FClient* FindGuest(const std::string& Number, const FClient& Host);
	std::string DescribeIce(bool bRelay);
	std::string MakeList() const;
	std::string MakeWord(size_t Length);
};

void FRendezvous::Log(const char* Format, ...) const
{
	if (Options.bQuiet)
		return;
	char Time[32];
	const time_t Seconds = time(nullptr);
	strftime(Time, sizeof(Time), "%Y-%m-%d %H:%M:%S", localtime(&Seconds));
	printf("%s ", Time);
	va_list Values;
	va_start(Values, Format);
	vprintf(Format, Values);
	va_end(Values);
	putchar('\n');
	fflush(stdout);
}

bool FRendezvous::Start()
{
	Listener = socket(AF_INET, SOCK_STREAM, 0);
	const int On = 1;
#ifndef _WIN32
	setsockopt(Listener, SOL_SOCKET, SO_REUSEADDR, (const char*)&On, sizeof(On));
#endif
	sockaddr_in Address = {};
	Address.sin_family = AF_INET;
	Address.sin_port = htons((unsigned short)Options.Port);
	if (Listener == NoHandle || bind(Listener, (sockaddr*)&Address, sizeof(Address)) || listen(Listener, 64))
	{
		fprintf(stderr, "TCP port %i cannot be used.\n", Options.Port);
		return false;
	}
	DoNotWait(Listener);

	juice_set_log_level(JUICE_LOG_LEVEL_ERROR);
	juice_server_config_t Config = {};
	Config.port = (unsigned short)Options.Port;
	Config.realm = "avaris";
	Config.max_allocations = Options.MaxRelayed;
	Config.max_peers = 4;
	if (*Options.Address)
		Config.external_address = Options.Address;
	if (Options.MaxRelayed)
	{
		Config.relay_port_range_begin = (unsigned short)Options.RelayPorts;
		Config.relay_port_range_end = (unsigned short)std::min(Options.RelayPorts + Options.MaxRelayed * 2, 65535);
	}
	Ice = juice_server_create(&Config);
	if (!Ice)
	{
		fprintf(stderr, "UDP port %i cannot be used.\n", Options.Port);
		return false;
	}
	Log("Waiting for games and players on port %i, TCP and UDP", Options.Port);
	if (Options.MaxRelayed)
		Log("Up to %i players are relayed through %s, UDP ports %i to %i", Options.MaxRelayed, Options.Address, Options.RelayPorts, Config.relay_port_range_end);
	return true;
}

void FRendezvous::Run()
{
	std::vector<FPollHandle> Handles;
	long LastCheck = Now();
	while (!GEnd)
	{
		Handles.clear();
		Handles.push_back({ Listener, POLLIN, 0 });
		for (const auto& Client : Clients)
			Handles.push_back({ Client->Handle, (short)(POLLIN | (Client->Unsent.empty() ? 0 : POLLOUT)), 0 });
		const size_t Known = Clients.size();
		if (WaitFor(Handles.data(), Handles.size(), 1000) > 0)
		{
			for (size_t Index = 0; Index < Known; ++Index)
			{
				FClient& Client = *Clients[Index];
				const short Events = Handles[Index + 1].revents;
				if (!Client.bGone && (Events & POLLOUT))
					Flush(Client);
				if (!Client.bGone && (Events & (POLLIN | POLLHUP | POLLERR | POLLNVAL)))
					Receive(Client);
			}
			if (Handles[0].revents)
				Accept();
		}
		if (Now() != LastCheck)
		{
			LastCheck = Now();
			CheckTimes();
		}
		for (size_t Index = Clients.size(); Index-- > 0; )
			if (Clients[Index]->bGone)
			{
				Leave(*Clients[Index]);
				CloseHandleOf(Clients[Index]->Handle);
				Clients.erase(Clients.begin() + Index);
			}
	}
	Log("Ended");
}

void FRendezvous::Accept()
{
	while (true)
	{
		sockaddr_in Address = {};
		socklen_t Size = sizeof(Address);
		const FHandle Handle = accept(Listener, (sockaddr*)&Address, &Size);
		if (Handle == NoHandle)
			return;
		char Text[INET_ADDRSTRLEN] = "";
		inet_ntop(AF_INET, &Address.sin_addr, Text, sizeof(Text));
		const size_t Same = std::count_if(Clients.begin(), Clients.end(), [&](const std::unique_ptr<FClient>& Client) { return Client->Address == Text; });
		if (Clients.size() >= MaxClients || Same >= MaxPerAddress)
		{
			CloseHandleOf(Handle);
			continue;
		}
		DoNotWait(Handle);
		auto Client = std::make_unique<FClient>();
		Client->Handle = Handle;
		Client->Address = Text;
		Client->Since = Client->LastHeard = Now();
		Clients.push_back(std::move(Client));
	}
}

void FRendezvous::Receive(FClient& Client)
{
	char Bytes[4096];
	// One client does not hold up the others.
	for (int Count = 0; Count < 8; ++Count)
	{
		const int Size = (int)recv(Client.Handle, Bytes, sizeof(Bytes), 0);
		if (Size < 0 && IsBusy())
			break;
		if (Size <= 0)
		{
			Client.bGone = true;
			return;
		}
		if (Client.bEnding)
			continue;
		Client.LastHeard = Now();
		Client.Inbox.Add(Bytes, Size);
		FMessage Message;
		while (!Client.bEnding && !Client.bGone && Client.Inbox.Take(Message))
			Handle(Client, Message);
		if (Client.Inbox.IsBroken() && !Client.bEnding)
			End(Client, "broken", "This is not a message that is known here");
	}
}

void FRendezvous::Send(FClient& Client, const std::string& Message)
{
	Client.Unsent += Message;
	if (Client.Unsent.size() > MaxUnsent)
		Client.bGone = true;
	else
		Flush(Client);
}

void FRendezvous::Flush(FClient& Client)
{
	while (!Client.Unsent.empty())
	{
		const int Size = (int)send(Client.Handle, Client.Unsent.data(), (int)Client.Unsent.size(), SendFlags);
		if (Size > 0)
			Client.Unsent.erase(0, Size);
		else
		{
			Client.bGone |= !IsBusy();
			return;
		}
	}
	if (Client.bEnding)
#ifdef _WIN32
		shutdown(Client.Handle, SD_SEND);
#else
		shutdown(Client.Handle, SHUT_WR);
#endif
}

void FRendezvous::End(FClient& Client, const char* Word, const char* Text)
{
	Client.bEnding = true;
	Client.Since = Now();
	Send(Client, Pack("ERROR", Word, Text));
}

std::string FRendezvous::MakeWord(size_t Length)
{
	static const char Letters[] = "abcdefghijkmnopqrstuvwxyz23456789";
	std::random_device Device;
	std::string Word;
	while (Word.size() < Length)
		Word += Letters[Device() % (sizeof(Letters) - 1)];
	return Word;
}

std::string FRendezvous::DescribeIce(bool bRelay)
{
	std::string Text = "port=" + std::to_string(Options.Port) + "\n";
	if (bRelay && Options.MaxRelayed)
	{
		const std::string User = MakeWord(12), Password = MakeWord(24);
		juice_server_credentials_t Credentials = {};
		Credentials.username = User.c_str();
		Credentials.password = Password.c_str();
		Credentials.allocations_quota = 2;
		if (!juice_server_add_credentials(Ice, &Credentials, RelayLifetime))
			Text += "user=" + User + "\npassword=" + Password + "\n";
	}
	return Text;
}

// What a game says about itself, without what would break the list.
static std::string Clean(const std::string& State)
{
	std::string Text = State.substr(0, 1024);
	for (char& Letter : Text)
		if ((unsigned char)Letter < 32 && Letter != '\n')
			Letter = ' ';
	return Text;
}

std::string FRendezvous::MakeList() const
{
	std::string List;
	for (const auto& Entry : Games)
	{
		if (!Entry.second.Host)
			continue;
		std::string Line = Entry.first;
		for (const char* const Field : Fields)
			Line += '\t' + GetValue(Entry.second.State, Field);
		List += Line + '\n';
	}
	return List;
}

void FRendezvous::Handle(FClient& Client, const FMessage& Message)
{
	if (Message.Verb == "PING")
		Send(Client, Pack("PONG"));
	else if (Message.Verb == "PONG")
		return;
	else if (Client.Kind == FClient::Unknown)
		HandleUnknown(Client, Message);
	else if (Client.Kind == FClient::Host)
		HandleHost(Client, Message);
	else
		HandleGuest(Client, Message);
}

void FRendezvous::HandleUnknown(FClient& Client, const FMessage& Message)
{
	if (Message.Verb == "LIST")
	{
		const std::string List = MakeList();
		Client.bEnding = true;
		Client.Since = Now();
		// It may be longer than what this server takes itself.
		Send(Client, Pack("LIST", "-", List));
		return;
	}
	if (!IsId(Message.About))
	{
		End(Client, "broken", "The number of the game is wrong");
		return;
	}
	if (Message.Verb == "HOST")
	{
		const auto Known = Games.find(Message.About);
		if (Known == Games.end() && Games.size() >= MaxGames)
		{
			End(Client, "full", "There are too many games here");
			return;
		}
		if (Known != Games.end() && Known->second.Host)
		{
			FClient& Old = *Known->second.Host;
			// The same computer comes again after its connection broke. Nobody else gets the place of a game.
			if (Old.Address != Client.Address)
			{
				End(Client, "taken", "A game with this number is here already");
				return;
			}
			End(Old, "replaced", "The game has come again with a new connection");
			Old.Kind = FClient::Unknown;
		}
		FGame& Game = Games[Message.About];
		Game.Host = &Client;
		Game.State = Clean(Message.Text);
		Client.Kind = FClient::Host;
		Client.Id = Message.About;
		Send(Client, Pack("WELCOME", Client.Address, DescribeIce(false)));
		Log("Game %s from %s: %s", Client.Id.c_str(), Client.Address.c_str(), GetValue(Game.State, "name").c_str());
	}
	else if (Message.Verb == "GUEST")
	{
		const auto Known = Games.find(Message.About);
		if (Known == Games.end())
			End(Client, "unknown", "This game is not here");
		else if (!Known->second.Host)
			End(Client, "away", "This game is loading a map");
		else
		{
			Client.Kind = FClient::Guest;
			Client.Id = Message.About;
			Client.Number = NextNumber++;
			Client.Since = Now();
			Send(Client, Pack("WELCOME", Client.Address, DescribeIce(true)));
		}
	}
	else
		End(Client, "broken", "This is not a message that is known here");
}

void FRendezvous::HandleHost(FClient& Client, const FMessage& Message)
{
	if (Message.Verb == "STATE")
		Games[Client.Id].State = Clean(Message.Text);
	else if (Message.Verb == "ANSWER" || Message.Verb == "REFUSE")
	{
		FClient* const Guest = FindGuest(Message.About, Client);
		if (!Guest)
			return;
		if (Message.Verb == "ANSWER")
			Send(*Guest, Pack("ANSWER", "-", Message.Text));
		else
			End(*Guest, "refused", Message.Text.c_str());
	}
	else
		End(Client, "broken", "This is not a message that is known here");
}

FClient* FRendezvous::FindGuest(const std::string& Number, const FClient& Host)
{
	for (const auto& Client : Clients)
		if (Client->Kind == FClient::Guest && !Client->bEnding && !Client->bGone && Client->Id == Host.Id && std::to_string(Client->Number) == Number)
			return Client.get();
	return nullptr;
}

void FRendezvous::HandleGuest(FClient& Client, const FMessage& Message)
{
	if (Message.Verb != "OFFER" || Client.bOffered)
	{
		End(Client, "broken", "This is not a message that is known here");
		return;
	}
	std::vector<long>& Times = Offers[Client.Address];
	Times.erase(std::remove_if(Times.begin(), Times.end(), [](long Time) { return Now() - Time > 60; }), Times.end());
	const auto Known = Games.find(Client.Id);
	if ((int)Times.size() >= MaxOffersPerMinute)
		End(Client, "often", "Too many attempts, wait for a minute");
	else if (Known == Games.end() || !Known->second.Host)
		End(Client, "away", "This game is loading a map");
	else
	{
		Times.push_back(Now());
		Client.bOffered = true;
		Send(*Known->second.Host, Pack("OFFER", std::to_string(Client.Number) + "/" + Client.Address, Message.Text));
		Log("%s joins %s", Client.Address.c_str(), Client.Id.c_str());
	}
}

void FRendezvous::Leave(FClient& Client)
{
	if (Client.Kind != FClient::Host)
		return;
	const auto Known = Games.find(Client.Id);
	if (Known != Games.end() && Known->second.Host == &Client)
	{
		Known->second.Host = nullptr;
		Known->second.AwaySince = Now();
	}
}

void FRendezvous::CheckTimes()
{
	const long Time = Now();
	for (const auto& Client : Clients)
	{
		if (Client->bEnding)
			Client->bGone |= Time - Client->Since > FirstWordSeconds;
		else if (Client->Kind == FClient::Unknown)
			Client->bGone |= Time - Client->Since > FirstWordSeconds;
		else if (Client->Kind == FClient::Guest && Time - Client->Since > GuestSeconds)
			End(*Client, "late", "The game did not answer");
		else
			Client->bGone |= Time - Client->LastHeard > SilentSeconds;
	}
	for (auto Game = Games.begin(); Game != Games.end(); )
		if (!Game->second.Host && Time - Game->second.AwaySince > AwaySeconds)
		{
			Log("Game %s is over", Game->first.c_str());
			Game = Games.erase(Game);
		}
		else
			++Game;
	for (auto Entry = Offers.begin(); Entry != Offers.end(); )
		Entry = Entry->second.empty() || Time - Entry->second.back() > 60 ? Offers.erase(Entry) : std::next(Entry);
}

bool IsSame(const char* Word, const char* Name)
{
	for (; *Word && *Name; ++Word, ++Name)
		if (tolower((unsigned char)*Word) != *Name)
			return false;
	return *Word == *Name;
}

}

int ParseRendezvousOptions(int Count, char** Words, FRendezvousOptions& Options)
{
	bool bWanted = false;
	for (int Index = 1; Index < Count; ++Index)
		bWanted |= IsSame(Words[Index], "-rendezvous");
	if (!bWanted)
		return 0;
	for (int Index = 1; Index < Count; ++Index)
	{
		std::string Name = Words[Index], Value;
		const size_t Equal = Name.find('=');
		if (Equal != std::string::npos)
		{
			Value = Name.substr(Equal + 1);
			Name.resize(Equal);
		}
		const int Number = atoi(Value.c_str());
		if (IsSame(Name.c_str(), "-rendezvous"))
			continue;
		if (IsSame(Name.c_str(), "-port") && Number > 0 && Number < 65536)
			Options.Port = Number;
		else if (IsSame(Name.c_str(), "-address") && !Value.empty())
			Options.Address = Words[Index] + Equal + 1;
		else if (IsSame(Name.c_str(), "-relay") && Number > 0 && Number <= 1000)
			Options.MaxRelayed = Number;
		else if (IsSame(Name.c_str(), "-relayports") && Number > 1023 && Number < 65000)
			Options.RelayPorts = Number;
		else if (IsSame(Name.c_str(), "-quiet"))
			Options.bQuiet = true;
		else
		{
			fprintf(stderr, "%s is not known to the rendezvous server. It takes\n"
				"  -port=NUMBER         TCP and UDP, 7790 by default\n"
				"  -relay=NUMBER        so many players are relayed if there is no direct way; needs -address\n"
				"  -address=IP          of this computer on the internet\n"
				"  -relayports=NUMBER   the first UDP port for them, 50000 by default\n"
				"  -quiet               writes nothing\n", Words[Index]);
			return -1;
		}
	}
	if (Options.MaxRelayed && !*Options.Address)
	{
		fprintf(stderr, "-relay needs -address=IP, where players reach this computer.\n");
		return -1;
	}
	return 1;
}

int RunRendezvous(const FRendezvousOptions& Options)
{
#ifdef _WIN32
	WSADATA Data;
	WSAStartup(MAKEWORD(2, 2), &Data);
#else
	signal(SIGPIPE, SIG_IGN);
#endif
	signal(SIGINT, OnSignal);
	signal(SIGTERM, OnSignal);
	FRendezvous Server(Options);
	if (!Server.Start())
		return 1;
	Server.Run();
	return 0;
}
