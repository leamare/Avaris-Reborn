// Meshes that do not bend: buildings, plants, weapons lying around.
//
// OpenUT2k4 by GloriousEggroll and contributors (https://github.com/GloriousEggroll/OpenUT2k4, MIT License)
// was used as closest reference implementation.
#pragma once

// 11: tree of the triangles that can be hit. 12, 13: size and place of the packed vertices. 14: lines of meshes in strips.
#define STATICMESH_VERSION 14

struct ENGINE_API FStaticMeshVertex
{
	FVector	Position;
	FVector	Normal;

	friend FArchive& operator<<(FArchive& Ar, FStaticMeshVertex& V)		{ return Ar << V.Position << V.Normal; }
};

struct ENGINE_API FStaticMeshUV
{
	FLOAT	U, V;

	friend FArchive& operator<<(FArchive& Ar, FStaticMeshUV& C)			{ return Ar << C.U << C.V; }
};

class ENGINE_API FStaticMeshVertexStream : public FVertexStream
{
public:
	TArray<FStaticMeshVertex>	Vertices;
	INT							Revision = 0;

	INT GetRevision() override												{ return Revision; }
	INT GetStride() override												{ return sizeof(FStaticMeshVertex); }
	INT GetSize() override													{ return Vertices.Num() * sizeof(FStaticMeshVertex); }
	INT GetComponents(FVertexComponent* Components) override;
	void GetStreamData(void* Dest) override									{ appMemcpy(Dest, &Vertices(0), GetSize()); }
	void GetRawStreamData(void** Dest, INT FirstVertex) override			{ *Dest = &Vertices(FirstVertex); }

	friend ENGINE_API FArchive& operator<<(FArchive& Ar, FStaticMeshVertexStream& S);
};

class ENGINE_API FStaticMeshColorStream : public FRawColorStream
{
public:
	INT GetComponents(FVertexComponent* Components) override;
};

class ENGINE_API FStaticMeshUVStream : public FVertexStream
{
public:
	TArray<FStaticMeshUV>		UVs;
	INT							CoordinateIndex = 0;		// Which set of the mesh this is.
	INT							Revision = 0;

	INT GetRevision() override												{ return Revision; }
	INT GetStride() override												{ return sizeof(FStaticMeshUV); }
	INT GetSize() override													{ return UVs.Num() * sizeof(FStaticMeshUV); }
	INT GetComponents(FVertexComponent* Components) override;
	void GetStreamData(void* Dest) override									{ appMemcpy(Dest, &UVs(0), GetSize()); }
	void GetRawStreamData(void** Dest, INT FirstVertex) override			{ *Dest = &UVs(FirstVertex); }

	friend ENGINE_API FArchive& operator<<(FArchive& Ar, FStaticMeshUVStream& S);
};

// The triangles with one material.
class ENGINE_API FStaticMeshSection
{
public:
	UBOOL	IsStrip = 0;
	_WORD	FirstIndex = 0;
	_WORD	MinVertexIndex = INDEX_NONE, MaxVertexIndex = INDEX_NONE;
	_WORD	NumTriangles = 0;
	_WORD	NumPrimitives = 0;			// To draw. A strip has some without an area.

	friend FArchive& operator<<(FArchive& Ar, FStaticMeshSection& S)
	{
		return Ar << S.IsStrip << S.FirstIndex << S.MinVertexIndex << S.MaxVertexIndex << S.NumTriangles << S.NumPrimitives;
	}
};

// What a mesh is built from.
struct ENGINE_API FStaticMeshTriangle
{
	enum { MaxUVs = 8 };

	FVector			Vertices[3];
	FStaticMeshUV	UVs[3][MaxUVs];
	FColor			Colors[3];
	INT				MaterialIndex;
	DWORD			SmoothingMask;		// Triangles with a common bit look like one round surface.
	INT				NumUVs;

	// Only for importers.
	UMaterial*		LegacyMaterial;
	DWORD			LegacyPolyFlags;

	friend ENGINE_API FArchive& operator<<(FArchive& Ar, FStaticMeshTriangle& T);
};

class ENGINE_API FStaticMeshMaterial
{
public:
	UMaterial*	Material;
	UBOOL		EnableCollision;
	UBOOL		BuiltWithCollision;		// What it was when the mesh was built.

	FStaticMeshMaterial(UMaterial* InMaterial) : Material(InMaterial), EnableCollision(1), BuiltWithCollision(1) {}

	friend FArchive& operator<<(FArchive& Ar, FStaticMeshMaterial& M)
	{
		return Ar << M.Material << AR_INDEX(M.EnableCollision) << AR_INDEX(M.BuiltWithCollision);
	}
};

#include "TriangleTree.h"

class ENGINE_API UStaticMesh : public UPrimitive
{
	DECLARE_CLASS(UStaticMesh, UPrimitive, CLASS_SafeReplace | CLASS_CollapseCategories | CLASS_AutoPrecache, Engine)
public:
	// To draw. All streams have the same vertices.
	TArray<FStaticMeshSection>	Sections;
	FStaticMeshVertexStream		VertexStream;
	FStaticMeshColorStream		ColorStream, AlphaStream;
	TArray<FStaticMeshUVStream>	UVStreams;
	FRawIndexBuffer				IndexBuffer, WireframeIndexBuffer;
	TArray<FStaticMeshMaterial>	Materials;

	// To collide with.
	UModel*						CollisionModel;			// a few simple solids
	UStaticMesh*				CollisionStaticMesh;	// another mesh, for all that has a size
	FTriangleTree				CollisionTree;

	// The packed vertices of the disc go from -1 to 1.
	FVector						CompressionScale, CompressionInvScale, CompressionOffset;

	// Settings of the artist.
	UBOOL						UseSimpleLineCollision;
	UBOOL						UseSimpleBoxCollision;
	UBOOL						UseSimpleKarmaCollision;
	UBOOL						UseVertexColor;
	UBOOL						UseTriStrips, BuiltAsStrips;
	UBOOL						bCacheOptimize, bBuiltForCache;

	TLazyArray<FStaticMeshTriangle>	RawTriangles;		// They stay in the file until somebody needs them.
	INT							InternalVersion;
	DWORD						AuthenticationKey;

	UStaticMesh() {}

	void StaticConstructor();
	void PostEditChange() override;
	void Serialize(FArchive& Ar) override;
	void PostLoad() override;
	void Rename(const TCHAR* NewName = NULL, UObject* NewOuter = NULL) override;

	FBox GetRenderBoundingBox(const AActor*) override						{ return BoundingBox; }
	FSphere GetRenderBoundingSphere(const AActor*) override					{ return BoundingSphere; }
	FBox GetCollisionBoundingBox(const AActor* Owner) const override;
	UBOOL UseCylinderCollision(const AActor* Owner) override;
	FVector GetEncroachExtent(AActor* Owner) override						{ return GetCollisionBoundingBox(Owner).GetExtent(); }
	FVector GetEncroachCenter(AActor* Owner) override						{ return GetCollisionBoundingBox(Owner).GetCenter(); }
	UBOOL PointCheck(FCheckResult& Result, AActor* Owner, const FVector& Location, const FVector& Extent, DWORD ExtraNodeFlags) override;
	UBOOL LineCheck(FCheckResult& Result, AActor* Owner, AActor* Source, const FVector& End, const FVector& Start,
		const FVector& Extent, DWORD ExtraNodeFlags, DWORD TraceFlags) override;

	// Finds out which lights reach the vertices of an actor with this mesh.
	void Illuminate(AActor* Owner, UBOOL ChangedOnly) override;

	// Makes everything else from the triangles and the materials.
	void Build();

	// The material of the actor, or that of the mesh.
	UMaterial* GetSkin(AActor* Owner, INT Index);

private:
	void ReadDisc();
	void MakeTriangles();
	void MakeLines(const TArray<_WORD>& Corners);
	void MeasurePacking();
};

// A light that can reach an actor.
class FStaticMeshLightInfo
{
public:
	AActor*			LightActor;
	TArray<BYTE>	VisibilityBits;		// One for each vertex.
	UBOOL			Applied;			// Whether it is in the colors.

	FStaticMeshLightInfo() {}
	FStaticMeshLightInfo(AActor* Light) : LightActor(Light), Applied(0) {}

	friend FArchive& operator<<(FArchive& Ar, FStaticMeshLightInfo& L)	{ return Ar << L.LightActor << L.VisibilityBits << L.Applied; }
};

// The light on the mesh of one actor.
class ENGINE_API UStaticMeshInstance : public UObject
{
	DECLARE_CLASS(UStaticMeshInstance, UObject, 0, Engine)
public:
	TArray<FStaticMeshLightInfo>	Lights;
	FRawColorStream					ColorStream;

	UStaticMeshInstance() {}
	void Serialize(FArchive& Ar) override;
};
