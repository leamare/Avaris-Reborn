// How actors come into a level and leave it.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"
#include "UnNet.h"

/*-----------------------------------------------------------------------------
	Coming.
-----------------------------------------------------------------------------*/

static const TCHAR* WhyNotSpawnable(UClass* Class)
{
	return !Class							? TEXT("no class was specified")
		: Class->ClassFlags & CLASS_Abstract	? TEXT("the class is abstract")
		: !Class->IsChildOf(AActor::StaticClass()) ? TEXT("the class is not one of actors")
		: NULL;
}

// Details are left out on slow machines, and on servers that draw nothing.
static UBOOL IsDetailWanted(const AActor* Actor, const ALevelInfo* Info)
{
	return Actor->DetailLevel < DM_High
		|| (Info->DetailMode >= Actor->DetailLevel && !Info->bDropDetail && Info->NetMode != NM_DedicatedServer);
}

// Returns NULL if the actor may not exist, does not fit, or removes itself in one of its first events.
AActor* ULevel::SpawnActor(UClass* Class, FName InName, FVector Location, FRotator Rotation, AActor* Template, DWORD IgnoreFlags, UBOOL bRemoteOwned, AActor* Owner, APawn* Instigator)
{
	guard(ULevel::SpawnActor);
	if (GetFlags() & RF_Unreachable)
		return NULL;
	if (const TCHAR* const Reason = WhyNotSpawnable(Class))
	{
		debugf(NAME_Warning, TEXT("SpawnActor failed for %s: %s"), Class ? Class->GetName() : TEXT("None"), Reason);
		return NULL;
	}
	AActor* const Actor = (AActor*)StaticConstructObject(Class, GetOuter(), InName, 0, Template ? Template : Class->GetDefaultActor());
	if (!Actor)
		return NULL;

	const UBOOL bCheckCollision = !(IgnoreFlags & IGNORE_SPAWN_Collision);
	if (!GIsEditor)
	{
		const UBOOL bOnlyFromMap = !GIgnoreStaticFlag && (Actor->bStatic || Actor->bNoDelete);
		if (bOnlyFromMap)
			debugf(NAME_Warning, TEXT("SpawnActor failed for %s: the class has bStatic or bNoDelete"), Class->GetName());
		if (bOnlyFromMap || !(IgnoreFlags & IGNORE_SPAWN_DetailLevel || IsDetailWanted(Actor, GetLevelInfo())))
		{
			delete Actor;
			return NULL;
		}
	}
	if (bCheckCollision
		&& (Actor->bCollideWorld || (Actor->bCollideWhenPlacing && GetLevelInfo()->NetMode != NM_Client))
		&& !FindSpot(Actor->GetCylinderExtent(), Location))
	{
		delete Actor;
		return NULL;
	}

	// The very first actor of a level is its own LevelInfo.
	const INT Index = Actors.Add();
	Actors(Index) = Actor;
	ALevelInfo* const Info = GetLevelInfo();

	Actor->SetFlags(RF_Transactional);
	Actor->Tag = Class->GetFName();
	Actor->Region = FPointRegion(Info);
	Actor->Level = Info;
	Actor->XLevel = this;
	Actor->bTicked = !Ticked;
	check(Actor->Role == ROLE_Authority);
	if (bRemoteOwned)
		Exchange(Actor->Role, Actor->RemoteRole);
	Actor->Brush = NULL;		// Two brushes cannot share a model.
	Actor->Location = Location;
	Actor->Rotation = Rotation;
	if (Actor->bCollideActors && Hash)
		Hash->AddActor(Actor);
	Actor->PhysicsVolume = Info->PhysicsVolume;
	Actor->SetOwner(Owner);
	Actor->Instigator = Instigator;

	Actor->InitExecution();
	Actor->Spawned();
	Actor->eventPreBeginPlay();
	if (Actor->bDeleteMe)
		return NULL;
	Actor->eventBeginPlay();
	if (Actor->bDeleteMe)
		return NULL;
	Actor->SetZone(Index == 0, 1);
	Actor->ClearRenderData();

	// Touches those who are there already.
	if (bCheckCollision)
	{
		if (Actor->bCollideActors && Hash)
			Hash->RemoveActor(Actor);
		if (CheckEncroachment(Actor, Actor->Location, Actor->Rotation, 1))
		{
			DestroyActor(Actor);
			return NULL;
		}
		if (Actor->bCollideActors && Hash)
			Hash->AddActor(Actor);
	}

	Actor->eventPostBeginPlay();
	if (Actor->bDeleteMe)
		return NULL;
	Actor->PostBeginPlay();
	Actor->eventSetInitialState();

	if (!GIsEditor && !Actor->Base && Actor->bCollideWorld && Actor->bShouldBaseAtStartup && (Actor->Physics == PHYS_None || Actor->Physics == PHYS_Rotating))
		Actor->FindBase();
	if (InTick)
		NewlySpawned = new(GEngineMem) FActorLink(Actor, NewlySpawned);
	if (!bRemoteOwned)
		Actor->eventPostNetBeginPlay();
	Actor->SpawnedTime = TimeSeconds;
	return Actor;
	unguardf((TEXT("(%s)"), Class ? Class->GetName() : TEXT("None")));
}

ABrush* ULevel::SpawnBrush()
{
	guard(ULevel::SpawnBrush);
	ABrush* const Brush = (ABrush*)SpawnActor(ABrush::StaticClass());
	check(Brush);
	return Brush;
	unguard;
}

/*-----------------------------------------------------------------------------
	Leaving. Each event may end in the removal of the same actor.
-----------------------------------------------------------------------------*/

UBOOL ULevel::EditorDestroyActor(AActor* Actor)
{
	guard(ULevel::EditorDestroyActor);
	check(Actor && Actor->IsValid());
	if ((Actor->bPathColliding && Actor->bBlockActors) || Actor->IsA(ANavigationPoint::StaticClass()) || Actor->IsA(APickup::StaticClass()))
		GetLevelInfo()->bPathsRebuilt = 0;
	return DestroyActor(Actor);
	unguard;
}

// A player on another machine is told first. The actor goes when the connection is closed.
static UBOOL CloseConnectionOf(AActor* Actor)
{
	APlayerController* const Player = Actor->IsAPlayerController() ? (APlayerController*)Actor : NULL;
	UNetConnection* const Connection = Player ? Cast<UNetConnection>(Player->Player) : NULL;
	if (!Connection || !Connection->Channels[0] || Connection->State == USOCK_Closed)
		return 0;
	Player->bPendingDestroy = true;
	Connection->Channels[0]->Close();
	return 1;
}

// Takes the actor out of the list and out of everything that works with it. The memory stays until CleanupDestroyed,
// because the actor may be in the middle of one of its own functions. Returns 0 if it has to stay.
UBOOL ULevel::DestroyActor(AActor* Actor, UBOOL bNetForce, UBOOL bForceStatic, UBOOL bForceNoDelete)
{
	guard(ULevel::DestroyActor);
	check(Actor && Actor->IsValid());
	if (!GIsEditor)
	{
		if ((Actor->bStatic && !bForceStatic) || (Actor->bNoDelete && !bForceNoDelete))
			return 0;
		if (Actor->bDeleteMe || Actor->bPendingDelete)
			return 1;
		if (Actor->Role != ROLE_Authority && !bNetForce && !Actor->bNetTemporary)
			return 0;
		if (CloseConnectionOf(Actor))
			return 0;
	}

	const INT Index = GetActorIndex(Actor);
	Actors.ModifyItem(Index);
	Actor->Modify();
	Actor->bPendingDelete = true;

	if (Actor->GetStateFrame() && Actor->GetStateFrame()->StateNode)
	{
		Actor->eventEndState();
		if (Actor->bDeleteMe)
			return 1;
	}
	Actor->Skins.Empty();
	Actor->FuncTimers.Empty();
	Actor->eventDestroyed();
	Actor->PostScriptDestroyed();

	// A slow search for mistakes in scripts.
	if (Engine && Engine->bServerRefChecking && GetLevelInfo()->NetMode == NM_DedicatedServer)
	{
		UObject::CheckDanglingOuter(Actor);
		UObject::CheckDanglingRefs(Actor);
	}

	if (Actor->Base)
	{
		Actor->SetBase(NULL);
		if (Actor->bDeleteMe)
			return 1;
	}
	// Letting go of one can let go of others, too.
	for (INT Left = Actor->Attached.Num(); Left > 0 && Actor->Attached.Num(); --Left)
		if (AActor* const Last = Actor->Attached.Last())
			Last->SetBase(NULL);
	if (Actor->bDeleteMe)
		return 1;

	CLOCK(CleanUp, GStats.DWORDStats(GEngineStats.STATS_Game_CleanupDestroyedCycles));
	for (INT Touch = 0; Touch < Actor->Touching.Num(); )
	{
		AActor* const Other = Actor->Touching(Touch);
		if (!Other || Other->Touching.FindItemIndex(Actor) == INDEX_NONE)
		{
			++Touch;
			continue;
		}
		Actor->EndTouch(Other, 1);
		if (Actor->bDeleteMe)
			return 1;
	}
	UNCLOCK();

	if (Actor->Owner)
	{
		Actor->Owner->eventLostChild(Actor);
		if (Actor->bDeleteMe)
			return 1;
	}

	if (Engine && Engine->Audio)
		Engine->Audio->NoteDestroy(Actor);
	if (NetDriver)
		NetDriver->NotifyActorDestroyed(Actor);
	if (DemoRecDriver && !DemoRecDriver->ServerConnection)
		DemoRecDriver->NotifyActorDestroyed(Actor);
	if (Hash && Actor->bCollideActors)
		Hash->RemoveActor(Actor);
	Actor->ClearRenderData();

	check(Actors(Index) == Actor);
	Actors(Index) = NULL;
	Actor->bDeleteMe = 1;
	Actor->ConditionalDestroy();

	// In the editor the garbage collector does the rest, so that the removal can be undone.
	if (!GIsEditor)
	{
		Actor->Deleted = FirstDeleted;
		FirstDeleted = Actor;
	}
	return 1;
	unguardf((TEXT("(%s)"), Actor->GetFullName()));
}

// Closes the gaps in the list.
void ULevel::CompactActors()
{
	guard(ULevel::CompactActors);
	INT Kept = iFirstDynamicActor;
	for (INT Index = iFirstDynamicActor; Index < Actors.Num(); ++Index)
	{
		AActor* const Actor = Actors(Index);
		if (!Actor)
			continue;
		if (Actor->bDeleteMe)
		{
			debugf(TEXT("Undeleted %s"), Actor->GetFullName());
			continue;
		}
		if (Kept != Index)
			Actors.ModifyItem(Kept);
		Actors(Kept++) = Actor;
	}
	if (Kept < Actors.Num())
		Actors.Remove(Kept, Actors.Num() - Kept);
	unguard;
}

// Removes what the scripts still know about destroyed actors, then frees their memory.
// All actors have to be searched for that, so without bForce it waits until enough have gathered.
void ULevel::CleanupDestroyed(UBOOL bForce)
{
	guard(ULevel::CleanupDestroyed);
	enum { WorthSearching = 128 };
	if (!GIsEditor && !bForce)
		CompactActors();

	INT Count = 0;
	for (const AActor* Actor = FirstDeleted; Actor && Count < WorthSearching; Actor = Actor->Deleted)
		++Count;
	if (Count < (bForce ? 1 : WorthSearching))
		return;

	for (INT Index = 0; Index < Actors.Num(); ++Index)
		if (AActor* const Actor = Actors(Index))
			Actor->GetClass()->CleanupDestroyed((BYTE*)Actor);
	if (GIsEditor)
		return;

	while (AActor* const Actor = FirstDeleted)
	{
		check(Actor->bDeleteMe);
		FirstDeleted = Actor->Deleted;
		delete Actor->MeshInstance;
		Actor->MeshInstance = NULL;
		delete Actor;
	}
	unguard;
}
