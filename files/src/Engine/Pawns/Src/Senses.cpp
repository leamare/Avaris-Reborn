// What players and bots see and hear.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"
#include "NativeBinding.h"
#include "Controllers.h"

#define COUNT_SIGHT_TIME()	FUNC_CLOCK(SightTime, GStats.DWORDStats(GEngineStats.STATS_Game_SeePlayerCycles))

/*-----------------------------------------------------------------------------
	Lines of sight.
-----------------------------------------------------------------------------*/

// Two of the four edges of its cylinder: not the one that is nearest to the center of the level nor the farthest.
UBOOL AController::SeesSideOf(AActor* Other, const FVector& Eyes)
{
	const FLOAT Radius = Other->CollisionRadius;
	const FVector Sides[4] =
	{
		Other->Location + FVector(-Radius, Radius, 0), Other->Location + FVector(Radius, Radius, 0),
		Other->Location + FVector(-Radius, -Radius, 0), Other->Location + FVector(Radius, -Radius, 0),
	};
	INT Nearest = 0, Farthest = 0;
	for (INT Side = 1; Side < 4; ++Side)
	{
		if (Sides[Side].SizeSquared() > Sides[Farthest].SizeSquared())
			Farthest = Side;
		else if (Sides[Side].SizeSquared() < Sides[Nearest].SizeSquared())
			Nearest = Side;
	}
	for (INT Side = 0; Side < 3; ++Side)
		if (Side != Nearest && Side != Farthest && Pawns::IsFreeUpTo(this, Other, Eyes, Sides[Side]))
			return 1;
	return 0;
}

// bTakeTurns: checks only the head in one frame and only the sides in the next one.
UBOOL AController::SeesPartOf(AActor* Other, UBOOL bTakeTurns)
{
	guard(AController::SeesPartOf);
	if (!Other)
		return 0;
	const AActor* const Viewer = GetViewTarget();
	const FVector Eyes = Viewer == Pawn ? Pawns::Eyes(Pawn) : Viewer->Location;
	const FLOAT DistanceSq = (Other->Location - Viewer->Location).SizeSquared();
	const FLOAT WidthSq = Other->CollisionRadius * Other->CollisionRadius;
	const UBOOL bSeesCenter = Pawns::IsFreeUpTo(this, Other, Eyes, Other->Location);

	if (Other == Enemy)
	{
		if (bSeesCenter || Pawns::IsFreeUpTo(this, Other, Eyes, Pawns::Eyes(Enemy)))
		{
			// The controller remembers it even if the enemy is behind its back.
			LastSeenTime = Level->TimeSeconds;
			LastSeeingPos = GetViewTarget()->Location;
			LastSeenPos = Enemy->Location;
			bEnemyInfoValid = 1;
			return 1;
		}
		return WidthSq / DistanceSq >= 0.0001f && SeesSideOf(Other, Eyes);
	}

	if (bSeesCenter)
		return 1;
	const FLOAT Range = bIsPlayer && Other->IsAPawn() ? 8000.f : 2000.f;
	if (DistanceSq > Range * Range)
		return 0;
	if ((!bTakeTurns || !bLOSflag) && Pawns::IsFreeUpTo(this, Other, Eyes, Other->Location + FVector(0, 0, Other->CollisionHeight * 0.8)))
		return 1;
	if (bTakeTurns && !bLOSflag)
		return 0;
	return WidthSq / DistanceSq >= 0.00015f && SeesSideOf(Other, Eyes);
	unguard;
}

UBOOL AController::LineOfSightTo(AActor* Other)
{
	return SeesPartOf(Other, 0);
}
SCRIPT_BODY(AController, LineOfSightTo)

// Has the pawn noticed the other? With bMaySkipChecks chance decides: far away or at the edge of the view it takes longer.
UBOOL AController::SeeActor(AActor* Other, UBOOL bMaySkipChecks)
{
	guard(AController::SeeActor);
	if (!Other || !Pawn)
		return 0;
	if (Other != Enemy)
		bLOSflag = !bLOSflag;

	const FVector Way = Other->Location - Pawn->Location;
	const FLOAT Range = Pawn->SightRadius * Min(1.f, Other->IsAPawn() ? ((APawn*)Other)->Visibility / 128.f : 1.f);
	if (Way.SizeSquared() > Range * Range)
		return 0;
	const FLOAT Distance = Way.Size();
	if (bMaySkipChecks && appFrand() * Distance > 0.1f * Range)
		return 0;

	FVector Sight = Way.SafeNormal();
	const FVector Look = Rotation.Vector();
	Stimulus = Sight | Look;
	if (Stimulus < Pawn->PeripheralVision)
		return 0;
	if (bMaySkipChecks && appFrand() * Distance > 0.1f * Range)
	{
		// Up and down the view is only half as wide.
		Sight.Z *= 2.f;
		Sight.Normalize();
		if ((Sight | Look) < Pawn->PeripheralVision || appFrand() * Distance < Abs(Way.Z))
			return 0;
	}
	Stimulus = 1;
	return SeesPartOf(Other, bMaySkipChecks);
	unguard;
}

UBOOL AController::CanSee(AActor* Other)
{
	return SeeActor(Other, 0);
}
SCRIPT_BODY(AController, CanSee)

void AController::CheckEnemyVisible()
{
	guard(AController::CheckEnemyVisible);
	COUNT_SIGHT_TIME();
	if (Enemy && !LineOfSightTo(Enemy))
		eventEnemyNotVisible();
	unguard;
}

// Shows the pawn to all controllers that are ready to look at somebody.
void AController::ShowSelf()
{
	guard(AController::ShowSelf);
	if (!Pawn)
		return;
	COUNT_SIGHT_TIME();
	for (AController* Other = Level->ControllerList; Other; Other = Other->nextController)
	{
		if (Other == this || !(bIsPlayer || Other->bIsPlayer) || Other->SightCounter >= 0.f
			|| !Other->IsProbing(bIsPlayer ? NAME_SeePlayer : NAME_SeeMonster) || !Other->SeeActor(Pawn))
			continue;
		if (bIsPlayer)
			Other->eventSeePlayer(Pawn);
		else
			Other->eventSeeMonster(Pawn);
	}
	unguard;
}

// Without a server it is enough to know whether it has been drawn.
UBOOL AActor::PlayerCanSeeMe()
{
	guard(AActor::PlayerCanSeeMe);
	if (Level->NetMode == NM_Standalone || Level->NetMode == NM_Client)
		return GetLevel()->TimeSeconds - LastRenderTime < 1;
	for (AController* Controller = Level->ControllerList; Controller; Controller = Controller->nextController)
	{
		if (!Controller->IsAPlayerController())
			continue;
		APlayerController* const Player = (APlayerController*)Controller;
		if (Player->GetViewTarget() == this)
			return 1;
		const FVector Way = Location - Player->ViewTarget->Location;
		const FLOAT DistanceSq = Way.SizeSquared();
		if (DistanceSq < 100000.f * (CollisionRadius + 3.6)
			&& (Player->bBehindView || Square(Player->Rotation.Vector() | Way) >= 0.25f * DistanceSq)
			&& Player->LineOfSightTo(this))
			return 1;
	}
	return 0;
	unguard;
}
SCRIPT_BODY(AActor, PlayerCanSeeMe)

/*-----------------------------------------------------------------------------
	Noises.
-----------------------------------------------------------------------------*/

UBOOL AController::CanHear(const FVector& Source, FLOAT Loudness, AActor* Other)
{
	guard(AController::CanHear);
	// The noises of the dead do not count.
	if (bUsePlayerHearing || !Other->Instigator || !Other->Instigator->Controller || !Pawn)
		return 0;
	const FLOAT DistanceSq = (Pawn->Location - Source).SizeSquared();
	const FLOAT ReachSq = Loudness * Pawn->HearingThreshold * Pawn->HearingThreshold * Max(0.f, Pawn->Alertness + 1.f);
	if (ReachSq < DistanceSq)
		return 0;
	if ((Pawn->bSameZoneHearing || Pawn->bAdjacentZoneHearing) && Pawn->Region.Zone == Other->Region.Zone)
		return 1;
	if (!Pawn->bLOSHearing)
		return 0;

	// Only the level itself keeps a noise out.
	const FVector Ears = Pawns::Eyes(Pawn);
	FCheckResult Hit(1.f);
	if (Movement::Trace(this, Hit, Ears, Source, TRACE_Level))
		return 1;
	if (Pawn->bMuffledHearing && ReachSq > 4 * DistanceSq)
	{
		// Through a wall, if it is not too thick.
		const FVector NearSide = Hit.Location;
		Movement::Trace(this, Hit, Source, Ears, TRACE_Level);
		const FLOAT WallSq = (NearSide - Hit.Location).SizeSquared();
		if (ReachSq > 4 * DistanceSq + WallSq * WallSq)
			return 1;
	}
	return Pawn->bAroundCornerHearing && HearsAroundCorner(Source, Ears, ReachSq, Other);
	unguard;
}

// Is there a point of the navigation network from which the way is free to both?
UBOOL AController::HearsAroundCorner(const FVector& Source, const FVector& Ears, FLOAT ReachSq, const AActor* Other)
{
	guard(AController::HearsAroundCorner);
	const FLOAT LegSq = ReachSq * 0.125f;
	FNearestNodes Corners;
	for (ANavigationPoint* Node = Level->NavigationPointList; Node; Node = Node->nextNavigationPoint)
	{
		if (!Node->bPropagatesSound)
			continue;
		const FLOAT ToPawn = (Node->Location - Pawn->Location).SizeSquared(), ToSource = (Node->Location - Other->Location).SizeSquared();
		if (ToPawn < LegSq && ToSource < LegSq)
			Corners.Add(Node, appTrunc(ToPawn + ToSource));
	}
	UModel* const Model = GetLevel()->Model;
	for (INT Index = 0; Index < Corners.Count; ++Index)
	{
		const FVector& Corner = Corners.Nodes[Index]->Location;
		if (Model->FastLineCheck(Corner, Source) && Model->FastLineCheck(Corner, Ears))
			return 1;
	}
	return 0;
	unguard;
}

// A pawn remembers its last two noises, so that a burst of them is heard only once.
static UBOOL IsNewNoise(APawn* Pawn, const FVector& Place, FLOAT Loudness, FLOAT Now)
{
	const FLOAT NearSq = 50.f * 50.f;
	const UBOOL bNear1 = (Pawn->noise1spot - Place).SizeSquared() < NearSq, bNear2 = (Pawn->noise2spot - Place).SizeSquared() < NearSq;
	if ((bNear1 && Pawn->noise1time > Now - 0.2f && Pawn->noise1loudness >= 0.9f * Loudness)
		|| (bNear2 && Pawn->noise2time > Now - 0.2f && Pawn->noise2loudness >= 0.9f * Loudness))
		return 0;

	const UBOOL bOld1 = Pawn->noise1time < Now - 0.18f;
	if (!bOld1 && Pawn->noise2time < Now - 0.18f)
	{
		Pawn->noise2time = Now;
		Pawn->noise2spot = Place;
		Pawn->noise2loudness = Loudness;
	}
	else if (bOld1 || (bNear1 && Pawn->noise1loudness <= Loudness) || Pawn->noise2loudness <= Loudness)
	{
		Pawn->noise1time = Now;
		Pawn->noise1spot = Place;
		Pawn->noise1loudness = Loudness;
	}
	return 1;
}

// Tells all bots that can hear it.
void AActor::MakeNoise(FLOAT Loudness)
{
	guard(AActor::MakeNoise);
	if (Level->NetMode == NM_Client || !Instigator)
		return;
	COUNT_SIGHT_TIME();
	if (Owner == Instigator || Instigator == this)
		Loudness *= Instigator->SoundDampening;
	if (Instigator->Visibility < 2)
		Loudness *= 0.3f;
	if (!Instigator->Controller || !IsNewNoise(Instigator, Location, Loudness, GetLevel()->TimeSeconds))
		return;

	// What monsters do among themselves interests only those of the same group.
	APawn* const Enemy = Instigator->Controller->Enemy;
	const UBOOL bOnlyGroup = !Instigator->IsPlayer() && (!Enemy || !Enemy->IsPlayer());
	for (AController* Listener = Level->ControllerList; Listener; Listener = Listener->nextController)
		if (Listener->Pawn != Instigator && Listener->IsProbing(NAME_HearNoise) && (!bOnlyGroup || Listener->Tag == Tag)
			&& Listener->CanHear(Location, Loudness, this))
			Listener->eventHearNoise(Loudness, this);
	unguard;
}
SCRIPT_BODY(AActor, MakeNoise)
