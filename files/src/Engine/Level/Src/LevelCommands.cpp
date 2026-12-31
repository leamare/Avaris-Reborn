// Console commands of a level, also those for demos.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"
#include "UnNet.h"

UBOOL ULevel::Exec(const TCHAR* Cmd, FOutputDevice& Ar)
{
	guard(ULevel::Exec);
	if ((NetDriver && NetDriver->Exec(Cmd, Ar)) || (DemoRecDriver && DemoRecDriver->Exec(Cmd, Ar)))
		return 1;

	if (ParseCommand(&Cmd, TEXT("DEMOREC")))
	{
		RecordDemo(Cmd, Ar);
	}
	else if (ParseCommand(&Cmd, TEXT("DEMOPLAY")))
	{
		PlayDemo(Cmd, Ar);
	}
	else if (ParseCommand(&Cmd, TEXT("SHOWEXTENTLINECHECK")))
	{
		bShowExtentLineChecks = !bShowExtentLineChecks;
	}
	else if (ParseCommand(&Cmd, TEXT("SHOWLINECHECK")))
	{
		bShowLineChecks = !bShowLineChecks;
	}
	else if (ParseCommand(&Cmd, TEXT("SHOWPOINTCHECK")))
	{
		bShowPointChecks = !bShowPointChecks;
	}
	else if (ParseCommand(&Cmd, TEXT("DETAIL")))
	{
		if (ParseCommand(&Cmd, TEXT("SUPER")))
			DetailChange(DM_SuperHigh);
		else if (ParseCommand(&Cmd, TEXT("HIGH")))
			DetailChange(DM_High);
		else if (ParseCommand(&Cmd, TEXT("LOW")))
			DetailChange(DM_Low);
	}
	else if (ParseCommand(&Cmd, TEXT("PARTICLEATTEN")))
	{
		// The share of the particles, for the effects that are there and for those to come.
		const FLOAT Share = appAtof(*ParseToken(Cmd, 0));
		if (Share <= 0.f)
			return 1;
		GetLevelInfo()->ParticleAttenRange.Max = Share;
		for (TObjectIterator<AEmitter> Effect; Effect; ++Effect)
			for (INT Index = 0; !Effect->bDeleteMe && Index < Effect->Emitters.Num(); ++Index)
				if (Effect->Emitters(Index) && !Effect->Emitters(Index)->Disabled)
					Effect->Emitters(Index)->AttenMaxParticles(Share);
	}
	else if (ParseCommand(&Cmd, TEXT("DYNPARTICLEATTEN")))
	{
		const FLOAT Share = appAtof(*ParseToken(Cmd, 0));
		if (Share > 0.f)
			GetLevelInfo()->DynamicParticleAtten = Share;
	}
	else
		return 0;
	return 1;
	unguard;
}

/*-----------------------------------------------------------------------------
	Demos.
-----------------------------------------------------------------------------*/

static FString FreeDemoName()
{
	for (INT Number = 1; Number < 1000; ++Number)
	{
		const FString Name = FString::Printf(TEXT("demo%04d.dem"), Number);
		if (GFileManager->FileSize(*Name) < 0)
			return Name;
	}
	return TEXT("demo0001.dem");
}

void ULevel::RecordDemo(const TCHAR* Cmd, FOutputDevice& Ar)
{
	guard(ULevel::RecordDemo);

	// A second recording ends the first one.
	delete DemoRecDriver;
	DemoRecDriver = NULL;

	FURL Target;
	if (!ParseToken(Cmd, Target.Map, 0))
		Target.Map = FreeDemoName();
	if (Target.Map.Right(4) != TEXT(".dem"))
		Target.Map += TEXT(".dem");

	UClass* const Class = StaticLoadClass(UDemoRecDriver::StaticClass(), NULL, TEXT("ini:Engine.Engine.DemoRecordingDevice"), NULL, LOAD_NoFail, NULL);
	DemoRecDriver = ConstructObject<UDemoRecDriver>(Class);
	FString Error;
	if (DemoRecDriver->InitListen(this, Target, Error))
	{
		Ar.Logf(TEXT("Demo recording started to %s"), *Target.Map);
		return;
	}
	Ar.Logf(TEXT("Demo recording failed: %s"), *Error);
	delete DemoRecDriver;
	DemoRecDriver = NULL;
	unguard;
}

void ULevel::PlayDemo(const TCHAR* Cmd, FOutputDevice& Ar)
{
	guard(ULevel::PlayDemo);
	FString Name;
	if (!ParseToken(Cmd, Name, 0))
	{
		Ar.Log(TEXT("You must specify a filename"));
		return;
	}

	// The name may have options behind it, so the ending is put back after they are split off.
	const INT Ending = Name.Caps().InStr(TEXT(".DEM"));
	if (Ending != INDEX_NONE)
		Name = Name.Left(Ending) + Name.Mid(Ending + 4);
	FURL Source(NULL, *Name, TRAVEL_Absolute);
	Source.Map += TEXT(".dem");
	debugf(TEXT("Attempting to play demo %s"), *Source.Map);

	UGameEngine* const Game = CastChecked<UGameEngine>(Engine);
	if (Game->GPendingLevel)
		Game->CancelPending();
	Game->GPendingLevel = new UDemoPlayPendingLevel(Game, Source);
	if (!Game->GPendingLevel->DemoRecDriver)
	{
		Ar.Logf(TEXT("Demo playback failed: %s"), *Game->GPendingLevel->Error);
		delete Game->GPendingLevel;
		Game->GPendingLevel = NULL;
	}
	unguard;
}
