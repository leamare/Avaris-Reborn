// What happens to a movement that is stopped: stairs, slopes, walls and corners.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"
#include "Movement.h"

using namespace Movement;

/*-----------------------------------------------------------------------------
	Sliding.
-----------------------------------------------------------------------------*/

// Turns what is left of a movement that touches a second wall: along the edge of a sharp corner, else along the new wall.
void AActor::TwoWallAdjust(const FVector& DesiredDir, FVector& Delta, const FVector& HitNormal, const FVector& OldHitNormal, FLOAT HitTime)
{
	if ((OldHitNormal | HitNormal) <= 0)
	{
		const FVector Edge = (HitNormal ^ OldHitNormal).SafeNormal();
		Delta = (Delta | Edge) * (1.f - HitTime) * Edge;
		if ((DesiredDir | Delta) < 0)
			Delta = -1 * Delta;
	}
	else
	{
		Delta = Along(Delta, HitNormal) * (1.f - HitTime);
		if ((Delta | DesiredDir) <= 0)
			Delta = FVector(0,0,0);
	}
}

// Moves without any physics: over stairs and along walls. False if something stopped the first try.
UBOOL AActor::moveSmooth(const FVector& Delta)
{
	guard(AActor::moveSmooth);
	FUNC_CLOCK(PhysicsTime, GStats.DWORDStats(GEngineStats.STATS_Game_PhysicsCycles));

	FCheckResult Hit(1.f);
	const UBOOL Moved = Push(this, Delta, Hit);
	if (Hit.Time >= 1.f)
		return Moved;

	const FVector Down = DownFor(this);
	const FVector Direction = Delta.SafeNormal();
	if (IsAcrossStair(Hit.Normal, Down | Direction))
	{
		ClimbStair(Down, Direction, Delta * (1.f - Hit.Time), Hit);
		return Moved;
	}

	FVector Slide = Along(Delta, Hit.Normal) * (1.f - Hit.Time);
	if ((Delta | Slide) >= 0)
	{
		const FVector FirstWall = Hit.Normal;
		Push(this, Slide, Hit);
		if (Hit.Time < 1.f)
		{
			WallBrushed(Hit.Normal, Hit.Actor);
			TwoWallAdjust(Direction, Slide, Hit.Normal, FirstWall, Hit.Time);
			Push(this, Slide, Hit);
		}
	}
	return Moved;
	unguard;
}

UBOOL AActor::IsAcrossStair(const FVector& Normal, FLOAT Downwards)
{
	return Abs(Normal.Z) < 0.2f && Downwards < 0.5f && Downwards > -0.2f;
}

/*-----------------------------------------------------------------------------
	Stairs.
-----------------------------------------------------------------------------*/

// Lifts the actor by the height of a stair, moves it on and puts it down again. Used also for what cannot be climbed:
// then the actor slides along it.
void AActor::ClimbStair(const FVector& Down, const FVector& Direction, FVector Delta, FCheckResult& Hit)
{
	guard(AActor::ClimbStair);
	const FVector StepDown = Down * UCONST_MAXSTEPHEIGHT;

	const UBOOL IsPawn = IsAPawn();
	if (Abs(Hit.Normal.Z) < StairNormalZ || (IsPawn && IsFloor(Hit.Normal)))
	{
		Push(this, -1 * StepDown, Hit);
		Push(this, Delta, Hit);
	}
	else if (!IsPawn || Physics != PHYS_Walking)
		Push(this, Delta + FVector(0, 0, Delta.Size() * Hit.Normal.Z), Hit);

	if (Hit.Time < 1.f)
	{
		if (PushesAway(Hit, Direction))
		{
			if (Physics == PHYS_Falling)
				return;
		}
		else if (Abs(Hit.Normal.Z) < StairNormalZ && Hit.Time * Delta.SizeSquared() > 144.f)
		{
			// It got ahead: this may be the next stair.
			Push(this, StepDown, Hit);
			ClimbStair(Down, Direction, Delta * (1 - Hit.Time), Hit);
			return;
		}
		WallHit(Hit.Normal, Hit.Actor);
		if (Physics == PHYS_Falling)
			return;

		// Slide along it as if it were vertical.
		Hit.Normal.Z = 0;
		Hit.Normal = Hit.Normal.SafeNormal();
		const FVector FirstWall = Hit.Normal;
		FVector Slide = Along(Delta, Hit.Normal) * (1.f - Hit.Time);
		if ((Slide | Delta) >= 0)
		{
			Push(this, Slide, Hit);
			if (Hit.Time < 1.f)
			{
				WallHit(Hit.Normal, Hit.Actor);
				if (Physics == PHYS_Falling)
					return;
				TwoWallAdjust(Direction, Slide, Hit.Normal, FirstWall, Hit.Time);
				Push(this, Slide, Hit);
			}
		}
	}
	Push(this, StepDown, Hit);
	unguard;
}

UBOOL AActor::PushesAway(const FCheckResult& Hit, const FVector& Direction)
{
	return 0;
}

// Players push some decorations in front of them. That costs speed.
UBOOL APawn::PushesAway(const FCheckResult& Hit, const FVector& Direction)
{
	ADecoration* const Decoration = IsHumanControlled() ? Cast<ADecoration>(Hit.Actor) : NULL;
	if (!Decoration || !Decoration->bPushable || (Hit.Normal | Direction) >= -0.9)
		return 0;
	bNoVelocityUpdate = 1;
	Velocity *= Mass / (Mass + Decoration->Mass);
	WallHit(Hit.Normal, Decoration);
	return 1;
}

/*-----------------------------------------------------------------------------
	News for the scripts.
-----------------------------------------------------------------------------*/

void AActor::WallBrushed(const FVector& Normal, AActor* Wall)
{
	eventHitWall(Normal, Wall);
}

void APawn::WallBrushed(const FVector& Normal, AActor* Wall)
{
	FVector Reported = Normal;
	if (Controller)
	{
		if (Physics == PHYS_Walking)
			Reported.Z = 0;
		if (Controller->eventNotifyHitWall(Reported, Wall))
			return;
	}
	eventHitWall(Reported, Wall);
}

void AActor::WallHit(const FVector& Normal, AActor* Wall)
{
	if (Wall && !Wall->IsAPawn())
		eventHitWall(Normal, Wall);
}

void APawn::WallHit(const FVector& Normal, AActor* Wall)
{
	if (!Wall || Wall->IsAPawn())
		return;

	FVector Reported = Normal;
	if (Controller && !bDirectHitWall)
	{
		if (Controller->bHitWallAccel && Acceleration.IsZero())
			return;
		FVector Direction = (Controller->Destination - Location).SafeNormal();
		if (Physics == PHYS_Walking)
		{
			Reported.Z = Direction.Z = 0;
			Reported = Reported.SafeNormal();
			Direction = Direction.SafeNormal();
		}

		// Only a wall that is in the way counts, and the controller is asked first.
		if ((Direction | Reported) > Controller->MinHitWall || Controller->eventNotifyHitWall(Reported, Wall))
			return;
		if (Physics != PHYS_Falling)
		{
			FCheckResult Hit(1.f);
			Push(this, FVector(0, 0, -1.f * UCONST_MAXSTEPHEIGHT), Hit);
			if (Controller)
				Controller->AdjustFromWall(Reported, Wall);
		}
	}
	eventHitWall(Reported, Wall);
}
