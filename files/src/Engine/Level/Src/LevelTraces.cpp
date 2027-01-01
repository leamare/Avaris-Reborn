// Lines and boxes against everything in the level: BSP geometry, terrain, actors.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"

// Calls Visit(Zone, Terrain) until it returns false. Zones without settings of their own share those of the level.
template <class T> static UBOOL ForEachTerrain(ULevel* Level, T Visit)
{
	UBOOL bLevelInfoDone = 0;
	for (INT Index = 0; Index < FBspNode::MAX_ZONES; ++Index)
	{
		AZoneInfo* const Zone = Level->GetZoneActor(Index);
		if (!Zone || !Zone->bTerrainZone)
			continue;
		if (Zone == Level->GetLevelInfo())
		{
			if (bLevelInfoDone)
				continue;
			bLevelInfoDone = 1;
		}
		for (INT Terrain = 0; Terrain < Zone->Terrains.Num(); ++Terrain)
			if (!Visit(Zone, Zone->Terrains(Terrain)))
				return 0;
	}
	return 1;
}

// Terrain counts only in its own zone.
static UBOOL IsInZone(ULevel* Level, const FVector& Location, const AZoneInfo* Zone)
{
	return Level->Model->PointRegion(Level->GetLevelInfo(), Location).Zone == Zone;
}

/*-----------------------------------------------------------------------------
	Boxes.
-----------------------------------------------------------------------------*/

// True if a box is partly in the BSP geometry, the terrain, or an actor that belongs to the geometry.
UBOOL ULevel::EncroachingWorldGeometry(FCheckResult& Hit, const FVector& Location, const FVector& Extent, DWORD ExtraNodeFlags, ALevelInfo* Level)
{
	guard(ULevel::EncroachingWorldGeometry);
	FMemMark Mark(GMem);
	const FCheckResult* const First = MultiPointCheck(GMem, Location, Extent, ExtraNodeFlags, Level, 1, 1, 1);
	if (First)
		Hit = *First;
	Mark.Pop();
	return First != NULL;
	unguard;
}

// A list of everything that a box touches. bSingleResult: one of them is enough.
FCheckResult* ULevel::MultiPointCheck(FMemStack& Mem, const FVector& Location, const FVector& Extent, DWORD ExtraNodeFlags, ALevelInfo* Level, UBOOL bActors, UBOOL bOnlyWorldGeometry, UBOOL bSingleResult)
{
	guard(ULevel::MultiPointCheck);
	FUNC_CLOCK(MPCyc, GStats.DWORDStats(GEngineStats.STATS_Game_MPCheckCycles));
	if (bShowPointChecks && GTempLineBatcher)
		GTempLineBatcher->AddBox(FBox(Location - Extent, Location + Extent), FColor(0, 128, 255));

	FCheckResult* Result = NULL;
	const auto Add = [&](const FCheckResult& Hit, AActor* Actor)
	{
		FCheckResult* const Added = new(Mem) FCheckResult(Hit);
		Added->Actor = Actor;
		Added->GetNext() = Result;
		Result = Added;
	};

	if (Level)
	{
		FCheckResult Hit(1.f);
		if (!Level->GetLevel()->Model->PointCheck(Hit, NULL, Location, Extent, 0))
			Add(Hit, Level);
		if (Result && bSingleResult)
			return Result;
	}
	ForEachTerrain(this, [&](AZoneInfo* Zone, ATerrainInfo* Terrain)
	{
		FCheckResult Hit(1.f);
		if (!Terrain->PointCheck(Hit, Location, Extent) && IsInZone(this, Hit.Location, Zone))
			Add(Hit, Terrain);
		return !(Result && bSingleResult);
	});
	if ((Result && bSingleResult) || !bActors || !Hash)
		return Result;

	FCheckResult* const Actors = Hash->ActorPointCheck(Mem, Location, Extent, bOnlyWorldGeometry ? TRACE_World : TRACE_AllColliding, ExtraNodeFlags, bSingleResult);
	if (!Actors)
		return Result;
	FCheckResult* Last = Actors;
	while (Last->GetNext())
		Last = Last->GetNext();
	Last->GetNext() = Result;
	return Actors;
	unguard;
}

/*-----------------------------------------------------------------------------
	Lines.
-----------------------------------------------------------------------------*/

// The nearest thing that a line or a moving box hits. Returns 1 if the way is free.
UBOOL ULevel::SingleLineCheck(FCheckResult& Hit, AActor* SourceActor, const FVector& End, const FVector& Start, DWORD TraceFlags, FVector Extent)
{
	guard(ULevel::SingleLineCheck);
	FMemMark Mark(GMem);
	const FCheckResult* Found = MultiLineCheck(GMem, End, Start, Extent, TraceFlags & TRACE_Level ? GetLevelInfo() : NULL, TraceFlags | TRACE_SingleResult, SourceActor);

	// The sky throws no shadow.
	if (TraceFlags & TRACE_ShadowCast)
		while (Found && Found->Actor == GetLevelInfo() && Found->Item != INDEX_NONE && Model->Surfs(Model->Nodes(Found->Item).iSurf).PolyFlags & PF_FakeBackdrop)
			Found = (const FCheckResult*)Found->Next;

	if (Found)
		Hit = *Found;
	else
	{
		Hit.Time = 1.f;
		Hit.Actor = NULL;
	}
	Mark.Pop();
	return !Found;
	unguard;
}

static void DrawHitAxes(const FCheckResult& Hit)
{
	const FLOAT Length = 100.f;
	const FVector Normal = Hit.Normal.SafeNormal();
	const FVector Right = Normal ^ GMath.UnitCoords.ZAxis;
	const FVector Up = Right ^ Normal;
	GTempLineBatcher->AddLine(Hit.Location, Hit.Location + Normal * Length, FColor(128, 0, 0));
	GTempLineBatcher->AddLine(Hit.Location, Hit.Location + Right * Length, FColor(0, 128, 0));
	GTempLineBatcher->AddLine(Hit.Location, Hit.Location + Up * Length, FColor(0, 0, 128));
}

// A list of all things that a line or a moving box hits, the nearest first.
FCheckResult* ULevel::MultiLineCheck(FMemStack& Mem, const FVector& End, const FVector& Start, const FVector& Extent, ALevelInfo* LevelInfo, DWORD TraceFlags, AActor* SourceActor)
{
	guard(ULevel::MultiLineCheck);
	FUNC_CLOCK(MLCyc, GStats.DWORDStats(GEngineStats.STATS_Game_MLCheckCycles));
	enum { MaxHits = 64 };
	FCheckResult Hits[MaxHits];
	INT NumHits = 0;
	if (GetFlags() & RF_Unreachable)
		return NULL;

	if (GTempLineBatcher && bShowLineChecks && Extent.IsZero())
		GTempLineBatcher->AddLine(Start, End, FColor(0, 255, 128));
	else if (GTempLineBatcher && bShowExtentLineChecks && !Extent.IsZero())
	{
		GTempLineBatcher->AddLine(Start, End, FColor(0, 255, 255));
		GTempLineBatcher->AddBox(FBox(End - Extent, End + Extent), FColor(0, 255, 255));
	}

	// The search ends a little behind the nearest wall. Times are parts of the whole line.
	FVector NearEnd = End;
	FLOAT Part = 1.f;
	const auto AddWall = [&](AActor* Actor, FLOAT Behind)
	{
		FCheckResult& Hit = Hits[NumHits++];
		Hit.Actor = Actor;
		Hit.Time *= Part;
		const FLOAT Way = (Hit.Location - Start).Size();
		Part = ::Min(1.f, Hit.Time * (Way + Behind) / (Way + 0.0001f));
		NearEnd = Start + (End - Start) * Part;
	};
	const auto IsEnough = [&] { return NumHits > 0 && (TraceFlags & TRACE_StopAtFirstHit); };

	if ((TraceFlags & TRACE_Level) && LevelInfo && !LevelInfo->GetLevel()->Model->LineCheck(Hits[0], NULL, NULL, NearEnd, Start, Extent, 0, TraceFlags))
		AddWall(LevelInfo, 5.f);
	if ((TraceFlags & TRACE_Level) && !IsEnough())
		ForEachTerrain(this, [&](AZoneInfo* Zone, ATerrainInfo* Terrain)
		{
			if (!Terrain->LineCheck(Hits[NumHits], NearEnd, Start, Extent, TraceFlags, 0) && IsInZone(this, Hits[NumHits].Location, Zone))
				AddWall(Terrain, 20.f);
			return NumHits < MaxHits;
		});

	if (bShowLineChecks && GTempLineBatcher)
		for (INT Index = 0; Index < NumHits; ++Index)
			DrawHitAxes(Hits[Index]);

	if ((TraceFlags & TRACE_Hash) && Hash && !IsEnough())
		for (const FCheckResult* Link = Hash->ActorLineCheck(Mem, NearEnd, Start, Extent, TraceFlags, 0, SourceActor); Link && NumHits < MaxHits; Link = (const FCheckResult*)Link->Next)
		{
			Hits[NumHits] = *Link;
			Hits[NumHits++].Time *= Part;
		}
	if (!NumHits)
		return NULL;

	// Few hits, mostly in order already. Equal ones keep their order.
	for (INT Index = 1; Index < NumHits; ++Index)
	{
		const FCheckResult Hit = Hits[Index];
		INT Place = Index;
		for (; Place > 0 && Hits[Place - 1].Time > Hit.Time; --Place)
			Hits[Place] = Hits[Place - 1];
		Hits[Place] = Hit;
	}
	FCheckResult* const Result = new(Mem, NumHits) FCheckResult;
	for (INT Index = 0; Index < NumHits; ++Index)
	{
		Result[Index] = Hits[Index];
		Result[Index].Next = Index + 1 < NumHits ? &Result[Index + 1] : NULL;
	}
	return Result;
	unguard;
}
