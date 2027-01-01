// The program of the editor: starts the engine for editing and runs the frames of its window.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "EditorLog.h"
#include "EditorWindow.h"
#include "FConfigCacheIni.h"
#include "SplashWindow.h"
#include "SystemFiles.h"

extern "C" { TCHAR GPackage[64] = TEXT("AvarisEditor"); }

// What Core gets from the program.
static FConsoleErrors Error;
static FSystemFileManager FileManager;

static void StartEngine()
{
	guard(StartEngine);
	const DOUBLE Start = appSeconds();
	GIsEditor = GIsClient = GIsServer = GIsScriptable = 1;
	GLazyLoad = 1;
	// The class of the script belongs to the native one.
	UObject::StaticLoadClass(UUnrealEdEngine::StaticClass(), NULL, TEXT("UnrealEd.UnrealEdEngine"), NULL, LOAD_NoFail, NULL);
	UEngine* const Engine = ConstructObject<UUnrealEdEngine>(UUnrealEdEngine::StaticClass());
	UEngine::GEngine = Engine;
	Engine->Init();
	debugf(TEXT("Startup time: %.1f seconds"), appSeconds() - Start);
	unguard;
}

static void RunFrames(FEditorWindow& Window)
{
	guard(RunFrames);
	static const DOUBLE FrameTime = 1.0 / 60.0;
	GIsRunning = 1;
	INT ExitFrames = 0;
	Parse(appCmdLine(), TEXT("EXITFRAMES="), ExitFrames);
	DOUBLE Last = appSeconds();
	while (!GIsRequestingExit)
	{
		if (Window.IsIdle() && !SDL_WaitEventTimeout(NULL, Window.GetWaitTime()) && Window.IsIdle())
			continue;
		const DOUBLE Time = appSeconds();
		Window.Frame(Clamp<FLOAT>(Time - Last, 0.0005f, 0.25f));
		Last = Time;
		appSleep(Max<FLOAT>(0.f, FrameTime - (appSeconds() - Time)));
		if (ExitFrames > 0 && --ExitFrames == 0)
			appRequestExit(0);
	}
	GIsRunning = 0;
	unguard;
}

static void Run(const TCHAR* CommandLine)
{
	appInit(GPackage, CommandLine, &GEditorLog, &Error, &GEditorMessages, &FileManager, FConfigCacheIni::Factory, 1);
	FSplashWindow Splash;
	if (!ParseParam(appCmdLine(), TEXT("nosplash")))
		Splash.Open();
	StartEngine();
	FEditorWindow Window;
	Window.Open();
	Window.Later([&Splash] { Splash.Close(); });		// As soon as the window has a picture.
	// A map may be named, as in "AvarisEditor ../Maps/Name.unr".
	const TCHAR* Options = appCmdLine();
	FString Map;
	if (ParseToken(Options, Map, 0) && Map[0] != '-')
		Window.Later([&Window, Map] { Window.LoadMap(*Map); });
	RunFrames(Window);
	Window.Close();
	appPreExit();
}

int main(int argc, char** argv)
{
	TCHAR CommandLine[4096] = TEXT("");		// As long as that of Core.
	UBOOL bOwnSettings = 0;
	for (int Index = 1; Index < argc; ++Index)
	{
		if (appStrlen(CommandLine) + strlen(argv[Index]) + 32 > ARRAY_COUNT(CommandLine))
		{
			fprintf(stderr, "The command line is too long.\n");
			return 1;
		}
		bOwnSettings |= SDL_strncasecmp(argv[Index], "-ini=", 5) == 0;
		if (Index > 1)
			appStrcat(CommandLine, TEXT(" "));
		appStrcat(CommandLine, appFromAnsi(argv[Index]));
	}
	// The settings are those of the game.
	if (!bOwnSettings)
		appStrcat(CommandLine, TEXT(" -INI=Avaris.ini"));

	GIsStarted = 1;
#ifndef _WIN32
	strcpy(GModule, "AvarisEditor");		// Names the log.
#endif
	appStrcpy(GPackage, appPackage());

	bool bFailed = false;
#ifdef _DEBUG
	Run(CommandLine);
#else
	try
	{
		GIsGuarded = 1;
		Run(CommandLine);
		GIsGuarded = 0;
	}
	catch (...)
	{
		bFailed = true;
		Error.HandleError();
	}
#endif
	appExit();
	GIsStarted = 0;
	if (bFailed)
	{
		fflush(NULL);
		_Exit(1);
	}
	return 0;
}
