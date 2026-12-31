// Meshes that are moved by the bones of a skeleton.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#pragma once

// So many bones fit into the graphics chip of the Xbox at once. The sections for it are cut accordingly.
#define GPUBONES_MAX 43

// Where the data of the disc keeps the vertices of a mesh.
#define SKELMESH_VS_PF TEXT("%s_vs_%d")
#define SKELMESH_PB_PF TEXT("%s_%d_%d_pb")

// =====================================================================================================================
//  Bones
// =====================================================================================================================

struct VJointPos
{
	FQuat	Orientation;
	FVector	Position;					// As the parent sees it.
	FLOAT	Length;
	FLOAT	XSize, YSize, ZSize;

	friend FArchive& operator<<(FArchive& Ar, VJointPos& J)
	{
		return Ar << J.Orientation << J.Position << J.Length << J.XSize << J.YSize << J.ZSize;
	}
};

struct FMeshBone
{
	FName		Name;
	DWORD		Flags;
	VJointPos	BonePos;				// In the pose of the mesh.
	INT			ParentIndex;			// Before the bone itself. 0 for the root.
	INT			NumChildren;
	INT			Depth;					// 0 for the root. Only while a mesh is made.

	friend FArchive& operator<<(FArchive& Ar, FMeshBone& B)			{ return Ar << B.Name << B.Flags << B.BonePos << B.NumChildren << B.ParentIndex; }
};

// Shots hit these instead of the cylinder of the actor.
struct FSkelBoneSphere
{
	FName		BoneName;
	FVector		Offset;
	FLOAT		Radius;

	friend FArchive& operator<<(FArchive& Ar, FSkelBoneSphere& S)	{ return Ar << S.BoneName << S.Offset << S.Radius; }
};

struct FSkelBoneBox
{
	FName		BoneName;
	FVector		Offset;
	FVector		Radii;

	friend FArchive& operator<<(FArchive& Ar, FSkelBoneBox& B)		{ return Ar << B.BoneName << B.Offset << B.Radii; }
};

// =====================================================================================================================
//  The skin as it was made
// =====================================================================================================================

struct FVertInfluence
{
	FLOAT		Weight;
	_WORD		VertIndex;
	_WORD		BoneIndex;

	friend FArchive& operator<<(FArchive& Ar, FVertInfluence& V)	{ return Ar << V.Weight << V.VertIndex << V.BoneIndex; }
};

struct VTriangle
{
	_WORD		WedgeIndex[3];
	BYTE		MatIndex;
	BYTE		AuxMatIndex;
	DWORD		SmoothingGroups;

	friend FArchive& operator<<(FArchive& Ar, VTriangle& T)
	{
		return Ar << T.WedgeIndex[0] << T.WedgeIndex[1] << T.WedgeIndex[2] << T.MatIndex << T.AuxMatIndex << T.SmoothingGroups;
	}
};

// Meshes of the first version: vertices ordered by how many bones move them.
struct VBoneInfluence
{
	_WORD		BoneWeight;
	_WORD		BoneIndex;

	friend FArchive& operator<<(FArchive& Ar, VBoneInfluence& V)	{ return Ar << V.BoneWeight << V.BoneIndex; }
};

struct VWeightIndex
{
	TArray<_WORD>	PointIndices;
	INT				WeightBase;

	friend FArchive& operator<<(FArchive& Ar, VWeightIndex& V)		{ return Ar << V.PointIndices << V.WeightBase; }
};

struct VertInfIndex
{
	_WORD		InfIndex[4];
	_WORD		BoneIndex[4];
};

// =====================================================================================================================
//  The skin for drawing
// =====================================================================================================================

struct FSkinPoint
{
	FVector		Point;
	FMeshNorm	Normal;					// Here 511 is the middle.

	friend FArchive& operator<<(FArchive& Ar, FSkinPoint& P)		{ return Ar << P.Point << P.Normal; }
};

struct FSkelMeshSection
{
	_WORD		MaterialIndex;
	_WORD		FirstIndex;
	_WORD		MinIndex, MaxIndex;
	_WORD		TotalVerts, TotalWedges;
	_WORD		MaxInfluences;			// Of a rigid section: its bone.
	_WORD		ShaderIndex;
	_WORD		FirstFace, TotalFaces;

	friend FArchive& operator<<(FArchive& Ar, FSkelMeshSection& S)
	{
		return Ar << S.MaterialIndex << S.FirstIndex << S.MinIndex << S.MaxIndex << S.TotalVerts << S.MaxInfluences
			<< S.ShaderIndex << S.FirstFace << S.TotalFaces;
	}
};

struct FSkinGPUVertex
{
	FVector		Position;
	FVector		Normal;
	FLOAT		U, V;
	FLOAT		Index[4];				// Three times the number of a bone in its chunk.
	FLOAT		Weight[4];

	friend ENGINE_API FArchive& operator<<(FArchive& Ar, FSkinGPUVertex& V);
};

// The bones of one section for the graphics chip.
struct FGPUBoneChunk
{
	_WORD			FirstBoneSlot;
	TArray<_WORD>	ChunkBoneIndices;	// Empty means all of them.

	friend FArchive& operator<<(FArchive& Ar, FGPUBoneChunk& C)		{ return Ar << C.FirstBoneSlot << C.ChunkBoneIndices; }
};

template <class T> class TSkinStream : public FVertexStream
{
public:
	INT			Revision;
	TArray<T>	Vertices;

	TSkinStream() : Revision(1), Reserved() {}

	INT GetRevision() override										{ return Revision; }
	INT GetStride() override										{ return sizeof(T); }
	INT GetSize() override											{ return Vertices.Num() * sizeof(T); }
	void GetStreamData(void* Dest) override							{ appMemcpy(Dest, Vertices.GetData(), GetSize()); }
	void GetRawStreamData(void** Dest, INT FirstVertex) override	{ *Dest = &Vertices(FirstVertex); }

protected:
	UBOOL		Reserved[2];			// Two switches of the package that no mesh uses.
};

// Vertices that one bone moves, so they stay as they are.
class ENGINE_API FSkinVertexStream : public TSkinStream<FAnimMeshVertex>
{
public:
	INT GetComponents(FVertexComponent* Components) override;

	friend FArchive& operator<<(FArchive& Ar, FSkinVertexStream& S)	{ return Ar << S.Revision << S.Reserved[0] << S.Reserved[1] << S.Vertices; }
};

class ENGINE_API FSkinGPUVertexStream : public TSkinStream<FSkinGPUVertex>
{
public:
	INT GetComponents(FVertexComponent* Components) override;

	friend ENGINE_API FArchive& operator<<(FArchive& Ar, FSkinGPUVertexStream& S);
};

// The mesh for one range of distances.
class ENGINE_API FStaticLODModel
{
public:
	// Vertices that several bones move, computed again for each frame. See SkeletalSkinning.cpp for the stream.
	TArray<DWORD>				SkinningStream;
	TArray<FSkinPoint>			SmoothVerts;
	INT							SmoothStreamWedges;		// How many vertices the stream gives.
	TArray<FSkelMeshSection>	SmoothSections;
	FRawIndexBuffer				SmoothIndexBuffer;

	// Vertices that go with one bone each.
	TArray<FSkelMeshSection>	RigidSections;
	FRawIndexBuffer				RigidIndexBuffer;
	FSkinVertexStream			RigidVertexStream;

	// The same for the graphics chip.
	TArray<FSkelMeshSection>	GPUMultiBoneSections;
	FRawIndexBuffer				GPUIndexBuffer;
	FSkinGPUVertexStream		GPUVertexStream;
	TArray<FGPUBoneChunk>		GPUBoneChunks;
	FVector						CompressionScale;
	FVector						CompressionInvScale;
	FVector						CompressionOffset;

	// What all this was made of. Stays in the package until the editor needs it.
	TLazyArray<FVertInfluence>	Influences;
	TLazyArray<FMeshWedge>		Wedges;
	TLazyArray<FMeshFace>		Faces;
	TLazyArray<FVector>			Points;
	TArray<_WORD>				ActiveBoneIndices;

	FLOAT						DisplayFactor;			// Drawn when the mesh is this large, or smaller.
	FLOAT						LODHysteresis;
	INT							DupVertCount;			// Vertices the stream needs more than once.
	INT							MaxInfluences;
	UBOOL						bUniqueSubset;			// An artist made it, not a program.
	UBOOL						bUseSmoothing;

	// Making a model: put in the influences, wedges, faces and points, then these in this order.
	void SortFaces();
	void SortCorners();
	void MakeSkinningStream(INT NumBones);
	void ConstructGPUStream(UMeshInstance* Instance, INT MaxBonesPerChunk);

	void CalculateNormals(TArray<FVector>& Normals);		// For each point.
	// Makes the stream for the processor from the vertices for the graphics chip, as the disc has only those.
	void RestoreSkinningStream(class USkeletalMesh* Mesh);

	friend ENGINE_API FArchive& operator<<(FArchive& Ar, FStaticLODModel& M);

private:
	void ReadGPUStream(UBOOL bStrips);
};

// =====================================================================================================================
//  The mesh
// =====================================================================================================================

class ENGINE_API USkeletalMesh : public ULodMesh
{
	DECLARE_CLASS(USkeletalMesh, ULodMesh, CLASS_SafeReplace | CLASS_AutoPrecache, Engine)
public:
	TArray<FMeshBone>			RefSkeleton;			// A bone stands behind its parent.
	INT							SkeletalDepth;
	TArray<FStaticLODModel>		LODModels;				// The best one first.
	UMeshAnimation*				DefaultAnim;			// For actors that have linked no other.
	USkeletalMesh*				DefaultRefMesh;
	TArray<FCoords>				RefBasesInverse;		// From the pose of the mesh to each of its bones, made at first use.
	UBOOL						bIsTristripped;			// Only the triangles for the graphics chip.

	// Other names of bones, where actors can be fastened.
	TArray<FName>				TagAliases;
	TArray<FName>				TagNames;
	TArray<FCoords>				TagCoords;

	// Sizes before the scale of the mesh, but the models of the boxes have it.
	TArray<FSkelBoneSphere>		BoneCollisionSpheres;
	TArray<FSkelBoneBox>		BoneCollisionBoxes;
	TArray<UModel*>				BoneCollisionBoxModels;

	// The skin as it was made. Stays in the package until the editor needs it.
	TLazyArray<FVector>			RawVerts;
	TLazyArray<FMeshNorm>		RawNormals;
	TLazyArray<FMeshWedge>		RawWedges;
	TLazyArray<VTriangle>		RawFaces;
	TLazyArray<FVertInfluence>	RawInfluences;
	TLazyArray<_WORD>			RawCollapseWedges;
	TLazyArray<_WORD>			RawFaceLevel;

	// Meshes of the first version.
	TArray<FVector>				Points;
	TArray<VWeightIndex>		MultiBlends;
	TArray<VBoneInfluence>		Weights;
	TArray<VertInfIndex>		InfluenceIndex;

	USkeletalMesh() {}
	void Serialize(FArchive& Ar) override;
	void PostLoad() override;
	void Destroy() override;
	UClass* MeshGetInstanceClass() override;

	// Bones by their own or their other name. INDEX_NONE if there is none.
	INT MatchRefBone(FName Name) const;
	const TArray<FCoords>& GetRefBasesInverse();
	UBOOL SetAttachAlias(FName Alias, FName BoneName, FCoords& Coords);
	UBOOL SetAttachmentLocation(AActor* Actor, AActor* Attached);

	// Collision.
	FBox GetRenderBoundingBox(const AActor* Owner) override;
	FSphere GetRenderBoundingSphere(const AActor* Owner) override;
	FBox GetCollisionBoundingBox(const AActor* Owner) const override;
	FSkelBoneSphere* FindBoneCollisionSphere(FName BoneName);
	UBOOL UseCylinderCollision(const AActor* Owner) override;
	UBOOL LineCheck(FCheckResult& Result, AActor* Owner, AActor* Source, const FVector& End, const FVector& Start,
		const FVector& Extent, DWORD ExtraNodeFlags, DWORD TraceFlags) override;
	UBOOL PointCheck(FCheckResult& Result, AActor* Owner, const FVector& Location, const FVector& Extent, DWORD ExtraNodeFlags) override;

	// Making and converting meshes.
	void ReconstructRawMesh();
	void GenerateLodModel(INT Level, FLOAT Part, FLOAT DistanceFactor, INT MaxInfluences, UBOOL bSortFaces);
	void InsertLodModel(INT Level, USkeletalMesh* Source, FLOAT DistanceFactor, UBOOL bSortFaces);
	void ExtractRigidParts(INT Level, INT MinCorners, INT MaxParts, INT Method);
	void FlipFaces();
	UBOOL ConformSkeletonTo(USkeletalMesh* Source);		// Reports which bones the other mesh does not have.
	void ComputeCompressionScales();
	void ConvertMeshToStrips();
	INT MemFootprint(UBOOL bOnlyDrawn = 0) override;
	INT LODFootprint(INT Level, UBOOL bOnlyDrawn);

private:
	void LoadRaw();
	FStaticLODModel& NewLodModel(INT Level);
	void ReadDisc();
};
