// The state of the program that every module sees.
#pragma once

/*-----------------------------------------------------------------------------
	Services. appInit sets them.
-----------------------------------------------------------------------------*/

CORE_API extern FOutputDevice*		GLog;
CORE_API extern FOutputDevice*		GNull;			// Drops what it gets.
CORE_API extern FOutputDevice*		GThrow;			// Throws what it gets, like appThrowf.
CORE_API extern FOutputDevice*		GLogHook;		// Gets the log as well, if there is one.
CORE_API extern FOutputDeviceError*	GError;
CORE_API extern FFeedbackContext*	GWarn;
CORE_API extern FConfigCache*		GConfig;
CORE_API extern FFileManager*		GFileManager;
CORE_API extern FTransactionBase*	GUndo;			// Only while the editor makes a change that can be taken back.
CORE_API extern FExec*				GExec;			// Commands of the program around the engine.
CORE_API extern USystem*			GSys;
CORE_API extern USubsystem*			GWindowManager;
CORE_API extern USubsystem*			GLoadSaveManager;
CORE_API extern UDebugger*			GDebugger;
CORE_API extern FMemStack			GMem;
CORE_API extern FGlobalMath			GMath;

/*-----------------------------------------------------------------------------
	What the program is and what it is doing.
-----------------------------------------------------------------------------*/

CORE_API extern UBOOL	GIsClient;					// It has a player. Both are set in a game that also serves.
CORE_API extern UBOOL	GIsServer;
CORE_API extern UBOOL	GIsEditor;
CORE_API extern UBOOL	GIsUCC;
CORE_API extern UBOOL	GIsStarted;					// Inside of the main function.
CORE_API extern UBOOL	GIsGuarded;					// Errors are caught there.
CORE_API extern UBOOL	GIsRunning;					// Inside of its loop.
CORE_API extern UBOOL	GIsRequestingExit;			// The loop is to end.
CORE_API extern UBOOL	GIsCriticalError;
CORE_API extern UBOOL	GIsSlowTask;
CORE_API extern UBOOL	GIsBenchmarking;
CORE_API extern UBOOL	GIsGarbageCollecting;
CORE_API extern UBOOL	GIsProcessMarkPass;			// The part of it that looks for what is still in use.
CORE_API extern UBOOL	GLazyLoad;					// Large data stays in its file until it is needed.
CORE_API extern UBOOL	GIgnoreStaticFlag;			// Static actors may be made in a running game.
CORE_API extern QWORD	GTicks;						// Frames since the start.
CORE_API extern DWORD	GUglyHackFlags;				// Bit 1: the interface is being drawn.

CORE_API extern UBOOL	GEdShowFogInViewports;
CORE_API extern UBOOL	GEdSelectionLock;			// Nothing else can be selected.
CORE_API extern TArray<FEdLoadError> GEdLoadErrors;

/*-----------------------------------------------------------------------------
	The script.
-----------------------------------------------------------------------------*/

CORE_API extern UProperty*	GProperty;				// What the last instruction with a variable found: its kind,
CORE_API extern BYTE*		GPropAddr;				// where it is,
CORE_API extern UObject*	GPropObject;			// and the object it is in, if that has to know about changes.
CORE_API extern DWORD		GRuntimeUCFlags;
CORE_API extern UBOOL		GIsScriptable;
CORE_API extern UBOOL		GIsStrict;				// Warnings of the script are errors.
CORE_API extern UBOOL		GScriptEntryTag;		// How many calls deep it is.
CORE_API extern INT			GScriptCycles;

/*-----------------------------------------------------------------------------
	Texts and numbers.
-----------------------------------------------------------------------------*/

CORE_API extern TCHAR		GTrue[64], GFalse[64], GYes[64], GNo[64], GNone[64];	// In the language of the player.
CORE_API extern TCHAR		GIni[256], GUserIni[256];
CORE_API extern TCHAR		GCdPath[256];
CORE_API extern TCHAR		GErrorHist[4096];		// The error and the functions it went through.
CORE_API extern TCHAR		GBuildLabel[32], GMachineOS[32], GMachineCPU[32], GMachineVideo[32];
CORE_API extern ERunningOS	GRunningOS;
extern "C" DLL_EXPORT TCHAR	GPackage[];				// The name of the module. Each has its own.

constexpr DOUBLE	GSecondsPerCycle		= 1e-9;		// appCycles counts nanoseconds.
constexpr FLOAT		GAudioDefaultRadius		= 80.f;
constexpr FLOAT		NEAR_CLIPPING_PLANE		= 10.f;
constexpr FLOAT		FAR_CLIPPING_PLANE		= 65536.f;
