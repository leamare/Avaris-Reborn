// What can be seen of each zone.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "Engine.h"
#include "VisibleZones.h"

namespace
{

template <class TCheck> UBOOL IsSeen(const FVisibleZone& Zone, TCheck Check)
{
	for (const FConvexVolume* Opening : Zone.Openings)
		if (Check(*Opening) & CF_Inside)
		{
			for (const FConvexVolume* Blocker : Zone.Blockers)
				if (!(Check(*Blocker) & CF_Outside))
					return 0;
			return 1;
		}
	return 0;
}

// Adds a plane that has the point on its inner side. Returns 0 if there is no room. An edge that is seen as a point
// gives no plane, and needs none.
UBOOL AddPlane(FConvexVolume& Volume, const FPlane& Plane, const FVector& Inside)
{
	if (Plane.IsZero())
		return 1;
	if (Volume.NumPlanes == FConvexVolume::MAX_VOLUME_PLANES)
		return 0;
	Volume.BoundingPlanes[Volume.NumPlanes++] = Plane.PlaneDot(Inside) > 0.f ? Plane.Flip() : Plane;
	return 1;
}

}

UBOOL FVisibleZone::Visible(const FBox& Box)
{
	const FVector Center = Box.GetCenter(), Extent = Box.Max - Center;
	return IsSeen(*this, [&](const FConvexVolume& Volume) { return Volume.BoxCheck(Center, Extent); });
}

UBOOL FVisibleZone::Visible(const FSphere& Sphere)
{
	return IsSeen(*this, [&](const FConvexVolume& Volume) { return Volume.SphereCheck(Sphere); });
}

void FVisibleZone::AddBlocker(const FConvexVolume* Volume)
{
	if (!Volume)
		return;
	for (const FConvexVolume* Known : Blockers)
		if (Known == Volume)
			return;
	Blockers.Add(Volume);
}

FConvexVolume* VolumeBehind(const FVector& Eye, const FPoly& Shape)
{
	const FPlane Front(Shape.Vertex[0], Shape.Normal);
	const FLOAT Distance = Front.PlaneDot(Eye);
	if (Shape.NumVertices < 3 || Abs(Distance) < 1.f)
		return NULL;

	// The sides follow from the order of the corners. What is left of an opening may be so narrow that its middle is no
	// help.
	FConvexVolume* const Volume = new(GSceneMem) FConvexVolume;
	Volume->BoundingPlanes[Volume->NumPlanes++] = Distance > 0.f ? Front : Front.Flip();
	for (INT Index = 0; Index < Shape.NumVertices; ++Index)
	{
		const FPlane Side(Eye, Shape.Vertex[Index], Shape.Vertex[(Index + 1) % Shape.NumVertices]);
		if (!Side.IsZero())
			Volume->BoundingPlanes[Volume->NumPlanes++] = Distance > 0.f ? Side : Side.Flip();
	}
	return Volume;
}

FConvexVolume* VolumeBehind(const FVector& Eye, const UConvexVolume& Shape, const FMatrix& LocalToWorld)
{
	FVector Middle(0.f, 0.f, 0.f);
	INT NumVertices = 0;
	for (INT Face = 0; Face < Shape.Faces.Num(); ++Face)
		for (INT Index = 0; Index < Shape.Faces(Face).Vertices.Num(); ++Index, ++NumVertices)
			Middle += Shape.Faces(Face).Vertices(Index);
	if (!NumVertices)
		return NULL;
	Middle = LocalToWorld.TransformFVector(Middle / NumVertices);

	// The sides that look to the eye are the front of the volume, and their outline is where it goes on.
	FConvexVolume* const Volume = new(GSceneMem) FConvexVolume;
	UBOOL* const bFront = New<UBOOL>(GSceneMem, Shape.Faces.Num());
	for (INT Face = 0; Face < Shape.Faces.Num(); ++Face)
	{
		const FPlane Plane = Shape.Faces(Face).Plane.TransformBy(LocalToWorld);
		bFront[Face] = Plane.PlaneDot(Middle) * Plane.PlaneDot(Eye) < 0.f;
		if (bFront[Face] && !AddPlane(*Volume, Plane, Middle))
			return NULL;
	}
	if (!Volume->NumPlanes)
		return NULL;
	for (INT Index = 0; Index < Shape.Edges.Num(); ++Index)
	{
		const FConvexVolumeEdge& Edge = Shape.Edges(Index);
		if (bFront[Edge.Faces[0]] == bFront[Edge.Faces[1]])
			continue;
		const FVector A = LocalToWorld.TransformFVector(Shape.Faces(Edge.Faces[0]).Vertices(Edge.Vertices[0]));
		const FVector B = LocalToWorld.TransformFVector(Shape.Faces(Edge.Faces[1]).Vertices(Edge.Vertices[1]));
		if (!AddPlane(*Volume, FPlane(Eye, A, B), Middle))
			return NULL;
	}
	return Volume;
}
