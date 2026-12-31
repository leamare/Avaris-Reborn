// Volumes between planes.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"

IMPLEMENT_CLASS(UConvexVolume);

namespace
{
	// Something reaches that far from its middle, which is at a distance from a plane. Returns 0 if it is all outside:
	// then no other plane matters.
	inline UBOOL Compare(FLOAT Distance, FLOAT Reach, BYTE& Flags)
	{
		if (Distance > -Reach)
			Flags |= CF_Outside;
		if (Distance > Reach)
			Flags &= ~CF_Inside;
		return Flags & CF_Inside;
	}
}

BYTE FConvexVolume::SphereCheck(const FSphere& Sphere) const
{
	BYTE Flags = CF_Inside;
	for (INT i = 0; i < NumPlanes; i++)
		if (!Compare(BoundingPlanes[i].PlaneDot(Sphere), Sphere.W, Flags))
			break;
	return Flags;
}

BYTE FConvexVolume::BoxCheck(const FVector& Origin, const FVector& Extent) const
{
	BYTE Flags = CF_Inside;
	for (INT i = 0; i < NumPlanes; i++)
		if (!Compare(BoundingPlanes[i].PlaneDot(Origin), FBoxPushOut(BoundingPlanes[i], Extent), Flags))
			break;
	return Flags;
}

FPoly FConvexVolume::ClipPolygon(FPoly Polygon) const
{
	for (INT i = 0; i < NumPlanes; i++)
		if (!Polygon.Split(-FVector(BoundingPlanes[i]), BoundingPlanes[i] * BoundingPlanes[i].W, 1))
		{
			Polygon.NumVertices = 0;
			break;
		}
	return Polygon;
}

void UConvexVolume::Serialize(FArchive& Ar)
{
	guard(UConvexVolume::Serialize);

	Super::Serialize(Ar);
	Ar << Faces << Edges << BoundingBox;

	unguard;
}
