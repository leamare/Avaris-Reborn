// Scripts that a server has sent, and what they may not do.
#include "CorePrivate.h"
#include "ScriptTrust.h"

// Commands that start programs, write settings and files, end the game or make it fail.
static const TCHAR* const RefusedCommands[] =
{
	TEXT("BINDKEY"), TEXT("CONFIGHASH"), TEXT("COPYTEXT"), TEXT("CRASH"), TEXT("DEBUG"), TEXT("DEMOPLAY"), TEXT("DEMOREC"),
	TEXT("DLMGR"), TEXT("DUMPLOADS"), TEXT("DUMPNATIVES"), TEXT("DUMPSTATS"), TEXT("EXEC"), TEXT("EXIT"), TEXT("GPF"), TEXT("INJECT"),
	TEXT("LANGUAGE"), TEXT("LANSPEED"), TEXT("LAUNCHMOD"), TEXT("MAPNAMES"), TEXT("NETSPEED"), TEXT("OBJ"), TEXT("OPENLINK"), TEXT("PASSWORD"), TEXT("QUIT"),
	TEXT("RELAUNCH"), TEXT("SAVEDISPLAY"), TEXT("SAVEGAME"), TEXT("SET"), TEXT("SETLANG"), TEXT("SETMOUSE"), TEXT("SETRENDERER"),
	TEXT("SOUND_REBOOT"), TEXT("SUPPRESS"), TEXT("UNSUPPRESS"),
};

static INT NumLimits = 0;

static UBOOL IsFromServer(const UObject* Object)
{
	while (Object && Object->GetOuter())
		Object = Object->GetOuter();
	return Object && Object->IsA(UPackage::StaticClass()) && (((const UPackage*)Object)->PackageFlags & PKG_FromServer);
}

UBOOL IsScriptOfServer(const FFrame& Stack)
{
	if (NumLimits)
		return 1;
	for (const FFrame* Frame = &Stack; Frame; Frame = Frame->PrevFrame)
		if (IsFromServer(Frame->Node))
			return 1;
	return 0;
}

FCommandsOfScript::FCommandsOfScript(const FFrame& Stack)
:	bLimited(IsScriptOfServer(Stack))
{
	NumLimits += bLimited;
}

FCommandsOfScript::~FCommandsOfScript()
{
	NumLimits -= bLimited;
}

UBOOL IsCommandRefused(const TCHAR* Command)
{
	if (!NumLimits)
		return 0;
	for (const TCHAR* Refused : RefusedCommands)
	{
		if (appStricmp(Refused, Command))
			continue;
		debugf(NAME_Warning, TEXT("A script of the server may not use the command %s"), Command);
		return 1;
	}
	return 0;
}
