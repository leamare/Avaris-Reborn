// Actors in the air that nothing but gravity moves, and how they land.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"
#include "Movement.h"

using namespace Movement;

/*-----------------------------------------------------------------------------
	Parts that all falling actors share.
-----------------------------------------------------------------------------*/

// Goes on along a wall that stopped the fall. True if that ends on something to stand on.
UBOOL AActor::FallAlongWall(const FVector& Delta, FLOAT ClimbFactor, FCheckResult& Hit)
{
	WallHit(Hit.Normal, Hit.Actor);
	return SlideInAir(Delta, ClimbFactor, Hit);
}

UBOOL AActor::SlideInAir(const FVector& Delta, FLOAT ClimbFactor, FCheckResult& Hit)
{
	const FVector FirstWall = Hit.Normal;
	FVector Slide = Along(Delta, FirstWall) * (1.f - Hit.Time);
	if ((Slide | Delta) < 0.f)
		return 0;
	if (Slide.Z > 0)
		Slide *= ClimbFactor;
	Push(this, Slide, Hit);
	if (Hit.Time >= 1.f)
		return 0;
	if (IsFloor(Hit.Normal))
		return 1;

	WallHit(Hit.Normal, Hit.Actor);
	TwoWallAdjust(Delta.SafeNormal(), Slide, Hit.Normal, FirstWall, Hit.Time);

	// Two slopes that lean against each other carry the actor, too.
	const UBOOL IsDitch = FirstWall.Z > 0 && Hit.Normal.Z > 0 && Slide.Z == 0 && (Hit.Normal | FirstWall) < 0;
	Push(this, Slide, Hit);
	return IsDitch || IsFloor(Hit.Normal);
}

// The velocity at the end of a step, from the way that the actor really made. The speed in the middle is the average.
void AActor::MeasureFall(const FVector& OldLocation, const FVector& OldVelocity, FLOAT Seconds)
{
	Velocity = (Location - OldLocation) / Seconds - PhysicsVolume->ZoneVelocity;
	if (Velocity.Z < OldVelocity.Z || OldVelocity.Z >= 0.f)
		Velocity = 2 * Velocity - OldVelocity;
	LimitLength(Velocity, PhysicsVolume->TerminalVelocity);
}

// The velocity with which the actor touched the ground.
void AActor::MeasureImpact(const FVector& OldLocation, FLOAT Seconds, FLOAT HitTime)
{
	if (!bJustTeleported && HitTime > 0.1f && HitTime * Seconds > 0.003f)
		Velocity = (Location - OldLocation) / (Seconds * HitTime);
}

/*-----------------------------------------------------------------------------
	Things.
-----------------------------------------------------------------------------*/

void AActor::MoveFalling(FLOAT DeltaSeconds, INT Steps)
{
	guard(AActor::MoveFalling);
	if (Location.Z < KillHeight(this, 1))
	{
		eventFellOutOfWorld(Region.Zone->KillZType);
		return;
	}
	if (IsOutsideWorld(this))
	{
		if (Role == ROLE_Authority && (IsA(APickup::StaticClass()) || IsA(ADecoration::StaticClass())))
			debugf(TEXT("%s fell out of the world at %f %f %f!"), GetFullName(), Location.X, Location.Y, Location.Z);
		eventFellOutOfWorld(KILLZ_None);
		return;
	}

	const FVector WantedAcceleration = Acceleration;
	FCheckResult Hit(1.f);
	INT NumBounces = 0;
	FLOAT TimeLeft = DeltaSeconds;
	while (TimeLeft > 0.f && Steps < MaxSteps)
	{
		++Steps;
		FLOAT StepTime = NextStep(TimeLeft);
		TimeLeft -= StepTime;
		bJustTeleported = 0;
		const FVector OldLocation = Location;
		FVector OldVelocity = Velocity;

		Velocity = OldVelocity * (1.f - 0.5f * PhysicsVolume->FluidFriction * StepTime) + 0.5f * (Acceleration + GetGravity()) * StepTime;
		FVector Delta = (Velocity + PhysicsVolume->ZoneVelocity) * StepTime;
		Push(this, Delta, Hit);
		if (bDeleteMe)
			return;
		if (Hit.Time < 1.f && ShrinkToPoint(Hit.Actor))
		{
			StepTime *= 1.f - Hit.Time;
			Delta = (Velocity + PhysicsVolume->ZoneVelocity) * StepTime;
			Push(this, Delta, Hit);
		}

		if (Hit.Time < 1.f)
		{
			ADecoration* const Decoration = Cast<ADecoration>(this);
			if (Decoration && Hit.Actor->IsAPawn())
				Decoration->numLandings = ::Max(0, Decoration->numLandings - 1);

			if (bBounce)
			{
				eventHitWall(Hit.Normal, Hit.Actor);
				if (Physics == PHYS_None)
					return;
				if (NumBounces++ < 2)
					TimeLeft += StepTime * (1.f - Hit.Time);
			}
			else if (IsFloor(Hit.Normal))
			{
				TimeLeft += StepTime * (1.f - Hit.Time);
				MeasureImpact(OldLocation, StepTime, Hit.Time);
				Land(Hit.Normal, Hit.Actor, TimeLeft, Steps);
				return;
			}
			else
			{
				if (FallAlongWall(Delta, 0.5f, Hit))
				{
					Land(Hit.Normal, Hit.Actor, 0.f, Steps);
					return;
				}
				const FVector Moved = (Location - OldLocation) / StepTime;
				OldVelocity = FVector(Moved.X, Moved.Y, OldVelocity.Z);
			}
		}
		if (!bBounce && !bJustTeleported)
			MeasureFall(OldLocation, OldVelocity, StepTime);
	}
	Acceleration = WantedAcceleration;
	unguard;
}

void AActor::Land(const FVector& Normal, AActor* Ground, FLOAT TimeLeft, INT Steps)
{
	guard(AActor::Land);
	if (Location.Z < Region.Zone->KillZ)
		eventFellOutOfWorld(Region.Zone->KillZType);
	if (bDeleteMe || BounceOffVolume())
		return;

	eventLanded(Normal);
	if (Physics == PHYS_Falling)
	{
		setPhysics(PHYS_None, Ground, Normal);
		Velocity = FVector(0,0,0);
	}
	if (bOrientOnSlope && Physics == PHYS_None)
		TurnTo(this, FindSlopeRotation(Normal, Rotation));
	unguard;
}

UBOOL AActor::BounceOffVolume()
{
	if (!PhysicsVolume->bBounceVelocity || PhysicsVolume->ZoneVelocity == FVector(0,0,0))
		return 0;
	Velocity = PhysicsVolume->ZoneVelocity + FVector(0,0,80);
	return 1;
}

// Decorations do not stay on an edge: with nothing below the middle and more than one corner in the air they tip over.
void ADecoration::Land(const FVector& Normal, AActor* Ground, FLOAT TimeLeft, INT Steps)
{
	guard(ADecoration::Land);
	if (Location.Z < Region.Zone->KillZ)
		eventFellOutOfWorld(Region.Zone->KillZType);
	if (bDeleteMe || BounceOffVolume())
		return;

	if (numLandings < 5)
	{
		FCheckResult Hit(1.f);
		Trace(this, Hit, Location - FVector(0, 0, 0.8 * CollisionHeight), Location - FVector(0, 0, CollisionHeight + CollisionRadius + 8),
			TRACE_ProjTargets | TRACE_StopAtFirstHit);
		if (!Hit.Actor)
		{
			static const INT Corners[4][2] = { { 1, 1 }, { -1, 1 }, { -1, -1 }, { 1, -1 } };
			const FVector Extent(0.5 * CollisionRadius, 0.5 * CollisionRadius, CollisionHeight);
			UBOOL IsFree[4];
			INT NumFree = 0;
			FVector Direction(0, 0, 0.5);
			for (INT Corner = 0; Corner < 4; ++Corner)
			{
				const FVector Side(Corners[Corner][0] * 0.5 * CollisionRadius, Corners[Corner][1] * 0.5 * CollisionRadius, 0);
				IsFree[Corner] = Trace(this, Hit, Location + Side, Location + Side + FVector(0,0,-8), TRACE_AllBlocking | TRACE_StopAtFirstHit, Extent) != 0;
				if (IsFree[Corner])
				{
					++NumFree;
					Direction.X += Corners[Corner][0];
					Direction.Y += Corners[Corner][1];
				}
			}
			if (NumFree > 1 && (IsFree[0] || IsFree[2]) && (IsFree[1] || IsFree[3]))
			{
				++numLandings;
				Velocity = 2 * Clamp(-1.f * Velocity.Z, 30.f, 30.f + CollisionRadius) * Direction;
				return;
			}
		}
	}
	numLandings = 0;
	Super::Land(Normal, Ground, TimeLeft, Steps);
	unguard;
}

/*-----------------------------------------------------------------------------
	Pawns.
-----------------------------------------------------------------------------*/

// How far a pawn may steer in the air. Returns the horizontal speed that steering must not exceed, 0 for no limit.
FLOAT APawn::LimitAirControl(FLOAT DeltaSeconds)
{
	Acceleration.Z = 0.f;
	FLOAT Control = AirControl;
	if (Control > 0.05f)
	{
		// Not towards a wall, else pawns would climb it.
		FVector Ahead = (Control * AccelRate * Acceleration.SafeNormal() + Velocity) * DeltaSeconds;
		Ahead.Z = 0;
		FCheckResult Hit(1.f);
		Trace(this, Hit, Location, Location + Ahead, TRACE_World | TRACE_StopAtFirstHit, FVector(CollisionRadius, CollisionRadius, CollisionHeight));
		if (Hit.Actor)
			Control = 0.f;
	}

	FLOAT Longest = AccelRate * Control;
	FLOAT SpeedLimit = 0.f;
	const FLOAT Speed = Velocity.Size2D();
	if (Speed < 10.f && Control > 0.f)
		Longest += (10 - Speed) / DeltaSeconds;
	else if (Speed >= GroundSpeed)
	{
		if (Control <= 0.05f)
			Longest = 1.f;
		else
			SpeedLimit = Speed;
	}
	LimitLength(Acceleration, Longest);
	return SpeedLimit;
}

void APawn::NoticeJumpApex(FLOAT OldSpeed)
{
	if (Controller && Controller->bNotifyApex && Velocity.Z <= 0.f && OldSpeed > 0.f)
	{
		bJustTeleported = 1;
		Controller->eventNotifyJumpApex();
		if (Controller)
			Controller->bJumpOverWall = 0;
	}
}

// Tells the scripts when the ground comes near, so the animation of the landing can begin.
void APawn::PredictLanding()
{
	if (Velocity.Z >= 0.f || Physics != PHYS_Falling)
	{
		bPreLanded = 0;
		return;
	}
	const FVector Start = Location;
	FCheckResult Ground(1.f);
	const UBOOL IsNear = !Trace(this, Ground, Start, Start - FVector(0, 0, PreLandTraceDist), TRACE_Level | TRACE_StopAtFirstHit, GetCylinderExtent());
	if (IsNear && !bPreLanded)
	{
		if (eventPreLand(GetLandingTime(Start, Ground.Location, Velocity)))
			bPreLanded = 1;
	}
	else if (!IsNear && bPreLanded)
	{
		bPreLanded = 0;
		eventPreLandEnd();
	}
}

void APawn::MoveFalling(FLOAT DeltaSeconds, INT Steps)
{
	guard(APawn::MoveFalling);
	FVector WantedAcceleration = Acceleration;
	const FLOAT SpeedLimit = LimitAirControl(DeltaSeconds);

	FCheckResult Hit(1.f);
	FLOAT TimeLeft = DeltaSeconds;
	while (TimeLeft > 0.f && Steps < MaxSteps)
	{
		++Steps;
		const FLOAT StepTime = NextStep(TimeLeft);
		TimeLeft -= StepTime;
		bJustTeleported = 0;
		const FVector OldLocation = Location;
		FVector OldVelocity = Velocity;

		// Air and water slow down only where the gravity is not that of the level. A mistake of old, but the jumps of the game depend on it.
		const UBOOL HasFriction = GetGravity().Z != Level->GetDefaultPhysicsVolume()->Gravity.Z;
		const FLOAT Friction = HasFriction ? 0.5f * PhysicsVolume->FluidFriction : 0.f;
		const FVector Pull = Acceleration + GetGravity() + ConstantAcceleration;
		Velocity = OldVelocity * (1.f - Friction * StepTime) + 0.5f * Pull * StepTime;
		if (IsProbing(NAME_ModifyVelocity))
			eventModifyVelocity(StepTime, OldVelocity);
		NoticeJumpApex(OldVelocity.Z);

		if (SpeedLimit != 0.f)
		{
			FVector Horizontal(Velocity.X, Velocity.Y, 0);
			LimitLength(Horizontal, SpeedLimit);
			Velocity = FVector(Horizontal.X, Horizontal.Y, Velocity.Z);
		}

		const FVector Delta = (Velocity + PhysicsVolume->ZoneVelocity) * StepTime;
		Push(this, Delta, Hit);
		if (bDeleteMe)
			return;
		const UBOOL TouchedWall = Hit.Time < 1.f;
		if (TouchedWall)
		{
			// Without speed anything that is touched is the ground, else the pawn could hang on an edge for ever.
			if (IsFloor(Hit.Normal) || (Hit.Time > KINDA_SMALL_NUMBER && OldVelocity.IsNearlyZero()))
			{
				TimeLeft += StepTime * (1.f - Hit.Time);
				MeasureImpact(OldLocation, StepTime, Hit.Time);
				Land(Hit.Normal, Hit.Actor, TimeLeft, Steps);
				return;
			}

			UBOOL Landed;
			if (Controller && Controller->bPhysicsAirControl && WantedAcceleration.IsZero() && Cast<AAIController>(Controller))
			{
				// A bot that does not steer pushes on, over the wall.
				Acceleration = FVector(Velocity.X, Velocity.Y, 0.f).SafeNormal();
				Acceleration *= AccelRate;
				WantedAcceleration = Acceleration;
				Landed = SlideInAir(Delta, 1.f, Hit);
			}
			else
				Landed = FallAlongWall(Delta, 1.f, Hit);
			if (Landed)
			{
				Land(Hit.Normal, Hit.Actor, 0.f, Steps);
				return;
			}
			const FVector Moved = (Location - OldLocation) / StepTime;
			OldVelocity = FVector(Moved.X, Moved.Y, OldVelocity.Z);
		}

		if (!bJustTeleported)
		{
			MeasureFall(OldLocation, OldVelocity, StepTime);
			NoticeJumpApex(OldVelocity.Z);
			if (TouchedWall && MaxHitWallVelocity > 0.f)
				LimitLength(Velocity, MaxHitWallVelocity);
		}
		PredictLanding();
	}
	Acceleration = WantedAcceleration;
	unguard;
}

void APawn::Land(const FVector& Normal, AActor* Ground, FLOAT TimeLeft, INT Steps)
{
	guard(APawn::Land);

	// A gap in the geometry of the level can look like a floor. Then look for a place beside it.
	FCheckResult Hit(1.f);
	Trace(this, Hit, Location, Location - FVector(0, 0, 0.2f * CollisionHeight + 8), TRACE_Actors | TRACE_World | TRACE_StopAtFirstHit, 0.9f * GetCylinderExtent());
	if (Hit.Time == 1.f)
	{
		FVector Place = Location;
		if (GetLevel()->FindSpot(1.1f * GetCylinderExtent(), Place) && Place != Location)
		{
			GetLevel()->FarMoveActor(this, Place, 0, 0);
			Velocity.X += appFrand() * 60 - 30;
			Velocity.Y += appFrand() * 60 - 30;
			return;
		}
	}

	Floor = Normal;
	if (!Controller || !Controller->eventNotifyLanded(Normal))
		eventLanded(Normal);
	if (Physics == PHYS_Falling)
		setPhysics(Health > 0 ? PHYS_Walking : PHYS_None, Ground, Normal);
	if (Physics == PHYS_Walking)
		Acceleration = Acceleration.SafeNormal();
	MoveByPhysics(TimeLeft, Steps);

	if (!Controller && Physics == PHYS_None)
		TurnTo(this, FindSlopeRotation(Normal, Rotation));
	bPreLanded = 0;
	unguard;
}
