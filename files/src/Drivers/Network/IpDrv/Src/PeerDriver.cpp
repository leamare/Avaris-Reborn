#include "UnIpDrv.h"
#include "PeerDriver.h"
#include "PeerProtocol.h"

// IP, UDP, DTLS and SCTP.
static const INT PeerHeaders = 93;

static const INT MaxGuests = 32;				// That are not connected yet.
static const DOUBLE GuestTime = 20.0;
static const DOUBLE HostRetryTime = 10.0;
static const DOUBLE StateInterval = 5.0;

static const DOUBLE AttemptTime = 12.0;			// Of a player, from the question to the connection.
static const DOUBLE PauseTime = 3.0;
static const DOUBLE JoinTime = 40.0;			// A server that changes its map is away for a while.

static std::string ToText(const FString& Text)
{
	return std::string(*Text, Text.Len());
}

static FString FromText(const std::string& Text)
{
	return FString(Text.c_str());
}

UBOOL ParsePeerAddress(const FURL& URL, FString& Id, FString& Host, INT& Port)
{
	const INT Dot = URL.Host.InStr(TEXT("."));
	if (Dot != PeerProtocol::IdLength || URL.Host.Len() <= Dot + 1)
		return 0;
	Id = URL.Host.Left(Dot).Locs();
	if (!PeerProtocol::IsId(ToText(Id)))
		return 0;
	Host = URL.Host.Mid(Dot + 1);
	// The usual port of a game is what an address without one has.
	Port = URL.Port == FURL::DefaultPort ? PeerProtocol::DefaultPort : URL.Port;
	return 1;
}

// =====================================================================================================================
//  Connections
// =====================================================================================================================

IMPLEMENT_CLASS(UPeerConnection);

UPeerConnection::UPeerConnection(FPeer* InPeer, UNetDriver* InDriver, const FIpAddr& Address, EConnectionState InState, const FURL& InURL)
:	UTcpipConnection(INVALID_SOCKET, InDriver, Address, InState, InURL)
,	Peer(InPeer)
{
	PacketOverhead = PeerHeaders;
}

void UPeerConnection::Destroy()
{
	delete Peer;
	Peer = NULL;
	Super::Destroy();
}

void UPeerConnection::LowLevelSend(void* Data, INT Count)
{
	if (Peer)
	{
		FUNC_CLOCK(SendCycles, Driver->SendCycles);
		Peer->Send(Data, Count);
	}
}

// =====================================================================================================================
//  The rendezvous server
// =====================================================================================================================

struct FRendezvousLink::FInboxOf : public PeerProtocol::FInbox {};

FRendezvousLink::FRendezvousLink(const FString& InHost, INT InPort)
:	Port(InPort)
,	ResolveInfo(NULL)
,	Socket(INVALID_SOCKET)
,	bConnected(0)
,	bLost(0)
,	LastHeard(appSeconds())
,	LastPing(appSeconds())
,	Inbox(new FInboxOf)
{
	const FIpAddr Address = FIpAddr::Parse(*InHost, Port);
	if (Address.Addr != INADDR_NONE)
		Connect(Address.Addr);
	else
		ResolveInfo = new FResolveInfo(*InHost);
}

FRendezvousLink::~FRendezvousLink()
{
	delete ResolveInfo;
	CloseSocket(Socket);
}

void FRendezvousLink::Connect(DWORD Address)
{
	Socket = OpenSocket(SOCK_STREAM);
	bLost = Socket == INVALID_SOCKET || !ConnectSocket(Socket, FIpAddr(Address, Port));
}

void FRendezvousLink::Send(const std::string& Message)
{
	Unsent += Message;
}

void FRendezvousLink::Tick()
{
	guard(FRendezvousLink::Tick);
	if (bLost)
		return;
	if (ResolveInfo)
	{
		if (!ResolveInfo->Resolved())
			return;
		if (ResolveInfo->GetError())
			bLost = 1;
		else
			Connect(ResolveInfo->GetAddr());
		delete ResolveInfo;
		ResolveInfo = NULL;
		return;
	}
	if (!bConnected)
	{
		const EConnectResult Result = GetConnectResult(Socket);
		bConnected = Result == CONNECT_Done;
		bLost = Result == CONNECT_Failed || (!bConnected && appSeconds() - LastHeard > PeerProtocol::SilentSeconds);
		if (!bConnected)
			return;
		LastHeard = LastPing = appSeconds();
	}

	BYTE Data[4096];
	INT Size;
	while ((Size = ReceiveSocket(Socket, Data, sizeof(Data))) > 0)
	{
		Inbox->Add((const char*)Data, Size);
		LastHeard = appSeconds();
	}
	bLost = Size == 0 || !IsSocketBusy() || Inbox->IsBroken() || appSeconds() - LastHeard > PeerProtocol::SilentSeconds;
	if (bLost)
		return;
	if (appSeconds() - LastPing > PeerProtocol::PingSeconds)
	{
		LastPing = appSeconds();
		Send(PeerProtocol::Pack("PING"));
	}
	while (!Unsent.empty())
	{
		const INT Sent = SendSocket(Socket, Unsent.data(), (INT)Unsent.size());
		if (Sent <= 0)
		{
			bLost = !IsSocketBusy();
			return;
		}
		Unsent.erase(0, Sent);
	}
	unguard;
}

// What was received before the connection was lost still counts.
UBOOL FRendezvousLink::Take(std::string& Verb, std::string& About, std::string& Text)
{
	PeerProtocol::FMessage Message;
	while (Inbox->Take(Message))
		if (Message.Verb == "PING")
			Send(PeerProtocol::Pack("PONG"));
		else if (Message.Verb != "PONG")
		{
			Verb.swap(Message.Verb);
			About.swap(Message.About);
			Text.swap(Message.Text);
			return 1;
		}
	return 0;
}

// =====================================================================================================================
//  Servers
// =====================================================================================================================

FPeerHost::FPeerHost(UTcpNetDriver* InDriver, const FString& Address)
:	Driver(InDriver)
,	Server(Address)
,	Port(PeerProtocol::DefaultPort)
,	RetryTime(0.0)
,	StateTime(0.0)
,	bKnown(0)
,	bTold(0)
{
	guard(FPeerHost::FPeerHost);
	const INT Colon = Address.InStr(TEXT(":"));
	Host = Colon < 0 ? Address : Address.Left(Colon);
	if (Colon >= 0 && appAtoi(*Address + Colon + 1) > 0)
		Port = appAtoi(*Address + Colon + 1);

	// Beside the settings. Several servers on a computer have different ports.
	std::string Path = GIni;
	const size_t Slash = Path.find_last_of("/\\");
	Path.erase(Slash == std::string::npos ? 0 : Slash + 1);
	Path += "GameKey" + std::to_string(Driver->LocalAddr.Port) + ".pem";
	if (!Identity.Load(Path))
		warnf(TEXT("There is no key for this game, so players cannot join it through %s"), *Server);
	unguard;
}

FString FPeerHost::GetJoinAddress() const
{
	return bKnown ? FString::Printf(TEXT("%s.%s:%i"), Identity.Id.c_str(), *Host, Port) : FString();
}

void FPeerHost::SetState(const FString& Text)
{
	State = ToText(Text).substr(0, 1024);
}

void FPeerHost::Tick()
{
	guard(FPeerHost::Tick);
	if (!Identity.IsValid())
		return;
	if (!Link)
	{
		if (appSeconds() < RetryTime)
			return TickGuests();
		Link.reset(new FRendezvousLink(Host, Port));
		Link->Send(PeerProtocol::Pack("HOST", Identity.Id, State));
		SentState = State;
		StateTime = appSeconds();
	}
	Link->Tick();
	std::string Verb, About, Text;
	while (Link && Link->Take(Verb, About, Text))
		Handle(Verb, About, Text);
	if (Link && Link->IsLost())
	{
		if (bKnown || !bTold)
			debugf(NAME_Log, TEXT("The rendezvous server %s cannot be reached"), *Server);
		bTold = 1;
		bKnown = 0;
		Link.reset();
		RetryTime = appSeconds() + HostRetryTime;
	}
	if (Link && bKnown && State != SentState && appSeconds() - StateTime > StateInterval)
	{
		Link->Send(PeerProtocol::Pack("STATE", "-", State));
		SentState = State;
		StateTime = appSeconds();
	}
	TickGuests();
	unguard;
}

void FPeerHost::Handle(const std::string& Verb, const std::string& About, const std::string& Text)
{
	guard(FPeerHost::Handle);
	if (Verb == "WELCOME")
	{
		bKnown = bTold = 1;
		debugf(NAME_Log, TEXT("Players can join with the address %s"), *GetJoinAddress());
	}
	else if (Verb == "OFFER")
	{
		const size_t Slash = About.find('/');
		const std::string Number = About.substr(0, Slash);
		const FIpAddr Address = FIpAddr::Parse(Slash == std::string::npos ? TEXT("") : About.c_str() + Slash + 1, 0);
		if (Address.Addr == INADDR_NONE || (INT)Guests.size() >= MaxGuests)
		{
			Link->Send(PeerProtocol::Pack("REFUSE", Number, "The server has no time"));
			return;
		}
		FPeerServers Servers;
		Servers.Host = ToText(Host);
		Servers.Port = Port;
		FGuest Guest;
		Guest.Peer.reset(new FPeer(Servers, &Identity));
		Guest.Number = Number;
		Guest.Address = Address.Addr;
		Guest.Since = appSeconds();
		if (Guest.Peer->Answer(Text))
			Guests.push_back(std::move(Guest));
		else
			Link->Send(PeerProtocol::Pack("REFUSE", Number, "The offer is wrong"));
	}
	else if (Verb == "ERROR")
	{
		debugf(NAME_Log, TEXT("The rendezvous server %s says: %s"), *Server, *FromText(Text));
		// Somebody has this number. Another one is better than none.
		if (About == "taken" || About == "replaced")
			Identity.Make();
		bKnown = 0;
		Link.reset();
		RetryTime = appSeconds() + HostRetryTime;
	}
	unguard;
}

void FPeerHost::TickGuests()
{
	guard(FPeerHost::TickGuests);
	for (size_t Index = Guests.size(); Index-- > 0; )
	{
		FGuest& Guest = Guests[Index];
		std::string Description;
		if (Link && Guest.Peer->TakeDescription(Description))
			Link->Send(PeerProtocol::Pack("ANSWER", Guest.Number, Description));
		const FPeer::EState PeerState = Guest.Peer->GetState();
		if (PeerState == FPeer::Open)
			Driver->AcceptPeer(Guest.Peer.release(), FIpAddr(Guest.Address, 0));
		if (PeerState != FPeer::Connecting || appSeconds() - Guest.Since > GuestTime)
			Guests.erase(Guests.begin() + Index);
	}
	unguard;
}

// =====================================================================================================================
//  Players
// =====================================================================================================================

FPeerGuest::FPeerGuest(UPeerConnection* InConnection, const FString& InId, const FString& InHost, INT InPort)
:	Connection(InConnection)
,	Id(ToText(InId))
,	Host(InHost)
,	Port(InPort)
,	Started(appSeconds())
,	TryTime(0.0)
,	bEnded(0)
{}

void FPeerGuest::Fail(const TCHAR* Problem)
{
	warnf(TEXT("Cannot join through %s: %s"), *Host, Problem);
	bEnded = 1;
	Link.reset();
	Peer.reset();
	Connection->State = USOCK_Closed;
}

void FPeerGuest::TryAgain(const TCHAR* Problem)
{
	if (appSeconds() - Started > JoinTime)
	{
		Fail(Problem);
		return;
	}
	debugf(NAME_Log, TEXT("Cannot join through %s yet: %s"), *Host, Problem);
	Link.reset();
	Peer.reset();
	TryTime = appSeconds() + PauseTime;
}

void FPeerGuest::Tick()
{
	guard(FPeerGuest::Tick);
	if (bEnded)
		return;
	if (Peer && Peer->GetState() == FPeer::Open)
	{
		debugf(NAME_Log, TEXT("Connected directly after %.1f seconds"), appSeconds() - Started);
		Connection->Peer = Peer.release();
		Link.reset();
		bEnded = 1;
		return;
	}
	if (!Link)
	{
		if (appSeconds() < TryTime)
			return;
		TryTime = appSeconds();
		Link.reset(new FRendezvousLink(Host, Port));
		Link->Send(PeerProtocol::Pack("GUEST", Id));
	}
	Link->Tick();
	std::string Verb, About, Text;
	while (Link && Link->Take(Verb, About, Text))
		Handle(Verb, About, Text);
	if (!Link)
		return;
	if (Peer && Peer->TakeDescription(Text))
		Link->Send(PeerProtocol::Pack("OFFER", "-", Text));
	if (Link->IsLost())
		TryAgain(TEXT("the rendezvous server cannot be reached"));
	else if (Peer && Peer->GetState() == FPeer::Closed)
		TryAgain(TEXT("there is no way to the server"));
	else if (appSeconds() - TryTime > AttemptTime)
		TryAgain(TEXT("the server does not answer"));
	unguard;
}

void FPeerGuest::Handle(const std::string& Verb, const std::string& About, const std::string& Text)
{
	guard(FPeerGuest::Handle);
	if (Verb == "WELCOME" && !Peer)
	{
		FPeerServers Servers;
		Servers.Host = ToText(Host);
		Servers.Port = Port;
		Servers.User = PeerProtocol::GetValue(Text, "user");
		Servers.Password = PeerProtocol::GetValue(Text, "password");
		Peer.reset(new FPeer(Servers, NULL));
		Peer->Offer();
	}
	else if (Verb == "ANSWER" && Peer)
	{
		if (!Peer->Accept(Text, Id))
			Fail(TEXT("somebody else has answered in the name of the server"));
	}
	else if (Verb == "ERROR")
	{
		if (About == "refused" || About == "unknown" || About == "broken")
			Fail(*FromText(Text));
		else
			TryAgain(*FromText(Text));
	}
	unguard;
}
