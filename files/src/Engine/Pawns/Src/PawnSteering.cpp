// Where a pawn accelerates and turns to, and how it gets around obstacles.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"
#include "NativeBinding.h"
#include "Controllers.h"

/*-----------------------------------------------------------------------------
	Speed.
-----------------------------------------------------------------------------*/

FLOAT APawn::GetMaxSpeed()
{
	return Physics == PHYS_Flying ? AirSpeed : GroundSpeed;
}

// Backwards it goes slower.
FLOAT APawn::CalcMaxSpeed(FLOAT MaxSpeed)
{
	if (BackPedalPct <= 0.0)
		return MaxSpeed;
	const FLOAT Forward = Rotation.Vector() | Acceleration.SafeNormal();
	return Forward < 0.0 ? MaxSpeed * (1.0 - BackPedalPct * -Forward) : MaxSpeed;
}

// The time after which a bot gives up a movement.
void APawn::SetMoveTimer(FLOAT Distance)
{
	if (!Controller)
		return;
	Controller->MoveTimer = 0.5f;
	if (DesiredSpeed != 0.f)
		Controller->MoveTimer += 2.f * Distance / (DesiredSpeed * 0.6f * GetMaxSpeed());
	if (Controller->bPreparingMove && Controller->PendingMover)
		Controller->MoveTimer += 2.0;
}

/*-----------------------------------------------------------------------------
	Serpentines: a bot does not run straight along a path, but stays inside of its width.
-----------------------------------------------------------------------------*/

void APawn::StartNewSerpentine(const FVector& Dir, const FVector& Start)
{
	guard(APawn::StartNewSerpentine);
	// To the other side of the path.
	SerpentineDir = FVector(Dir.Y, -Dir.X, Dir.Z);
	if ((SerpentineDir | (Location - Start)) > 0.f)
		SerpentineDir *= -1.f;

	const FLOAT PathRadius = Controller->CurrentPath->CollisionRadius, Room = PathRadius - CollisionRadius;
	if (!Controller->bAdvancedTactics)
	{
		// Not to dodge shots, only so that not all bots walk on the same line.
		SerpentineTime = 9999.f;
		SerpentineDist = appFrand();
		if (appFrand() < 0.4f)
			SerpentineDir *= -1.f;
		SerpentineDist *= Max(0.f, Room);
	}
	else if (appFrand() < 0.2f)
		SerpentineTime = 0.1f + 0.4f * appFrand();
	else
	{
		SerpentineTime = 0.f;
		const FLOAT Least = Min(1.f, 4.f * CollisionRadius / PathRadius);
		SerpentineDist = (Least + (1.f - Least) * appFrand()) * Room;
	}
	unguard;
}

void APawn::ClearSerpentine()
{
	SerpentineTime = 999.f;
	SerpentineDist = 0.f;
}

// Changes the direction to the goal. As long as SerpentineTime runs the pawn keeps to one side of the path.
FVector APawn::Weave(const FVector& Direction, const FVector& Way, FLOAT Distance)
{
	guard(APawn::Weave);
	const FVector Start = Controller->CurrentPath->Start->Location, PathDir = Controller->CurrentPathDir;
	const FVector FromPath = Location - (Start + (PathDir | (Location - Start)) * PathDir);
	auto IsNearEnd = [&]() { return Distance < 2.f * SerpentineDist; };
	auto IsAside = [&]() { return FromPath.SizeSquared() >= SerpentineDist * SerpentineDist && (FromPath | SerpentineDir) > 0.f; };

	if (SerpentineTime > 0.f)
	{
		SerpentineTime -= AvgPhysicsTime;
		if (SerpentineTime > 0.f)
		{
			if (SerpentineDist <= 0.f)
				return Direction;
			if (!IsNearEnd())
				return (IsAside() ? Way + SerpentineDir * SerpentineDist : Direction + 0.2f * SerpentineDir).SafeNormal();
			ClearSerpentine();
			return Direction;
		}
		StartNewSerpentine(PathDir, Start);
		if (SerpentineTime > 0.f)
			return Direction;
	}
	if (IsNearEnd())
		ClearSerpentine();
	else if (IsAside())
		StartNewSerpentine(PathDir, Start);
	else
		return (Direction + SerpentineDir).SafeNormal();
	return Direction;
	unguard;
}

/*-----------------------------------------------------------------------------
	Moving and turning.
-----------------------------------------------------------------------------*/

void APawn::SteerInAir(const FVector& Way, AActor* Goal)
{
	guard(APawn::SteerInAir);
	if (Way.Z > 0.f && Velocity.Z <= 0.f)
	{
		// Below the goal and going down.
		if (Way.Z > 2.f * MAXJUMPHEIGHT)
		{
			Controller->MoveTimer = -1.f;
			Controller->eventNotifyMissedJump();
		}
	}
	else if (Controller->bPhysicsAirControl)
	{
		Acceleration = FVector(Way.X, Way.Y, 0.f).SafeNormal() * AccelRate;
		// Straight above the goal: falls down onto it.
		const FLOAT Near = 1.5f * CollisionRadius;
		if (Way.Size2D() < (Goal ? Min(Goal->CollisionRadius, Near) : Near))
			Velocity.X = Velocity.Y = 0.f;
	}
	else if (Velocity.X == 0.f && Velocity.Y == 0.f)
		Acceleration = FVector(0,0,0);
	unguard;
}

static UBOOL IsWallBetween(APawn* Pawn, const FVector& From, const FVector& To)
{
	FCheckResult Hit(1.f);
	return !Movement::Trace(Pawn, Hit, From, To, TRACE_World);
}

UBOOL APawn::moveToward(const FVector& Dest, AActor* Goal)
{
	guard(APawn::moveToward);
	if (!Controller)
		return 0;
	if (Controller->bAdjusting)
		Goal = NULL;
	const FVector Way = Dest - Location;
	if (Physics == PHYS_Falling)
	{
		SteerInAir(Way, Goal);
		return 0;		// The movement goes on after the landing.
	}

	if (AActor* const Item = Cast<APickup>(Controller->MoveTarget))
		if (Abs(Location.Z - Item->Location.Z) < CollisionHeight && (Location - Item->Location).SizeSquared2D() < Square(CollisionRadius))
			Item->eventTouch(this);

	FVector Direction = Way;
	if (Physics == PHYS_Walking)
		Direction.Z = 0.f;
	const FLOAT Distance = Direction.Size();
	const UBOOL bGlides = !bCanStrafe && Physics == PHYS_Flying;
	if (ReachedDestination(Dest - Location, Goal))
	{
		if (!bGlides)
			Acceleration = FVector(0,0,0);
		if (ANavigationPoint* const Node = Cast<ANavigationPoint>(Goal))
			SetAnchor(Node);
		return 1;
	}
	if (Physics == PHYS_Walking && Distance < CollisionRadius
		&& (!Goal || (Way.Z > CollisionHeight + 2.f * UCONST_MAXSTEPHEIGHT && IsWallBetween(this, Location, Dest))))
		return 1;		// The goal is out of reach above the pawn.

	if (bGlides)
		Direction = Rotation.Vector();
	else if (Distance > 0.f)
	{
		Direction = Direction / Distance;
		if (Controller->CurrentPath)
			Direction = Weave(Direction, Dest - Location, Distance);
	}
	Acceleration = Direction * AccelRate;

	if (!Controller->bAdjusting && Controller->MoveTarget && Controller->MoveTarget->IsAPawn())
		return Distance < CollisionRadius + Controller->MoveTarget->CollisionRadius + 0.8f * MeleeRange;

	const FLOAT Speed = Velocity.Size();
	if (!bGlides && Speed > 100.f)
	{
		// Turns the velocity faster than the acceleration alone would do it.
		const FVector Moving = Velocity / Speed;
		Acceleration -= 0.2f * (1 - (Direction | Moving)) * Speed * (Moving - Direction);
	}
	if (Distance < 1.4f * AvgPhysicsTime * Speed)
	{
		// Slows down in order not to run past the goal.
		if (!bReducedSpeed)
		{
			DesiredSpeed = 0.51f * DesiredSpeed;
			bReducedSpeed = 1;
		}
		if (Speed > 0)
			DesiredSpeed = Min(DesiredSpeed, 200.f / Speed);
		return bGlides;
	}
	return 0;
	unguard;
}

void APawn::rotateToward(AActor* Focus, FVector FocalPoint)
{
	guard(APawn::rotateToward);
	if (bRollToDesired)
		return;
	if (!bCanStrafe && Physics == PHYS_Flying)
		Acceleration = Rotation.Vector() * AccelRate;
	if (Focus)
	{
		// Looks along the path to the next point, not at the point itself.
		const UBOOL bFollowsPath = Focus->IsA(ANavigationPoint::StaticClass()) && Controller && Controller->CurrentPath
			&& Controller->MoveTarget == Focus && !Velocity.IsZero();
		FocalPoint = bFollowsPath ? Focus->Location - Controller->CurrentPath->Start->Location + Location : Focus->Location;
	}
	DesiredRotation = (FocalPoint - Location).Rotation();
	DesiredRotation.Yaw &= 65535;
	if (Physics == PHYS_Walking && (!Controller || !Controller->MoveTarget || !Controller->MoveTarget->IsAPawn()))
		DesiredRotation.Pitch = 0;
	unguard;
}

/*-----------------------------------------------------------------------------
	Obstacles. The controller is given a place to go to first, from which there is a way on.
-----------------------------------------------------------------------------*/

// Is there room at an offset, and further on from there?
UBOOL APawn::SideStep(const FVector& Offset, const FVector& Further)
{
	const FVector Extent = GetCylinderExtent(), Place = Location + Offset;
	if (!Pawns::IsFree(this, Location, Place, Extent) || !Pawns::IsFree(this, Place, Place + Further, Extent))
		return 0;
	Controller->SetAdjustLocation(Place);
	return 1;
}

// To the left or to the right, wherever the destination can be seen from.
UBOOL APawn::StepAside(const FVector& Direction, FLOAT Distance, const AActor* Goal, UBOOL& bNoView)
{
	guard(APawn::StepAside);
	const FVector Left(Direction.Y, -Direction.X, 0.f), Further = 14.f * Direction, Eyes = Pawns::Eyes(this);
	auto SeesFrom = [&](FLOAT Side, const AActor* Accepted)
	{
		return Pawns::IsFreeUpTo(this, Accepted, Eyes + Side * (Left * 1.4f * CollisionRadius), Controller->Destination);
	};

	const FLOAT First = SeesFrom(1.f, Goal) ? 1.f : -1.f;
	bNoView = First < 0.f && !SeesFrom(-1.f, Goal);
	if (bNoView)
		return 0;
	if (Physics == PHYS_Walking && bCanJump && JumpOverWall(Direction))
		return 1;
	if (SideStep(First * Left * Distance, Further))
		return 1;
	if (First < 0.f)
		return 0;
	bNoView = !SeesFrom(-1.f, NULL);
	return !bNoView && SideStep(-Left * Distance, Further);
	unguard;
}

UBOOL APawn::JumpOverWall(const FVector& Direction)
{
	guard(APawn::JumpOverWall);
	const FLOAT Jumps = bCanDoubleJump ? 2.f : 1.f;
	const FVector Extent = GetCylinderExtent(), Further = 14.f * Direction;
	FVector Up(0, 0, Jumps * MAXJUMPHEIGHT);
	FCheckResult Hit(1.f);
	Movement::Trace(this, Hit, Location, Location + Up, TRACE_World, Extent);
	const FLOAT Free = Hit.Time;
	if (Free <= 0.5f / Jumps)
		return 0;
	UBOOL bOver = Pawns::IsFree(this, Location + Up * Free, Location + Up * Free + Further, Extent);
	if (!bOver && Jumps > 1.f && Free > 1.f / Jumps)
	{
		// There may be a gap at the height of a single jump.
		Up = FVector(0, 0, MAXJUMPHEIGHT);
		bOver = Pawns::IsFree(this, Location + Up, Location + Up + Further, Extent);
	}
	if (!bOver)
		return 0;

	FVector Forward = Controller->Destination - Location;
	Forward.Z = 0.f;
	Forward = Forward.SafeNormal();
	Velocity = GroundSpeed * Forward;
	Velocity.Z = JumpZ;
	Acceleration = AccelRate * Forward;
	bNoJumpAdjust = 1;		// The scripts must not change this jump.
	Controller->bJumpOverWall = 1;
	Controller->bNotifyApex = 1;
	setPhysics(PHYS_Falling);
	return 1;
	unguard;
}

UBOOL APawn::PickWallAdjust()
{
	guard(APawn::PickWallAdjust);
	if (Physics == PHYS_Falling || !Controller)
		return 0;
	const UBOOL bFlies = Physics == PHYS_Flying;
	const FVector Way = Controller->Destination - Location, Up(0, 0, CollisionHeight);
	const FVector Flat(Way.X, Way.Y, 0.f);
	const AActor* const Goal = Controller->MoveTarget ? Controller->MoveTarget->AssociatedLevelGeometry() : NULL;

	// Close to the destination, but too low or too high.
	INT Tried = 0;
	if (Way.Z < CollisionHeight)
	{
		if (Flat.SizeSquared() < CollisionRadius * CollisionRadius)
			return 0;
		if (bFlies && Flat.SizeSquared() < 4 * CollisionHeight * CollisionHeight)
		{
			Tried = Location.Z < Controller->Destination.Z ? -1 : 1;
			if (SideStep(Tried * Up, Flat.SafeNormal() * CollisionRadius))
				return 1;
		}
	}
	const FLOAT Distance = Flat.Size();
	if (Distance == 0.f)
		return 0;
	const FVector Direction = Flat / Distance;

	FLOAT Aside = 1.5f * CollisionRadius + 16.f;
	if (!Pawns::IsFreeUpTo(this, Goal, Pawns::Eyes(this), Controller->Destination))
	{
		if (!bFlies)
			Aside += CollisionRadius;
		else if (Way.Z > 0 && Pawns::IsFree(this, Location, Location + 2 * Up, GetCylinderExtent()))
		{
			Controller->SetAdjustLocation(Location + Up);
			return 1;
		}
	}

	UBOOL bNoView = 0;
	if (StepAside(Direction, Aside, Goal, bNoView))
		return 1;
	if (!bFlies || bNoView)
		return 0;
	return (Tried != 1 && SideStep(Up, 14.f * Direction)) || (Tried != -1 && SideStep(-Up, 14.f * Direction));
	unguard;
}

UBOOL AController::PickWallAdjust(FVector)
{
	const FPathClock Clock;
	return Pawn && Pawn->PickWallAdjust();
}
SCRIPT_BODY(AController, PickWallAdjust)
