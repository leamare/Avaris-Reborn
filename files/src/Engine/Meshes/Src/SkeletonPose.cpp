// Skeletons: where the bones are now, out of the movements on all channels.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "Engine.h"
#include "UnRender.h"

// =====================================================================================================================
//  One pose
// =====================================================================================================================

// Puts the bones together. What a bone did in the last pose stays available until the end, because movements start there.
class FSkeletonPose
{
public:
	FSkeletonPose(USkeletalMeshInstance& InInstance) :
		Instance(InInstance), Bones(InInstance.SkelMesh()->RefSkeleton), NumBones(Bones.Num()), Mark(GMem),
		Now(new(GMem, NumBones) FKey), State(new(GMem, NumBones) BYTE), IsMoved(new(GMem, NumBones) BYTE), Turns(NULL)
	{
	}
	~FSkeletonPose()										{ Mark.Pop(); }

	void Make(AActor* Owner);

private:
	enum { InReference, InMotion };

	struct FKey
	{
		FQuat	Rotation;
		FVector	Position;
	};

	// The first bone of a channel that turns as if its movement were that of the whole skeleton.
	struct FTurn
	{
		INT		Bone;
		FQuat	Rotation;
		FLOAT	Alpha;
		FTurn*	Next;
	};

	USkeletalMeshInstance&		Instance;
	const TArray<FMeshBone>&	Bones;
	const INT					NumBones;
	FMemMark					Mark;
	FKey*						Now;
	BYTE*						State;
	BYTE*						IsMoved;		// By the channel at hand.
	FTurn*						Turns;

	FKey Reference(INT Bone) const							{ return {Bones(Bone).BonePos.Orientation, Bones(Bone).BonePos.Position}; }
	FKey Before(INT Bone) const								{ return {Instance.CachedOrientations(Bone), Instance.CachedPositions(Bone)}; }
	static FKey Mix(const FKey& A, const FKey& B, FLOAT Alpha)
	{
		FKey Result;
		FastSlerpNormQuat(&A.Rotation, &B.Rotation, Alpha, &Result.Rotation);
		Result.Position = A.Position + (B.Position - A.Position) * Alpha;
		return Result;
	}

	// A channel, if it moves anything.
	struct FPlaying
	{
		const MeshAnimLinkup*	Linkup;
		const MotionChunk*		Move;
		UBOOL					bTween;
	};
	UBOOL GetPlaying(INT Channel, FPlaying& Playing) const;
	INT FirstChannel() const;
	static FLOAT Visible(const MeshAnimChannel& Channel);
	FKey GetKey(const FPlaying& Playing, INT Bone, FLOAT Time) const;
	FCoords GetPlace(const FPlaying& Playing, INT Bone, FLOAT Time) const;

	void Play(INT Channel, UBOOL bFirst);
	FLOAT Approach(INT Channel);
	void MoveActorWithRoot(AActor* Owner);
	void ScaleBones();
	void DirectBones();
	void BuildSkeleton();
	void TurnToWorld(const MeshBoneDirector& Director, FCoords& Bone);
};

UBOOL FSkeletonPose::GetPlaying(INT Channel, FPlaying& Playing) const
{
	const MeshAnimChannel& C = Instance.Blends(Channel);
	if (!Instance.AnimLinkups.IsValidIndex(C.MeshAnimIndex))
		return 0;
	Playing.Linkup = &Instance.AnimLinkups(C.MeshAnimIndex);
	Playing.Move = Playing.Linkup->Anim ? Playing.Linkup->Anim->GetMovement(C.AnimSequence) : NULL;
	Playing.bTween = C.AnimFrame < 0.f && Instance.CacheActive;
	return Playing.Linkup->CachedLinks.Num() == NumBones && (Playing.Move || Playing.bTween);
}

// A channel that moves the whole skeleton and hides the ones below it can be the first.
INT FSkeletonPose::FirstChannel() const
{
	if (!Instance.AnimLinkups.Num())
		return 0;
	for (INT Channel = Instance.Blends.Num() - 1; Channel > 0; --Channel)
	{
		const MeshAnimChannel& C = Instance.Blends(Channel);
		FPlaying Playing;
		if (C.BlendAlpha >= 1.f && !C.StartBone && C.AnimSequence != NAME_None && C.MeshAnimIndex >= 0)
			return GetPlaying(Channel, Playing) && Playing.Move ? Channel : 0;
	}
	return 0;
}

// How much of a channel can be seen now. At its start it can come in slowly.
FLOAT FSkeletonPose::Visible(const MeshAnimChannel& C)
{
	if (C.BlendInTime <= 0.f || C.AnimFrame >= C.BlendInTime)
		return C.BlendAlpha;
	return C.AnimFrame < 0.f ? 0.f : C.BlendAlpha * (C.AnimFrame / C.BlendInTime);
}

FSkeletonPose::FKey FSkeletonPose::GetKey(const FPlaying& Playing, INT Bone, FLOAT Time) const
{
	FKey Key = Reference(Bone);
	const INT Track = Playing.Linkup->CachedLinks(Bone);
	if (Track >= 0)
	{
		const FVector Position = Key.Position;
		Playing.Move->GetKey(Track, Time, Position, Key.Rotation, Key.Position);
	}
	return Key;
}

// Where a bone would be in the mesh if this were the only movement.
FCoords FSkeletonPose::GetPlace(const FPlaying& Playing, INT Bone, FLOAT Time) const
{
	const FKey Key = GetKey(Playing, Bone, Time);
	const FCoords Place = FQuaternionCoords(Key.Rotation, Key.Position);
	return Bone ? Place.ApplyPivot(GetPlace(Playing, Bones(Bone).ParentIndex, Time)) : Place;
}

// AnimFrame counts up to 0 while the bones go over to the first frame of a movement. Returns how much of the way they go now.
FLOAT FSkeletonPose::Approach(INT Channel)
{
	const MeshAnimChannel C = Instance.Blends(Channel);
	AActor* const Actor = Instance.OurActor;
	const FLOAT Part = 1.f - C.AnimFrame / C.CachedFrame;
	if (C.CachedSeq == C.AnimSequence && Part >= 0.f && Part <= 1.f)
	{
		Actor->SetCachedFrame(Channel, C.AnimFrame);
		Actor->SetTweenProgress(Channel, C.TweenProgress + (1.f - C.TweenProgress) * Part);
		return Part;
	}
	const FMeshAnimSeq* const Sequence = Instance.AnimLinkups(C.MeshAnimIndex).Anim->GetAnimSeq(C.AnimSequence);
	Actor->SetCachedFrame(Channel, -1.f / Max(Sequence->NumFrames, 1));
	Actor->SetCachedSeq(Channel, C.AnimSequence);
	Actor->SetTweenProgress(Channel, 0.f);
	return 0;
}

void FSkeletonPose::Play(INT Channel, UBOOL bFirst)
{
	const MeshAnimChannel& C = Instance.Blends(Channel);
	FPlaying Playing;
	if ((!bFirst && C.BlendAlpha <= 0.f) || !GetPlaying(Channel, Playing) || !Playing.Move)
		return;

	const FLOAT Part = Playing.bTween ? Approach(Channel) : 1.f;
	const FLOAT Time = Clamp(C.AnimFrame, 0.f, 1.f) * Playing.Move->TrackTime;
	const FLOAT Alpha = bFirst ? 1.f : Visible(C);
	for (INT Bone = 0; Bone < NumBones; ++Bone)
	{
		IsMoved[Bone] = Bone == C.StartBone || (Bone && IsMoved[Bones(Bone).ParentIndex]);
		if (!IsMoved[Bone] || Playing.Linkup->CachedLinks(Bone) < 0)
			continue;
		if (C.bGlobalPose && Bone && Bone == C.StartBone)
		{
			// This has to wait until its parents are at their places.
			const FCoordsQuaternion Rotation(GetPlace(Playing, Bone, Time));
			FTurn** Last = &Turns;
			while (*Last)
				Last = &(*Last)->Next;
			*Last = new(GMem) FTurn{Bone, Rotation, Playing.bTween ? C.TweenProgress * Visible(C) : Visible(C), NULL};
			continue;
		}

		FKey Key = GetKey(Playing, Bone, Time);
		if (Playing.bTween)
			Key = Mix(Before(Bone), Key, Part);
		if (Alpha >= 1.f)
			Now[Bone] = Key;
		else
		{
			if (State[Bone] == InReference)
				Now[Bone] = Reference(Bone);
			if (Alpha != 0.f)
				Now[Bone] = Mix(Now[Bone], Key, Alpha);
		}
		State[Bone] = InMotion;
	}
}

// The actor goes where the root goes, and the root stays with it.
void FSkeletonPose::MoveActorWithRoot(AActor* Owner)
{
	ARootMotionActor* const Actor = GIsEditor ? NULL : Cast<ARootMotionActor>(Owner);
	if (!Actor || !NumBones || (Actor->RootMotionMode != RMM_Lock && Actor->RootMotionMode != RMM_Normal))
		return;
	FVector& Root = Now[0].Position;
	const FVector Place = Instance.MeshToWorld().TransformFVector(Root);
	Root = FVector(0, 0, Root.Z);
	if (Actor->RootMotionMode == RMM_Lock)
		return;
	const FVector Last = Actor->LastRootPosition;
	Actor->LastRootPosition = Place;
	// The way of the actor since the last time is in it as well, therefore a half.
	const FVector Move = FVector(Place.X - Last.X, Place.Y - Last.Y, 0) * 0.5f;
	FCheckResult Hit;
	if (!Last.IsZero() && !(Move * 2.f).IsNearlyZero())
		Actor->GetLevel()->MoveActor(Actor, Move, Actor->Rotation, Hit, 0, 0, 0, 0);
}

void FSkeletonPose::ScaleBones()
{
	for (INT Index = 0; Index < Instance.Scalers.Num(); ++Index)
	{
		const MeshBoneScaler& Scaler = Instance.Scalers(Index);
		if (!Instance.SpaceBases.IsValidIndex(Scaler.Bone))
			continue;
		FCoords& Bone = Instance.SpaceBases(Scaler.Bone);
		Bone.XAxis *= Scaler.ScaleUniform;
		Bone.YAxis *= Scaler.ScaleUniform;
		Bone.ZAxis *= Scaler.ScaleUniform;
	}
}

void FSkeletonPose::DirectBones()
{
	for (INT Index = 0; Index < Instance.Directors.Num(); ++Index)
	{
		const MeshBoneDirector& Director = Instance.Directors(Index);
		if (!Instance.SpaceBases.IsValidIndex(Director.Bone))
			continue;
		FCoords& Bone = Instance.SpaceBases(Director.Bone);
		if (Director.TurnAlpha > 0.f)
		{
			const FVector Origin = Bone.Origin;
			Bone = GMath.UnitCoords * (GMath.UnitCoords / (Director.Turn * Director.TurnAlpha)) * Bone.Transpose();
			Bone.Origin = Origin;
		}
		if (Director.TransAlpha > 0.f)
			Bone.Origin += Director.Trans * Director.TransAlpha;
	}
}

static void NormalizeAxes(FCoords& Coords)
{
	Coords.XAxis.Normalize();
	Coords.YAxis.Normalize();
	Coords.ZAxis.Normalize();
}

void FSkeletonPose::TurnToWorld(const MeshBoneDirector& Director, FCoords& Bone)
{
	if (Director.TurnAlpha > 0.f)
	{
		FCoords Turn = GMath.UnitCoords / (Director.Turn * Director.TurnAlpha);
		NormalizeAxes(Turn);
		if (!Director.Flags)
			Turn = Turn * Bone.Transpose();
		else
		{
			FCoords ToMesh = Instance.CachedMeshTrafo.Transpose();
			NormalizeAxes(ToMesh);
			Turn = ToMesh * Turn;
		}
		Turn.Origin = Bone.Origin;
		Bone = Turn;
	}
	if (Director.TransAlpha > 0.f)
		Bone.Origin += Director.Trans.TransformVectorBy(Instance.CachedMeshTrafo.Inverse()) * Director.TransAlpha;
}

// A bone as another one sees it.
static FCoords SeenFrom(const FCoords& Bone, const FCoords& Parent)
{
	const FCoords Outside = Bone.Transpose();
	return FCoords((Bone.Origin - Parent.Origin).TransformVectorByTranspose(Parent), Outside.XAxis.TransformVectorByTranspose(Parent),
		Outside.YAxis.TransformVectorByTranspose(Parent), Outside.ZAxis.TransformVectorByTranspose(Parent));
}

// From bones that know only their parents to bones in the mesh.
void FSkeletonPose::BuildSkeleton()
{
	TArray<FCoords>& Places = Instance.SpaceBases;
	for (INT Bone = 1; Bone < NumBones; ++Bone)
	{
		const FCoords& Parent = Places(Bones(Bone).ParentIndex);
		FCoords& Place = Places(Bone);
		Place = Place.ApplyPivot(Parent);
		for (const FTurn* Turn = Turns; Turn; Turn = Turn->Next)
		{
			if (Turn->Bone != Bone || Turn->Alpha <= 0.f)
				continue;
			const FCoordsQuaternion Own(Place);
			FQuat Rotation;
			FastSlerpNormQuat(&Own, &Turn->Rotation, Turn->Alpha, &Rotation);
			Place = FQuaternionCoords(Rotation, Place.Origin);
			// The next movement starts from here.
			Instance.CachedOrientations(Bone) = FCoordsQuaternion(SeenFrom(Place, Parent));
			Instance.CachedOrientations(Bone).Normalize();
		}
		for (INT Index = 0; Index < Instance.WorldSpacers.Num(); ++Index)
			if (Instance.WorldSpacers(Index).Bone == Bone)
				TurnToWorld(Instance.WorldSpacers(Index), Place);
	}
}

void FSkeletonPose::Make(AActor* Owner)
{
	guard(FSkeletonPose::Make);
	const INT First = FirstChannel();

	// Bones that nothing moves are in the pose of the mesh, or stay if a channel waits for a movement that is not there.
	UBOOL bStay = 0;
	for (INT Channel = First; Channel < Instance.Blends.Num(); ++Channel)
	{
		FPlaying Playing;
		if (Channel == First || Instance.Blends(Channel).BlendAlpha > 0.f)
			bStay |= GetPlaying(Channel, Playing) && !Playing.Move;
	}
	for (INT Bone = 0; Bone < NumBones; ++Bone)
	{
		Now[Bone] = Before(Bone);
		State[Bone] = bStay ? InMotion : InReference;
	}
	for (INT Channel = First; Channel < Instance.Blends.Num(); ++Channel)
		Play(Channel, Channel == First);
	MoveActorWithRoot(Owner);

	for (INT Bone = 0; Bone < NumBones; ++Bone)
	{
		if (State[Bone] == InReference || Instance.bForceRefpose)
			Now[Bone] = Reference(Bone);
		Instance.CachedOrientations(Bone) = Now[Bone].Rotation;
		Instance.CachedPositions(Bone) = Now[Bone].Position;
		Instance.SpaceBases(Bone) = FQuaternionCoords(Now[Bone].Rotation, Now[Bone].Position);
	}
	Instance.CacheActive = 1;

	// A head turns as its body does.
	if (Owner->bUseOwnerVis && Owner->Owner && Owner->Owner->Mesh)
		if (USkeletalMeshInstance* const Body = Cast<USkeletalMeshInstance>(Owner->Owner->Mesh->MeshGetInstance(Owner->Owner)))
			Instance.Directors = Body->Directors;
	ScaleBones();
	DirectBones();
	BuildSkeleton();
	unguard;
}

// =====================================================================================================================
//  The bones of an actor
// =====================================================================================================================

// The skeleton whose bones the actor takes. NULL if it has its own movements.
USkeletalMeshInstance* USkeletalMeshInstance::OwnerInstance(AActor* Owner)
{
	AActor* const Other = Owner->bAnimByOwner ? Owner->Owner : NULL;
	return Other && Other->Mesh ? Cast<USkeletalMeshInstance>(Other->Mesh->MeshGetInstance(Other)) : NULL;
}

// Bones of the same name are at the same places.
void USkeletalMeshInstance::TakeBones(USkeletalMeshInstance* Other)
{
	guard(USkeletalMeshInstance::TakeBones);
	const TArray<FMeshBone>& Bones = SkelMesh()->RefSkeleton;
	const TArray<FMeshBone>& Others = Other->SkelMesh()->RefSkeleton;
	if (AnimLinkups.Num() != 1 || AnimLinkups(0).Anim || AnimLinkups(0).Mesh != Other->OurMesh || AnimLinkups(0).CachedLinks.Num() != Bones.Num())
	{
		AnimLinkups.Empty();
		AnimLinkups.AddZeroed();
		AnimLinkups(0).Mesh = Other->OurMesh;
		for (INT Bone = 0; Bone < Bones.Num(); ++Bone)
		{
			INT Link = Others.Num() - 1;
			while (Link >= 0 && Others(Link).Name != Bones(Bone).Name)
				--Link;
			AnimLinkups(0).CachedLinks.AddItem(Link);
			if (Link < 0)
				debugf(TEXT("Warning: bone %i (%s) of %s is not in %s"), Bone, *Bones(Bone).Name, OurMesh->GetName(), Other->OurMesh->GetName());
		}
	}
	for (INT Bone = 0; Bone < Bones.Num(); ++Bone)
	{
		const INT Link = AnimLinkups(0).CachedLinks(Bone);
		SpaceBases(Bone) = Other->SpaceBases.IsValidIndex(Link) ? Other->SpaceBases(Link) : GMath.UnitCoords;
	}
	unguard;
}

// Computes the bones, once in a tick and for a moment of the movement. The vertices follow when they are drawn.
void USkeletalMeshInstance::GetFrame(AActor* Owner, FLevelSceneNode* SceneNode, FVector* Result, INT Size, INT& NumVertices, DWORD Task)
{
	guard(USkeletalMeshInstance::GetFrame);
	FUNC_CLOCK(PoseCyc, GStats.DWORDStats(GEngineStats.STATS_Mesh_PoseCycles));
	USkeletalMesh* const Mesh = SkelMesh();
	const INT NumBones = Mesh->RefSkeleton.Num();
	ValidateAnimChannel(0);

	USkeletalMeshInstance* const Other = OwnerInstance(Owner);
	const USkeletalMeshInstance* const Playing = Other ? Other : this;
	const FLOAT Frame = Playing->Blends.Num() ? Playing->Blends(0).AnimFrame : -1.f;
	UBOOL bSame = Playing->LastGTicks == GTicks && Playing->LastAnimFrame == Frame;
	if (Other && (!bSame || !Other->SpaceBases.Num()))
		Other->GetFrame(Owner->Owner, SceneNode, Result, Size, NumVertices, Task);
	LastGTicks = GTicks;
	LastAnimFrame = Frame;

	if (CachedOrientations.Num() != NumBones || SpaceBases.Num() != NumBones)
	{
		bSame = 0;
		CacheActive = 0;
		CachedOrientations.Empty(NumBones);
		CachedPositions.Empty(NumBones);
		for (INT Bone = 0; Bone < NumBones; ++Bone)
		{
			CachedOrientations.AddItem(Mesh->RefSkeleton(Bone).BonePos.Orientation);
			CachedPositions.AddItem(Mesh->RefSkeleton(Bone).BonePos.Position);
		}
		SpaceBases.Empty(NumBones);
		SpaceBases.AddZeroed(NumBones);
		for (INT Channel = 0; Channel < Blends.Num(); ++Channel)
			OurActor->SetCachedFrame(Channel, 0.f);
	}

	CachedMeshTrafo = GMath.UnitCoords * (Owner->Location + Owner->PrePivot) * Owner->Rotation * Mesh->RotOrigin
		* FScale(Mesh->Scale * Owner->DrawScale * Owner->DrawScale3D, 0.f, SHEER_None);
	CachedMeshTrafo.Origin += Mesh->Origin;

	if (Other)
	{
		TakeBones(Other);
		return;
	}
	ActualizeAnimLinkups();
	if (!bSame || GIsEditor)
	{
		VerifyAnimationPresent();
		FSkeletonPose(*this).Make(Owner);
	}

	if (SceneNode && SceneNode->Viewport->bShowBones)
	{
		DebugPivots.Empty(NumBones);
		DebugParents.Empty(NumBones);
		for (INT Bone = 0; Bone < NumBones; ++Bone)
		{
			DebugPivots.AddItem(SpaceBases(Bone).Origin);
			DebugParents.AddItem(Mesh->RefSkeleton(Bone).ParentIndex);
		}
	}
	unguard;
}

FMatrix USkeletalMeshInstance::MeshToWorld()
{
	const FMatrix ToWorld = FScaleMatrix(OurMesh->Scale * OurActor->DrawScale3D * OurActor->DrawScale)
		* FRotationMatrix(OurMesh->RotOrigin)
		* FRotationMatrix(OurActor->Rotation)
		* FTranslationMatrix(OurActor->Location + OurActor->PrePivot);
	return bForceRawOffset ? ToWorld : FTranslationMatrix(-OurMesh->Origin) * ToWorld;
}

void USkeletalMeshInstance::ForceBoneRefresh()
{
	INT NumVertices = 0;
	if (OurActor)
		GetFrame(OurActor, NULL, NULL, 0, NumVertices, GF_BonesOnly);
}

void USkeletalMeshInstance::ForceUpdate()
{
	if (!SpaceBases.Num() || LastGTicks < GTicks)
		ForceBoneRefresh();
}

// =====================================================================================================================
//  Questions about bones
// =====================================================================================================================

// Seen from the world, with axes of the length 1.
FCoords USkeletalMeshInstance::GetBoneCoords(DWORD Bone)
{
	guard(USkeletalMeshInstance::GetBoneCoords);
	ForceUpdate();
	if (!SpaceBases.IsValidIndex(Bone))
		return GMath.UnitCoords;
	const FMatrix ToWorld = MeshToWorld(), Joint = SpaceBases(Bone).Matrix() * ToWorld;
	return FCoords(ToWorld.TransformFVector(SpaceBases(Bone).Origin), Joint.GetAxis(0).SafeNormal(), Joint.GetAxis(1).SafeNormal(), Joint.GetAxis(2).SafeNormal());
	unguard;
}

FRotator USkeletalMeshInstance::GetBoneRotation(DWORD Bone, INT Space)
{
	guard(USkeletalMeshInstance::GetBoneRotation);
	ForceUpdate();
	return SpaceBases.IsValidIndex(Bone) ? (SpaceBases(Bone).Transpose() * CachedMeshTrafo).OrthoRotation() : FRotator(0, 0, 0);
	unguard;
}

FRotator USkeletalMeshInstance::GetBoneRotation(FName BoneName, INT Space)
{
	const INT Bone = MatchRefBone(BoneName);
	if (Bone >= 0)
		return GetBoneRotation((DWORD)Bone, Space);
	debugf(TEXT("GetBoneRotation: %s has no bone %s"), OurMesh->GetName(), *BoneName);
	return FRotator(0, 0, 0);
}

FVector USkeletalMeshInstance::GetRootLocation()
{
	if (CachedPositions.Num())
		return MeshToWorld().TransformFVector(CachedPositions(0));
	return OurActor ? OurActor->Location : FVector(0, 0, 0);
}

void USkeletalMeshInstance::GetRootBoneOffset(AActor* Owner, INT Channel, FLOAT FrameTime, FVector& Location, FRotator& Rotation)
{
	if (!Blends.IsValidIndex(Channel))
		return;
	const FCoords Root = GetBoneCoords(0);
	Location = Root.Origin;
	Rotation = Root.XAxis.Rotation();
	debugf(TEXT("Frame %2.1f: root at %2.1f, %2.1f, %2.1f"), FrameTime, Location.X, Location.Y, Location.Z);
}

// What the movement of a channel says about a bone at any time.
void USkeletalMeshInstance::GetCurAnimTrackRotPos(INT Channel, FLOAT FrameTime, FQuat& Rotation, FVector& Position, INT Bone)
{
	guard(USkeletalMeshInstance::GetCurAnimTrackRotPos);
	Rotation = FQuat(0, 0, 0, 0);
	Position = FVector(0, 0, 0);
	if (!Blends.IsValidIndex(Channel) || !AnimLinkups.IsValidIndex(Blends(Channel).MeshAnimIndex))
		return;
	const MeshAnimLinkup& Linkup = AnimLinkups(Blends(Channel).MeshAnimIndex);
	const MotionChunk* const Move = Linkup.Anim ? Linkup.Anim->GetMovement(Blends(Channel).AnimSequence) : NULL;
	if (Move && Bone > 0 && Linkup.CachedLinks.IsValidIndex(Bone) && Linkup.CachedLinks(Bone) > 0)
		Move->GetKey(Linkup.CachedLinks(Bone), FrameTime, SkelMesh()->RefSkeleton(Bone).BonePos.Position, Rotation, Position);
	unguard;
}
