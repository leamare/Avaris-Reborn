// What the files about pawns and controllers have in common.
#pragma once

#include "Movement.h"
#include "Navigation.h"

// Numbers of the poll functions. The state frame of a controller holds the one that runs.
enum ELatentMove
{
	LATENT_MoveTo			= 501,
	LATENT_MoveToward		= 503,
	LATENT_FinishRotation	= 509,
	LATENT_WaitToSeeEnemy	= 511,
	LATENT_WaitForLanding	= 528,
};

// Searching for paths is not counted as time of the scripts that asked for it.
class FPathClock
{
	FScopedStat Stat;

public:
	FPathClock() : Stat((DWORD*)&GStats.DWORDStats(GEngineStats.STATS_Game_FindPathCycles))	{ GScriptCycles += appCycles(); }
	~FPathClock()																			{ GScriptCycles -= appCycles(); }
};

namespace Pawns
{

const DWORD SightFlags = TRACE_World | TRACE_StopAtFirstHit;

// True if nothing of the level is between the two points.
inline UBOOL IsFree(AActor* Asking, const FVector& From, const FVector& To, const FVector& Extent = FVector(0,0,0))
{
	FCheckResult Hit(1.f);
	return Movement::Trace(Asking, Hit, From, To, SightFlags, Extent);
}

// The same, but the way may end at the goal itself.
inline UBOOL IsFreeUpTo(AActor* Asking, const AActor* Goal, const FVector& From, const FVector& To)
{
	FCheckResult Hit(1.f);
	return Movement::Trace(Asking, Hit, From, To, SightFlags) || Hit.Actor == Goal;
}

inline FVector Eyes(const APawn* Pawn)
{
	return Pawn->Location + FVector(0, 0, Pawn->BaseEyeHeight);
}

}
