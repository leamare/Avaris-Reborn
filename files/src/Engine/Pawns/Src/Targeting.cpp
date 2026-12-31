// Whom a player or bot aims at.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"
#include "NativeBinding.h"
#include "Controllers.h"

/*-----------------------------------------------------------------------------
	Angles.
-----------------------------------------------------------------------------*/

static UBOOL HaveOppositeSigns(FLOAT A, FLOAT B)
{
	return (A > 0.f && B < 0.f) || (A < 0.f && B > 0.f);
}

// How far the direction is off the target to the side and in height: 1 if it points at the cylinder, less the further it
// points past it. Returns the squared distance to the part of the target that was used.
FLOAT AController::GetDotToTarget(const AActor* Target, const FVector& Start, FVector Direction, FLOAT& SideDot, FLOAT& HeightDot)
{
	guard(AController::GetDotToTarget);
	FVector ToCenter = Target->Location - Start;
	ToCenter.Normalize();
	Direction.Normalize();
	const FCoords TargetAxes = GMath.UnitCoords / ToCenter.Rotation(), ViewAxes = GMath.UnitCoords / Direction.Rotation();

	// The edge of the cylinder on the side to which the direction points.
	const FVector Aside = TargetAxes.YAxis * ((Direction | TargetAxes.YAxis) < 0 ? -1 : 1) * Target->CollisionRadius;
	const FVector Above = TargetAxes.ZAxis * ((Direction | TargetAxes.ZAxis) < 0 ? -1 : 1) * Target->CollisionHeight;
	FVector ToEdge = Target->Location + Aside + Above - Start;
	ToEdge.Normalize();

	FVector Used = Target->Location;
	if (HaveOppositeSigns(ViewAxes.YAxis | ToCenter, ViewAxes.YAxis | ToEdge) && HaveOppositeSigns(ViewAxes.ZAxis | ToCenter, ViewAxes.ZAxis | ToEdge))
		SideDot = HeightDot = 1.f;		// Between the center and the edge.
	else
	{
		FLOAT EdgeSideDot, EdgeHeightDot;
		ToCenter.Dot2D(Direction, SideDot, HeightDot);
		ToEdge.Dot2D(Direction, EdgeSideDot, EdgeHeightDot);
		if (EdgeSideDot > SideDot)
		{
			SideDot = EdgeSideDot;
			Used += Aside;
		}
		if (EdgeHeightDot > HeightDot)
		{
			HeightDot = EdgeHeightDot;
			Used += Above;
		}
	}
	return (Used - Start).SizeSquared();
	unguard;
}

/*-----------------------------------------------------------------------------
	Candidates.
-----------------------------------------------------------------------------*/

// Can the pawn be a target of this controller?
UBOOL AController::IsRival(const APawn* Other, const APlayerReplicationInfo* Info, UBOOL bTeamGame) const
{
	return Other && Other != Pawn && Other->Health > 0 && Other->bProjTarget
		&& (!PlayerReplicationInfo || !Info || !bTeamGame || PlayerReplicationInfo->Team != Info->Team);
}

UBOOL AController::SeesTarget(const AActor* Target, FLOAT EyeHeight)
{
	return Pawns::IsFree(this, Pawn->Location + FVector(0, 0, Pawn->EyeHeight), Target->Location + FVector(0, 0, EyeHeight));
}

// The target closest to the direction. BestSide and BestHeight hold the limits before the call.
AActor* AController::GetTargetByDot(FLOAT& BestSide, FLOAT& BestHeight, FLOAT& BestDist, FVector ViewDir, FVector Start, FLOAT MaxRange, Script::Optional<UClass*> ExtraClass)
{
	guard(AController::GetTargetByDot);
	if (!Pawn)
		return NULL;
	const UBOOL bTeamGame = Level->GRI && Level->GRI->bTeamGame;
	const TTransArray<AActor*>& Actors = GetLevel()->Actors;

	TArray<AActor*> Candidates;
	if (Level->NetMode == NM_Client)
	{
		// Clients do not know the controllers of others.
		for (INT Index = 0; Index < Actors.Num(); ++Index)
		{
			APawn* const Other = Actors(Index) && Actors(Index)->IsAPawn() ? (APawn*)Actors(Index) : NULL;
			if (Other && IsRival(Other, Other->PlayerReplicationInfo, bTeamGame))
				Candidates.AddItem(Other);
		}
	}
	else
	{
		for (AController* Other = Level->ControllerList; Other; Other = Other->nextController)
			if (Other != this && IsRival(Other->Pawn, Other->PlayerReplicationInfo, bTeamGame))
				Candidates.AddItem(Other->Pawn);
	}
	if (UClass* const Extra = ExtraClass.Or(NULL))
		for (INT Index = 0; Index < Actors.Num(); ++Index)
			if (Actors(Index) && !Actors(Index)->bDeleteMe && Actors(Index)->IsA(Extra))
				Candidates.AddItem(Actors(Index));

	const FLOAT LeastSide = Max(0.f, BestSide), LeastHeight = Max(0.f, BestHeight);
	AActor* Best = NULL;
	FLOAT BestSum = 0.f;
	for (INT Index = 0; Index < Candidates.Num(); ++Index)
	{
		FLOAT Side, Height;
		const FLOAT DistanceSq = GetDotToTarget(Candidates(Index), Start, ViewDir, Side, Height);
		if (Side < LeastSide || Height < LeastHeight || DistanceSq > MaxRange * MaxRange || Side + Height <= BestSum || !SeesTarget(Candidates(Index)))
			continue;
		Best = Candidates(Index);
		BestSide = Side;
		BestHeight = Height;
		BestDist = appSqrt(DistanceSq);
		BestSum = Side + Height;
	}
	return Best;
	unguard;
}
SCRIPT_BODY(AController, GetTargetByDot)

// The target to lock on: near ones count more, and those with the flag. BestSide holds the limit before the call.
APawn* AController::AquireTarget(FLOAT& BestSide, FLOAT& BestHeight, FLOAT& BestDist, FVector ViewDir, FVector Start, FLOAT MaxRange)
{
	guard(AController::AquireTarget);
	const UBOOL bTeamGame = Level->GRI && Level->GRI->bTeamGame;
	const FLOAT Least = BestSide, RangeSq = MaxRange * MaxRange;
	APawn* Best = NULL;
	FLOAT BestSum = 0.f;
	for (APawn* Other = Level->PawnList; Pawn && Other; Other = Other->NextPawn)
	{
		if (!IsRival(Other, Other->PlayerReplicationInfo, bTeamGame))
			continue;
		FLOAT Side, Height;
		const FLOAT DistanceSq = GetDotToTarget(Other, Start, ViewDir, Side, Height);
		if (DistanceSq >= RangeSq || Side <= Least)
			continue;
		const FLOAT ForDistance = appPow((RangeSq - DistanceSq) / RangeSq, TargetDistExp) * TargetDistWeight;
		const FLOAT ForAngle = appPow(Side, TargetDotPExp) * TargetDotPWeight;
		FLOAT Sum = ForDistance + ForAngle;
		if (Other->PlayerReplicationInfo && Other->PlayerReplicationInfo->bHasFlag)
			Sum += FlagLockMetric;
		if (Sum <= BestSum || (!SeesTarget(Other) && !SeesTarget(Other, Other->EyeHeight)))
			continue;
		Best = Other;
		BestSide = BestHeight = Side;
		BestDist = DistanceSq;		// The scripts expect the square.
		BestSum = Sum;
	}
	return Best;
	unguard;
}
SCRIPT_BODY(AController, AquireTarget)

// Helps with the aim of a shot. BestAim holds the limit for the cosine before the call.
APawn* AController::PickTarget(FLOAT& BestAim, FLOAT& BestDist, FVector FireDir, FVector Start, FLOAT MaxRange)
{
	guard(AController::PickTarget);
	if (!Pawn)
		return NULL;
	// As long as there is no target the height does not have to be right.
	const FLOAT LeastWithHeight = BestAim * 3.f - 2.f;
	FVector FlatDir(FireDir.X, FireDir.Y, 0.f);
	FlatDir.Normalize();
	const UBOOL bTeamGame = Level->Game && Level->Game->bTeamGame;
	const UBOOL bZooms = IsAPlayerController() && FovAngle != ((APlayerController*)this)->DefaultFOV;

	APawn* Best = NULL;
	for (AController* Other = Level->ControllerList; Other; Other = Other->nextController)
	{
		if (Other == this || !IsRival(Other->Pawn, Other->PlayerReplicationInfo, bTeamGame))
			continue;
		const FVector Way = Other->Pawn->Location - Start;
		if ((FireDir | Way) <= 0 || (Way.SizeSquared() >= MaxRange * MaxRange && !bZooms))
			continue;
		const FLOAT Distance = appSqrt(Way.SizeSquared()), Aim = (FireDir | Way) / Distance;
		const UBOOL bBetter = Aim > BestAim;
		if (!bBetter && (Best || (FlatDir | Way) / Distance <= BestAim || Aim <= LeastWithHeight))
			continue;
		if (!SeesTarget(Other->Pawn) && !SeesTarget(Other->Pawn, Other->Pawn->EyeHeight))
			continue;
		Best = Other->Pawn;
		BestDist = Distance;
		if (bBetter)
			BestAim = Aim;
	}
	return Best;
	unguard;
}
SCRIPT_BODY(AController, PickTarget)

// The same for things that are no pawns.
AActor* AController::PickAnyTarget(FLOAT& BestAim, FLOAT& BestDist, FVector FireDir, FVector Start)
{
	guard(AController::PickAnyTarget);
	const FLOAT MaxRange = 2000.f;
	AActor* Best = NULL;
	for (INT Index = 0; Index < GetLevel()->Actors.Num(); ++Index)
	{
		AActor* const Other = GetLevel()->Actors(Index);
		if (!Other || !Other->bProjTarget || Other->IsAPawn())
			continue;
		const FVector Way = Other->Location - Start;
		if ((FireDir | Way) <= 0 || Way.SizeSquared() >= MaxRange * MaxRange)
			continue;
		const FLOAT Distance = appSqrt(Way.SizeSquared()), Aim = (FireDir | Way) / Distance;
		if (Aim <= BestAim || !LineOfSightTo(Other))
			continue;
		Best = Other;
		BestAim = Aim;
		BestDist = Distance;
	}
	return Best;
	unguard;
}
SCRIPT_BODY(AController, PickAnyTarget)
