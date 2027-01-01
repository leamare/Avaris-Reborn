// The connection between the editor and a game that it follows: messages of lines with fields, on this computer only.
#pragma once

#include <string>
#include <vector>

typedef std::vector<std::string> FDebugFields;

class FDebugLink
{
public:
	FDebugLink() {}
	~FDebugLink()								{ Close(); }
	FDebugLink(const FDebugLink&) = delete;
	FDebugLink& operator=(const FDebugLink&) = delete;

	// The editor waits for the game. Listen gives the port, or 0.
	int Listen();
	bool Accept();								// Whether somebody has come. Only one is let in.
	bool Connect(int Port);						// The game.
	void Close();

	bool IsOpen() const							{ return Socket != None; }
	void Send(const FDebugFields& Fields);
	bool Receive(FDebugFields& Fields);			// Does not wait. IsOpen tells whether the other one has gone.
	void Wait(int Milliseconds);				// Until something comes.

private:
	static constexpr long long None = -1;
	long long	Socket = None, Listener = None;
	std::string	Incoming;

	void Start(long long NewSocket);
};
