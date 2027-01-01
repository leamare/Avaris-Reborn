// A direct connection to another computer over a WebRTC data channel. It gets through most routers without open ports.
// Nothing here knows the engine, because the library calls back from threads of its own.
#pragma once

#include <memory>
#include <string>
#include <vector>

// The certificate of a game. Its fingerprint is the number that players join with, so nobody in between can take its place.
struct FPeerIdentity
{
	std::string	Certificate, Key;		// As PEM.
	std::string	Id;						// See PeerProtocol.

	bool IsValid() const				{ return !Id.empty(); }
	bool Make();
	// From the file, or a new one that is written there.
	bool Load(const std::string& Path);
};

// Where a computer learns how it is seen from outside, and who relays if there is no direct way.
struct FPeerServers
{
	std::string	Host;
	int			Port = 0;
	std::string	User, Password;			// Empty without a relay.
	bool		bOnlyRelay = false;		// For tests.
};

class FPeer
{
public:
	enum EState { Connecting, Open, Closed };

	FPeer(const FPeerServers& Servers, const FPeerIdentity* Identity);
	~FPeer();

	// A guest begins with an offer. A host gives the offer that it got, and has an answer then.
	bool Offer();
	bool Answer(const std::string& Description);
	// For the guest: what the host has answered. Id is that of the game.
	bool Accept(const std::string& Description, const std::string& Id);

	// True once, when the description for the other side is complete.
	bool TakeDescription(std::string& Description);

	EState GetState() const;
	// One packet each. They may get lost or arrive in another order.
	void Send(const void* Data, size_t Count);
	bool Receive(std::vector<unsigned char>& Packet);

private:
	struct FShared;
	struct FLibrary;
	std::shared_ptr<FShared>	Shared;
	std::unique_ptr<FLibrary>	Library;
};

// Ends the threads of the library, when the last peer is gone.
void ClosePeerLibrary();
