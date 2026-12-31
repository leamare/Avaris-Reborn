// Can a pawn get to a place in a straight line? It tries it out itself, step by step, and is put back afterwards.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"
#include "NativeBinding.h"
#include "Controllers.h"

/*-----------------------------------------------------------------------------
	Trial movements. Nobody is told about them, and pawns do not stand in the way.
-----------------------------------------------------------------------------*/

static void Try(APawn* Pawn, const FVector& Delta, FCheckResult& Hit)
{
	Pawn->GetLevel()->MoveActor(Pawn, Delta, Pawn->Rotation, Hit, 1, 1);
}

static void PutBack(APawn* Pawn, const FVector& Place)
{
	Pawn->GetLevel()->FarMoveActor(Pawn, Place, 1, 1);
}

namespace
{

// Brings the pawn back when the trial is over.
class FTrial
{
	APawn*	Pawn;
	FVector	Start, Speed;

public:
	explicit FTrial(APawn* InPawn) : Pawn(InPawn), Start(InPawn->Location), Speed(InPawn->Velocity) {}
	~FTrial()
	{
		PutBack(Pawn, Start);
		Pawn->Velocity = Speed;
	}
};

// Longer ways are given up.
const INT MaxSteps = 100;

}

// Changes a place to where the pawn has room beside it.
static UBOOL MakeRoom(APawn* Pawn, FVector& Place)
{
	const FVector Start = Pawn->Location;
	if (!Pawn->GetLevel()->FarMoveActor(Pawn, Place, 1))
		return 0;
	Place = Pawn->Location;
	PutBack(Pawn, Start);
	return 1;
}

/*-----------------------------------------------------------------------------
	Arrival.
-----------------------------------------------------------------------------*/

static UBOOL Touches(const APawn* Pawn, AActor* Goal)
{
	if (Pawn->Touching.FindItemIndex(Goal) != INDEX_NONE)
		return 1;
	// The list is not kept up to date during a trial.
	FCheckResult Hit(1.f);
	if (!Goal->GetPrimitive()->PointCheck(Hit, Goal, Pawn->Location, Pawn->GetCylinderExtent(), 0))
		return 1;
	const FVector Way = Goal->Location - Pawn->Location;
	return Abs(Way.Z) <= Goal->CollisionHeight + Pawn->CollisionHeight && Way.Size2D() <= Goal->CollisionRadius + Pawn->CollisionRadius;
}

// Way: from the pawn to the goal or to a place near it.
UBOOL APawn::ReachedDestination(FVector Way, AActor* Goal)
{
	guard(APawn::ReachedDestination);
	const FLOAT FullHeight = ((AActor*)GetClass()->GetDefaultObject())->CollisionHeight;
	FLOAT Above = FullHeight + FullHeight - CollisionHeight;
	FLOAT Below = CollisionHeight;
	FLOAT Aside = CollisionRadius;
	if (Goal)
	{
		if (bCollideActors && Goal->bCollideActors && !Goal->bBlockActors && !GIsEditor)
		{
			if (!Touches(this, Goal))
				return 0;
			if (Goal->IsA(ATeleporter::StaticClass()))
				return 1;
		}
		if (Goal->IsA(ANavigationPoint::StaticClass()))
		{
			// The center has to be reached, otherwise the next path starts beside it.
			Above = Max<FLOAT>(Above, 2.f + Goal->CollisionHeight - CollisionHeight + UCONST_MAXSTEPHEIGHT);
			Below = Max<FLOAT>(Below, 2.f + CollisionHeight + UCONST_MAXSTEPHEIGHT - Goal->CollisionHeight);
		}
		else if (Goal->IsAPawn())
		{
			Above = Max(Above, Goal->CollisionHeight);
			if (Goal->Physics == PHYS_Falling)
				Above += 2.f * MAXJUMPHEIGHT;
			Below = Max(Below, Goal->CollisionHeight);
			Aside = CollisionRadius + Min(1.5f * CollisionRadius, MeleeRange) + Goal->CollisionRadius;
		}
		else
		{
			Above += Goal->CollisionHeight;
			Below += Goal->CollisionHeight;
			if (Goal->bBlockActors || GIsEditor)
				Aside = CollisionRadius + Goal->CollisionRadius;
		}
		Aside += DestinationOffset;
	}

	if (Way.SizeSquared2D() > Aside * Aside)
		return 0;
	const FLOAT Height = Abs(Way.Z), Limit = Way.Z > 0.f ? Above : Below;
	if (Height <= Limit)
		return 1;
	if (Height > 2.f * Limit)
		return 0;

	// On a slope the wide cylinder of a pawn stands higher than a narrow one, and lower than a wider one.
	FCheckResult Hit(1.f);
	if (Movement::Trace(this, Hit, Location, Location - FVector(0, 0, 6.f), TRACE_World, FVector(CollisionRadius, CollisionRadius, CollisionHeight))
		|| Hit.Normal.Z >= 0.95f || !Movement::IsFloor(Hit.Normal))
		return 0;
	const FLOAT Steepness = appSqrt(1.f / (Hit.Normal.Z * Hit.Normal.Z) - 1.f);
	if (Way.Z < 0 && Height < FullHeight + CollisionRadius * Steepness)
		return 1;
	const FLOAT GoalRadius = (Goal ? Goal : ANavigationPoint::StaticClass()->GetDefaultActor())->CollisionRadius;
	return CollisionRadius < GoalRadius && Way.Z < FullHeight + (GoalRadius + 15.f - CollisionRadius) * Steepness;
	unguard;
}

UBOOL APawn::HasReached(AActor* Goal)
{
	return Goal && ReachedDestination(Goal->Location - Location, Goal);
}

void APawn::execReachedDestination(FFrame& Stack, RESULT_DECL)
{
	guardSlow(APawn::execReachedDestination);
	Script::Detail::Invoke(this, &APawn::HasReached, Stack, Result);
	unguardexecSlow;
}

/*-----------------------------------------------------------------------------
	Questions.
-----------------------------------------------------------------------------*/

// Is the other in a volume that hurts? Some pawns are immune.
UBOOL APawn::HurtByVolume(AActor* Other)
{
	guard(APawn::HurtByVolume);
	for (INT Index = 0; Index < Other->Touching.Num(); ++Index)
	{
		const APhysicsVolume* const Volume = Cast<APhysicsVolume>(Other->Touching(Index));
		if (Volume && Volume->bPainCausing && Volume->DamageType != ReducedDamageType && Volume->DamagePerSec > 0)
			return 1;
	}
	return 0;
	unguard;
}

// Paths may lead through such volumes.
UBOOL AScout::HurtByVolume(AActor*)
{
	return 0;
}

// The return value holds the abilities that are needed, see EReachSpecFlags.
INT APawn::actorReachable(AActor* Other, UBOOL bKnowVisible, UBOOL bNoAnchorCheck)
{
	guard(APawn::actorReachable);
	if (!Other || Other->bDeleteMe || (Other->Physics == PHYS_Flying && !bCanFly))
		return 0;

	// The network of paths may know it already.
	const APickup* const Pickup = Cast<APickup>(Other);
	if (ANavigationPoint* const Node = Pickup && Pickup->myMarker ? Pickup->myMarker : Cast<ANavigationPoint>(Other))
	{
		const FVector Way = Node->Location - Location;
		if (!bNoAnchorCheck)
		{
			if (ReachedDestination(Way, Node))
			{
				Anchor = Node;
				return 1;
			}
			if (ValidAnchor())
			{
				UReachSpec* const Path = Anchor->GetReachSpecTo(Node);
				return Path && Path->supports(CollisionRadius, CollisionHeight, calcMoveFlags(), MaxFallSpeed);
			}
		}
		if (Way.SizeSquared() > 0.5f * MAXPATHDISTSQ && !GIsEditor)
			return 0;
	}

	const FLOAT DistanceSq = (Other->Location - Location).SizeSquared();
	if (!GIsEditor && (DistanceSq > MAXPATHDISTSQ || HurtByVolume(Other) || (Other->PhysicsVolume && Other->PhysicsVolume->bWaterVolume)))
		return 0;

	FCheckResult Hit(1.f);
	const FVector Eyes = Pawns::Eyes(this);
	if (!bKnowVisible && !Movement::Trace(this, Hit, Eyes, Other->Location, TRACE_World) && Hit.Actor != Other)
		return 0;
	if (Other->IsAPawn() && DistanceSq <= Square(CollisionRadius + Min(1.5f * CollisionRadius, MeleeRange) + Other->CollisionRadius))
		return 1;

	FVector Dest = Other->Location;
	if (Other->Physics == PHYS_Falling)
	{
		// Goes to where it will land.
		if (Movement::Trace(this, Hit, Other->Location, Other->Location - FVector(0, 0, 400.f), TRACE_World))
			return 0;
		Dest = Hit.Location + FVector(0, 0, CollisionRadius + UCONST_MAXSTEPHEIGHT);
		if (!MakeRoom(this, Dest) || (!Movement::Trace(this, Hit, Eyes, Dest, TRACE_World) && Hit.Actor != Other))
			return 0;
	}
	else if (CollisionRadius > Other->CollisionRadius || CollisionHeight > Other->CollisionHeight)
		MakeRoom(this, Dest);
	return Reachable(Dest, Other);
	unguard;
}

INT APawn::pointReachable(FVector Point, INT bKnowVisible)
{
	guard(APawn::pointReachable);
	if (!GIsEditor && (Point - Location).SizeSquared2D() > MAXPATHDISTSQ)
		return 0;
	if (!bKnowVisible && !Pawns::IsFree(this, Pawns::Eyes(this), Point))
		return 0;
	MakeRoom(this, Point);
	return Reachable(Point, NULL);
	unguard;
}

INT APawn::Reachable(const FVector& Dest, AActor* Goal)
{
	switch (Physics)
	{
	case PHYS_Walking:
	case PHYS_Falling:	return WalkReachable(Dest, Goal);
	case PHYS_Flying:	return FlyReachable(Dest, Goal);
	default:			return 0;
	}
}

/*-----------------------------------------------------------------------------
	Whole ways.
-----------------------------------------------------------------------------*/

INT APawn::FlyReachable(const FVector& Dest, AActor* Goal)
{
	guard(APawn::FlyReachable);
	const FTrial Trial(this);
	const FLOAT Stride = Max(200.f, CollisionRadius);
	for (INT Step = 0; Step <= MaxSteps; ++Step)
	{
		const FVector Way = Dest - Location;
		if (ReachedDestination(Way, Goal))
			return R_FLY;
		const ETestMoveResult Moved = Way.SizeSquared() < Stride * Stride
			? FlyMove(Way, Goal, 8.f) : FlyMove(Way.SafeNormal() * Stride, Goal, MINMOVETHRESHOLD);
		if (Moved == TESTMOVE_HitGoal)
			return R_FLY;
		if (Moved == TESTMOVE_Stopped || PhysicsVolume->bWaterVolume)
			return 0;
	}
	return 0;
	unguard;
}

INT APawn::WalkReachable(const FVector& Dest, AActor* Goal)
{
	guard(APawn::WalkReachable);
	const FTrial Trial(this);
	INT Needed = R_WALK;
	FLOAT Stride = GIsEditor ? 16.f : Max(bJumpCapable ? 128.f : 12.f, CollisionRadius);
	const FLOAT LastPartSq = Stride * Stride;
	FCheckResult Hit(1.f);
	for (INT Step = 0; Step <= MaxSteps; ++Step)
	{
		FVector Way = Dest - Location;
		if (ReachedDestination(Way, Goal))
			return Needed;

		Way.Z = 0;
		const UBOOL bLastPart = Way.SizeSquared() < LastPartSq;
		if (!bLastPart)
			Way = Way.SafeNormal() * Stride;
		const ETestMoveResult Moved = walkMove(Way, Hit, Goal, bLastPart ? 8.f : MINMOVETHRESHOLD);

		if (Moved == TESTMOVE_HitGoal)
			return HurtByVolume(this) ? 0 : Needed;
		if (Moved == TESTMOVE_Moved)
		{
			// Paths that lead over a gap are marked.
			const FLOAT Depth = 0.5f * CollisionHeight + UCONST_MAXSTEPHEIGHT + 4.0;
			if (GIsEditor && Pawns::IsFree(this, Location, Location - FVector(0, 0, Depth), 0.5f * GetCylinderExtent()))
				Needed |= R_JUMP;
		}
		else if (Region.ZoneNumber == 0)
			return 0;
		else if (bCanFly)
		{
			const INT Flight = FlyReachable(Dest, Goal);
			return Flight && !HurtByVolume(this) ? Needed | Flight : 0;
		}
		else if (bJumpCapable)
		{
			Needed |= R_JUMP;
			FVector Landing = Dest;
			if (Goal)
				Landing.Z = Landing.Z - Goal->CollisionHeight + CollisionHeight;
			if ((Moved == TESTMOVE_Fell ? JumpDown(Landing) : JumpUp(Way)) != TESTMOVE_Moved)
				return 0;
		}
		else if (Moved == TESTMOVE_Fell && Stride > UCONST_MAXSTEPHEIGHT)
			Stride = UCONST_MAXSTEPHEIGHT;		// Tries it again with smaller steps.
		else
			return 0;
		if (HurtByVolume(this) || PhysicsVolume->bWaterVolume)
			return 0;
	}
	return 0;
	unguard;
}

/*-----------------------------------------------------------------------------
	Single steps.
-----------------------------------------------------------------------------*/

// Navigation points are not solid: to bump into something that belongs to one is not enough.
static ETestMoveResult BumpInto(const AActor* Goal)
{
	return Goal->IsA(ANavigationPoint::StaticClass()) ? TESTMOVE_Stopped : TESTMOVE_HitGoal;
}

static ETestMoveResult MovedFrom(const APawn* Pawn, const FVector& Start, FLOAT Threshold)
{
	return (Pawn->Location - Start).SizeSquared() < Threshold * Threshold ? TESTMOVE_Stopped : TESTMOVE_Moved;
}

// One step on the ground, up or down a stair. If the ground ends the pawn is left over the edge.
ETestMoveResult APawn::walkMove(FVector Delta, FCheckResult& Hit, AActor* Goal, FLOAT Threshold)
{
	guard(APawn::walkMove);
	const FVector Start = Location, DownDir = Movement::DownFor(this), Down = DownDir * UCONST_MAXSTEPHEIGHT;
	Delta.Z = 0.f;
	Try(this, Delta, Hit);
	if (Goal && Hit.Actor == Goal)
		return BumpInto(Goal);
	if (Hit.Time < 1.f)
	{
		const FVector AtWall = Location;
		Delta *= 1.f - Hit.Time;
		Try(this, -Down, Hit);
		Try(this, Delta, Hit);
		if (Goal && Hit.Actor == Goal)
			return BumpInto(Goal);
		Try(this, Down, Hit);
		if (Hit.Time < 1.f && !Movement::IsFloor(Hit.Normal))
		{
			PutBack(this, AtWall);
			return TESTMOVE_Stopped;
		}
	}

	const FVector OverGround = Location;
	Try(this, DownDir * (UCONST_MAXSTEPHEIGHT + 2.f), Hit);
	if (Hit.Time == 1.f || !Movement::IsFloor(Hit.Normal))
	{
		PutBack(this, OverGround);
		return TESTMOVE_Fell;
	}
	if (Goal && Hit.Actor == Goal)
		return BumpInto(Goal);
	return MovedFrom(this, Start, Threshold);
	unguard;
}

ETestMoveResult APawn::FlyMove(const FVector& Delta, AActor* Goal, FLOAT Threshold)
{
	guard(APawn::FlyMove);
	const FVector Start = Location;
	FCheckResult Hit(1.f);
	Try(this, Delta, Hit);
	if (Goal && Hit.Actor == Goal)
		return BumpInto(Goal);
	if (Hit.Time < 1.f)
	{
		const FVector Rest = Delta * (1.f - Hit.Time);
		Try(this, FVector(0, 0, UCONST_MAXSTEPHEIGHT), Hit);
		Try(this, Rest, Hit);
		if (Goal && Hit.Actor == Goal)
			return BumpInto(Goal);
	}
	return MovedFrom(this, Start, Threshold);
	unguard;
}

// Onto something that is too high for a step.
ETestMoveResult APawn::JumpUp(const FVector& Delta)
{
	guard(APawn::JumpUp);
	const FVector Start = Location;
	FCheckResult Hit(1.f);
	Try(this, FVector(0, 0, MAXJUMPHEIGHT - UCONST_MAXSTEPHEIGHT), Hit);
	const ETestMoveResult Moved = walkMove(Delta, Hit, NULL, MINMOVETHRESHOLD);
	if (Moved == TESTMOVE_Stopped)
		return TESTMOVE_Stopped;
	Try(this, FVector(0, 0, -MAXJUMPHEIGHT), Hit);
	return (Location - Start).SizeSquared2D() < MINMOVETHRESHOLD * MINMOVETHRESHOLD ? TESTMOVE_Stopped : Moved;
	unguard;
}

// Over an edge. It has to bring the pawn nearer to the goal.
ETestMoveResult APawn::JumpDown(const FVector& Dest)
{
	guard(APawn::JumpDown);
	const FVector Start = Location;
	if (!FallFrom(SuggestJumpVelocity(Dest, GroundSpeed, 0.f)) || HurtByVolume(this) || PhysicsVolume->bWaterVolume)
		return TESTMOVE_Stopped;
	const FLOAT Nearer = (Dest - Start).Size2D() - (Dest - Location).Size2D();
	return Nearer > 0.f ? TESTMOVE_Moved : TESTMOVE_Stopped;
	unguard;
}

// Falls until there is a floor or water. Returns false if the pawn is where it was: it came too fast, left the
// world or did not come down in time.
UBOOL APawn::FallFrom(FVector Speed)
{
	guard(APawn::FallFrom);
	const FLOAT TickTime = 0.1f;
	const INT MaxTicks = 35;
	const FVector Start = Location;
	UBOOL bLanded = 0;
	for (INT Tick = 0; !bLanded; ++Tick)
	{
		const FLOAT Friction = PhysicsVolume->bWaterVolume ? PhysicsVolume->FluidFriction : 0.f;
		Speed = Speed * (1 - Friction * TickTime) + GetGravity() * TickTime;
		const FVector Delta = (Speed + PhysicsVolume->ZoneVelocity) * TickTime;
		FCheckResult Hit(1.f);
		Try(this, Delta, Hit);
		if (PhysicsVolume->bWaterVolume)
			bLanded = 1;
		else if (Speed.Z < -MaxFallSpeed)
		{
			bLanded = 1;
			PutBack(this, Start);
		}
		else if (Hit.Time < 1.f && Movement::IsFloor(Hit.Normal))
			bLanded = 1;
		else if (Hit.Time < 1.f)
		{
			// Slides along the wall, and in a corner along both.
			const FVector FirstNormal = Hit.Normal;
			FVector Slide = Movement::Along(Delta, FirstNormal) * (1.f - Hit.Time);
			if ((Slide | Delta) >= 0)
			{
				Try(this, Slide, Hit);
				if (Hit.Time < 1.f)
				{
					bLanded = Movement::IsFloor(Hit.Normal);
					TwoWallAdjust(Delta.SafeNormal(), Slide, Hit.Normal, FirstNormal, Hit.Time);
					Try(this, Slide, Hit);
					bLanded = bLanded || Movement::IsFloor(Hit.Normal);
				}
			}
		}
		if (Region.ZoneNumber == 0 || Tick >= MaxTicks)
		{
			PutBack(this, Start);
			bLanded = 1;
		}
	}
	if (AScout* const Scout = Cast<AScout>(this))
		Scout->MaxLandingVelocity = Max(Scout->MaxLandingVelocity, -Speed.Z);
	return Location != Start;
	unguard;
}
