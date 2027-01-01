// Two ends of a direct connection in one program.
#include "PeerLink.h"
#include "PeerProtocol.h"

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <thread>

static int Failures = 0;

static void Check(bool bRight, const char* What)
{
	if (!bRight)
	{
		printf("FAIL: %s\n", What);
		++Failures;
	}
}

// Until something happens, but not for ever.
template<class T> static bool WaitFor(T Happens)
{
	for (int Step = 0; Step < 2000; ++Step)
	{
		if (Happens())
			return true;
		std::this_thread::sleep_for(std::chrono::milliseconds(5));
	}
	return false;
}

static void TestInbox()
{
	PeerProtocol::FInbox Inbox;
	PeerProtocol::FMessage Message;
	const std::string Sent = PeerProtocol::Pack("STATE", "-", "name=A\nmap=DM-B\n") + PeerProtocol::Pack("PING");
	for (size_t Index = 0; Index + 1 < Sent.size(); ++Index)
		Inbox.Add(&Sent[Index], 1);
	Check(Inbox.Take(Message) && Message.Verb == "STATE" && Message.About == "-", "a message in pieces");
	Check(PeerProtocol::GetValue(Message.Text, "map") == "DM-B" && PeerProtocol::GetValue(Message.Text, "ma").empty(), "values of a message");
	Check(!Inbox.Take(Message) && !Inbox.IsBroken(), "half a message");
	Inbox.Add(&Sent.back(), 1);
	Check(Inbox.Take(Message) && Message.Verb == "PING" && Message.Text.empty(), "the rest of a message");
	for (const char* const Wrong : { "GET / HTTP/1.1\r\n", "HOST x -5\n", "HOST x 99999\n", "HOST\n" })
	{
		PeerProtocol::FInbox Broken;
		Broken.Add(Wrong, strlen(Wrong));
		Check(!Broken.Take(Message) && Broken.IsBroken(), Wrong);
	}
	Check(PeerProtocol::IsId("0123456789abcdef0123456789abcdef") && !PeerProtocol::IsId("0123456789ABCDEF0123456789abcdef"), "numbers of games");
}

static void TestIdentity(const std::string& Path, FPeerIdentity& Identity)
{
	std::filesystem::remove(Path);
	FPeerIdentity Again, Other;
	Check(Identity.Load(Path) && PeerProtocol::IsId(Identity.Id), "a new key");
	Check(Again.Load(Path) && Again.Id == Identity.Id, "the same key from the file");
	Check(Other.Make() && Other.Id != Identity.Id, "another key");
#ifndef _WIN32
	Check((std::filesystem::status(Path).permissions() & std::filesystem::perms(077)) == std::filesystem::perms::none, "nobody else reads the key");
#endif
	std::filesystem::remove(Path);
}

static void TestConnection(const FPeerIdentity& Identity)
{
	FPeer Guest(FPeerServers(), nullptr), Host(FPeerServers(), &Identity);
	std::string Text;
	Guest.Offer();
	Check(WaitFor([&] { return Guest.TakeDescription(Text); }), "an offer");
	Check(Host.Answer(Text) && WaitFor([&] { return Host.TakeDescription(Text); }), "an answer");
	Check(!Guest.Accept(Text, std::string(PeerProtocol::IdLength, '0')), "another host is refused");
	Check(Guest.Accept(Text, Identity.Id), "the host is accepted");
	Check(WaitFor([&] { return Guest.GetState() == FPeer::Open && Host.GetState() == FPeer::Open; }), "the connection opens");

	// Lost packets are allowed, but hardly all of them here.
	std::vector<unsigned char> Packet;
	bool bWhole = false;
	Check(WaitFor([&]
	{
		unsigned char Data[1200];
		memset(Data, 77, sizeof(Data));
		Guest.Send(Data, sizeof(Data));
		const bool bCame = Host.Receive(Packet);
		bWhole = bCame && Packet == std::vector<unsigned char>(Data, Data + sizeof(Data));
		return bCame;
	}) && bWhole, "a packet to the host");
	Check(WaitFor([&] { Host.Send("abc", 3); return Guest.Receive(Packet); }) && Packet.size() == 3, "a packet to the guest");

	FPeer Confused(FPeerServers(), &Identity);
	Check(!Confused.Answer("nonsense") || WaitFor([&] { return Confused.GetState() == FPeer::Closed; }), "nonsense instead of an offer");
}

int main(int Count, char** Arguments)
{
	FPeerIdentity Identity;
	TestInbox();
	TestIdentity(Count > 1 ? Arguments[1] : "PeerLinkTests.pem", Identity);
	TestConnection(Identity);
	ClosePeerLibrary();
	if (!Failures)
		puts("PASS");
	return Failures != 0;
}
