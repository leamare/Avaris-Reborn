// Meshes that have all their vertices for each frame of a movement.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#pragma once

class ENGINE_API UVertMesh : public ULodMesh
{
	DECLARE_CLASS(UVertMesh, ULodMesh, 0, Engine)
public:
	TArray<FMeshVert>		AnimVerts;			// For importers. The frames are in Verts.
	TArray<FMeshNorm>		AnimNormals;
	TArray<FLOAT>			FrameKeys;
	TArray<FMeshAnimSeq>	AnimSeqs;
	TArray<FBox>			BoundingBoxes;		// For each frame.
	TArray<FSphere>			BoundingSpheres;
	INT						FrameVerts;
	INT						AnimFrames;

	FAnimMeshVertexStream	VertexStream;
	FMeshLODChunk			LODChunks[4];		// Only the first is used.

	UVertMesh() {}
	void Serialize(FArchive& Ar) override;
	void PostLoad() override;
	UClass* MeshGetInstanceClass() override;
	FBox GetRenderBoundingBox(const AActor* Owner) override;
	FSphere GetRenderBoundingSphere(const AActor* Owner) override;

	// Makes the sections. FALSE if they are there already.
	INT RenderPreProcess();
};

// Only channel 0 plays something.
class ENGINE_API UVertMeshInstance : public ULodMeshInstance
{
	DECLARE_CLASS(UVertMeshInstance, ULodMeshInstance, 0, Engine)
public:
	MeshAnimChannel		BaseChannel;

	UVertMeshInstance() {}
	void Serialize(FArchive& Ar) override;

	INT GetAnimCount() override;
	HMeshAnim GetAnimIndexed(INT Index) override;
	HMeshAnim GetAnimNamed(FName Name) override;
	FMeshAnimSeq* GetAnimSeq(FName Name) override;
	FName AnimGetName(HMeshAnim Anim) override;
	FName AnimGetGroup(HMeshAnim Anim) override;
	UBOOL AnimIsInGroup(HMeshAnim Anim, FName Group) override;
	FLOAT AnimGetFrameCount(HMeshAnim Anim) override;
	FLOAT AnimGetRate(HMeshAnim Anim) override;
	INT AnimGetNotifyCount(HMeshAnim Anim) override;
	FLOAT AnimGetNotifyTime(HMeshAnim Anim, INT Index) override;
	const TCHAR* AnimGetNotifyText(HMeshAnim Anim, INT Index) override;
	UAnimNotify* AnimGetNotifyObject(HMeshAnim Anim, INT Index) override;

	UBOOL PlayAnim(INT Channel, FName Name, FLOAT Rate, FLOAT TweenTime, UBOOL bLoop) override;
	UBOOL UpdateAnimation(FLOAT DeltaSeconds) override;
	UBOOL StopAnimating() override;
	UBOOL AnimStopLooping(INT Channel = 0) override;
	UBOOL AnimForcePose(FName Name, FLOAT Frame, FLOAT Delta, INT Channel = 0) override;
	void SetAnimFrame(INT Channel, FLOAT Frame, INT bFrameNumber = 0) override;
	UBOOL IsAnimating(INT Channel = 0) override;
	UBOOL IsAnimLooping(INT Channel = 0) override;
	UBOOL IsAnimPastLastFrame(INT Channel = 0) override;
	FName GetActiveAnimSequence(INT Channel = 0) override;
	FLOAT GetActiveAnimRate(INT Channel = 0) override;
	FLOAT GetActiveAnimFrame(INT Channel = 0) override;

	FBox GetRenderBoundingBox(const AActor* Owner) override;
	FSphere GetRenderBoundingSphere(const AActor* Owner) override;
	UMaterial* GetMaterial(INT Index, AActor* Owner) override;
	void GetFrame(AActor* Owner, FLevelSceneNode* SceneNode, FVector* Result, INT Size, INT& NumVertices, DWORD Task) override;
	void GetMeshVerts(AActor* Owner, FVector* Result, INT Size, INT& NumVertices) override;
	FMatrix MeshToWorld() override;
	void Render(FDynamicActor* Owner, FLevelSceneNode* SceneNode, TList<FDynamicLight*>* Lights,
		TList<FProjectorRenderInfo*>* Projectors, FRenderInterface* RI) override;

	void MeshBuildBounds() override;
	void SetScale(FVector Scale) override;

private:
	// The last picture, from which the next movement starts.
	TArray<FVector>		Points, Normals;
	UVertMesh*			PointsMesh;
	FName				PointsSequence;
	FLOAT				PointsFrame;
	FLOAT				Arrived;				// How near the points are to the first frame, up to 1.

	UVertMesh* VertMesh()															{ return (UVertMesh*)OurMesh; }
	void ShowFrame(const FMeshAnimSeq* Sequence);
	void ApproachFrame(const FMeshAnimSeq* Sequence);
	INT VerticesFor(FDynamicActor* Owner, FLevelSceneNode* SceneNode);
};
