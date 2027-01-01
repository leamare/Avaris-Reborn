// Games and players that find each other with the help of a rendezvous server and then talk directly. The network driver
// has one of the two classes at the end, if it is needed.
#pragma once

#include <memory>
#include <string>
#include <vector>

#include "NetDriver.h"
#include "PeerLink.h"

// A player or a server at the other end of a peer. It has no socket, and its address has no port.
class DLL_EXPORT_CLASS UPeerConnection : public UTcpipConnection
{
	DECLARE_CLASS(UPeerConnection, UTcpipConnection, CLASS_Config | CLASS_Transient, IpDrv)
	NO_DEFAULT_CONSTRUCTOR(UPeerConnection)

	FPeer*	Peer;			// NULL until there is one.

	UPeerConnection(FPeer* InPeer, UNetDriver* InDriver, const FIpAddr& Address, EConnectionState InState, const FURL& InURL);
	void Destroy();
	void LowLevelSend(void* Data, INT Count);
};

// The conversation with the rendezvous server.
class FRendezvousLink
{
public:
	FRendezvousLink(const FString& InHost, INT InPort);
	~FRendezvousLink();

	void Tick();
	void Send(const std::string& Message);
	UBOOL Take(std::string& Verb, std::string& About, std::string& Text);
	UBOOL IsLost() const			{ return bLost; }

private:
	struct FInboxOf;
	const INT		Port;
	FResolveInfo*	ResolveInfo;
	SOCKET			Socket;
	UBOOL			bConnected, bLost;
	std::string		Unsent;
	DOUBLE			LastHeard, LastPing;
	std::unique_ptr<FInboxOf>	Inbox;

	void Connect(DWORD Address);
};

// For a server: waits for players.
class FPeerHost
{
public:
	FPeerHost(UTcpNetDriver* InDriver, const FString& Address);

	void Tick();
	void SetState(const FString& Text);			// Lines of "key=value".
	const FString& GetServer() const	{ return Server; }
	FString GetJoinAddress() const;				// Empty before the rendezvous server knows this game.

private:
	struct FGuest
	{
		std::unique_ptr<FPeer>	Peer;
		std::string				Number;
		DWORD					Address;
		DOUBLE					Since;
	};

	UTcpNetDriver* const			Driver;
	const FString					Server;
	FString							Host;
	INT								Port;
	FPeerIdentity					Identity;
	std::unique_ptr<FRendezvousLink> Link;
	std::vector<FGuest>				Guests;
	std::string						State, SentState;
	DOUBLE							RetryTime, StateTime;
	UBOOL							bKnown, bTold;

	void Handle(const std::string& Verb, const std::string& About, const std::string& Text);
	void TickGuests();
};

// For a player: asks for a game until its server answers.
class FPeerGuest
{
public:
	FPeerGuest(UPeerConnection* InConnection, const FString& InId, const FString& InHost, INT InPort);

	void Tick();

private:
	UPeerConnection* const			Connection;
	const std::string				Id;
	const FString					Host;
	const INT						Port;
	std::unique_ptr<FRendezvousLink> Link;
	std::unique_ptr<FPeer>			Peer;
	const DOUBLE					Started;
	DOUBLE							TryTime;
	UBOOL							bEnded;

	void Handle(const std::string& Verb, const std::string& About, const std::string& Text);
	void TryAgain(const TCHAR* Problem);
	void Fail(const TCHAR* Problem);
};

// The address of a game behind a rendezvous server is <number of the game>.<host>[:port].
UBOOL ParsePeerAddress(const FURL& URL, FString& Id, FString& Host, INT& Port);
