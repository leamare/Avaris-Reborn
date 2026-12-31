// Lines, boxes and points against a terrain.
//
// OpenUT2k4 by GloriousEggroll and contributors (https://github.com/GloriousEggroll/OpenUT2k4, MIT License)
// was used as closest reference implementation.
#include "Engine.h"

IMPLEMENT_CLASS(UTerrainPrimitive);

// A box on its way over the terrain. The nearest hit up to now is in Result.
struct FTerrainTrace
{
	FCheckResult&	Result;
	const FVector&	Start;
	const FVector&	End;
	const FVector&	Extent;
	FVector			Path;
	FVector			OneOverPath;
	UBOOL			bWantsMaterial;
	UBOOL			bInvisibleToo;
	INT				LastSector;			// The sector asked for last, and whether a line comes near it.
	UBOOL			bNearLastSector;
};

namespace
{

// How far the hit stays before the surface.
const FLOAT PullBack = 0.5f;

UBOOL IsInTriangle(const FVector& Point, const FVector& A, const FVector& B, const FVector& C, const FVector& Up, FLOAT Slack)
{
	return FPlane(A, (B - A) ^ Up).PlaneDot(Point) <= Slack
		&& FPlane(B, (C - B) ^ Up).PlaneDot(Point) <= Slack
		&& FPlane(C, (A - C) ^ Up).PlaneDot(Point) <= Slack;
}

}

void UTerrainPrimitive::Serialize(FArchive& Ar)
{
	guard(UTerrainPrimitive::Serialize);
	Super::Serialize(Ar);
	Ar << Info;
	unguard;
}

UBOOL UTerrainPrimitive::LineCheck(FCheckResult& Result, AActor* Owner, AActor* Source, const FVector& End, const FVector& Start,
	const FVector& Extent, DWORD ExtraNodeFlags, DWORD TraceFlags)
{
	guard(UTerrainPrimitive::LineCheck);
	return Info->LineCheck(Result, End, Start, Extent, TraceFlags, 0);
	unguard;
}

UBOOL UTerrainPrimitive::PointCheck(FCheckResult& Result, AActor* Owner, const FVector& Point, const FVector& Extent, DWORD ExtraNodeFlags)
{
	guard(UTerrainPrimitive::PointCheck);
	return Info->PointCheck(Result, Point, Extent, 0);
	unguard;
}

UBOOL ATerrainInfo::PointCheck(FCheckResult& Result, const FVector& Point, const FVector& Extent, UBOOL bInvisibleToo)
{
	guard(ATerrainInfo::PointCheck);
	const FVector Height(0, 0, Extent.Z);
	if (LineCheck(Result, Point - Height, Point + Height, FVector(Extent.X, Extent.Y, 0), 0, bInvisibleToo))
		return 1;
	Result.Location += Height;
	return 0;
	unguard;
}

// Follows the line over the picture of heights, column by column, or row by row if it stays in one column.
UBOOL ATerrainInfo::LineCheck(FCheckResult& Result, const FVector& End, const FVector& Start, const FVector& Extent, DWORD TraceFlags, UBOOL bInvisibleToo)
{
	guard(ATerrainInfo::LineCheck);
	if (!TerrainMap || bDeleteMe)
		return 1;
	FUNC_CLOCK(Collision, GStats.DWORDStats(GEngineStats.STATS_Terrain_CollisionCycles));
	CheckComputeDataOnLoad();

	const FVector From = WorldToHeightmap(Start), To = WorldToHeightmap(End);
	const FLOAT Width = Abs(Extent.TransformVectorBy(ToHeightmap).X);
	const FVector Longer = (To - From).SafeNormal() * Width;
	const FLOAT First[2] = {From.X - Longer.X, From.Y - Longer.Y}, Last[2] = {To.X + Longer.X, To.Y + Longer.Y};
	const INT MaxQuad[2] = {HeightmapX - 2, HeightmapY - 2};
	INT FirstQuad[2], LastQuad[2];
	for (INT Axis = 0; Axis < 2; ++Axis)
	{
		const INT A = appTrunc(First[Axis]), B = appTrunc(Last[Axis]);
		if ((A < 0 && B < 0) || (A > MaxQuad[Axis] && B > MaxQuad[Axis]))
			return 1;
		FirstQuad[Axis] = Clamp(A, 0, MaxQuad[Axis]);
		LastQuad[Axis] = Clamp(B, 0, MaxQuad[Axis]);
	}

	Result.Actor = NULL;
	const FVector Path = End - Start;
	FTerrainTrace Trace = {Result, Start, End, Extent, Path, FVector(1.f / Path.X, 1.f / Path.Y, 1.f / Path.Z), (TraceFlags & TRACE_Material) != 0, bInvisibleToo, -1, 0};

	const INT Along = FirstQuad[0] == LastQuad[0], Across = !Along;
	if (FirstQuad[Along] == LastQuad[Along])
		return !QuadLineCheck(FirstQuad[0], FirstQuad[1], Trace);

	const FLOAT Slope = (Last[Across] - First[Across]) / (Last[Along] - First[Along]);
	const FLOAT Base = Last[Across] - Slope * Last[Along];
	const INT Step = FirstQuad[Along] > LastQuad[Along] ? -1 : 1;
	INT Quad[2], HitAt = 0;
	UBOOL bHit = 0;
	for (Quad[Along] = FirstQuad[Along]; Quad[Along] != LastQuad[Along] + Step; Quad[Along] += Step)
	{
		const FLOAT A = Slope * Quad[Along] + Base, B = Slope * (Quad[Along] + 1) + Base;
		const INT LastAcross = Clamp(appTrunc(Max(A, B) + Width), 0, MaxQuad[Across]);
		for (Quad[Across] = Clamp(appTrunc(Min(A, B) - Width), 0, MaxQuad[Across]); Quad[Across] <= LastAcross; ++Quad[Across])
		{
			if (QuadLineCheck(Quad[0], Quad[1], Trace))
			{
				if (!bHit)
					HitAt = Quad[Along];
				bHit = 1;
			}
		}
		// A wide box can still touch something nearer in the next columns.
		if (bHit && Abs(HitAt - Quad[Along]) > Width)
			break;
	}
	return !bHit;
	unguard;
}

// Whether the quad is hit nearer than all before.
UBOOL ATerrainInfo::QuadLineCheck(INT X, INT Y, FTerrainTrace& Trace) const
{
	if (Trace.Extent.IsZero())
	{
		const INT Sector = GetSectorIndex(X, Y);
		if (Sector != Trace.LastSector)
		{
			Trace.LastSector = Sector;
			Trace.bNearLastSector = FLineBoxIntersection(Sectors(Sector)->BoundingBox, Trace.Start, Trace.End, Trace.Path, Trace.OneOverPath);
		}
		if (!Trace.bNearLastSector)
			return 0;
	}
	if (!Trace.bInvisibleToo && !GetQuadVisibilityBitmap(X, Y))
		return 0;

	// The surface comes nearer by the height of the box.
	FCheckResult& Result = Trace.Result;
	const FLOAT Side = Inverted ? -1.f : 1.f;
	FVector Corners[4];
	GetCorners(X, Y, Corners);
	for (INT Corner = 0; Corner < 4; ++Corner)
		Corners[Corner].Z += Side * Trace.Extent.Z;

	UBOOL bHit = 0;
	for (INT Triangle = 0; Triangle < 2; ++Triangle)
	{
		const BYTE* Corner = TerrainQuad::Upward[GetEdgeTurnBitmap(X, Y)][Triangle];
		const FVector &A = Corners[Corner[0]], &B = Corners[Corner[1]], &C = Corners[Corner[2]];
		const FVector Up = ((B - A) ^ (C - A)).SafeNormal(), Normal = Up * Side;
		if ((Normal | Trace.Path) >= -0.0001f)
			continue;

		const FVector Point = FLinePlaneIntersection(Trace.End, Trace.Start, FPlane(Corners[Triangle ? 2 : 0], Normal));
		const FLOAT Time = ((Point - Trace.Start) | Trace.Path) / (Trace.Path | Trace.Path);
		if (!(Time >= 0.f && Time <= 1.f) || !IsInTriangle(Point, A, B, C, Up, Trace.Extent.X))
			continue;
		if (Result.Actor && (Point - Trace.Start).SizeSquared() >= (Result.Location - Trace.Start).SizeSquared())
			continue;

		Result.Time = Clamp(Time - PullBack / Trace.Path.Size(), 0.f, 1.f);
		Result.Location = Trace.Start + Trace.Path * Result.Time;
		Result.Normal = Owner ? Normal.TransformVectorBy(Owner->ToWorld()) : Normal;
		Result.Material = Trace.bWantsMaterial ? GetQuadDomMaterialBitmap(X, Y) : NULL;
		Result.Actor = const_cast<ATerrainInfo*>(this);
		bHit = 1;
	}
	return bHit;
}
