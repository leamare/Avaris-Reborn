// The program of the game: installs its content if that is missing, lets the player choose what to start, starts
// the engine and runs its frames.
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>

#include "Engine.h"
#include "AssetInstall.h"
#include "LauncherTexts.h"
#include "Rendezvous.h"
#include "ScriptDebugger.h"
#include "SetupWindow.h"

#include "FConfigCacheIni.h"
#include "ServerConsole.h"
#include "Messages.h"
#include "SystemFiles.h"

extern "C" { TCHAR GPackage[64] = TEXT("SDLLaunch"); }

// What Core gets from the program.
static FLogFile Log;
static FConsoleErrors Error;
static FConsoleMessages Warn;
static FSystemFileManager FileManager;

// -BENCHMARK -SECONDS=n plays n seconds of game time in equal steps, however long the frames take, and
// writes their durations to ../Benchmark.
class FBenchmark
{
public:
	static constexpr FLOAT Step = 1.f / 30.f;

	FBenchmark()
	{
		INT Seconds = 0;
		Parse(appCmdLine(), TEXT("SECONDS="), Seconds);
		Frames = Seconds * 30;
		appRandInit(0);
	}

	void FrameEnded(FLOAT Milliseconds)
	{
		// The first ones still load.
		if (++Played > Discarded)
			Durations.AddItem(Milliseconds);
		if (Frames && Played >= Frames)
			appRequestExit(0);
	}

	void Report() const
	{
		if (!Durations.Num())
			return;
		FString Table = TEXT("Frame,Milliseconds\r\n");
		FLOAT Total = 0.f, Shortest = Durations(0), Longest = Durations(0);
		for (INT Index = 0; Index < Durations.Num(); ++Index)
		{
			const FLOAT Duration = Durations(Index);
			Table += FString::Printf(TEXT("%i,%f\r\n"), Index, Duration);
			Total += Duration;
			Shortest = Min(Shortest, Duration);
			Longest = Max(Longest, Duration);
		}
		INT Year, Month, DayOfWeek, Day, Hour, Minute, Second, Millisecond;
		appSystemTime(Year, Month, DayOfWeek, Day, Hour, Minute, Second, Millisecond);
		const FString Time = FString::Printf(TEXT("%i-%02i-%02i-%02i-%02i-%02i"), Year, Month, Day, Hour, Minute, Second);
		const FString Result = FString::Printf(TEXT("%s: %f / %f / %f frames per second (lowest, average, highest)\r\n"),
			*Time, 1000.f / Longest, 1000.f * Durations.Num() / Total, 1000.f / Shortest);
		debugf(TEXT("Benchmark %s"), *Result);

		GFileManager->MakeDirectory(TEXT("../Benchmark"));
		appSaveStringToFile(Table, *FString::Printf(TEXT("../Benchmark/%s.csv"), *Time));
		FString Results;
		appLoadFileToString(Results, TEXT("../Benchmark/benchmark.log"));
		appSaveStringToFile(Results + Result, TEXT("../Benchmark/benchmark.log"));
	}

private:
	static constexpr INT Discarded = 10;
	INT				Frames = 0, Played = 0;
	TArray<FLOAT>	Durations;
};

static void WaitForTickRate(UEngine* Engine, DOUBLE FrameStart)
{
	guard(WaitForTickRate);
	const FLOAT Rate = Engine->GetMaxTickRate();
	if (Rate > 0.f)
		appSleep(Max<FLOAT>(0.f, 1.0 / Rate - (appSeconds() - FrameStart)));
	unguard;
}

static void RunFrames(UEngine* Engine, FServerConsole* Console)
{
	guard(RunFrames);
	const UBOOL Recording = ParseParam(appCmdLine(), TEXT("RECORDMOVIE"));
	INT ExitFrames = 0;
	Parse(appCmdLine(), TEXT("EXITFRAMES="), ExitFrames);
	FBenchmark* Benchmark = GIsBenchmarking ? new FBenchmark : nullptr;
	UClient* Client = Engine->Client;

	GIsRunning = 1;
	TakeDebuggedTime();
	DOUBLE LastTime = appSeconds(), SecondStart = LastTime;
	DWORD LastCycles = appCycles();
	INT Ticks = 0;
	while (GIsRunning && !GIsRequestingExit)
	{
		GStats.Clear();
		LastTime += TakeDebuggedTime();			// No time has passed for the game while it stood still.
		DOUBLE Time = appSeconds();
		Engine->Tick(Benchmark || Recording ? FBenchmark::Step : Time - LastTime);
		if (appSeconds() < Time)
			SecondStart = Time = appSeconds();	// Somebody has set the clock back.
		LastTime = Time;
		if (GDebugger)
			GDebugger->Tick();

		++Ticks;
		if (Time > SecondStart + 1.0)
		{
			Engine->CurrentTickRate = Ticks / (Time - SecondStart);
			SecondStart = Time;
			Ticks = 0;
		}
		if (!Benchmark)
			WaitForTickRate(Engine, Time);
		if (Client && Client->Viewports.Num())
		{
			Client->Viewports(0)->UpdateInput(0, 0);
			if (Recording)
				Client->Viewports(0)->Exec(TEXT("shot"));
		}

		if (Console)
			Console->Tick(Engine);

		const DWORD Cycles = appCycles();
		GStats.DWORDStats(GEngineStats.STATS_Frame_TotalCycles) = Cycles - LastCycles;
		GStats.DWORDStats(GEngineStats.STATS_Game_ScriptCycles) = GScriptCycles;
		GScriptCycles = 0;
		if (Benchmark)
			Benchmark->FrameEnded((DWORD)(Cycles - LastCycles) * GSecondsPerCycle * 1000.f);
		LastCycles = Cycles;
		if (ExitFrames > 0 && --ExitFrames == 0)
			appRequestExit(0);
	}
	GIsRunning = 0;
	if (Benchmark)
		Benchmark->Report();
	delete Benchmark;
	unguard;
}

// -640x480 and the like: the size in fullscreen.
static void ApplyResolutionOption()
{
	guard(ApplyResolutionOption);
	FString Client;
	GConfig->GetString(TEXT("Engine.Engine"), TEXT("ViewportManager"), Client);
	const TCHAR* CommandLine = appCmdLine();
	for (FString Option; ParseToken(CommandLine, Option, 0); )
	{
		INT Width = 0, Height = 0, Length = 0;
		if (sscanf(appToAnsi(*Option), "-%dx%d%n", &Width, &Height, &Length) != 2 || Length != Option.Len() || Width <= 0 || Height <= 0)
			continue;
		GConfig->SetInt(*Client, TEXT("FullscreenViewportX"), Width);
		GConfig->SetInt(*Client, TEXT("FullscreenViewportY"), Height);
	}
	unguard;
}

static UEngine* StartEngine()
{
	guard(StartEngine);
	const DOUBLE Start = appSeconds();
	UClass* Class = UObject::StaticLoadClass(UGameEngine::StaticClass(), NULL, TEXT("ini:Engine.Engine.GameEngine"), NULL, LOAD_NoFail, NULL);
	UEngine* Engine = ConstructObject<UEngine>(Class);
	UEngine::GEngine = Engine;
	Engine->Init();
	debugf(TEXT("Startup time: %f seconds"), appSeconds() - Start);
	return Engine;
	unguard;
}

// Installs the content of the original game if it is missing, -install= says from where.
// The game itself does not get to see that option.
static UBOOL LanguageChosen = 0;		// In the window that installs the content, so the settings do not have it yet.

static UBOOL PrepareAssets(int& argc, char** argv, UBOOL Interactive)
{
	std::string Source;
	int Count = 1;
	for (int Index = 1; Index < argc; ++Index)
		if (SDL_strncasecmp(argv[Index], "-install=", 9) == 0)
			Source = argv[Index] + 9;
		else
			argv[Count++] = argv[Index];
	argc = Count;

	// The directory above System.
	char* Current = SDL_GetCurrentDirectory();
	std::string Root = Current ? Current : "";
	SDL_free(Current);
	for (char& Letter : Root)
		if (Letter == '\\')
			Letter = '/';
	if (Root.size() && Root.back() == '/')
		Root.pop_back();
	Root = Root.find('/') != std::string::npos ? Root.substr(0, Root.rfind('/')) : "..";
	const FAssetInstall Install(Root);
	// Named again, a source can add what an earlier one did not have.
	if (Source.empty() ? Install.IsInstalled() : Install.IsComplete())
		return 1;
	SetLauncherLanguage(Interactive ? FindSystemLanguage() : "int");
	LanguageChosen = Interactive;
	return SetupAssets(Root, Source, Interactive);
}

// The settings of an older version can name a renderer that is gone.
static void ReplaceOldRenderer()
{
	if (appStricmp(GConfig->GetStr(TEXT("Engine.Engine"), TEXT("RenderDevice")), TEXT("D3DDrv.D3DRenderDevice")))
		return;
#ifdef _WIN32
	const TCHAR* Class = TEXT("D3D11Drv.D3D11RenderDevice");
#else
	const TCHAR* Class = TEXT("OpenGLDrv.OpenGLRenderDevice");
#endif
	GConfig->SetString(TEXT("Engine.Engine"), TEXT("RenderDevice"), Class);
	GConfig->Flush(0);
}

// Started without options, the player chooses what to start. After several crashes in a row also another renderer.
static void SaveLanguage()
{
	const TCHAR* const Language = appFromAnsi(GetLauncherLanguage());
	if (!appStricmp(UObject::GetLanguage(), Language))
		return;
	GConfig->SetString(TEXT("Engine.Engine"), TEXT("Language"), Language);
	GConfig->Flush(0);
	UObject::SetLanguage(Language);
}

static ESetupChoice AskPlayer(FCrashCounter& Counter)
{
	guard(AskPlayer);
	const UBOOL Crashed = Counter.GetCrashes() >= 2;
	const TCHAR* Options = appCmdLine();
	while (*Options == ' ')
		++Options;
	if (!Crashed && *Options)
		return SETUP_Play;
	std::string Class = appToAnsi(GConfig->GetStr(TEXT("Engine.Engine"), TEXT("RenderDevice")));
	SetLauncherLanguage(appToAnsi(UObject::GetLanguage()));
	const ESetupChoice Choice = SetupStart(Crashed ? GetSetupRenderers() : std::vector<FSetupRenderer>(), Class, Crashed, GIsRequestingExit);
	SaveLanguage();
	if (Crashed && Choice == SETUP_Play)
	{
		GConfig->SetString(TEXT("Engine.Engine"), TEXT("RenderDevice"), appFromAnsi(Class.c_str()));
		GConfig->Flush(0);
	}
	if (Crashed)
		Counter.Reset();
	return Choice;
	unguard;
}

static ESetupChoice Run(const TCHAR* CommandLine, UBOOL DedicatedServer)
{
	FServerConsole* const Console = DedicatedServer ? new FServerConsole : nullptr;
	GIsServer = DedicatedServer;
	GIsClient = !DedicatedServer;
	appInit(GPackage, CommandLine, &Log, &Error, &Warn, &FileManager, FConfigCacheIni::Factory, 1);

	// A player's game is a server as well: others can join it.
	GIsServer = 1;
	GIsEditor = 0;
	GIsScriptable = 1;
	GLazyLoad = DedicatedServer || ParseParam(appCmdLine(), TEXT("LAZY"));
	GIsBenchmarking = ParseParam(appCmdLine(), TEXT("BENCHMARK"));
	ApplyResolutionOption();
	ReplaceOldRenderer();

	// Test runs and servers have nobody to ask.
	const UBOOL Attended = !DedicatedServer && !GIsBenchmarking && !appStrfind(appCmdLine(), TEXT("EXITFRAMES="));
	if (Attended && LanguageChosen)
		SaveLanguage();
	FCrashCounter* Counter = Attended ? new FCrashCounter : nullptr;
	const ESetupChoice Choice = Counter ? AskPlayer(*Counter) : SETUP_Play;
	if (Choice == SETUP_Play)
	{
		if (Counter)
			Counter->Start();
		if (DedicatedServer)
			FServerConsole::ReadOptions();
		StartDebugger();
		UEngine* Engine = StartEngine();
		FString Script;
		if (Parse(appCmdLine(), TEXT("EXEC="), Script) && Engine->Client && Engine->Client->Viewports.Num())
			Engine->Client->Viewports(0)->Exec(*(FString(TEXT("exec ")) + Script), *GLog);
		if (!GIsRequestingExit)
			RunFrames(Engine, Console);
	}
	if (Counter)
		Counter->Finish();
	delete Counter;
	appPreExit();
	delete Console;
	return Choice;
}

int main(int argc, char** argv)
{
	// This server needs nothing of the game.
	FRendezvousOptions Rendezvous;
	if (const int Wanted = ParseRendezvousOptions(argc, argv, Rendezvous))
		return Wanted > 0 ? RunRendezvous(Rendezvous) : 1;

	// The setup allocates memory before the engine does.
	UBOOL DedicatedServer = 0;
	for (int Index = 1; Index < argc; ++Index)
		DedicatedServer |= ParseParam(appFromAnsi(argv[Index]), TEXT("SERVER"));
	if (!PrepareAssets(argc, argv, !DedicatedServer))
		return 1;

	TCHAR CommandLine[4096] = TEXT("");		// As long as that of Core.
	for (int Index = 1; Index < argc; ++Index)
	{
		if (appStrlen(CommandLine) + SDL_strlen(argv[Index]) + 2 > ARRAY_COUNT(CommandLine))
		{
			fprintf(stderr, "The command line is too long.\n");
			return 1;
		}
		if (Index > 1)
			appStrcat(CommandLine, TEXT(" "));
		appStrcat(CommandLine, appFromAnsi(argv[Index]));
	}

	GIsStarted = 1;
#ifndef _WIN32
	strcpy(GModule, "Avaris");		// Names the log and the configuration.
#endif
	appStrcpy(GPackage, appPackage());

	bool Failed = false;
	ESetupChoice Choice = SETUP_Play;
#ifdef _DEBUG
	Choice = Run(CommandLine, DedicatedServer);
#else
	try
	{
		GIsGuarded = 1;
		Choice = Run(CommandLine, DedicatedServer);
		GIsGuarded = 0;
	}
	catch (...)
	{
		Failed = true;
		Error.HandleError();
	}
#endif
	appExit();
	GIsStarted = 0;
	if (Failed)
	{
		// The class objects are not in a state to be destroyed after an error; show the message and leave.
		fflush(NULL);
		_Exit(1);
	}
	if (Choice == SETUP_Editor)
		return StartEditor() ? 0 : 1;
	return 0;
}
