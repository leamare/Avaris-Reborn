// How the engine starts and ends.
#include "CorePrivate.h"

#ifndef FINAL_RELEASE
TCHAR GCmdLine[4096] = TEXT("");
#else
TCHAR GCmdLine[256] = TEXT("");
#endif

const TCHAR* appCmdLine()
{
	return GCmdLine;
}

// The name of the settings is on the command line, or it is Name. The file is made from the one with the defaults.
static void FindSettings(const TCHAR* Match, const TCHAR* Name, const TCHAR* Defaults, UBOOL Required, TCHAR* Result, INT Size)
{
	if (!Parse(appCmdLine(), Match, Result, Size))
		appStrncpy(Result, Name, Size);
	if (!Required || GFileManager->FileSize(Result) >= 0)
		return;
	FString Text;
	if (!appLoadFileToString(Text, Defaults))
		appErrorf(TEXT("%s is missing."), Defaults);
	appSaveStringToFile(Text, Result);
}

void appInit(const TCHAR* Package, const TCHAR* CommandLine, FMalloc* Malloc, FOutputDevice* Log, FOutputDeviceError* Error,
	FFeedbackContext* Warn, FFileManager* FileManager, FConfigCache* (*ConfigFactory)(), UBOOL RequireConfig)
{
	guard(appInit);
	// Each step needs those before it.
	appStrncpy(GCmdLine, CommandLine, ARRAY_COUNT(GCmdLine));
	appStrncpy(GErrorHist, TEXT("General protection fault!\r\n\r\nHistory: "), ARRAY_COUNT(GErrorHist));
	GFileManager = FileManager;
	GLog = Log;
	GError = Error;
	GWarn = Warn;
	GMalloc = Malloc;
	GMalloc->Init();
	if (GSynchronizeFactory)
		GSynchronizeFactory->Init();
	if (GThreadFactory)
		GThreadFactory->Init();
	FName::StaticInit();
	appPlatformPreInit();

	// The files. Names are relative to the directory of the program.
	GFileManager->Init(1);
	GFileManager->SetDefaultDirectory(appBaseDir());
	debugf(NAME_Init, TEXT("Version: %i"), ENGINE_VERSION);
	debugf(NAME_Init, TEXT("Compiled: %s"), TEXT(__DATE__) TEXT(" ") TEXT(__TIME__));
	debugf(NAME_Init, TEXT("Command line: %s"), appCmdLine());
	debugf(NAME_Init, TEXT("Base directory: %s"), appBaseDir());
	GIsStrict = ParseParam(appCmdLine(), TEXT("STRICT"));

	// The settings. A mod has its own.
	FindSettings(TEXT("INI="), *FString::Printf(TEXT("%s.ini"), Package), TEXT("Default.ini"), RequireConfig, GIni, ARRAY_COUNT(GIni));
	FindSettings(TEXT("USERINI="), TEXT("User.ini"), TEXT("DefUser.ini"), RequireConfig, GUserIni, ARRAY_COUNT(GUserIni));
	appInitMod();
	debugf(NAME_Init, TEXT("Ini:%s   UserIni:%s"), GIni, GUserIni);
	GConfig = ConfigFactory();
	GConfig->Init(GIni, GUserIni, RequireConfig);
	TCHAR Language[256];
	if (GConfig->GetString(TEXT("Engine.Engine"), TEXT("Language"), Language, ARRAY_COUNT(Language)))
		UObject::SetLanguage(Language);

	UObject::StaticInit();
	GMem.Init(65536);
	appPlatformInit();
	unguard;
}

// The part of the end that may fail. It is left out after an error.
void appPreExit()
{
	guard(appPreExit);
	debugf(NAME_Exit, TEXT("Preparing to exit."));
	appPlatformPreExit();
	GMem.Exit();
	UObject::StaticExit();
	unguard;
}

void appExit()
{
	guard(appExit);
	debugf(NAME_Exit, TEXT("Exiting."));
	appPlatformExit();
	if (GConfig)
	{
		GConfig->Exit();
		delete GConfig;
		GConfig = NULL;
	}
	FName::StaticExit();
	if (!GIsCriticalError)
		GMalloc->DumpAllocs();
	appRelaunch();
	unguard;
}
