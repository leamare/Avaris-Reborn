// A server that brings players and games behind routers together. It needs no content of the game and no open match.
#pragma once

struct FRendezvousOptions
{
	int			Port = 7790;			// TCP for the games, and UDP with the same number to find out addresses.
	const char*	Address = "";			// Of this computer on the internet. Only relaying needs it.
	int			MaxRelayed = 0;			// Players whose packets may go through here if there is no direct way.
	int			RelayPorts = 50000;		// The first of their UDP ports.
	bool		bQuiet = false;
};

// Reads the command line. 0 if it does not ask for this server, -1 if it is wrong.
int ParseRendezvousOptions(int Count, char** Words, FRendezvousOptions& Options);

// Until the program is told to end. Gives the code for the system.
int RunRendezvous(const FRendezvousOptions& Options);
