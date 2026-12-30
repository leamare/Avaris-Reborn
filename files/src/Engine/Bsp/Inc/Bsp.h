// The BSP: the walls of a level cut into convex pieces by a tree of planes. Brushes are models as well.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#ifndef AVARIS_BSP_H
#define AVARIS_BSP_H

#include "LightMaps.h"

struct ENGINE_API FBspVertex
{
	FVector	Position;
	FVector	Normal;
	FLOAT	U, V;		// in the material
	FLOAT	U2, V2;		// in the light map texture

	friend FArchive& operator<<(FArchive& Ar, FBspVertex& V)
	{
		return Ar << V.Position << V.U << V.V << V.U2 << V.V2 << V.Normal;
	}
};

class ENGINE_API FBspVertexStream : public FVertexStream
{
public:
	TArray<FBspVertex>	Vertices;
	INT					Revision = 0;

	virtual INT GetSize()									{ return Vertices.Num() * sizeof(FBspVertex); }
	virtual INT GetStride()									{ return sizeof(FBspVertex); }
	virtual INT GetComponents(FVertexComponent* Components)
	{
		Components[0] = FVertexComponent(CT_Float3, FVF_Position);
		Components[1] = FVertexComponent(CT_Float3, FVF_Normal);
		Components[2] = FVertexComponent(CT_Float2, FVF_TexCoord0);
		Components[3] = FVertexComponent(CT_Float2, FVF_TexCoord1);
		return 4;
	}
	virtual void GetStreamData(void* Dest)					{ appMemcpy(Dest, Vertices.GetData(), GetSize()); }
	virtual void GetRawStreamData(void** Dest, INT First)	{ *Dest = &Vertices(First); }
	virtual INT GetRevision()								{ return Revision; }

	friend FArchive& operator<<(FArchive& Ar, FBspVertexStream& S)
	{
		if (IsXboxPackage(Ar))
			S.bInXPR = SerializeXboxItems(Ar, S.Vertices);
		else
			Ar << S.Vertices;
		return Ar << S.Revision;
	}
};

// The pieces of the walls that can be drawn together.
class ENGINE_API FBspSection
{
public:
	FBspVertexStream	Vertices;
	INT					NumNodes = 0;
	UMaterial*			Material = NULL;
	DWORD				PolyFlags = 0;
	INT					iLightMapTexture = INDEX_NONE;

	friend FArchive& operator<<(FArchive& Ar, FBspSection& S)
	{
		Ar << S.Vertices << S.Material << S.NumNodes << S.PolyFlags << S.iLightMapTexture;
		if (Ar.Ver() < 107 && Ar.IsLoading())
			S.iLightMapTexture = INDEX_NONE;
		return Ar;
	}
};

enum { MAX_NODES = 65536 };
enum { MAX_POINTS = 128000 };

class ENGINE_API UModel : public UPrimitive
{
	DECLARE_CLASS(UModel, UPrimitive, 0, Engine)

	UPolys*						Polys;				// what a brush was drawn as, before it was cut
	TTransArray<FBspNode>		Nodes;
	TTransArray<FVert>			Verts;
	TTransArray<FVector>		Vectors;
	TTransArray<FVector>		Points;
	TTransArray<FBspSurf>		Surfs;
	TArray<FBox>				Bounds;
	TArray<INT>					LeafHulls;
	TArray<FLeaf>				Leaves;
	TArray<AActor*>				Lights;				// lists that end with NULL, one for each leaf that has lights

	TArray<FBspSection>			Sections;
	TArray<FLightMapTexture>	LightMapTextures;
	TArray<FLightMap>			LightMaps;
	TArray<_WORD>				DynamicLightMaps;

	UBOOL						RootOutside;
	UBOOL						Linked;
	INT							MoverLink;
	INT							NumSharedSides;
	INT							NumZones;
	FZoneProperties				Zones[FBspNode::MAX_ZONES];

	UBOOL						bInvalidLightsRemoved;
	UBOOL						bSectionsChanged;	// Sections have to be built again, but still hold the only light.

	UModel();
	UModel(ABrush* Owner, UBOOL InRootOutside = 1);

	// UObject interface.
	virtual void Serialize(FArchive& Ar);
	virtual void PostLoad();
	virtual void Destroy();
	virtual void Rename(const TCHAR* InName = NULL, UObject* NewOuter = NULL);

	// UPrimitive interface.
	virtual UBOOL PointCheck(FCheckResult& Result, AActor* Owner, const FVector& Location, const FVector& Extent, DWORD ExtraNodeFlags);
	virtual UBOOL LineCheck(FCheckResult& Result, AActor* Owner, AActor* Source, const FVector& End, const FVector& Start,
		const FVector& Extent, DWORD ExtraNodeFlags, DWORD TraceFlags);
	virtual FBox GetCollisionBoundingBox(const AActor* Owner) const;
	virtual UBOOL UseCylinderCollision(const AActor* Owner);
	virtual FBox GetRenderBoundingBox(const AActor* Owner);
	virtual FVector GetEncroachExtent(AActor* Owner);
	virtual FVector GetEncroachCenter(AActor* Owner);
	// Finds out which texels the lights of the level reach.
	virtual void Illuminate(AActor* Owner, UBOOL ChangedOnly);

	// Contents.
	void EmptyModel(INT EmptySurfInfo, INT EmptyPolys);
	void ShrinkModel();
	void BuildBound();
	void Transform(ABrush* Owner);

	// For the undo of the editor.
	void Modify(UBOOL DoTransArrays = 0);
	void ModifySurf(INT Index, UBOOL UpdateMaster);
	void ModifyAllSurfs(UBOOL UpdateMaster);
	void ModifySelectedSurfs(UBOOL UpdateMaster);

	// Leaves.
	void BoxLeaves(TArray<INT>& Result, FBox Box);
	UBOOL PotentiallyVisible(INT iLeaf1, INT iLeaf2)		{ return 1; }
	UBOOL HasInvalidLeafLights();
	void RemoveInvalidLeafLights();

	// Drawing.
	void BuildRenderData();
	void ClearRenderData(URenderDevice* RenDev);
	void Render(class FDynamicActor* Owner, class FLevelSceneNode* SceneNode, class FRenderInterface* RI);
	void AttachProjector(INT iNode, FProjectorRenderInfo* RenderInfo, const FPlane* FrustumPlanes);

	// Light maps.
	void CompressLightmaps();
	// Maps of the Xbox disc have the finished light maps, but not what they were made from.
	UBOOL HasOnlyFinishedLight() const						{ return LightMapTextures.Num() && !LightMaps.Num(); }

	// Collision.
	typedef void (*PLANE_FILTER_CALLBACK)(UModel* Model, INT iNode, int Param);
	typedef void (*SPHERE_FILTER_CALLBACK)(UModel* Model, INT iNode, int IsBack, int Outside, int Param);
	BYTE FastLineCheck(const FVector& End, const FVector& Start);
	FPointRegion PointRegion(AZoneInfo* Zone, FVector Location) const;
	FLOAT FindNearestVertex(const FVector& SourcePoint, FVector& DestPoint, FLOAT MinRadius, INT& pVertex) const;
	void PrecomputeSphereFilter(const FPlane& Sphere);
	INT ConvexVolumeMultiCheck(FBox& Box, FPlane* Planes, INT NumPlanes, const FVector& Normal, TArray<INT>& Result);
};

#endif
