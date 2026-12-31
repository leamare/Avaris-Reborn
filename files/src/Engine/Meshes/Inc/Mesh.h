// Meshes that move. The mesh itself is shared, each actor has an instance of it that knows what it is doing now.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#pragma once

class UMeshInstance;

// A movement of any kind of mesh. Only the instance that gave it knows what is behind it.
typedef void* HMeshAnim;

enum MInstanceFlags
{
	MINST_InUse		= 1,	// It runs a function of a script now, which may change the mesh of the actor.
	MINST_DeleteMe	= 2,	// It should have been deleted meanwhile.
};

enum GetFrameFlags
{
	GF_FullSkin		= 0,
	GF_RawVerts		= 1,
	GF_BonesOnly	= 2,
	GF_RootOnly		= 3,
};

class ENGINE_API UMesh : public UPrimitive
{
	DECLARE_CLASS(UMesh, UPrimitive, CLASS_AutoPrecache, Engine)
protected:
	UMeshInstance*	DefMeshInstance = NULL;		// For those who have no actor.

public:
	UMesh() {}
	void Serialize(FArchive& Ar) override;

	virtual UClass* MeshGetInstanceClass()										{ return NULL; }

	// Never NULL. An actor that has another mesh now gets a new instance.
	virtual UMeshInstance* MeshGetInstance(const AActor* Actor);
};

class ENGINE_API UMeshInstance : public UPrimitive
{
	DECLARE_CLASS(UMeshInstance, UPrimitive, 0, Engine)

	// Whose it is.
	virtual AActor* GetActor()													{ return NULL; }
	virtual void SetActor(AActor*)												{}
	virtual UMesh* GetMesh()													{ return NULL; }
	virtual void SetMesh(UMesh*)												{}
	virtual INT GetStatus()														{ return 0; }
	virtual void SetStatus(INT Flags)											{}

	// The movements of the mesh.
	virtual INT GetAnimCount()													{ return 0; }
	virtual HMeshAnim GetAnimIndexed(INT Index)									{ return NULL; }
	virtual HMeshAnim GetAnimNamed(FName Name)									{ return NULL; }
	virtual FName AnimGetName(HMeshAnim Anim)									{ return NAME_None; }
	virtual FName AnimGetGroup(HMeshAnim Anim)									{ return NAME_None; }
	virtual UBOOL AnimIsInGroup(HMeshAnim Anim, FName Group)					{ return 0; }
	virtual FLOAT AnimGetFrameCount(HMeshAnim Anim)								{ return 0; }
	virtual FLOAT AnimGetRate(HMeshAnim Anim)									{ return 15; }
	virtual INT AnimGetNotifyCount(HMeshAnim Anim)								{ return 0; }
	virtual FLOAT AnimGetNotifyTime(HMeshAnim Anim, INT Index)					{ return 0; }
	virtual const TCHAR* AnimGetNotifyText(HMeshAnim Anim, INT Index)			{ return TEXT(""); }
	virtual UAnimNotify* AnimGetNotifyObject(HMeshAnim Anim, INT Index)			{ return NULL; }

	// Playing them.
	virtual UBOOL PlayAnim(INT Channel, FName Name, FLOAT Rate, FLOAT TweenTime, UBOOL bLoop)	{ return 0; }
	virtual UBOOL UpdateAnimation(FLOAT DeltaSeconds)							{ return 0; }
	virtual UBOOL StopAnimating()												{ return 0; }
	virtual UBOOL FreezeAnimAt(FLOAT Time, INT Channel)							{ return 0; }
	virtual UBOOL AnimStopLooping(INT Channel = 0)								{ return 0; }
	virtual UBOOL AnimForcePose(FName Name, FLOAT Frame, FLOAT Delta, INT Channel = 0)			{ return 0; }
	virtual void SetAnimFrame(INT Channel, FLOAT Frame, INT bFrameNumber = 0)	{}
	virtual UBOOL IsAnimating(INT Channel = 0)									{ return 0; }
	virtual UBOOL IsAnimTweening(INT Channel = 0)								{ return 0; }
	virtual UBOOL IsAnimLooping(INT Channel = 0)								{ return 0; }
	virtual UBOOL IsAnimPastLastFrame(INT Channel = 0)							{ return 0; }
	virtual FName GetActiveAnimSequence(INT Channel = 0)						{ return NAME_None; }
	virtual FLOAT GetActiveAnimRate(INT Channel = 0)							{ return 0; }
	virtual FLOAT GetActiveAnimFrame(INT Channel = 0)							{ return 0; }

	// Places where other actors can be fastened.
	virtual INT GetAttachCount()												{ return 0; }
	virtual UBOOL GetAttachIdx(INT Index, FName& Name, FMatrix& Place)			{ return 0; }
	virtual UBOOL GetAttachMatrix(FName Name, FMatrix& Place)					{ return 0; }

	// A mesh answers for its instances if they do not know better.
	UBOOL PointCheck(FCheckResult& Result, AActor* Owner, const FVector& Location, const FVector& Extent, DWORD ExtraNodeFlags) override
	{
		return GetMesh()->PointCheck(Result, Owner, Location, Extent, ExtraNodeFlags);
	}
	UBOOL LineCheck(FCheckResult& Result, AActor* Owner, AActor* Source, const FVector& End, const FVector& Start,
		const FVector& Extent, DWORD ExtraNodeFlags, DWORD TraceFlags) override
	{
		return GetMesh()->LineCheck(Result, Owner, Source, End, Start, Extent, ExtraNodeFlags, TraceFlags);
	}
	FBox GetRenderBoundingBox(const AActor* Owner) override						{ return GetMesh()->GetRenderBoundingBox(Owner); }
	FSphere GetRenderBoundingSphere(const AActor* Owner) override				{ return GetMesh()->GetRenderBoundingSphere(Owner); }
	virtual FBox GetCollisionBoundingBox(const AActor* Owner)					{ return GetMesh()->GetCollisionBoundingBox(Owner); }

	// Drawing.
	virtual UMaterial* GetMaterial(INT Index, AActor* Owner)					{ return NULL; }
	virtual void GetFrame(AActor* Owner, FLevelSceneNode* SceneNode, FVector* Result, INT Size, INT& NumVertices, DWORD Task)	{}
	virtual FMatrix MeshToWorld()												{ return FMatrix::Identity; }
	virtual void Render(FDynamicActor* Owner, FLevelSceneNode* SceneNode, TList<FDynamicLight*>* Lights,
		TList<FProjectorRenderInfo*>* Projectors, FRenderInterface* RI)			{}

	// For importers.
	virtual void SetScale(FVector Scale)										{}
	virtual void MeshBuildBounds()												{}
};
