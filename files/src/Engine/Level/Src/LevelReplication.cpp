// What a server tells its clients in each frame.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) and OpenUT2k4 by GloriousEggroll and contributors
// (https://github.com/GloriousEggroll/OpenUT2k4, MIT License) were used as closest reference implementation.

#include "Engine.h"
#include "UnNet.h"

/*-----------------------------------------------------------------------------
	Which actors concern a player.
-----------------------------------------------------------------------------*/

static UBOOL IsOwnActor(AActor* Actor, APlayerController* RealViewer, AActor* Viewer)
{
	return Actor->bAlwaysRelevant || Actor->IsOwnedBy(Viewer) || Actor->IsOwnedBy(RealViewer)
		|| Actor == Viewer || Viewer == Actor->Instigator || RealViewer->bAllActorsRelevant;
}

static UBOOL IsUnnoticeable(const AActor* Actor)
{
	return (Actor->bHidden || Actor->bOnlyOwnerSee) && !Actor->bBlockPlayers && Actor->AmbientSoundCue == NAME_None;
}

static UBOOL IsBehindFog(const AActor* Actor, const FVector& Eye)
{
	const AZoneInfo* const Zone = Actor->Region.Zone;
	return Zone->bDistanceFog && (Actor->Location - Eye).SizeSquared() > Zone->DistanceFogEnd * Zone->DistanceFogEnd;
}

// Viewer is the actor that the player looks through, SrcLocation the place of the eye.
UBOOL AActor::IsNetRelevantFor(APlayerController* RealViewer, AActor* Viewer, const FVector& SrcLocation)
{
	guard(AActor::IsNetRelevantFor);
	if (IsOwnActor(this, RealViewer, Viewer))
		return 1;
	// What somebody carries is seen together with them.
	if ((Owner && Base == Owner && !bOnlyOwnerSee) || (Base && AttachmentBone != NAME_None && Cast<USkeletalMesh>(Base->Mesh)))
		return Base->IsNetRelevantFor(RealViewer, Viewer, SrcLocation);
	return !IsUnnoticeable(this) && !IsBehindFog(this, SrcLocation) && GetLevel()->Model->FastLineCheck(Location, SrcLocation);
	unguard;
}

UBOOL APlayerController::IsNetRelevantFor(APlayerController* RealViewer, AActor* Viewer, const FVector& SrcLocation)
{
	return this == RealViewer;
}

// Everything that a pawn carries asks for it again in the same frame.
UBOOL APawn::CacheNetRelevancy(UBOOL bIsRelevant, APlayerController* RealViewer, AActor* Viewer)
{
	bCachedRelevant = bIsRelevant;
	NetRelevancyTime = Level->TimeSeconds;
	LastRealViewer = RealViewer;
	LastViewer = Viewer;
	return bIsRelevant;
}

UBOOL APawn::IsNetRelevantFor(APlayerController* RealViewer, AActor* Viewer, const FVector& SrcLocation)
{
	guardSlow(APawn::IsNetRelevantFor);
	if (NetRelevancyTime == Level->TimeSeconds && RealViewer == LastRealViewer && Viewer == LastViewer)
		return bCachedRelevant;
	const UBOOL bRelevant = IsOwnActor(this, RealViewer, Viewer)
		|| (!IsUnnoticeable(this) && !IsBehindFog(this, SrcLocation)
			&& (GetLevel()->Model->FastLineCheck(Location + FVector(0, 0, CollisionHeight), SrcLocation) || GetLevel()->Model->FastLineCheck(Location, SrcLocation)));
	return CacheNetRelevancy(bRelevant, RealViewer, Viewer);
	unguardSlow;
}

/*-----------------------------------------------------------------------------
	The view of a player.
-----------------------------------------------------------------------------*/

namespace
{

struct FNetView
{
	APlayerController*	Player;
	AActor*				Viewer;
	FVector				Location;
	FRotator			Rotation;

	FNetView(UNetConnection* Connection, FLOAT DeltaSeconds)
	:	Player	(Connection->Actor)
	,	Viewer	(Player->GetViewTarget())
	,	Location(Viewer->Location)
	,	Rotation(Player->Rotation)
	{
		Player->eventPlayerCalcView(DeltaSeconds, Viewer, Location, Rotation, 0);

		// In every second frame from where the player will be soon, so that others are there in time.
		if (!(Connection->TickCount & 1))
			return;
		const FLOAT Seconds = Connection->TickCount & 2 ? 0.4f : 0.9f;
		FVector Ahead = Seconds * Viewer->Velocity;
		if (Viewer->Base)
			Ahead += Seconds * Viewer->Base->Velocity;
		if (Ahead.IsZero())
			return;
		FCheckResult Hit(1.f);
		Hit.Location = Location + Ahead;
		Viewer->GetLevel()->Model->LineCheck(Hit, NULL, NULL, Hit.Location, Location, FVector(0, 0, 0), NF_NotVisBlocking, 0);
		Location = Hit.Location;
	}

	UBOOL Concerns(AActor* Actor) const	{ return Actor->IsNetRelevantFor(Player, Viewer, Location); }
};

// An actor that waits for its turn. The longer it waits, the more important it gets.
struct FNetCandidate
{
	AActor*			Actor;
	UActorChannel*	Channel;
	INT				Priority;

	FNetCandidate(AActor* InActor, UActorChannel* InChannel, const UNetDriver* Driver, const TArray<FNetView>& Views)
	:	Actor	(InActor)
	,	Channel	(InChannel)
	,	Priority(0)
	{
		const FLOAT Waited = Channel ? Driver->Time - Channel->LastUpdateTime : Driver->SpawnPrioritySeconds;
		for (INT Index = 0; Index < Views.Num(); ++Index)
		{
			const FNetView& View = Views(Index);
			const UBOOL bBehind = !Actor->bHidden && (View.Rotation.Vector() | (Actor->Location - View.Location)) < 0.f;
			Priority = Max(Priority, appRound(65536.f * Actor->NetPriority * (bBehind ? Waited * 0.5f : Waited)));
		}
	}
};

}

// A connection carries the players of a split screen as children.
template <class T> static void ForEachPlayer(UNetConnection* Connection, T Visit)
{
	Visit(Connection);
	for (INT Index = 0; Index < Connection->Children.Num(); ++Index)
		Visit(Connection->Children(Index));
}

/*-----------------------------------------------------------------------------
	Choosing actors.
-----------------------------------------------------------------------------*/

// Notes who can get something in this frame.
static void ChooseViewers(UNetConnection* Connection)
{
	check(!Connection->IsA(UChildConnection::StaticClass()));
	const UBOOL bAnswers = Connection->Driver->Time - Connection->LastReceiveTime < 1.5f;
	ForEachPlayer(Connection, [=](UNetConnection* Player)
	{
		const UBOOL bReady = Player->Actor && Player->IsNetReady(0) && Player->State == USOCK_Open && (bAnswers || Player != Connection);
		Player->Viewer = bReady ? Player->Actor->GetViewTarget() : NULL;
		Player->OwnedActors.Empty(Player->OwnedActors.Num());
	});
}

// Controllers and pawns without an owner belong to themselves.
static AActor* NetOwnerOf(AActor* Actor)
{
	return Actor->Owner ? Actor->Owner : Actor->IsAPlayerController() || Actor->IsAPawn() ? Actor : NULL;
}

// Collects the actors whose time has come: those for everybody in Shared, those for one player at the connection of that player.
void ULevel::CollectNetActors(TArray<AActor*>& Shared, FLOAT DeltaSeconds)
{
	guard(ULevel::CollectNetActors);
	const FLOAT TickRate = Engine->GetMaxTickRate();
	const FLOAT FrameTime = TickRate == 0.f ? DeltaSeconds : 1.f / TickRate;
	if (Actors(0) && Actors(0)->RemoteRole != ROLE_None)
		Shared.AddItem(Actors(0));
	for (INT Index = iFirstNetRelevantActor; Index < Actors.Num(); ++Index)
	{
		AActor* const Actor = Actors(Index);
		if (!Actor || Actor->RemoteRole == ROLE_None || TimeSeconds <= Actor->NetUpdateTime)
			continue;
		Actor->NetUpdateTime = TimeSeconds + appFrand() * FrameTime + 1.f / Actor->NetUpdateFrequency;
		if (Actor->bAlwaysRelevant || !Actor->bOnlyRelevantToOwner)
		{
			Shared.AddItem(Actor);
			continue;
		}
		AActor* const NetOwner = NetOwnerOf(Actor);
		for (INT Client = 0; NetOwner && Client < NetDriver->ClientConnections.Num(); ++Client)
			ForEachPlayer(NetDriver->ClientConnections(Client), [=](UNetConnection* Player)
			{
				if (!Player->Viewer)
				{
					// Again as soon as the player can get it.
					if (Actor->IsOwnedBy(Player->Actor))
						UpdateSoon(Actor);
				}
				else if (NetOwner == Player->Viewer || NetOwner == Player->Actor)
					Player->OwnedActors.AddItem(Actor);
			});
	}
	unguard;
}

void ULevel::UpdateSoon(AActor* Actor)
{
	Actor->NetUpdateTime = TimeSeconds - 1.f;
}

// Some actors are only sent when a script has changed them.
static UBOOL IsUpToDate(const AActor* Actor, const UActorChannel* Channel)
{
	return Actor->bOnlyDirtyReplication && Channel && !Channel->bActorDirty && Channel->RecentMap.Num() && Channel->Dirty.Num() == 0;
}

/*-----------------------------------------------------------------------------
	Sending.
-----------------------------------------------------------------------------*/

static void CloseChannelOf(UNetConnection* Connection, AActor* Actor, UActorChannel* Channel)
{
	Channel->Close();
	if (!Cast<USkeletalMesh>(Actor->Mesh))
		return;
	for (INT Index = 0; Index < Actor->Attached.Num(); ++Index)
	{
		AActor* const Carried = Actor->Attached(Index);
		if (!Carried || Carried->bAlwaysRelevant || Carried->AttachmentBone == NAME_None)
			continue;
		if (UActorChannel* const Other = Connection->ActorChannels.FindRef(Carried))
			Other->Close();
	}
}

static UBOOL ConcernsAny(const TArray<FNetView>& Views, AActor* Actor)
{
	for (INT Index = 0; Index < Views.Num(); ++Index)
		if (Views(Index).Concerns(Actor))
			return 1;
	return 0;
}

// Sends the most important actors until the line is full. Returns the number of those sent.
INT ULevel::ReplicateTo(UNetConnection* Connection, const TArray<AActor*>& Shared, FLOAT DeltaSeconds)
{
	guard(ULevel::ReplicateTo);
	++NetTag;
	++Connection->TickCount;
	TArray<FNetView> Views;
	ForEachPlayer(Connection, [&](UNetConnection* Player)
	{
		if (Player->Actor)
			new(Views) FNetView(Player, DeltaSeconds);
	});

	// The tag keeps out who is in the list already, and temporary actors that the client has.
	for (INT Index = 0; Index < Connection->SentTemporaries.Num(); ++Index)
		Connection->SentTemporaries(Index)->NetTag = NetTag;
	TArray<FNetCandidate> Candidates;
	const auto Consider = [&](const TArray<AActor*>& List)
	{
		for (INT Index = 0; Index < List.Num(); ++Index)
		{
			AActor* const Actor = List(Index);
			if (Actor->NetTag == NetTag)
				continue;
			UActorChannel* const Channel = Connection->ActorChannels.FindRef(Actor);
			if (IsUpToDate(Actor, Channel))
			{
				Channel->RelevantTime = NetDriver->Time;
				continue;
			}
			Actor->NetTag = NetTag;
			new(Candidates) FNetCandidate(Actor, Channel, NetDriver, Views);
		}
	};
	Candidates.Empty(Shared.Num() + 16);
	Consider(Shared);
	ForEachPlayer(Connection, [&](UNetConnection* Player) { Consider(Player->OwnedActors); });
	Connection->LastRepTime = NetDriver->Time;
	if (Candidates.Num())
		Sort(&Candidates(0), Candidates.Num(), [](const FNetCandidate& A, const FNetCandidate& B) { return B.Priority - A.Priority; });

	INT Sent = 0, Next = 0;
	for (; Next < Candidates.Num(); ++Next)
	{
		AActor* const Actor = Candidates(Next).Actor;
		UActorChannel* Channel = Candidates(Next).Channel;
		if (Channel && !Channel->Actor)
			continue;		// Closed together with its bearer.

		// Who is seen already is looked for once in a while only.
		const UBOOL bSeen = !Actor->bTearOff && (!Channel || NetDriver->Time - Channel->RelevantTime > 1.f) && ConcernsAny(Views, Actor);
		if (!bSeen && !(Channel && NetDriver->Time - Channel->RelevantTime < NetDriver->RelevantTimeout))
		{
			if (Channel)
				CloseChannelOf(Connection, Actor, Channel);
			continue;
		}
		STAT_INC(GStats.DWORDStats(GEngineStats.STATS_Net_NumPV));
		if (!Channel && Connection->PackageMap->ObjectToIndex(Actor->GetClass()) != INDEX_NONE)
		{
			Channel = (UActorChannel*)Connection->CreateChannel(CHTYPE_Actor, 1);
			if (Channel)
				Channel->SetChannelActor(Actor);
		}
		if (!Channel)
			continue;
		if (!Connection->IsNetReady(0))
			break;
		if (bSeen)
			Channel->RelevantTime = NetDriver->Time + 0.5f * appFrand();
		if (Channel->IsNetReady(0))
		{
			Channel->ReplicateActor();
			++Sent;
			if (Channel->bActorDirty)
				UpdateSoon(Actor);		// Not everything had room.
		}
		else
			UpdateSoon(Actor);
		if (!Connection->IsNetReady(0))
			break;
	}
	for (; Next < Candidates.Num(); ++Next)
		if (ConcernsAny(Views, Candidates(Next).Actor))
			UpdateSoon(Candidates(Next).Actor);
	return Sent;
	unguard;
}

INT ULevel::ServerTickClients(FLOAT DeltaSeconds)
{
	guard(ULevel::ServerTickClients);
	FUNC_CLOCK(ServerTickClients, GStats.DWORDStats(GEngineStats.STATS_Net_ServetTickClientCyles));
	const TArray<UNetConnection*>& Clients = NetDriver->ClientConnections;
	if (!Clients.Num())
		return 0;
	for (INT Index = Clients.Num() - 1; Index >= 0; --Index)
		ChooseViewers(Clients(Index));
	TArray<AActor*> Shared;
	Shared.Empty(Actors.Num() - iFirstNetRelevantActor + 1);
	CollectNetActors(Shared, DeltaSeconds);

	// To and fro, so that a full line of the server does not always hit the same ones.
	static UBOOL bBackwards = 0;
	bBackwards = !bBackwards;
	INT Sent = 0;
	for (INT Count = 0; Count < Clients.Num(); ++Count)
	{
		UNetConnection* const Connection = Clients(bBackwards ? Clients.Num() - 1 - Count : Count);
		if (Connection->Viewer)
			Sent += ReplicateTo(Connection, Shared, DeltaSeconds);
	}
	return Sent;
	unguard;
}

/*-----------------------------------------------------------------------------
	The frame of a server and of a client.
-----------------------------------------------------------------------------*/

// The numbers that the console commands of a player ask for.
static void SendStatistics(ULevel* Level, UNetConnection* Connection)
{
	const FLOAT Milliseconds = GSecondsPerCycle * 1000;
	if (Connection->UserFlags & 1)
	{
		const INT NumClients = Level->NetDriver->ClientConnections.Num();
		INT NumActors = 0;
		for (INT Index = 0; Index < Level->Actors.Num(); ++Index)
			NumActors += Level->Actors(Index) != NULL;
		Connection->Actor->eventClientMessage(FString::Printf(TEXT("r=%i cli=%i act=%03.1f (%i) net=%03.1f pv/c=%i rep/c=%i rpc/c=%i"),
			appRound(Level->Engine->GetMaxTickRate()), NumClients,
			Milliseconds * GStats.DWORDStats(GEngineStats.STATS_Game_ActorTickCycles), NumActors,
			Milliseconds * GStats.DWORDStats(GEngineStats.STATS_Game_NetTickCycles),
			GStats.DWORDStats(GEngineStats.STATS_Net_NumPV) / NumClients,
			GStats.DWORDStats(GEngineStats.STATS_Net_NumReps) / NumClients,
			GStats.DWORDStats(GEngineStats.STATS_Net_NumRPC) / NumClients), NAME_None);
	}
	if (Connection->UserFlags & 2)
		Connection->Actor->eventClientMessage(FString::Printf(TEXT("snd=%02.1f recv=%02.1f"),
			Milliseconds * Connection->Driver->SendCycles, Milliseconds * Connection->Driver->RecvCycles), NAME_None);
}

void ULevel::TickNetServer(FLOAT DeltaSeconds)
{
	guard(ULevel::TickNetServer);
	const TArray<UNetConnection*>& Clients = NetDriver->ClientConnections;
	const auto SpreadChanges = [&](AActor* Actor)
	{
		if (!Actor || !Actor->bNetDirty)
			return;
		for (INT Index = Clients.Num() - 1; Index >= 0; --Index)
			Clients(Index)->SetActorDirty(Actor);
		Actor->bNetDirty = 0;
	};
	SpreadChanges(Actors(0));
	for (INT Index = iFirstNetRelevantActor; Index < Actors.Num(); ++Index)
		SpreadChanges(Actors(Index));

	INT Sent;
	CLOCK(NetTickCyc, GStats.DWORDStats(GEngineStats.STATS_Game_NetTickCycles));
	Sent = ServerTickClients(DeltaSeconds);
	UNCLOCK();

	// The title of the console window, once in a second.
	if ((INT)(TimeSeconds - DeltaSeconds) != (INT)TimeSeconds)
		debugf(NAME_Title, LocalizeProgress(TEXT("RunningNet"), TEXT("Engine")), *GetLevelInfo()->Title, *URL.Map, Clients.Num());
	for (INT Index = 0; Sent && Index < Clients.Num(); ++Index)
		if (Clients(Index)->Actor && Clients(Index)->State == USOCK_Open)
			SendStatistics(this, Clients(Index));
	unguard;
}

// A client sends its actors nothing but calls of functions, which go out at once. So only the end of the connection is noticed here.
void ULevel::TickNetClient(FLOAT DeltaSeconds)
{
	guard(ULevel::TickNetClient);
	FUNC_CLOCK(NetTick, GStats.DWORDStats(GEngineStats.STATS_Game_NetTickCycles));
	if (NetDriver->ServerConnection->State != USOCK_Closed)
		return;

	// Not if the way to another level is known already.
	const UGameEngine* const Game = Cast<UGameEngine>(Engine);
	UViewport* const Viewport = Engine->Client->Viewports(0);
	if (!(Game && Game->GPendingLevel) && (!Viewport->Actor || Viewport->Actor->PendingTravelURL == TEXT("")))
		Engine->SetClientTravel(Viewport, TEXT("?failed"), 0, TRAVEL_Absolute);
	unguard;
}
