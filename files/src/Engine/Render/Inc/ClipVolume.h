// Volumes between planes: what a view can see, what an antiportal hides.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#ifndef AVARIS_CLIPVOLUME_H
#define AVARIS_CLIPVOLUME_H

// Where something is. Both if it is cut.
enum EClippingFlag
{
	CF_Inside	= 1,
	CF_Outside	= 2
};

// The planes look outwards.
class ENGINE_API FConvexVolume
{
public:
	enum { MAX_VOLUME_PLANES = 32 };

	FPlane		BoundingPlanes[MAX_VOLUME_PLANES];
	INT			NumPlanes;

	FConvexVolume() : NumPlanes(0) {}

	// These return EClippingFlag.
	BYTE SphereCheck(const FSphere& Sphere) const;
	BYTE BoxCheck(const FVector& Origin, const FVector& Extent) const;

	// What is left of the polygon inside, without vertices if nothing is.
	FPoly ClipPolygon(FPoly Polygon) const;
};

// The volume of an antiportal as the editor makes it.
struct FConvexVolumeFace
{
	FPlane			Plane;
	TArray<FVector>	Vertices;

	friend FArchive& operator<<(FArchive& Ar, FConvexVolumeFace& Face)
	{
		return Ar << Face.Plane << Face.Vertices;
	}
};

struct FConvexVolumeEdge
{
	// The two faces that share it, and where it begins in each.
	INT		Faces[2];
	INT		Vertices[2];

	friend FArchive& operator<<(FArchive& Ar, FConvexVolumeEdge& Edge)
	{
		return Ar << Edge.Faces[0] << Edge.Faces[1] << Edge.Vertices[0] << Edge.Vertices[1];
	}
};

class ENGINE_API UConvexVolume : public UPrimitive
{
	DECLARE_CLASS(UConvexVolume,UPrimitive,0,Engine)

	TArray<FConvexVolumeFace>	Faces;
	TArray<FConvexVolumeEdge>	Edges;
	FBox						BoundingBox;

	UConvexVolume() {}

	virtual void Serialize(FArchive& Ar);
	virtual FBox GetRenderBoundingBox(const AActor* Owner)		{ return BoundingBox; }
};

#endif
