// Small steps that every kind of movement is made of.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#pragma once

namespace Movement
{

// A frame is divided into parts of at most this length, and into this many parts.
const FLOAT LongestStep = 0.05f;
const INT MaxSteps = 8;

// A side is steep enough to be climbed as a stair if its normal rises less than this.
const FLOAT StairNormalZ = 0.08f;

inline FLOAT NextStep(FLOAT TimeLeft)
{
	return TimeLeft > LongestStep ? Min(LongestStep, TimeLeft * 0.5f) : TimeLeft;
}

// Moves without turning. Hit keeps its old content if there was nothing to test.
inline UBOOL Push(AActor* Actor, const FVector& Delta, FCheckResult& Hit)
{
	return Actor->GetLevel()->MoveActor(Actor, Delta, Actor->Rotation, Hit);
}

inline void TurnTo(AActor* Actor, const FRotator& Rotation)
{
	FCheckResult Hit(1.f);
	Actor->GetLevel()->MoveActor(Actor, FVector(0,0,0), Rotation, Hit);
}

// True if the way is free.
inline UBOOL Trace(AActor* Actor, FCheckResult& Hit, const FVector& From, const FVector& To, DWORD Flags, const FVector& Extent = FVector(0,0,0))
{
	return Actor->GetLevel()->SingleLineCheck(Hit, Actor, To, From, Flags, Extent);
}

inline UBOOL IsFloor(const FVector& Normal)
{
	return Normal.Z >= UCONST_MINFLOORZ;
}

inline FVector DownFor(AActor* Actor)
{
	return FVector(0, 0, Actor->GetGravity().Z > 0 ? 1.f : -1.f);
}

// The part of a movement that goes along a wall.
inline FVector Along(const FVector& Delta, const FVector& Normal)
{
	return Delta - Normal * (Delta | Normal);
}

inline void LimitLength(FVector& Vector, FLOAT Longest)
{
	if (Vector.SizeSquared() > Longest * Longest)
	{
		Vector = Vector.SafeNormal();
		Vector *= Longest;
	}
}

// The height below which an actor counts as fallen out of its zone.
inline FLOAT KillHeight(const AActor* Actor, UBOOL MayBeSoft)
{
	const AZoneInfo* Zone = Actor->Region.Zone;
	return MayBeSoft && Zone->bSoftKillZ ? Zone->KillZ - 2500.f : Zone->KillZ;
}

inline UBOOL IsOutsideWorld(const AActor* Actor)
{
	return Actor->Region.ZoneNumber == 0 && !Actor->bIgnoreOutOfWorld;
}

}
