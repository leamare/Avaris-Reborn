// Points, lines and boxes against static meshes.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "Engine.h"

UBOOL UStaticMesh::UseCylinderCollision(const AActor* Owner)
{
	return Owner->bUseCylinderCollision;
}

FBox UStaticMesh::GetCollisionBoundingBox(const AActor* Owner) const
{
	guard(UStaticMesh::GetCollisionBoundingBox);
	if (CollisionStaticMesh && CollisionStaticMesh != this)
		return CollisionStaticMesh->GetCollisionBoundingBox(Owner);
	if (Owner->bUseCylinderCollision)
		return UPrimitive::GetCollisionBoundingBox(Owner);
	FBox Box = BoundingBox.TransformBy(Owner->LocalToWorld());
	if (CollisionModel)
		Box += CollisionModel->GetCollisionBoundingBox(Owner);
	return Box;
	unguard;
}

static FVector NormalInWorld(const FTriangleTrace& Trace, AActor* Owner)
{
	const FMatrix ToWorld = Owner->LocalToWorld();
	const FVector Normal = ToWorld.TransposeAdjoint().TransformNormal(Trace.Normal).SafeNormal();
	return ToWorld.Determinant() < 0.f ? -Normal : Normal;		// A mirrored mesh is inside out.
}

// The way of a box through a mesh can be blocked by another mesh that is made for it, by a few simple solids, or by its triangles.
UBOOL UStaticMesh::LineCheck(FCheckResult& Result, AActor* Owner, AActor* Source, const FVector& End, const FVector& Start,
	const FVector& Extent, DWORD ExtraNodeFlags, DWORD TraceFlags)
{
	guard(UStaticMesh::LineCheck);
	const UBOOL bThin = Extent.IsZero();
	const UBOOL bAsBox = !bThin || (TraceFlags & TRACE_IgnoreExtent);
	if (bAsBox && CollisionStaticMesh && CollisionStaticMesh != this)
		return CollisionStaticMesh->LineCheck(Result, Owner, Source, End, Start, Extent, ExtraNodeFlags, TraceFlags);

	FUNC_CLOCK(CollCyc, GStats.DWORDStats(GEngineStats.STATS_StaticMesh_CollisionCycles));
	if (Owner->bUseCylinderCollision)
		return UPrimitive::LineCheck(Result, Owner, Source, End, Start, Extent, ExtraNodeFlags, TraceFlags);
	if (bAsBox && CollisionModel && UseSimpleBoxCollision && !(TraceFlags & TRACE_ShadowCast))
		return CollisionModel->LineCheck(Result, Owner, Source, End, Start, Extent, ExtraNodeFlags, TraceFlags);

	Result.Time = 1.f;
	const FMatrix ToMesh = Owner->WorldToLocal();
	FVector From = Start;
	FTriangleTrace Trace(ToMesh, From, End, Extent);
	UBOOL bHit = bThin ? CollisionTree.TraceLine(Trace, VertexStream.Vertices) : CollisionTree.TraceBox(Trace, VertexStream.Vertices);
	if (!bHit && Trace.bStartsInside)
	{
		// Rounding can put a box that only touches a triangle inside of it. From a little farther away it hits.
		From = Start - (End - Start).SafeNormal() * 5.f;
		Trace = FTriangleTrace(ToMesh, From, End, Extent);
		bHit = CollisionTree.TraceBox(Trace, VertexStream.Vertices);
	}
	if (!bHit)
		return 1;
	const FVector Way = End - From;
	Result.Time = FStopBefore(Trace.Time, Way.Size());
	Result.Location = From + Way * Result.Time;
	Result.Normal = NormalInWorld(Trace, Owner);
	Result.Material = GetSkin(Owner, Trace.MaterialIndex);
	Result.Actor = Owner;
	Result.Primitive = this;
	return 0;
	unguard;
}

UBOOL UStaticMesh::PointCheck(FCheckResult& Result, AActor* Owner, const FVector& Location, const FVector& Extent, DWORD ExtraNodeFlags)
{
	guard(UStaticMesh::PointCheck);
	FUNC_CLOCK(PC, GStats.DWORDStats(GEngineStats.STATS_StaticMesh_CollisionCycles));
	if (CollisionStaticMesh && CollisionStaticMesh != this && !Extent.IsZero())
		return CollisionStaticMesh->PointCheck(Result, Owner, Location, Extent, ExtraNodeFlags);
	if (Owner->bUseCylinderCollision)
		return UPrimitive::PointCheck(Result, Owner, Location, Extent, ExtraNodeFlags);
	if (CollisionModel && UseSimpleBoxCollision)
		return CollisionModel->PointCheck(Result, Owner, Location, Extent, ExtraNodeFlags);

	FTriangleTrace Trace(Owner->WorldToLocal(), Location, Location, Extent);
	if (Extent.IsZero() || !CollisionTree.TouchesBox(Trace, VertexStream.Vertices))
		return 1;
	Result.Location = Owner->LocalToWorld().TransformFVector(Trace.Start + Trace.Normal * Trace.Time);
	Result.Normal = NormalInWorld(Trace, Owner);
	Result.Material = GetSkin(Owner, Trace.MaterialIndex);
	Result.Actor = Owner;
	Result.Primitive = this;
	return 0;
	unguard;
}
