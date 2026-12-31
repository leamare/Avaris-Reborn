// What vertex and skeletal meshes have in common: triangles, materials, scale, and fewer details far away.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#pragma once

// 2: skeletal meshes have separate models for each distance. 3: a flat picture for far away. 4: subdivision. 5: streams for the graphics card.
#define LODMESH_VERSION 5

// =====================================================================================================================
//  Drawing
// =====================================================================================================================

struct FAnimMeshVertex
{
	FVector	Position;
	FVector	Normal;
	FLOAT	U, V;

	friend FArchive& operator<<(FArchive& Ar, FAnimMeshVertex& V)		{ return Ar << V.Position << V.Normal << V.U << V.V; }
};

class ENGINE_API FAnimMeshVertexStream : public FVertexStream
{
public:
	TArray<FAnimMeshVertex>	Vertices;
	INT						Revision = 0;

	INT GetRevision() override											{ return Revision; }
	INT GetStride() override											{ return sizeof(FAnimMeshVertex); }
	INT GetSize() override												{ return Vertices.Num() * sizeof(FAnimMeshVertex); }
	INT GetComponents(FVertexComponent* Components) override;
	void GetStreamData(void* Dest) override								{ appMemcpy(Dest, &Vertices(0), GetSize()); }
	void GetRawStreamData(void** Dest, INT FirstVertex) override		{ *Dest = &Vertices(FirstVertex); }

	friend FArchive& operator<<(FArchive& Ar, FAnimMeshVertexStream& S)	{ return Ar << S.Vertices << S.Revision; }
};

// The triangles with one material.
struct FLODMeshSection
{
	_WORD	MaterialIndex;
	_WORD	FirstIndex;
	_WORD	MinIndex, MaxIndex;		// The vertices they use.
	_WORD	TotalVerts;
	_WORD	MaxInfluences;			// How many bones move one vertex at most.
	_WORD	ShaderIndex;
	_WORD	FirstFace, TotalFaces;

	friend FArchive& operator<<(FArchive& Ar, FLODMeshSection& S)
	{
		return Ar << S.MaterialIndex << S.FirstIndex << S.MinIndex << S.MaxIndex << S.TotalVerts << S.MaxInfluences
			<< S.ShaderIndex << S.FirstFace << S.TotalFaces;
	}
};

struct FMeshLODChunk
{
	FLOAT					LODFactor;
	FRawIndexBuffer			IndexBuffer;
	TArray<FLODMeshSection>	Sections;

	friend FArchive& operator<<(FArchive& Ar, FMeshLODChunk& C)			{ return Ar << C.LODFactor << C.IndexBuffer << C.Sections; }
};

// =====================================================================================================================
//  What a mesh consists of
// =====================================================================================================================

// A vertex in 32 bits.
struct FMeshVert
{
	INT X:11, Y:11, Z:10;

	FMeshVert() {}
	FMeshVert(const FVector& V) : X((INT)V.X), Y((INT)V.Y), Z((INT)V.Z)	{}
	FVector Vector() const												{ return FVector(X, Y, Z); }

	friend FArchive& operator<<(FArchive& Ar, FMeshVert& V)				{ return Ar << *(DWORD*)&V; }
};

// A direction in 30 bits. 512 is the middle.
struct FMeshNorm
{
	DWORD X:10, Y:10, Z:10;

	FMeshNorm() {}
	FMeshNorm(const FVector& N) : X((DWORD)N.X), Y((DWORD)N.Y), Z((DWORD)N.Z)	{}
	FMeshNorm(INT InX, INT InY, INT InZ) : X(InX), Y(InY), Z(InZ)		{}
	FVector Vector() const												{ return FVector((INT)X - 512, (INT)Y - 512, (INT)Z - 512); }

	friend FArchive& operator<<(FArchive& Ar, FMeshNorm& N)				{ return Ar << *(DWORD*)&N; }
};

struct FMeshByteUV
{
	BYTE U, V;

	friend FArchive& operator<<(FArchive& Ar, FMeshByteUV& C)			{ return Ar << C.U << C.V; }
};

struct FMeshUV
{
	FLOAT U, V;

	friend FArchive& operator<<(FArchive& Ar, FMeshUV& C)				{ return Ar << C.U << C.V; }
};

// A triangle as importers read it.
struct FMeshTri
{
	_WORD	iVertex[3];
	FMeshUV	Tex[3];
	DWORD	PolyFlags;
	INT		MaterialIndex;
};

// A corner: a vertex with a place on the texture.
struct FMeshWedge
{
	_WORD	iVertex;
	FMeshUV	TexUV;

	friend FArchive& operator<<(FArchive& Ar, FMeshWedge& W)			{ return Ar << W.iVertex << W.TexUV; }
};

struct FMeshFace
{
	_WORD	iWedge[3];
	_WORD	MeshMaterialIndex;

	friend FArchive& operator<<(FArchive& Ar, FMeshFace& F)				{ return Ar << F.iWedge[0] << F.iWedge[1] << F.iWedge[2] << F.MeshMaterialIndex; }
};

struct FMeshMaterial
{
	DWORD	PolyFlags;
	INT		MaterialIndex;		// In the materials of the mesh.

	friend FArchive& operator<<(FArchive& Ar, FMeshMaterial& M)			{ return Ar << M.PolyFlags << M.MaterialIndex; }
};

// How an importer shall reduce a mesh.
struct FLODProcessInfo
{
	UBOOL	LevelOfDetail;
	UBOOL	NoUVData;
	UBOOL	ApplySmoothingGroups;
	INT		SampleFrame;
	INT		MinVerts;
	INT		Style;
	INT		Specify;
	FLOAT	MaterialBias;
	FLOAT	MaterialMinVerts;
};

// A flat picture instead of a mesh that is far away.
struct FImpostorProps
{
	UMaterial*	Material;
	FVector		Scale3D;
	FRotator	RelativeRotation;
	FVector		RelativeLocation;
	FColor		ImpColor;
	INT			ImpSpaceMode, ImpDrawMode, ImpLightMode;

	friend FArchive& operator<<(FArchive& Ar, FImpostorProps& P)
	{
		return Ar << P.Material << P.RelativeLocation << P.RelativeRotation << P.Scale3D << P.ImpColor
			<< P.ImpSpaceMode << P.ImpDrawMode << P.ImpLightMode;
	}
};

// =====================================================================================================================
//  Classes
// =====================================================================================================================

class ENGINE_API ULodMesh : public UMesh
{
	DECLARE_CLASS(ULodMesh, UMesh, CLASS_SafeReplace, Engine)
public:
	INT						InternalVersion;

	INT						ModelVerts;
	TArray<FMeshVert>		Verts;
	TArray<UMaterial*>		Materials;
	FVector					Scale, Origin;
	FRotator				RotOrigin;

	// A mesh loses vertices from the last one on, each corner says which one takes its place.
	TArray<_WORD>			FaceLevel;			// With how many vertices a triangle is still there.
	TArray<FMeshFace>		Faces;
	TArray<_WORD>			CollapseWedgeThus;
	TArray<FMeshWedge>		Wedges;
	TArray<FMeshMaterial>	MeshMaterials;
	FLOAT					MeshScaleMax;
	FLOAT					LODStrength;
	INT						LODMinVerts;
	FLOAT					LODMorph;
	FLOAT					LODZDisplace;
	FLOAT					LODHysteresis;

	UBOOL					bImpostorPresent;
	FImpostorProps			ImpostorProps;
	FLOAT					SkinTesselationFactor;
	DWORD					AuthenticationKey;

	ULodMesh() {}
	void Serialize(FArchive& Ar) override;
	UClass* MeshGetInstanceClass() override;

	// The material of the actor, or that of the mesh.
	UMaterial* GetSkin(AActor* Owner, INT Index);

	// Bytes in memory.
	virtual INT MemFootprint(UBOOL bOnlyDrawn = 0)						{ return 0; }
};

class ENGINE_API ULodMeshInstance : public UMeshInstance
{
	DECLARE_CLASS(ULodMeshInstance, UMeshInstance, CLASS_Transient, Engine)
public:
	ULodMesh*	OurMesh;
	AActor*		OurActor;
	INT			StatusFlags;
	QWORD		LastGTicks;				// The tick for which the bones were computed last.
	FLOAT		LastAnimFrame;

	// Switches of the animation browser.
	UBOOL		bForceWireframe;
	UBOOL		bForceBackfaceCulling;
	UBOOL		bForceRawOffset;

	ULodMeshInstance() {}
	AActor* GetActor() override											{ return OurActor; }
	void SetActor(AActor* Actor) override								{ OurActor = Actor; }
	UMesh* GetMesh() override											{ return OurMesh; }
	void SetMesh(UMesh* Mesh) override									{ OurMesh = (ULodMesh*)Mesh; }
	INT GetStatus() override											{ return StatusFlags; }
	void SetStatus(INT Flags) override									{ StatusFlags = Flags; }
	UMaterial* GetMaterial(INT Index, AActor* Owner) override;

	// The vertices as they are now in the world, for conversions.
	virtual void GetMeshVerts(AActor* Owner, FVector* Result, INT Size, INT& NumVertices)	{}
	virtual FMeshAnimSeq* GetAnimSeq(FName Name)						{ return NULL; }
};
