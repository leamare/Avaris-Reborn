// A loaded level comes to life.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"
#include "GameParts.h"

// Scripts spawn and destroy actors on the way, so the list is read anew each time.
template<class T> static void ForActors(ULevel* Level, T Do)
{
	for (INT Index = 0; Index < Level->Actors.Num(); ++Index)
		if (AActor* const Actor = Level->Actors(Index))
			Do(Actor);
}

// New actors go through all of this when they are spawned.
template<class T> static void ForWaitingActors(ULevel* Level, T Do)
{
	ForActors(Level, [&](AActor* Actor) { if (!Actor->bScriptInitialized) Do(Actor); });
}

// Puts an actor on another one, by the tag or name that the map gives, or on what is below it.
static void FindStartBase(ULevel* Level, AActor* Actor)
{
	if (Actor->AttachTag != NAME_None)
	{
		for (INT Index = 0; Index < Level->Actors.Num(); ++Index)
		{
			AActor* const Base = Level->Actors(Index);
			if (Base && (Base->Tag == Actor->AttachTag || Base->GetFName() == Actor->AttachTag))
			{
				Actor->SetBase(Base, FVector(0, 0, 1), 0);
				return;
			}
		}
	}
	else if (Actor->bCollideWorld && Actor->bShouldBaseAtStartup && (Actor->Physics == PHYS_None || Actor->Physics == PHYS_Rotating))
		Actor->FindBase();
}

void BeginPlay(ULevel* Level, const FURL& URL, const FString& Options)
{
	guard(BeginPlay);
	ALevelInfo* const Info = Level->GetLevelInfo();
	if (!Info->bPathsRebuilt)
		debugf(TEXT("*** WARNING - PATHS MAY NOT BE VALID ***"));
	debugf(NAME_Log, TEXT("Bringing %s up for play (%i)..."), Level->GetFullName(), appRound(Level->Engine->GetMaxTickRate()));

	Level->FinishedPrecaching = 0;
	Level->TimeSeconds = 0;
	Info->TimeSeconds = 0;
	Info->GetDefaultPhysicsVolume()->bNoDelete = 1;

	// The server sends all others.
	if (!Level->IsServer())
		ForActors(Level, [=](AActor* Actor)
		{
			if (Actor->bStatic || Actor->bNoDelete)
				Exchange(Actor->Role, Actor->RemoteRole);
			else
				Level->DestroyActor(Actor);
		});

	ForActors(Level, [=](AActor* Actor)
	{
		Actor->LastRenderTime = 0.f;
		Actor->Touching.Empty();
		Actor->PhysicsVolume = Info->GetDefaultPhysicsVolume();
	});
	ForActors(Level, [](AActor* Actor) { Actor->InitExecution(); });

	// Scripts run from here on.
	Info->bBegunPlay = 1;
	Info->bStartup = 1;
	Info->NetMode = !Level->IsServer() ? NM_Client : !Level->Engine->Client ? NM_DedicatedServer
		: URL.HasOption(TEXT("Listen")) ? NM_ListenServer : NM_Standalone;
	if (Info->Game)
		Info->Game->eventInitGame(Options);
	ForWaitingActors(Level, [](AActor* Actor) { Actor->eventPreBeginPlay(); });
	ForWaitingActors(Level, [](AActor* Actor) { Actor->eventBeginPlay(); });

	TArray<AVolume*> Volumes;
	ForActors(Level, [&](AActor* Actor)
	{
		if (!Actor->bScriptInitialized)
			Actor->SetZone(1, 1);
		if (AVolume* const Volume = Cast<AVolume>(Actor))
			Volumes.AddItem(Volume);
	});
	ForWaitingActors(Level, [&](AActor* Actor) { Actor->SetVolumes(Volumes); });

	for (INT Index = 0; Index < Level->Actors.Num(); ++Index)
		if (Level->Actors(Index) && !Level->Actors(Index)->bScriptInitialized)
		{
			Level->Actors(Index)->eventPostBeginPlay();
			if (Level->Actors(Index))
				Level->Actors(Index)->PostBeginPlay();
		}
	ForWaitingActors(Level, [](AActor* Actor) { Actor->eventPostNetBeginPlay(); });
	ForWaitingActors(Level, [](AActor* Actor) { Actor->eventSetInitialState(); });
	ForActors(Level, [=](AActor* Actor) { FindStartBase(Level, Actor); });
	Info->bStartup = 0;
	unguard;
}

// Those that never move first, then those of them that the network needs, then all others.
void SortActors(ULevel* Level)
{
	guard(SortActors);
	enum { FIXED = 2 };			// The level's information and the brush of the editor.
	TArray<AActor*> Sorted;
	for (INT Index = 0; Index < FIXED; ++Index)
		Sorted.AddItem(Level->Actors(Index));
	const auto AddAll = [&](UBOOL bStatic, UBOOL bRelevant)
	{
		for (INT Index = FIXED; Index < Level->Actors.Num(); ++Index)
		{
			AActor* const Actor = Level->Actors(Index);
			if (Actor && !Actor->bStatic == !bStatic && (!bStatic || !Actor->bAlwaysRelevant == !bRelevant))
				Sorted.AddItem(Actor);
		}
	};
	AddAll(1, 0);
	Level->iFirstNetRelevantActor = Sorted.Num();
	AddAll(1, 1);
	Level->iFirstDynamicActor = Sorted.Num();
	AddAll(0, 0);

	Level->Actors.Empty();
	Level->Actors.Add(Sorted.Num());
	for (INT Index = 0; Index < Sorted.Num(); ++Index)
		Level->Actors(Index) = Sorted(Index);
	unguard;
}
