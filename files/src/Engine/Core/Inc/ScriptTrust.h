// Scripts that a server has sent. They may play, but the computer of the player is not theirs: no settings, files and programs.
#pragma once

// A package from the folder of downloads. The flag only exists in memory.
enum { PKG_FromServer = 0x40000000 };

// Whether the running script was sent by a server, or was called by one that was.
CORE_API UBOOL IsScriptOfServer(const FFrame& Stack);

// As long as it exists, commands that reach beyond the match are unknown if the script is one of a server.
class CORE_API FCommandsOfScript
{
public:
	explicit FCommandsOfScript(const FFrame& Stack);
	~FCommandsOfScript();
private:
	const UBOOL bLimited;
};

// For ParseCommand.
UBOOL IsCommandRefused(const TCHAR* Command);
