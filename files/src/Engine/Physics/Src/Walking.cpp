// Pawns on their feet.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"
#include "Movement.h"

using namespace Movement;

namespace
{

// The cylinder of a walking pawn floats this far above the floor.
const FLOAT LowestGap = 1.9f;
const FLOAT WidestGap = 2.4f;

const DWORD LedgeFlags = TRACE_World | TRACE_StopAtFirstHit;

UBOOL IsSolid(const AActor* Base)
{
	return Base && (Base->bStatic || Base->bWorldGeometry || !Base->bMovable);
}

}

/*-----------------------------------------------------------------------------
	Speed.
-----------------------------------------------------------------------------*/

// New velocity from acceleration and friction. Brakes: without acceleration the pawn stops, it does not drift.
void APawn::Accelerate(const FVector& Direction, FLOAT DeltaSeconds, FLOAT MaxSpeed, FLOAT Friction, UBOOL InFluid, UBOOL Brakes)
{
	guard(APawn::Accelerate);
	const FVector OldVelocity = Velocity;

	if (Brakes && Acceleration.IsZero())
	{
		// Always in parts of the same length: client and server have different frames, but must come to a stop at the same place.
		const FLOAT Part = 0.03f;
		FVector Average(0,0,0);
		for (FLOAT TimeLeft = DeltaSeconds; ; TimeLeft -= Part)
		{
			const FLOAT Time = TimeLeft > Part ? Part : TimeLeft;
			Velocity = Velocity - (2 * Velocity) * Time * Friction;
			if ((Velocity | OldVelocity) > 0.f)
				Average += Time * Velocity / DeltaSeconds;
			if (TimeLeft <= Part)
				break;
		}
		Velocity = Average;
		if ((OldVelocity | Velocity) < 0.f || Velocity.SizeSquared() < 100)
			Velocity = FVector(0,0,0);
	}
	else
	{
		MaxSpeed = CalcMaxSpeed(MaxSpeed);
		const FLOAT Speed = Velocity.Size();
		if (Acceleration.SizeSquared() > AccelRate * AccelRate)
			Acceleration = Direction * AccelRate;
		Velocity = Velocity - (Velocity - Direction * Speed) * DeltaSeconds * Friction;
	}

	Velocity = Velocity * (1 - InFluid * Friction * DeltaSeconds) + Acceleration * DeltaSeconds;
	if (!IsHumanControlled())
		MaxSpeed *= DesiredSpeed;
	if (IsProbing(NAME_ModifyVelocity))
		eventModifyVelocity(DeltaSeconds, OldVelocity);
	LimitLength(Velocity, MaxSpeed);
	unguard;
}

/*-----------------------------------------------------------------------------
	Ledges.
-----------------------------------------------------------------------------*/

// The movement of a pawn that should not fall down. At an edge it goes along it, stops, or decides to jump.
FVector APawn::AvoidLedge(const FVector& Direction, const FVector& Delta, const FVector& Down, UBOOL& AskedToFall, UBOOL& MustJump)
{
	guard(APawn::AvoidLedge);
	const FVector Extent = GetCylinderExtent();
	const FVector StepDown = Down * (UCONST_MAXSTEPHEIGHT + 4.f);

	FCheckResult Hit(1.f);
	if (!Base)
	{
		Trace(this, Hit, Location, Location - FVector(0,0,4), LedgeFlags, Extent);
		if (Hit.Time == 1.f)
		{
			MustJump = 1;
			return Delta;
		}
	}

	// A wall ahead, so no edge.
	FVector Target = Location + Delta + Direction * CollisionRadius;
	Trace(this, Hit, Location, Target, LedgeFlags);
	if (Hit.Time != 1.f)
		return Delta;

	// First a cheap look for the ground, with a line that reaches down far enough for a slope.
	const FLOAT Distance = Delta.Size();
	const FLOAT Depth = 4.f + CollisionHeight + ::Max((FLOAT)UCONST_MAXSTEPHEIGHT, CollisionRadius + Distance);
	Trace(this, Hit, Target, Target + Depth * Down, LedgeFlags);
	if (!bAvoidLedges)
		Target = Location + Delta;
	if (Hit.Time != 1.f && IsFloor(Hit.Normal))
		return Delta;

	// Then with the whole body.
	Trace(this, Hit, Location, Target, LedgeFlags, Extent);
	if (Hit.Time != 1.f)
		return Delta;
	Trace(this, Hit, Target, Target + StepDown, LedgeFlags, Extent);
	if (Hit.Time != 1.f && IsFloor(Hit.Normal))
		return Delta;

	if (Controller && Controller->StopAtLedge())
		return FVector(0,0,0);

	// Is there ground on the left or on the right?
	const FVector Forward = (Target - Location).SafeNormal();
	const FVector Left = Distance * FVector(Forward.Y, -1.f * Forward.X, 0.f);
	for (INT Side = 0; Side < 2; ++Side)
	{
		const FVector Beside = Side ? Target - Left : Target + Left;
		Trace(this, Hit, Target, Beside, LedgeFlags, Extent);
		if (Hit.Time != 1.f)
			continue;
		Trace(this, Hit, Beside, Beside + StepDown, LedgeFlags, Extent);
		if (Hit.Time < 1.f && IsFloor(Hit.Normal))
			return (Beside - Location).SafeNormal() * Distance;
	}

	if (!AskedToFall && Controller && Controller->IsProbing(NAME_MayFall))
	{
		AskedToFall = 1;
		Controller->eventMayFall();
		MustJump = bCanJump;
	}
	return Delta;
	unguard;
}

/*-----------------------------------------------------------------------------
	Walking.
-----------------------------------------------------------------------------*/

// Puts the pawn at the right height above the ground. Hit tells about the ground afterwards.
void APawn::StandOnFloor(const FVector& Down, const FVector& Delta, FCheckResult& Hit)
{
	const FVector Feet = Location - FVector(0, 0, CollisionHeight);
	Trace(this, Hit, Location, Feet, TRACE_Level | TRACE_StopAtFirstHit);
	if (Hit.Time < 1.f)
	{
		// The middle of the feet is in the ground, as may happen on terrain.
		Trace(this, Hit, Location, Feet, TRACE_AllBlocking, FVector(CollisionRadius, CollisionRadius, 2.f));
		Push(this, FVector(0, 0, 2.f + CollisionHeight * (1.f - Hit.Time)), Hit);
	}

	const FLOAT Reach = UCONST_MAXSTEPHEIGHT + 2.f;
	Trace(this, Hit, Location, Location + Down * Reach, TRACE_AllBlocking, GetCylinderExtent());
	const FLOAT Gap = Hit.Time * Reach;
	Floor = Hit.Normal;

	if (!IsFloor(Hit.Normal) && !Delta.IsNearlyZero() && (Delta | Hit.Normal) < 0)
	{
		// Too steep to stand on: slide down.
		Push(this, -1 * Along(FVector(0, 0, UCONST_MAXSTEPHEIGHT), Hit.Normal), Hit);
		if (Hit.Actor != Base && Physics == PHYS_Walking)
			SetBase(Hit.Actor, Hit.Normal);
	}
	else if (Hit.Time < 1.f && (Hit.Actor != Base || Gap > WidestGap))
	{
		Push(this, Down * Reach, Hit);
		if (Hit.Actor != Base && Physics == PHYS_Walking)
			SetBase(Hit.Actor, Hit.Normal);
	}
	else if (Gap < LowestGap)
	{
		const FVector Normal = Hit.Normal;
		Push(this, FVector(0, 0, 0.5f * (LowestGap + WidestGap) - Gap), Hit);
		Hit.Time = 0.f;
		Hit.Normal = Normal;
	}
}

// Leaves the ground and uses the rest of the frame for the new physics.
void APawn::StartFalling(FLOAT TimeLeft, INT Steps, UBOOL Jumped)
{
	eventFalling();
	if (Jumped && Physics == PHYS_Flying)
	{
		Velocity = FVector(0, 0, AirSpeed);
		Acceleration = FVector(0, 0, AccelRate);
	}
	if (!Jumped && Physics == PHYS_Walking)
		setPhysics(PHYS_Falling);
	bPreLanded = 0;
	MoveByPhysics(TimeLeft, Steps);
}

void APawn::MoveWalking(FLOAT DeltaSeconds, INT Steps)
{
	guard(APawn::MoveWalking);
	if (!Controller)
		return;

	Velocity.Z = Acceleration.Z = 0.f;
	const FVector Direction = Acceleration.IsZero() ? Acceleration : Acceleration.SafeNormal();
	Accelerate(Direction, DeltaSeconds, GroundSpeed, PhysicsVolume->GroundFriction, 0, 1);

	// A current pushes harder in long frames, because the speed is limited again in each one.
	FVector Speed = Velocity;
	const FLOAT Current = PhysicsVolume->ZoneVelocity.SizeSquared();
	if (Current > 0 && (IsHumanControlled() || Current > 10000.f))
		Speed = Speed + PhysicsVolume->ZoneVelocity * 25 * DeltaSeconds;
	Speed.Z = 0.f;

	const FVector Down = DownFor(this);
	const FVector OldLocation = Location;
	const FVector OldFloor = Floor;
	AActor* const OldBase = Base;
	FCheckResult Hit(1.f);
	UBOOL AskedToFall = 0;
	UBOOL MustJump = 0;
	bJustTeleported = 0;

	FLOAT TimeLeft = DeltaSeconds;
	while (TimeLeft > 0.f && Steps < MaxSteps && Controller)
	{
		++Steps;
		const FLOAT StepTime = NextStep(TimeLeft);
		TimeLeft -= StepTime;
		FVector Delta = StepTime * Speed;
		const FVector StepStart = Location;

		if (Delta.IsNearlyZero())
			TimeLeft = 0.f;
		else
		{
			if (Controller->WantsLedgeCheck())
			{
				Delta = AvoidLedge(Direction, Delta, Down, AskedToFall, MustJump);
				if (Controller && Controller->MoveTimer == -1.f)
					TimeLeft = 0.f;
			}
			Push(this, Delta, Hit);
			if (Hit.Time < 1.f)
			{
				const FLOAT Wanted = Delta.Size();
				ClimbStair(Down, Delta / Wanted, Delta * (1.f - Hit.Time), Hit);
				if (Physics == PHYS_Falling)
				{
					// The script let it jump.
					TimeLeft += StepTime * (1 - Min(1.f, (Location - StepStart).Size2D() / Wanted));
					StartFalling(TimeLeft, Steps, 1);
					return;
				}
			}
		}

		StandOnFloor(Down, Delta, Hit);

		if (!MustJump && Hit.Time < 1.f && IsFloor(Hit.Normal))
		{
			// Slippery slopes.
			const FLOAT Friction = PhysicsVolume->GroundFriction;
			if (Hit.Normal.Z < 1.f && Hit.Normal.Z * Friction < 3.3f)
			{
				const FVector Pull = (DeltaSeconds * GetGravity() / (2 * ::Max(0.5f, Friction))) * DeltaSeconds;
				Delta = Along(Pull, Hit.Normal);
				if ((Delta | Pull) >= 0.f)
					Push(this, Delta, Hit);
			}
			continue;
		}

		// No ground below.
		if (!MustJump && bCanJump && !AskedToFall && Controller && Controller->IsProbing(NAME_MayFall))
		{
			AskedToFall = 1;
			Controller->eventMayFall();
		}
		if (!bJustTeleported && !MustJump && !bCanJump)
		{
			// It does not want to fall: back to where it was.
			Velocity = Acceleration = FVector(0,0,0);
			GetLevel()->FarMoveActor(this, OldLocation, 0, 0);
			if (IsSolid(OldBase))
				SetBase(OldBase, OldFloor);
			if (Controller)
				Controller->MoveTimer = -1.f;
			return;
		}
		if (Hit.Time > KINDA_SMALL_NUMBER)
		{
			const FLOAT Wanted = Delta.Size();
			if (Wanted == 0.f)
				TimeLeft = 0.f;
			else
				TimeLeft += StepTime * (1.f - Min(1.f, (Location - StepStart).Size2D() / Wanted));
			Velocity.Z = 0.f;
			StartFalling(TimeLeft, Steps, 0);
			return;
		}
	}

	// Something touched on the way may have changed the physics, and with it the velocity.
	if (Physics != PHYS_Walking)
		return;
	const FVector Moved = Location - OldLocation;
	if (bUseDesiredPrePivot)
		PrePivot.Z -= Moved.Z;
	if (!bJustTeleported && !bNoVelocityUpdate)
		Velocity = Moved / DeltaSeconds;
	bNoVelocityUpdate = 0;
	Velocity.Z = 0.f;
	unguard;
}
