// What the skeleton of one actor is doing: its movements on several channels, and where its bones are.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#pragma once

// A set of movements that is there for the skeleton.
struct MeshAnimLinkup
{
	UMeshAnimation*	Anim;			// NULL if the bones are those of another mesh.
	UMesh*			Mesh;			// For which of the meshes the links are.
	UMesh*			RefMesh;		// An optional mesh for which the set was made.
	TArray<INT>		CachedLinks;	// For each bone of the mesh the track of the set. INDEX_NONE if there is none.

	friend FArchive& operator<<(FArchive& Ar, MeshAnimLinkup& L)
	{
		return Ar.IsPersistent() ? Ar : Ar << L.Mesh << L.RefMesh;
	}
};

// A movement that is going on. Channel 0 moves the whole skeleton, the others lie over it.
// Times count from 0 to 1 for the whole movement. Below 0 the bones are still on their way to its first frame.
struct MeshAnimChannel
{
	FName	ChannelID;
	INT		MeshAnimIndex;			// In the linked sets.
	FName	AnimSequence;
	FLOAT	AnimRate;				// Negative: depends on the speed of the actor.
	FLOAT	AnimFrame;
	FLOAT	AnimLast;				// The last frame.
	FLOAT	TweenRate;
	FLOAT	OldAnimRate;
	FLOAT	OrigRate;				// The rate the movement was made for.
	FLOAT	AnimRangeStart, AnimRangeEnd;
	INT		bAnimFinished;
	INT		bAnimLoop;
	INT		bAnimNotify;
	INT		bTimedBlend;
	INT		bTweening;
	INT		bAltRange;
	INT		bNotifyIgnore;
	INT		bGlobalPose;			// The first bone turns as if the movement were that of the whole skeleton.

	FLOAT	BlendAlpha;				// How much of it can be seen.
	FLOAT	BlendInTime;
	FLOAT	BlendOutTime;
	FLOAT	BlendTargetInterval;	// Seconds until the target is there.
	FLOAT	BlendTargetAlpha;
	FLOAT	TweenProgress;			// How near the bones are to the first frame.
	INT		StartBone;				// It moves this bone and all behind it.
	FLOAT	CachedFrame;			// What the kept bones show.
	FName	CachedSeq;

	friend FArchive& operator<<(FArchive& Ar, MeshAnimChannel& C)
	{
		if (Ar.IsPersistent())
			return Ar;
		Ar << C.ChannelID << C.MeshAnimIndex << C.AnimSequence << C.AnimRate << C.AnimFrame << C.AnimLast << C.TweenRate;
		Ar << C.OldAnimRate << C.OrigRate << C.AnimRangeStart << C.AnimRangeEnd << C.bAnimFinished << C.bAnimLoop << C.bAnimNotify;
		Ar << C.bTimedBlend << C.bTweening << C.bAltRange << C.bNotifyIgnore << C.bGlobalPose << C.BlendAlpha << C.BlendInTime;
		Ar << C.BlendOutTime << C.BlendTargetAlpha << C.BlendTargetInterval << C.TweenProgress << C.StartBone << C.CachedFrame;
		return Ar << C.CachedSeq;
	}
};

// A bone, and all behind it, larger or smaller.
struct MeshBoneScaler
{
	INT		Bone;					// INDEX_NONE for a free place.
	FName	BoneName;
	FLOAT	ScaleUniform;
	FCoords	ScalerTrafo;

	friend FArchive& operator<<(FArchive& Ar, MeshBoneScaler& S)	{ return Ar << S.Bone << S.BoneName << S.ScaleUniform << S.ScalerTrafo; }
};

// A bone that something else than a movement turns and shifts.
struct MeshBoneDirector
{
	INT			Bone;
	FName		BoneName;
	FRotator	Turn;
	FVector		Trans;
	DWORD		Flags;				// In the world: 0 on top of what the bone does, else instead of it.
	FLOAT		TurnAlpha;
	FLOAT		TransAlpha;

	friend FArchive& operator<<(FArchive& Ar, MeshBoneDirector& D)
	{
		return Ar << D.Bone << D.BoneName << D.Turn << D.Trans << D.TurnAlpha << D.TransAlpha;
	}
};

// Vertices that are computed right into the memory of the graphics card.
class ENGINE_API FSkinnedVertexStream : public FVertexStream
{
public:
	class USkeletalMeshInstance*	Instance;
	INT								Revision;

	FSkinnedVertexStream() : Instance(NULL), Revision(1) {}
	INT GetRevision() override										{ return Revision; }
	INT GetStride() override										{ return sizeof(FAnimMeshVertex); }
	INT GetSize() override;
	INT GetComponents(FVertexComponent* Components) override;
	void GetStreamData(void* Dest) override;
	void GetRawStreamData(void** Dest, INT FirstVertex) override	{ *Dest = NULL; }
};

class ENGINE_API USkeletalMeshInstance : public ULodMeshInstance
{
	DECLARE_CLASS(USkeletalMeshInstance, ULodMeshInstance, CLASS_Transient, Engine)
public:
	FSkinnedVertexStream		SkinStream;

	TArray<MeshAnimLinkup>		AnimLinkups;		// The first one that has a movement plays it.
	TArray<MeshAnimChannel>		Blends;
	TArray<MeshBoneScaler>		Scalers;
	TArray<MeshBoneDirector>	Directors;			// As the parent of the bone sees it.
	TArray<MeshBoneDirector>	WorldSpacers;		// As the world sees it.

	TArray<FCoords>				SpaceBases;			// The bones as the mesh sees them.
	FCoords						CachedMeshTrafo;	// From the mesh to the world.

	INT							CurrentLODLevel;	// Of the models of the mesh.
	FLOAT						LastLodFactor;		// The size of the mesh when it was chosen.
	INT							LastNotifyStage;	// The channel of the last event.
	INT							LastAnimEndStage;

	// For the editor.
	INT							ForcedLodModel;		// Draws always this model. 1 is the first.
	UBOOL						bForceRefpose;
	UBOOL						bPrintBoneNames;
	TArray<FVector>				DebugPivots;
	TArray<INT>					DebugParents;

	USkeletalMeshInstance() {}
	void Serialize(FArchive& Ar) override;
	void SetMesh(UMesh* Mesh) override;

	// The sets of movements.
	UBOOL SetSkelAnim(UMeshAnimation* Animation, USkeletalMesh* ReferenceMesh);
	void ClearSkelAnims();
	virtual void ActualizeAnimLinkups();
	virtual UMeshAnimation* CurrentSkelAnim(INT Channel);
	virtual UMeshAnimation* FindAnimObjectForSequence(FName Name);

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

	// Playing.
	UBOOL PlayAnim(INT Channel, FName Name, FLOAT Rate, FLOAT TweenTime, UBOOL bLoop) override;
	UBOOL UpdateAnimation(FLOAT DeltaSeconds) override;
	UBOOL StopAnimating() override										{ return StopAnimating(0); }
	UBOOL StopAnimating(UBOOL bClearAll);
	UBOOL FreezeAnimAt(FLOAT Time, INT Channel) override;
	UBOOL AnimStopLooping(INT Channel = 0) override;
	UBOOL AnimForcePose(FName Name, FLOAT Frame, FLOAT Delta, INT Channel = 0) override;
	UBOOL IsAnimating(INT Channel = 0) override;
	UBOOL IsAnimTweening(INT Channel = 0) override;
	UBOOL IsAnimLooping(INT Channel = 0) override;
	UBOOL IsAnimPastLastFrame(INT Channel = 0) override;
	FName GetActiveAnimSequence(INT Channel = 0) override;
	FLOAT GetActiveAnimRate(INT Channel = 0) override;
	FLOAT GetActiveAnimFrame(INT Channel = 0) override;
	FLOAT GetAnimRateOnChannel(INT Channel);		// Frames in a second.

	// Channels. One that does not exist yet is made, up to a limit.
	UBOOL ValidateAnimChannel(INT Channel);
	UBOOL SetBlendParams(INT Channel, FLOAT BlendAlpha, FLOAT InTime, FLOAT OutTime, FName StartBoneName, UBOOL bGlobalPose);
	void BlendToAlpha(INT Channel, FLOAT TargetAlpha, FLOAT Interval);
	void UpdateBlendAlpha(INT Channel, FLOAT GoalAlpha, FLOAT StepSize);
	void CopyAnimation(INT Source, INT Target, AActor* TargetActor = NULL);
	UBOOL EnableChannelNotify(INT Channel, INT Switch);

	FName GetAnimSequence(INT Channel);
	FLOAT GetAnimFrame(INT Channel);
	FLOAT GetBlendAlpha(INT Channel);
	void SetAnimSequence(INT Channel, FName Name);
	void SetAnimFrame(INT Channel, FLOAT Frame, INT bFrameNumber = 0) override;
	void SetBlendAlpha(INT Channel, FLOAT Alpha);
	void ScaleAnimRate(INT Channel, FLOAT Scale);
	void SetAnimRate(INT Channel, FLOAT Value)				{ SetValue(Channel, &MeshAnimChannel::AnimRate, Value); }
	void SetOrigRate(INT Channel, FLOAT Value)				{ SetValue(Channel, &MeshAnimChannel::OrigRate, Value); }
	void SetOldAnimRate(INT Channel, FLOAT Value)			{ SetValue(Channel, &MeshAnimChannel::OldAnimRate, Value); }
	void SetTweenRate(INT Channel, FLOAT Value)				{ SetValue(Channel, &MeshAnimChannel::TweenRate, Value); }
	void SetTweenProgress(INT Channel, FLOAT Value)			{ SetValue(Channel, &MeshAnimChannel::TweenProgress, Value); }
	void SetAnimLast(INT Channel, FLOAT Value)				{ SetValue(Channel, &MeshAnimChannel::AnimLast, Value); }
	void SetAnimLoop(INT Channel, UBOOL Value)				{ SetValue(Channel, &MeshAnimChannel::bAnimLoop, Value); }
	void SetAnimFinished(INT Channel, UBOOL Value)			{ SetValue(Channel, &MeshAnimChannel::bAnimFinished, Value); }
	void SetAnimNotify(INT Channel, UBOOL Value)			{ SetValue(Channel, &MeshAnimChannel::bAnimNotify, Value); }
	void SetNotifyIgnore(INT Channel, UBOOL Value)			{ SetValue(Channel, &MeshAnimChannel::bNotifyIgnore, Value); }
	void SetMeshAnimIndex(INT Channel, INT Value)			{ SetValue(Channel, &MeshAnimChannel::MeshAnimIndex, Value); }
	void SetStartBone(INT Channel, INT Value)				{ SetValue(Channel, &MeshAnimChannel::StartBone, Value); }
	void SetGlobalPose(INT Channel, UBOOL Value)			{ SetValue(Channel, &MeshAnimChannel::bGlobalPose, Value); }
	void SetCachedSeq(INT Channel, FName Value)				{ SetValue(Channel, &MeshAnimChannel::CachedSeq, Value); }
	void SetCachedFrame(INT Channel, FLOAT Value)			{ SetValue(Channel, &MeshAnimChannel::CachedFrame, Value); }
	void SetBlendInTime(INT Channel, FLOAT Value)			{ SetValue(Channel, &MeshAnimChannel::BlendInTime, Value); }
	void SetBlendOutTime(INT Channel, FLOAT Value)			{ SetValue(Channel, &MeshAnimChannel::BlendOutTime, Value); }
	void SetBlendTargetAlpha(INT Channel, FLOAT Value)		{ SetValue(Channel, &MeshAnimChannel::BlendTargetAlpha, Value); }
	void SetBlendTargetInterval(INT Channel, FLOAT Value)	{ SetValue(Channel, &MeshAnimChannel::BlendTargetInterval, Value); }
	void SetTimedBlend(INT Channel, UBOOL Value)			{ SetValue(Channel, &MeshAnimChannel::bTimedBlend, Value); }

	// Bones. Numbers are those of the mesh.
	INT MatchRefBone(FName Name);
	void ForceUpdate();								// Computes them if that has not been done in this tick.
	virtual void ForceBoneRefresh();				// Computes them again.
	FCoords GetBoneCoords(DWORD Bone);
	FRotator GetBoneRotation(DWORD Bone, INT Space);
	FRotator GetBoneRotation(FName BoneName, INT Space);
	FVector GetRootLocation();
	void GetRootBoneOffset(AActor* Owner, INT Channel, FLOAT FrameTime, FVector& Location, FRotator& Rotation);
	void GetCurAnimTrackRotPos(INT Channel, FLOAT FrameTime, FQuat& Rotation, FVector& Position, INT Bone);
	UBOOL SetBoneScale(INT Slot, FLOAT Scale, FName BoneName);
	UBOOL SetBoneLocation(FName BoneName, FVector Move, FLOAT Alpha);
	UBOOL SetBoneRotation(FName BoneName, FRotator Turn, INT Space, FLOAT Alpha);
	UBOOL SetBoneDirection(FName BoneName, FRotator Turn, FVector Move, FLOAT Alpha, INT Space);

	// Drawing.
	FBox GetRenderBoundingBox(const AActor* Owner) override;
	FSphere GetRenderBoundingSphere(const AActor* Owner) override;
	void GetFrame(AActor* Owner, FLevelSceneNode* SceneNode, FVector* Result, INT Size, INT& NumVertices, DWORD Task) override;
	void GetMeshVerts(AActor* Owner, FVector* Result, INT Size, INT& NumVertices) override;
	FMatrix MeshToWorld() override;
	void Render(FDynamicActor* Owner, FLevelSceneNode* SceneNode, TList<FDynamicLight*>* Lights,
		TList<FProjectorRenderInfo*>* Projectors, FRenderInterface* RI) override;

	// For importers.
	void MeshBuildBounds() override;
	void SetScale(FVector Scale) override;

private:
	friend class FSkinnedVertexStream;
	friend class FSkeletonPose;
	friend class FSkeletonPicture;
	friend class FPortraitSitter;

	// The bones as their parents see them, from which the next movement starts.
	TArray<FQuat>				CachedOrientations;
	TArray<FVector>				CachedPositions;
	UBOOL						CacheActive;		// Whether they show something that was played.

	USkeletalMesh* SkelMesh()												{ return (USkeletalMesh*)OurMesh; }
	template <class T> void SetValue(INT Channel, T MeshAnimChannel::*Member, T Value)
	{
		if (Blends.IsValidIndex(Channel))
			Blends(Channel).*Member = Value;
	}

	void VerifyAnimationPresent();
	void LinkBones(MeshAnimLinkup& Linkup);
	INT FindLinkup(FName Name);						// The set that has a movement.
	void Advance(INT Channel, FLOAT DeltaSeconds);
	void Blend(INT Channel, FLOAT DeltaSeconds);
	MeshBoneDirector* DirectorFor(TArray<MeshBoneDirector>& List, FName BoneName);
	static USkeletalMeshInstance* OwnerInstance(AActor* Owner);
	void TakeBones(USkeletalMeshInstance* Other);

	// The vertices of a model where the bones are now. Skinning takes the bones since the pose of the mesh.
	void GetFinalBones(TArray<FCoords>& Bones);
	void SkinVertices(INT Level, FAnimMeshVertex* Dest);
	INT ChooseLevel(FDynamicActor* Owner, FLevelSceneNode* SceneNode, UBOOL& bImpostor);
	void RenderImpostor(FDynamicActor* Owner, FLevelSceneNode* SceneNode, TList<FDynamicLight*>* Lights, FRenderInterface* RI);
};
