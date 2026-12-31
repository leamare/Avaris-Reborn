// Functions of the scripts that last: a bot walks, turns or falls, and its script goes on when that is over.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"
#include "NativeBinding.h"
#include "Controllers.h"

#define IMPLEMENT_POLL(cls, Name, Number) \
	void cls::exec##Name(FFrame& Stack, RESULT_DECL) \
	{ \
		guard(cls::exec##Name); \
		Name(); \
		unguardexec; \
	} \
	IMPLEMENT_FUNCTION(cls, Number, exec##Name);

/*-----------------------------------------------------------------------------
	Which of them runs.
-----------------------------------------------------------------------------*/

UBOOL AController::IsRunning(INT Action) const
{
	return const_cast<AController*>(this)->GetStateFrame()->LatentAction == Action;
}

void AController::EndAction()
{
	GetStateFrame()->LatentAction = 0;
}

UBOOL AController::InLatentExecution(INT Action)
{
	return IsRunning(Action);
}
SCRIPT_BODY(AController, InLatentExecution)

// Ends a Sleep.
void AController::StopWaiting()
{
	if (IsRunning(EPOLL_Sleep))
		LatentFloat = -1.f;
}
SCRIPT_BODY(AController, StopWaiting)

/*-----------------------------------------------------------------------------
	To a place.
-----------------------------------------------------------------------------*/

void AController::MoveTo(FVector Dest, Script::Optional<AActor*> ViewFocus, Script::Optional<UBOOL>)
{
	guard(AController::MoveTo);
	if (!Pawn)
		return;
	MoveTarget = NULL;
	Destination = AdjustLoc = Dest;
	Focus = ViewFocus.Or(NULL);
	if (!Focus)
		FocalPoint = Dest;
	CurrentPath = NULL;
	bAdjusting = 0;
	bAdvancedTactics = 0;

	Pawn->bReducedSpeed = 0;
	Pawn->DesiredSpeed = Pawn->MaxDesiredSpeed;
	Pawn->DestinationOffset = 0.f;
	Pawn->NextPathRadius = 0.f;
	Pawn->SetMoveTimer((Dest - Pawn->Location).Size());
	Pawn->ClearSerpentine();
	GetStateFrame()->LatentAction = LATENT_MoveTo;
	Pawn->moveToward(Dest, NULL);
	unguard;
}
SCRIPT_BODY(AController, MoveTo)

void AController::PollMoveTo()
{
	if (!Pawn || (MoveTimer < 0.f && Pawn->Physics != PHYS_Falling))
	{
		EndAction();
		return;
	}
	if (bAdjusting)
		bAdjusting = !Pawn->moveToward(AdjustLoc, NULL);
	if (!bAdjusting && (!Pawn || Pawn->moveToward(Destination, NULL)))
		EndAction();
	else
		CheckFears();
}
IMPLEMENT_POLL(AController, PollMoveTo, LATENT_MoveTo)

/*-----------------------------------------------------------------------------
	To an actor.
-----------------------------------------------------------------------------*/

// Some games let only one bot walk to a navigation point at a time.
static APathManager* GetPathManager(const AController* Controller)
{
	return Controller->Level->Game ? Controller->Level->Game->PathManager : NULL;
}

void AController::EndMoveToward()
{
	if (APathManager* const Manager = GetPathManager(this))
		Manager->eventReleaseTarget(MoveTarget, this);
	EndAction();
}

void AController::MoveToward(AActor* Goal, Script::Optional<AActor*> ViewFocus, Script::Optional<FLOAT> Offset, Script::Optional<UBOOL> bStrafe, Script::Optional<UBOOL>)
{
	guard(AController::MoveToward);
	if (!Goal || !Pawn)
		return;
	Focus = ViewFocus.Or(Goal);
	if (APathManager* const Manager = GetPathManager(this))
		if (AActor* const Other = Manager->eventClaimTarget(Goal, this))
			Goal = Other;

	MoveTarget = Goal;
	Destination = AdjustLoc = Goal->Location;
	CurrentPath = NULL;
	bAdjusting = 0;
	bAdvancedTactics = bStrafe.Or(0) && (Level->NetMode != NM_Standalone || Level->TimeSeconds - Pawn->LastRenderTime < 5.f || bSoaking);
	Pawn->bReducedSpeed = 0;
	Pawn->DesiredSpeed = Pawn->MaxDesiredSpeed;
	Pawn->ClearSerpentine();
	if (Goal->IsAPawn())
		MoveTimer = 1.2f;		// It does not stay where it is: soon the bot has to think again.
	else
		Pawn->SetMoveTimer((Goal->Location - Pawn->Location).Size());
	GetStateFrame()->LatentAction = LATENT_MoveToward;

	ANavigationPoint* const Node = Cast<ANavigationPoint>(Goal);
	const FLOAT NodeOffset = Node ? PlanWay(Node) : 0.f;
	Pawn->DestinationOffset = Offset.Or(0.f) == 0.f ? NodeOffset : Offset.Value;
	Pawn->NextPathRadius = 0.f;
	if (!bPreparingMove)
		Pawn->moveToward(Destination, MoveTarget);
	unguard;
}
SCRIPT_BODY(AController, MoveToward)

// Finds out by which path the pawn goes, and how. Returns how far from the point it may already turn to the next one.
FLOAT AController::PlanWay(ANavigationPoint* Goal)
{
	guard(AController::PlanWay);
	if (Goal->bSpecialMove)
		Goal->eventSuggestMovePreparation(Pawn);

	// An anchor of this frame may be one that the pawn has not reached completely. It was good enough for the search.
	const UBOOL bNewAnchor = Pawn->Anchor == Pawn->LastAnchor && Pawn->LastValidAnchorTime == Level->TimeSeconds;
	if (bNewAnchor || Pawn->ValidAnchor())
	{
		CurrentPath = Pawn->Anchor->GetReachSpecTo(Goal);
		if (CurrentPath)
		{
			// The pawn may have to do something first, for example wait for a lift.
			if (CurrentPath->reachFlags & R_FORCED && Goal->bSpecialForced)
				Goal->eventSuggestMovePreparation(Pawn);
			else if (!CurrentPath->supports(Pawn->CollisionRadius, Pawn->CollisionHeight, Pawn->calcMoveFlags(), Pawn->MaxFallSpeed))
				eventPrepareForMove(Goal, CurrentPath);
			CurrentPathDir = (CurrentPath->End->Location - CurrentPath->Start->Location).SafeNormal();
		}
	}
	if (Goal->bNeverUseStrafing || Goal->bForceNoStrafing)
		return 0.f;

	if (CurrentPath)
	{
		// Begins with a curve in the direction in which it runs now.
		Pawn->SerpentineTime = 0.f;
		Pawn->SerpentineDir = Pawn->Velocity.SafeNormal();
		Pawn->SerpentineDist = Clamp(CurrentPath->CollisionRadius - Pawn->CollisionRadius, 0.f, 4.f * Pawn->CollisionRadius) * (0.5f + 1.f * appFrand());
		const FLOAT Forward = CurrentPathDir | Pawn->SerpentineDir, Bend = 1.f - Forward * Forward * Forward * Forward;
		if (Forward < 0 && Bend < 0.5f)
			Pawn->SerpentineTime = 0.8f;
		else
			Pawn->SerpentineDist *= Bend;
	}
	return Goal != RouteGoal ? (0.7f + 0.3f * appFrand()) * Max(0.f, Pawn->NextPathRadius - Pawn->CollisionRadius) : 0.f;
	unguard;
}

// Stands under or over the goal and there is something in between.
static UBOOL IsStuckAbove(const AController* Bot)
{
	APawn* const Pawn = Bot->Pawn;
	return Pawn->Location.Z - Bot->Destination.Z > Pawn->CollisionRadius + 2 * UCONST_MAXSTEPHEIGHT
		&& !Pawns::IsFreeUpTo(Pawn, Bot->MoveTarget, Pawn->Location, Bot->Destination);
}

void AController::PollMoveToward()
{
	if (!MoveTarget || !Pawn || (MoveTimer < 0.f && Pawn->Physics != PHYS_Falling))
	{
		EndMoveToward();
		return;
	}
	if (bPreparingMove)
		return;
	if (bAdjusting)
		bAdjusting = !Pawn->moveToward(AdjustLoc, MoveTarget);
	if (!MoveTarget || !Pawn)		// The scripts may have been called.
	{
		EndMoveToward();
		return;
	}
	if (bAdjusting)
		return;

	Destination = MoveTarget->Location;
	if (Pawn->Physics == PHYS_Flying)
	{
		if (MoveTarget->IsAPawn())
			Destination.Z += 0.7 * MoveTarget->CollisionHeight;
		else if (MoveTarget->IsA(ALiftExit::StaticClass()) && CurrentPath && CurrentPath->Start->IsA(ALiftCenter::StaticClass()))
			Destination = FVector(Pawn->Location.X, Pawn->Location.Y, MoveTarget->Location.Z);
		else if (MoveTarget->IsA(ANavigationPoint::StaticClass()) && Pawn->Location.Z < Destination.Z)
			Destination.Z += 500.f;
	}

	const FLOAT OldDesiredSpeed = Pawn->DesiredSpeed;
	if (Pawn->moveToward(FVector(Destination), MoveTarget))
		EndMoveToward();
	else if (MoveTarget && Pawn && Pawn->Physics == PHYS_Walking && (Pawn->Location - Destination).SizeSquared2D() < Pawn->CollisionRadius * Pawn->CollisionRadius)
	{
		MoveTimer -= Pawn->AvgPhysicsTime;		// Gives up twice as fast.
		if (IsStuckAbove(this))
			EndMoveToward();
	}
	if (!MoveTarget || !Pawn)
	{
		if (!IsRunning(0))
			EndMoveToward();
		return;
	}
	if (!IsRunning(0))
		CheckFears();
	Destination = MoveTarget->Location;
	if (MoveTarget->IsAPawn())
	{
		Pawn->DesiredSpeed = OldDesiredSpeed;		// It would be out of reach before the pawn has slowed down.
		if (MoveTarget->PhysicsVolume->bWaterVolume)
			MoveTimer = -1.f;
	}
}
IMPLEMENT_POLL(AController, PollMoveToward, LATENT_MoveToward)

/*-----------------------------------------------------------------------------
	Turning, falling, watching.
-----------------------------------------------------------------------------*/

UBOOL AController::IsFacingTarget() const
{
	const INT Difference = Abs(Pawn->DesiredRotation.Yaw - (Pawn->Rotation.Yaw & 65535));
	return Difference < 2000 || Difference > 65535 - 2000;
}

void AController::FinishRotation()
{
	GetStateFrame()->LatentAction = LATENT_FinishRotation;
}
SCRIPT_BODY(AController, FinishRotation)

void AController::PollFinishRotation()
{
	if (!Pawn || IsFacingTarget())
		EndAction();
}
IMPLEMENT_POLL(AController, PollFinishRotation, LATENT_FinishRotation)

void AAIController::WaitToSeeEnemy()
{
	if (!Pawn || !Enemy)
		return;
	Focus = Enemy;
	GetStateFrame()->LatentAction = LATENT_WaitToSeeEnemy;
}
SCRIPT_BODY(AAIController, WaitToSeeEnemy)

void AAIController::PollWaitToSeeEnemy()
{
	if (!Pawn || !Enemy || (Level->TimeSeconds - LastSeenTime <= 0.1f && IsFacingTarget()))
		EndAction();
}
IMPLEMENT_POLL(AAIController, PollWaitToSeeEnemy, LATENT_WaitToSeeEnemy)

void AController::WaitForLanding()
{
	LatentFloat = 4.f;
	if (Pawn && Pawn->Physics == PHYS_Falling)
		GetStateFrame()->LatentAction = LATENT_WaitForLanding;
}
SCRIPT_BODY(AController, WaitForLanding)

void AController::PollWaitForLanding(FLOAT DeltaSeconds)
{
	if (Pawn && Pawn->Physics != PHYS_Falling && Pawn->Physics != PHYS_None)
	{
		EndAction();
		return;
	}
	// Steers to the last point where there was ground, in case the pawn was pushed over an edge.
	if (bPhysicsAirControl && Pawn && Pawn->Anchor && Pawn->Anchor->Location.Z < Pawn->Location.Z)
		Pawn->moveToward(Pawn->Anchor->Location, Pawn->Anchor);
	LatentFloat -= DeltaSeconds;
	if (LatentFloat < 0)
	{
		eventLongFall();
		LatentFloat = 1.f;
	}
}

void AController::execPollWaitForLanding(FFrame& Stack, RESULT_DECL)
{
	guard(AController::execPollWaitForLanding);
	PollWaitForLanding(*(FLOAT*)Result);
	unguardexec;
}
IMPLEMENT_FUNCTION(AController, LATENT_WaitForLanding, execPollWaitForLanding);

/*-----------------------------------------------------------------------------
	What changes the way.
-----------------------------------------------------------------------------*/

// Bends the way around the places that the scripts have marked as dangerous.
void AController::CheckFears()
{
	guard(AController::CheckFears);
	if (Pawn->Acceleration.IsZero())
		return;
	FVector Away(0,0,0);
	for (INT Index = 0; Index < ARRAY_COUNT(FearSpots); ++Index)
	{
		AActor* const Spot = FearSpots[Index];
		if (!Spot)
			continue;
		const FVector FromSpot = Pawn->Location - Spot->Location;
		const UBOOL bTouches = Square(FromSpot.Z) <= Square(Pawn->CollisionHeight + Spot->CollisionHeight)
			&& Square(FromSpot.X) + Square(FromSpot.Y) <= Square(Pawn->CollisionRadius + Spot->CollisionRadius);
		if (Spot->bDeleteMe || !bTouches)
			FearSpots[Index] = NULL;
		else
			Away += FromSpot / Spot->CollisionRadius;
	}
	if (Away.IsZero())
		return;

	Away.Normalize();
	const FLOAT Rate = Pawn->Acceleration.Size();
	const FVector Direction = Pawn->Acceleration / Rate;
	const FLOAT Agreement = Away | Direction;
	if (Agreement > 0.7f)
		return;
	if (Agreement < -0.7f)
		Away = 2.f * (Direction ^ FVector(0, 0, 1)).SafeNormal();		// Straight into it: turns to the side.
	Pawn->Acceleration = (Direction + Away).SafeNormal() * Rate;
	unguard;
}

void AController::AdjustFromWall(const FVector&, AActor*)
{
}

void AController::SetAdjustLocation(const FVector&)
{
}

void AAIController::SetAdjustLocation(const FVector& NewLoc)
{
	bAdjusting = 1;
	AdjustLoc = NewLoc;
}

// The physics call it when the pawn has run into something.
void AAIController::AdjustFromWall(const FVector& HitNormal, AActor* HitActor)
{
	guard(AAIController::AdjustFromWall);
	if (!bAdjustFromWalls || (!IsRunning(LATENT_MoveTo) && !IsRunning(LATENT_MoveToward)))
		return;
	AMover* const Mover = Pawn && MoveTarget ? Cast<AMover>(HitActor) : NULL;
	if (Mover && MoveTarget->HasAssociatedLevelGeometry(Mover))
	{
		// It is the door or lift that it wants to use.
		ANavigationPoint* const Node = Cast<ANavigationPoint>(MoveTarget);
		if (!Node || !Node->bSpecialMove || !Node->eventSuggestMovePreparation(Pawn))
			eventNotifyHitMover(HitNormal, Mover);
		return;
	}
	if (!bAdjusting)
	{
		Pawn->SerpentineDir *= -1.f;
		if (Pawn->PickWallAdjust())
			return;
	}
	MoveTimer = -1.f;
	unguard;
}

/*-----------------------------------------------------------------------------
	Ledges.
-----------------------------------------------------------------------------*/

// Is the pawn on the line of its path? Then somebody has already tried whether it can be walked.
UBOOL AController::IsOnPath() const
{
	if (!CurrentPath || CurrentPath->End != MoveTarget)
		return 0;
	FVector FromStart = Pawn->Location - CurrentPath->Start->Location;
	FromStart.Z = 0.f;
	if (FromStart.SizeSquared() < Pawn->CollisionRadius * Pawn->CollisionRadius)
		return 1;
	const FLOAT LengthSq = CurrentPath->Distance * CurrentPath->Distance;
	if (FromStart.SizeSquared() >= LengthSq || (Pawn->Location - CurrentPath->End->Location).SizeSquared2D() >= LengthSq)
		return 0;
	const DOUBLE Angle = appAcos(FVector(CurrentPathDir.X, CurrentPathDir.Y, 0.f) | FromStart.SafeNormal());
	const FLOAT Aside = appSin(Angle) * FromStart.Size();
	return Aside < Pawn->CollisionRadius;
}

// Should the pawn look out that it does not fall down?
UBOOL AController::WantsLedgeCheck()
{
	guard(AController::WantsLedgeCheck);
	if (!Pawn || !Pawn->bCheckLedges)
		return 0;
	if (Pawn->bCanJump && MoveTarget && IsRunning(LATENT_MoveToward))
	{
		if (IsOnPath())
			return 0;
		if (MoveTarget->Physics != PHYS_Falling || MoveTarget->Velocity.Z <= 0.f)
		{
			// It can jump over.
			const FLOAT Needed = Pawn->SuggestFallVelocity(MoveTarget->Location, Pawn->Location, Pawn->GroundSpeed, 0.f, 2 * Pawn->JumpZ, Pawn->GroundSpeed).Z;
			if (Needed < (Pawn->bCanDoubleJump ? Pawn->JumpZ * 1.5f : Pawn->JumpZ))
				return 0;
		}
	}
	return !Pawn->bCanFly;
	unguard;
}

UBOOL AController::StopAtLedge()
{
	if (Pawn->bCanJump && !Pawn->bStopAtLedges)
		return 0;
	MoveTimer = -1.f;
	return 1;
}

// Players look out for themselves.
UBOOL APlayerController::WantsLedgeCheck()
{
	return 0;
}

UBOOL APlayerController::StopAtLedge()
{
	return 0;
}
