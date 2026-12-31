// Models in packages, in the form of the PC and in that of the disc.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "Engine.h"

namespace
{

// Only while the editor builds a tree.
const BYTE BuildFlags = NF_IsNew | NF_IsFront | NF_IsBack;

// The disc keeps many numbers in words, also some that are written as a compact index.
void SerializeWord(FArchive& Ar, INT& Value)
{
	SWORD Word = Value;
	Ar << Word;
	Value = Word;
}

void SerializeIndex(FArchive& Ar, INT& Value, UBOOL bWord = 0)
{
	Ar << AR_INDEX(Value);
	if (bWord && Ar.IsLoading())
		Value = (SWORD)Value;
}

UBOOL IsFromDisc(FArchive& Ar)
{
	return Ar.LicenseeVer() == XBOX_PACKAGE_FORMAT;
}

template <class T> void Skip(FArchive& Ar)
{
	T Unused;
	Ar << Unused;
}

struct FOldLightMap
{
	friend FArchive& operator<<(FArchive& Ar, FOldLightMap& Map)
	{
		INT Index;
		BYTE Bits;
		const UBOOL bWithMatrices = Ar.Ver() >= 92;
		Ar << Index;
		if (bWithMatrices)
		{
			Ar << Index;
			Skip<FMatrix>(Ar);
			Skip<FMatrix>(Ar);
			Ar << Bits << Bits;
		}
		else
			Skip<FVector>(Ar);
		for (INT Vector = 0; Vector < 3 && Ar.Ver() >= 96; ++Vector)
			Skip<FVector>(Ar);
		for (INT Size = 0; Size < (bWithMatrices ? 4 : 2); ++Size)
			Ar << AR_INDEX(Index);
		for (INT Number = 0; Number < 3 && !bWithMatrices; ++Number)
			Ar << Index;
		return Ar;
	}
};

// Light of packages that are older than the light maps of today. It has to be calculated again.
void SkipOldLightMaps(FArchive& Ar)
{
	if (Ar.Ver() >= 105)
		return;
	Skip<TArray<FOldLightMap>>(Ar);
	if (Ar.Ver() < 92)
		Skip<TArray<BYTE>>(Ar);
	else
		Skip<TArray<FLightBitmap>>(Ar);
}

void SkipOldVertices(FArchive& Ar)
{
	if (Ar.Ver() >= 93)
		Skip<TArray<FBspVertexStream>>(Ar);
	else if (Ar.Ver() == 92)
		Skip<FBspVertexStream>(Ar);
}

}

FArchive& operator<<(FArchive& Ar, FZoneProperties& Zone)
{
	guard(FZoneProperties<<);
	Ar << *(UObject**)&Zone.ZoneActor;
	if (Ar.Ver() < 141)			// Which zones it is connected to and sees, and when it was drawn.
	{
		Skip<QWORD>(Ar);
		Skip<QWORD>(Ar);
		Skip<FLOAT>(Ar);
	}
	return Ar;
	unguard;
}

ENGINE_API FArchive& operator<<(FArchive& Ar, FLeaf& Leaf)
{
	guard(FLeaf<<);
	INT Zone = Leaf.iZone, Permeating = Leaf.iPermeating, Volumetric;
	Ar << AR_INDEX(Zone) << AR_INDEX(Permeating);
	Leaf = FLeaf(Zone, Permeating);
	if (Ar.Ver() < 144 && Ar.IsLoading())
		Ar << AR_INDEX(Volumetric);
	if (Ar.Ver() < 134)
		Skip<QWORD>(Ar);
	return Ar;
	unguard;
}

ENGINE_API FArchive& operator<<(FArchive& Ar, FBspSurf& Surf)
{
	guard(FBspSurf<<);

	const UBOOL Disc = IsFromDisc(Ar);
	Ar << Surf.Material << Surf.PolyFlags;
	for (INT* Index : {&Surf.pBase, &Surf.vNormal, &Surf.vTextureU, &Surf.vTextureV, &Surf.iBrushPoly})
		SerializeIndex(Ar, *Index, Disc);
	return Ar << Surf.Actor << Surf.Plane << Surf.LightMapScale;

	unguard;
}

ENGINE_API FArchive& operator<<(FArchive& Ar, FPoly& Poly)
{
	guard(FPoly<<);

	Ar << AR_INDEX(Poly.NumVertices);
	Ar << Poly.Base << Poly.Normal << Poly.TextureU << Poly.TextureV;
	for (INT Index = 0; Index < Poly.NumVertices; ++Index)
		Ar << Poly.Vertex[Index];
	Ar << Poly.PolyFlags << Poly.Actor << Poly.Material << Poly.ItemName;
	Ar << AR_INDEX(Poly.iLink) << AR_INDEX(Poly.iBrushPoly);
	return Ar << Poly.LightMapScale;

	unguard;
}

ENGINE_API FArchive& operator<<(FArchive& Ar, FBspNode& Node)
{
	guard(FBspNode<<);

	const UBOOL Disc = IsFromDisc(Ar);
	Ar << Node.Plane << Node.ZoneMask << Node.NodeFlags;
	SerializeIndex(Ar, Node.iVertPool);

	SerializeIndex(Ar, Node.iSurf);
	if (Disc)
		Node.iSurf = (_WORD)Node.iSurf;
	SerializeIndex(Ar, Node.iBack, Disc);
	SerializeIndex(Ar, Node.iFront, Disc);
	SerializeIndex(Ar, Node.iPlane, Disc);
	SerializeIndex(Ar, Node.iCollisionBound);
	SerializeIndex(Ar, Node.iRenderBound, Disc);

	Ar << Node.ExclusiveSphereBound;
	if (!Disc && Ar.Ver() < 134)
		Skip<FPlane>(Ar);
	Ar << Node.iZone[0] << Node.iZone[1] << Node.NumVertices;

	if (Disc)
	{
		SerializeWord(Ar, Node.iLeaf[0]);
		SerializeWord(Ar, Node.iLeaf[1]);
		SerializeWord(Ar, Node.iSection);
		SerializeWord(Ar, Node.iFirstVertex);
		SerializeWord(Ar, Node.iLightMap);
		Node.iSection = (_WORD)Node.iSection;			// These two go up to 65535.
		Node.iFirstVertex = (_WORD)Node.iFirstVertex;
	}
	else
	{
		Ar << Node.iLeaf[0] << Node.iLeaf[1] << Node.iSection << Node.iFirstVertex << Node.iLightMap;
		if (!Ar.IsSaving() && !Ar.IsLoading())
			Ar << Node.Projectors;
	}

	if (Ar.IsLoading())
		Node.NodeFlags &= ~BuildFlags;
	return Ar;

	unguard;
}

void UModel::Serialize(FArchive& Ar)
{
	guard(UModel::Serialize);

	Super::Serialize(Ar);
	Ar << Vectors << Points << Nodes << Surfs << Verts << NumSharedSides << NumZones;
	for (INT Zone = 0; Zone < NumZones; ++Zone)
		Ar << Zones[Zone];
	Ar << Polys;
	if (Polys && !Ar.IsTrans())
		Ar.Preload(Polys);

	SkipOldLightMaps(Ar);
	Ar << Bounds << LeafHulls << Leaves << Lights << RootOutside << Linked;
	if (Ar.Ver() < 105)
		SkipOldVertices(Ar);
	else
	{
		Ar << Sections;
		if (IsXboxPackage(Ar))
			for (INT Section = 0; Section < Sections.Num(); ++Section)
				if (Sections(Section).Vertices.bInXPR)
					LoadXboxItems(this, *FString::Printf(TEXT("%s_vs_%d"), GetName(), Section), Sections(Section).Vertices.Vertices);

		if (Ar.Ver() < 107)
			Skip<TArray<UTexture*>>(Ar);
		Ar << LightMaps;
		if (Ar.Ver() < 107 && Ar.IsLoading())
			LightMaps.Empty();

		if (Ar.Ver() >= 110)
			Ar << LightMapTextures;
		else if (Ar.Ver() >= 107)
			Skip<INT>(Ar);
	}

	if (!Ar.IsLoading() && !Ar.IsSaving())
		Ar << bInvalidLightsRemoved;

	unguard;
}

void UModel::PostLoad()
{
	guard(UModel::PostLoad);

	for (INT Index = 0; Index < Nodes.Num(); ++Index)
		Surfs(Nodes(Index).iSurf).Nodes.AddItem(Index);
	bInvalidLightsRemoved = 0;
	Super::PostLoad();

	unguard;
}
