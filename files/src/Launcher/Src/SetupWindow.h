// The window that opens before the game: installs the content of the original game while it is missing, then starts
// the game or the editor. After repeated crashes it offers another renderer.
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

// The program of the editor in the current directory, empty if this installation has none.
std::string FindEditor();
// Goes on by itself after this process has ended.
bool StartEditor();

enum ESetupChoice
{
	SETUP_Play, SETUP_Editor, SETUP_Quit
};
// Lets the player choose what to start. With Crashed also the renderer, Class holds the current one. Stop is set by
// a signal.
ESetupChoice SetupStart( const std::vector<FSetupRenderer>& Renderers, std::string& Class, bool Crashed, const volatile int& Stop );

// Counts the starts that did not end properly, in Running.ini of the current directory: Start adds one until
// Finish. Another game that runs at the same time does not count.
class FCrashCounter
{
public:
	FCrashCounter();
	~FCrashCounter();

	int		GetCrashes() const { return Crashes; }
	void	Reset() { Crashes = 0; }		// The player has seen the window.
	void	Start() { Write( Crashes + 1 ); }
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
