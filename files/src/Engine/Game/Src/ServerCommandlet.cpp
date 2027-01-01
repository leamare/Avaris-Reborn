// A dedicated server on the command line.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"
#include "ServerConsole.h"

IMPLEMENT_CLASS(UServerCommandlet)

void UServerCommandlet::StaticConstructor()
{
	LogToStdout = 1;
	IsClient = 0;
	IsEditor = 0;
	IsServer = 1;
	LazyLoad = 1;
}

INT UServerCommandlet::Main(const TCHAR* Parms)
{
	guard(UServerCommandlet::Main);
	TCHAR Language[256];
	if (GConfig->GetString(TEXT("Engine.Engine"), TEXT("Language"), Language, ARRAY_COUNT(Language)))
		UObject::SetLanguage(Language);

	FServerConsole::ReadOptions();
	FServerConsole Console;
	GLogHook = NULL;		// UCC shows the log itself.
	UEngine* const Engine = UEngine::GEngine = ConstructObject<UEngine>(
		StaticLoadClass(UEngine::StaticClass(), NULL, TEXT("ini:Engine.Engine.GameEngine"), NULL, LOAD_NoFail, NULL));
	Engine->Init();

	GIsRunning = 1;
	DOUBLE LastTime = appSeconds(), SecondStart = LastTime;
	INT Ticks = 0;
	while (GIsRunning && !GIsRequestingExit)
	{
		GStats.Clear();
		const DOUBLE Time = appSeconds();
		Engine->Tick(Max<FLOAT>(0.f, Time - LastTime));
		LastTime = Time;
		Console.Tick(Engine);

		++Ticks;
		if (Time > SecondStart + 1.0)
		{
			Engine->CurrentTickRate = Ticks / (Time - SecondStart);
			SecondStart = Time;
			Ticks = 0;
		}
		const FLOAT Rate = Engine->GetMaxTickRate();
		if (Rate > 0.f)
			appSleep(Max<FLOAT>(0.f, 1.0 / Rate - (appSeconds() - Time)));
	}
	GIsRunning = 0;
	return 0;
	unguard;
}
