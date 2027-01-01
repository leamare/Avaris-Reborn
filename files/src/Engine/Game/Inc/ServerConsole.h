// What the owner of a dedicated server needs: commands from the terminal, a password and a list of banned addresses.
#pragma once

class ENGINE_API FServerConsole
{
public:
	// Opens the terminal and shows the log there.
	FServerConsole();
	~FServerConsole();

	// Takes what the options say into the settings, where it stays. Before the engine starts.
	static void ReadOptions();

	// Runs the commands that came since the last frame.
	void Tick(UEngine* Engine);

	// Text of an error for a player who may not join, or nothing. Address can end with a port.
	static FString Refuse(const TCHAR* Options, const FString& Address);

	static UBOOL NeedsPassword();

	// One line as somebody would type it.
	static void Run(UEngine* Engine, const TCHAR* Line, FOutputDevice& Out);

private:
	ANSICHAR	Typed[1024];
	INT			Length;
	UBOOL		bClosed;

	INT Receive(ANSICHAR* Data, INT Size);
};
