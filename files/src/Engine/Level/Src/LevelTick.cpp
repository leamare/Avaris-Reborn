// A frame of a level.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"
#include "LipSync.h"
#ifdef WITH_BULLET
#include "RigidPhysics.h"
#endif
#include "UnNet.h"

UBOOL ULevel::IsPaused()
{
	return GetLevelInfo()->Pauser != NULL;
}

/*-----------------------------------------------------------------------------
	Actors.
-----------------------------------------------------------------------------*/

// Goes through the actors that had to wait for others or came into the level in this frame, until all had their turn.
// Visit returns whether the actor had it. If nobody has, the owners go round in a circle.
template <class T> static void VisitWaiting(ULevel* Level, INT Visited, T Visit)
{
	while (Level->NewlySpawned && Visited)
	{
		const FActorLink* Link = Level->NewlySpawned;
		Level->NewlySpawned = NULL;
		Visited = 0;
		for (; Link; Link = Link->Next)
			if (Link->Actor && Link->Actor->bTicked != (DWORD)Level->Ticked && !Link->Actor->bDeleteMe)
				Visited += Visit(Link->Actor);
	}
}

void ULevel::TickActors(ELevelTick TickType, FLOAT DeltaSeconds)
{
	guard(ULevel::TickActors);
	NewlySpawned = NULL;
	LipSyncTick(this, DeltaSeconds);
#ifdef WITH_BULLET
	// Not in a level that is edited, nor while only the players move.
	if (TickType == LEVELTICK_All)
		RigidPhysicsTick(this, DeltaSeconds);
#endif
	INT Visited = 1;
	for (INT Index = iFirstDynamicActor; Index < Actors.Num(); ++Index)
		if (Actors(Index) && !Actors(Index)->bDeleteMe)
			Visited += Actors(Index)->Tick(DeltaSeconds, TickType);
	VisitWaiting(this, Visited, [=](AActor* Actor) { return Actor->Tick(DeltaSeconds, TickType); });
	unguard;
}

// Takes the input away, so that it does not act later. Only the scripts for the pause see it.
static void TickPausedPlayer(APlayerController* Player, FLOAT DeltaSeconds)
{
	FLOAT LookX, LookY;
	UInput::ConsumeMouseLook((UViewport*)Player->Player, LookX, LookY);
	Player->Player->ReadInput(DeltaSeconds);
	if (Player->PlayerInput)
		Player->PlayerInput->eventPlayerInput(DeltaSeconds);
	for (TFieldIterator<UFloatProperty> It(Player->GetClass()); It; ++It)
		if (It->PropertyFlags & CPF_Input)
			*(FLOAT*)((BYTE*)Player + It->Offset) = 0.f;
	Player->eventPausedTick(DeltaSeconds);
}

void ULevel::TickPausedActors(ELevelTick TickType, FLOAT DeltaSeconds)
{
	guard(ULevel::TickPausedActors);
	NewlySpawned = NULL;
	const auto Visit = [=](AActor* Actor)
	{
		if (Actor->bAlwaysTick)
			return Actor->Tick(DeltaSeconds, TickType);
		Actor->bTicked = (DWORD)Ticked;
		return 0;
	};
	for (INT Index = iFirstDynamicActor; Index < Actors.Num(); ++Index)
	{
		AActor* const Actor = Actors(Index);
		APlayerController* const Player = Cast<APlayerController>(Actor);
		if (Player && Cast<UViewport>(Player->Player))
		{
			TickPausedPlayer(Player, DeltaSeconds);
			Player->bTicked = (DWORD)Ticked;
		}
		else if (Actor && !Actor->bDeleteMe)
			Visit(Actor);
	}
	VisitWaiting(this, 1, Visit);
	unguard;
}

/*-----------------------------------------------------------------------------
	Demos.
-----------------------------------------------------------------------------*/

// Who is not the owner of an actor records it as the server would send it.
static UBOOL IsRecorded(AActor* Actor, UBOOL bClient, const UNetConnection* Connection)
{
	const UBOOL bShared = Actor->RemoteRole != ROLE_None
		|| (bClient && (Actor->bTearOff || (Actor->Role != ROLE_None && Actor->Role != ROLE_Authority)));
	return bShared
		&& (!Actor->bNetTemporary || Connection->SentTemporaries.FindItemIndex(Actor) == INDEX_NONE)
		&& (Actor->bStatic || !Actor->GetClass()->GetDefaultActor()->bStatic);
}

INT ULevel::TickDemoRecord(FLOAT DeltaSeconds)
{
	guard(ULevel::TickDemoRecord);
	UNetConnection* const Connection = DemoRecDriver->ClientConnections(0);
	const UBOOL bClient = GetLevelInfo()->NetMode == NM_Client;
	for (INT Index = iFirstNetRelevantActor; Index < Actors.Num(); ++Index)
	{
		AActor* const Actor = Actors(Index);
		if (!Actor || !IsRecorded(Actor, bClient, Connection))
			continue;
		UActorChannel* Channel = Connection->ActorChannels.FindRef(Actor);
		if (!Channel && Connection->PackageMap->ObjectToIndex(Actor->GetClass()) != INDEX_NONE)
		{
			Channel = (UActorChannel*)Connection->CreateChannel(CHTYPE_Actor, 1);
			check(Channel);
			Channel->SetChannelActor(Actor);
		}
		if (!Channel)
			continue;
		check(!Channel->bClosing);
		if (!Channel->IsNetReady(0))
			continue;

		Actor->bDemoRecording = 1;
		Actor->bClientDemoRecording = bClient;
		Actor->bNetDirty = 1;
		const UBOOL bTornOff = Actor->bTearOff && Actor->Role == ROLE_Authority && Actor->RemoteRole == ROLE_None;
		if (bClient && bTornOff)
			Actor->RemoteRole = ROLE_SimulatedProxy;
		else if (bClient)
			Exchange(Actor->RemoteRole, Actor->Role);
		Channel->ReplicateActor();
		if (bClient && bTornOff)
			Actor->RemoteRole = ROLE_None;
		else if (bClient)
			Exchange(Actor->RemoteRole, Actor->Role);
		Actor->bDemoRecording = 0;
		Actor->bClientDemoRecording = 0;
	}
	return 1;
	unguard;
}

INT ULevel::TickDemoPlayback(FLOAT DeltaSeconds)
{
	guard(ULevel::TickDemoPlayback);
	const EConnectionState State = DemoRecDriver->ServerConnection->State;
	if (GetLevelInfo()->LevelAction == LEVACT_Connecting && State != USOCK_Pending)
	{
		GetLevelInfo()->LevelAction = LEVACT_None;
		Engine->SetProgress(TEXT(""), TEXT(""), 0.f);
	}
	if (State == USOCK_Closed && !DemoRecDriver->Loop)
	{
		check(Engine->Client->Viewports.Num());
		Engine->SetClientTravel(Engine->Client->Viewports(0), TEXT("?entry"), 0, TRAVEL_Absolute);
	}
	return 1;
	unguard;
}

/*-----------------------------------------------------------------------------
	The frame.
-----------------------------------------------------------------------------*/

void ULevel::Tick(ELevelTick TickType, FLOAT DeltaSeconds)
{
	guard(ULevel::Tick);
	ALevelInfo* const Info = GetLevelInfo();
	FMemMark Mark(GMem);
	FMemMark EngineMark(GEngineMem);
	GInitRunaway();
	InTick = 1;

	// What has come in.
	UBOOL bRecordFrame = 0;
	if (DemoRecDriver)
	{
		bRecordFrame = DemoRecDriver->UpdateDemoTime(&DeltaSeconds);
		DemoRecDriver->TickDispatch(DeltaSeconds);
		if (DemoRecDriver->ServerConnection)
			TickDemoPlayback(DeltaSeconds);
	}
	if (NetDriver)
	{
		NetDriver->TickDispatch(DeltaSeconds);
		if (NetDriver->ServerConnection)
			TickNetClient(DeltaSeconds);
	}
	if (Hash)
		Hash->Tick();

	// The clock.
	if (!GIsBenchmarking)
		DeltaSeconds *= Info->TimeDilation;
	if (!IsPaused())
		TimeSeconds += DeltaSeconds;
	Info->TimeSeconds = TimeSeconds;
	UpdateTime(Info);
	if (Info->bPlayersOnly)
		TickType = LEVELTICK_ViewportsOnly;
	DeltaSeconds = Clamp(DeltaSeconds, 0.0005f, 0.4f);		// 2000 to 2.5 frames in a second

	// The actors. While a client has no connection to its server, only the players on this machine go on.
	Info->Tick(DeltaSeconds, TickType);
	CLOCK(ActorTickCyc, GStats.DWORDStats(GEngineStats.STATS_Game_ActorTickCycles));
	const UNetConnection* const Server = NetDriver ? NetDriver->ServerConnection : NULL;
	if (IsPaused())
		TickPausedActors(TickType, DeltaSeconds);
	else if (TickType != LEVELTICK_TimeOnly && (!Server || Server->State == USOCK_Open))
		TickActors(TickType, DeltaSeconds);
	else if (TickType != LEVELTICK_TimeOnly && Server->State == USOCK_Closed && Engine && Engine->Client)
		for (INT Index = 0; Index < Engine->Client->Viewports.Num(); ++Index)
			if (Engine->Client->Viewports(Index) && Engine->Client->Viewports(Index)->Actor)
				Engine->Client->Viewports(Index)->Actor->Tick(DeltaSeconds, TickType);
	UNCLOCK();

	// What goes out.
	if (NetDriver)
	{
		if (!NetDriver->ServerConnection)
			TickNetServer(DeltaSeconds);
		NetDriver->TickFlush();
	}
	if (DemoRecDriver)
	{
		if (!DemoRecDriver->ServerConnection && bRecordFrame)
			TickDemoRecord(DeltaSeconds);
		DemoRecDriver->TickFlush();
	}

	Ticked = !Ticked;
	InTick = 0;
	Mark.Pop();
	EngineMark.Pop();
	CLOCK(CleanUp, GStats.DWORDStats(GEngineStats.STATS_Game_CleanupDestroyedCycles));
	CleanupDestroyed(0);
	UNCLOCK();
	unguardf((TEXT("(NetMode=%i)"), GetLevelInfo()->NetMode));
}
