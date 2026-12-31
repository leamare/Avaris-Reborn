// What a tree of the BSP consists of.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#pragma once

enum EBspNodeFlags
{
	NF_NotCsg			= 0x01,		// Does not part solid from empty, like the polygon of a pane of glass.
	NF_ShootThrough		= 0x02,
	NF_NotVisBlocking	= 0x04,		// A wall that cannot be seen.
	NF_BrightCorners	= 0x10,		// Only given to line checks: they may start inside of a wall.
	NF_IsNew			= 0x20,		// The rest is for the building of a tree.
	NF_IsFront			= 0x40,
	NF_IsBack			= 0x80,
};

// Where in the tree a point is.
struct ENGINE_API FPointRegion
{
	class AZoneInfo*	Zone;
	INT					iLeaf;
	BYTE				ZoneNumber;

	FPointRegion() {}
	FPointRegion(AZoneInfo* InZone, INT InLeaf = INDEX_NONE, BYTE InZoneNumber = 0) : Zone(InZone), iLeaf(InLeaf), ZoneNumber(InZoneNumber) {}
};

// A plane that divides a part of the level in two, and one polygon in it. More polygons of the same plane hang on iPlane.
// Without vertices it only divides. Of all pairs the first is the back, the second the front.
class FBspNode
{
public:
	enum { MAX_NODE_VERTICES = 16 };		// while the tree is built
	enum { MAX_ZONES = 64 };

	FPlane		Plane;
	QWORD		ZoneMask;					// Zones of this node and everything below.
	INT			iVertPool;					// The first of its vertices.
	INT			iSurf;
	union
	{
		struct { INT iBack, iFront; };
		INT		iChild[2];
	};
	INT			iPlane;
	FSphere		ExclusiveSphereBound;
	INT			iCollisionBound;			// Planes around the solid leaf below, in LeafHulls.
	INT			iRenderBound;
	BYTE		iZone[2];
	BYTE		NumVertices;
	BYTE		NodeFlags;
	INT			iLeaf[2];
	INT			iSection;					// Where its vertices are for drawing.
	INT			iFirstVertex;
	INT			iLightMap;
	TArray<struct FStaticProjectorInfo*> Projectors;

	UBOOL IsCsg(DWORD ExtraFlags = 0) const
	{
		return NumVertices > 0 && !(NodeFlags & (NF_IsNew | NF_NotCsg | ExtraFlags));
	}
	// Whether one side is outside of the walls, if that is so for the place of the node.
	UBOOL ChildOutside(INT Side, UBOOL Outside, DWORD ExtraFlags = 0) const
	{
		return IsCsg(ExtraFlags) ? Side != 0 : Outside;
	}
	ENGINE_API friend FArchive& operator<<(FArchive& Ar, FBspNode& Node);
};

class ENGINE_API FZoneProperties
{
public:
	AZoneInfo*	ZoneActor;

	friend FArchive& operator<<(FArchive& Ar, FZoneProperties& Zone);
};

// A convex room.
#pragma pack(push, 1)
class FLeaf
{
public:
	enum { INVALID_LIGHT = 0xff };			// Stands in the list for a light that is gone.

	INT			iZone;
	INT			iPermeating;				// The first of its lights in the list of the model.

	FLeaf() {}
	FLeaf(INT InZone, INT InPermeating) : iZone(InZone), iPermeating(InPermeating) {}
	ENGINE_API friend FArchive& operator<<(FArchive& Ar, FLeaf& Leaf);
};
#pragma pack(pop)

// A wall. The tree can cut it into several polygons.
class FBspSurf
{
public:
	UMaterial*	Material;
	DWORD		PolyFlags;
	INT			pBase;						// The point where the texture starts,
	INT			vNormal;
	INT			vTextureU;					// and the directions in which it goes on.
	INT			vTextureV;
	INT			iBrushPoly;					// Where it comes from:
	TArray<INT>	Nodes;
	ABrush*		Actor;						// this brush.
	FPlane		Plane;
	FLOAT		LightMapScale;				// How large a texel of light is.

	ENGINE_API friend FArchive& operator<<(FArchive& Ar, FBspSurf& Surf);
};

class FVert
{
public:
	INT			pVertex;
	INT			iSide;						// The same number for both sides of a shared edge, else INDEX_NONE.

	friend FArchive& operator<<(FArchive& Ar, FVert& Vert)
	{
		return Ar << AR_INDEX(Vert.pVertex) << AR_INDEX(Vert.iSide);
	}
};
