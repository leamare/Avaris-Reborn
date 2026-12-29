// The window that opens instead of the game: for the content of the original game while it is missing, and for
// another renderer after the game has crashed repeatedly.
#pragma once

#include <string>
#include <vector>

// Installs the content into Root, the directory above System. Source is a directory or an archive to start with
// right away, or empty. Without Interactive everything happens in the terminal. False: the game cannot start.
bool SetupAssets( const std::string& Root, const std::string& Source, bool Interactive );

struct FSetupRenderer
{
	std::string	Class, Title;
};
// The renderers that this system has the libraries for.
std::vector<FSetupRenderer> GetSetupRenderers();
// Lets the player choose, Class holds the current one. False: the player does not want to play, or Stop has been
// set, by a signal.
bool SetupRenderer( const std::vector<FSetupRenderer>& Renderers, std::string& Class, const volatile int& Stop );

// Counts the starts that did not end properly, in Running.ini of the current directory: each start adds one
// until Finish. Another game that runs at the same time does not count.
class FCrashCounter
{
public:
	FCrashCounter();
	~FCrashCounter();

	int		GetCrashes() const { return Crashes; }
	void	Reset();		// The player has seen the window.
	void	Finish();		// The game ends properly.

private:
	void	Write( int Number );

	int		Crashes = 0;		// Before this start.
#ifdef _WIN32
	void*	File;
#else
	int		File;
#endif
};
