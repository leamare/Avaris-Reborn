// The state of the program that every module sees, as it is before anything runs.
#include "CorePrivate.h"

// Whatever is said before the start, nobody hears it.
static class FNobody : public FOutputDeviceError
{
public:
	virtual void Serialize(const TCHAR* Text, EName Event) {}
	virtual void HandleError() {}
} Nobody;

static class FThrower : public FOutputDevice
{
public:
	virtual void Serialize(const TCHAR* Text, EName Event) { appThrowf(TEXT("%s"), Text); }
} Thrower;

FOutputDevice*		GLog = &Nobody;
FOutputDevice*		GNull = &Nobody;
FOutputDevice*		GThrow = &Thrower;
FOutputDevice*		GLogHook = NULL;
FOutputDeviceError*	GError = &Nobody;
FFeedbackContext*	GWarn = NULL;
FConfigCache*		GConfig = NULL;
FTransactionBase*	GUndo = NULL;
FExec*				GExec = NULL;
USystem*			GSys = NULL;
USubsystem*			GWindowManager = NULL;
USubsystem*			GLoadSaveManager = NULL;
UDebugger*			GDebugger = NULL;
FMemStack			GMem;
FGlobalMath			GMath;

UBOOL	GIsClient = 0;
UBOOL	GIsServer = 0;
UBOOL	GIsEditor = 0;
UBOOL	GIsUCC = 0;
UBOOL	GIsStarted = 0;
UBOOL	GIsGuarded = 0;
UBOOL	GIsRunning = 0;
UBOOL	GIsRequestingExit = 0;
UBOOL	GIsCriticalError = 0;
UBOOL	GIsSlowTask = 0;
UBOOL	GIsBenchmarking = 0;
UBOOL	GIsGarbageCollecting = 0;
UBOOL	GIsProcessMarkPass = 0;
UBOOL	GLazyLoad = 0;
UBOOL	GIgnoreStaticFlag = 0;
QWORD	GTicks = 1;
DWORD	GUglyHackFlags = 0;

UBOOL	GEdShowFogInViewports = 1;
UBOOL	GEdSelectionLock = 0;
TArray<FEdLoadError> GEdLoadErrors;

UProperty*	GProperty = NULL;
BYTE*		GPropAddr = NULL;
UObject*	GPropObject = NULL;
DWORD		GRuntimeUCFlags = 0;
UBOOL		GIsScriptable = 0;
UBOOL		GIsStrict = 0;
UBOOL		GScriptEntryTag = 0;
INT			GScriptCycles = 0;

TCHAR		GTrue[64] = TEXT("True");
TCHAR		GFalse[64] = TEXT("False");
TCHAR		GYes[64] = TEXT("Yes");
TCHAR		GNo[64] = TEXT("No");
TCHAR		GNone[64] = TEXT("None");
TCHAR		GIni[256] = TEXT("");
TCHAR		GUserIni[256] = TEXT("");
TCHAR		GCdPath[256] = TEXT("");
TCHAR		GErrorHist[4096] = TEXT("");
TCHAR		GBuildLabel[32] = TEXT("No Label");
TCHAR		GMachineOS[32] = TEXT("No OS");
TCHAR		GMachineCPU[32] = TEXT("No CPU");
TCHAR		GMachineVideo[32] = TEXT("No Video");
ERunningOS	GRunningOS = OS_UNKNOWN;

// Only for the objects of Core.
UBOOL	GNoGC = 0;
UBOOL	GCheckConflicts = 0;
UBOOL	GExitPurge = 0;

IMPLEMENT_PACKAGE(Core);
