// Animations of actors and the bones of their meshes, for scripts and for the engine.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"
#include "NativeBinding.h"

namespace
{

// The state of the mesh of an actor. NULL without a mesh.
UMeshInstance* InstanceOf(AActor* Actor)
{
	return Actor->Mesh ? Actor->Mesh->MeshGetInstance(Actor) : NULL;
}

// The same if the mesh has a skeleton.
USkeletalMeshInstance* SkeletonOf(AActor* Actor)
{
	return Actor->Mesh && Actor->Mesh->IsA(USkeletalMesh::StaticClass()) ? (USkeletalMeshInstance*)Actor->Mesh->MeshGetInstance(Actor) : NULL;
}

// What an actor plays its attachments play as well, as far as they want to.
template<class F> void ForMirrors(AActor* Actor, F&& Function)
{
	if (!Actor->bMirrorAnimToAttachments)
		return;
	for (INT Index = 0; Index < Actor->Attached.Num(); ++Index)
	{
		AActor* const Attachment = Actor->Attached(Index);
		if (Attachment && Attachment->bMirrorAnimFromOwner && !Attachment->bAnimByOwner)
			Function(Attachment);
	}
}

// Sets a value of a channel of the skeleton, and of the channels of the attachments. The attachments go first here, because the
// skeleton may set further values, again for both.
template<class T> void SetInChannel(AActor* Actor, void (USkeletalMeshInstance::*Set)(INT, T), void (AActor::*SetForActor)(INT, T), INT Channel, T Value)
{
	ForMirrors(Actor, [&](AActor* Attachment) { (Attachment->*SetForActor)(Channel, Value); });
	if (USkeletalMeshInstance* const Skeleton = Cast<USkeletalMeshInstance>(Actor->MeshInstance))
		(Skeleton->*Set)(Channel, Value);
}

} // namespace

/*-----------------------------------------------------------------------------
	Playing.
-----------------------------------------------------------------------------*/

// There is no time for the way from the old pose into the new one: the game looks right only without it.
void AActor::PlayAnim(INT Channel, FName SequenceName, FLOAT PlayAnimRate, FLOAT TweenTime, INT Loop)
{
	guard(AActor::PlayAnim);
	if (!Mesh)
		return;
	if (UMeshInstance* const Instance = InstanceOf(this))
		Instance->PlayAnim(Channel, SequenceName, PlayAnimRate, 0.f, Loop);
	ForMirrors(this, [&](AActor* Attachment) { Attachment->PlayAnim(Channel, SequenceName, PlayAnimRate, 0.f, Loop); });
	unguard;
}

void AActor::StopAnimating(UBOOL ClearAllButBase)
{
	UMeshInstance* const Instance = InstanceOf(this);
	if (USkeletalMeshInstance* const Skeleton = Cast<USkeletalMeshInstance>(Instance))
		Skeleton->StopAnimating(ClearAllButBase);
	else if (Instance)
		Instance->StopAnimating();
	ForMirrors(this, [&](AActor* Attachment) { Attachment->StopAnimating(ClearAllButBase); });
}

void AActor::FreezeAnimAt(FLOAT Time, INT Channel)
{
	if (UMeshInstance* const Instance = InstanceOf(this))
		Instance->FreezeAnimAt(Time, Channel);
	ForMirrors(this, [&](AActor* Attachment) { Attachment->FreezeAnimAt(Time, Channel); });
}

void AActor::SetAnimFrame(INT Channel, FLOAT NewFrame, INT UnitFlag)
{
	if (UMeshInstance* const Instance = InstanceOf(this))
		Instance->SetAnimFrame(Channel, NewFrame, UnitFlag);
	ForMirrors(this, [&](AActor* Attachment) { Attachment->SetAnimFrame(Channel, NewFrame, UnitFlag); });
}

// The seconds that are left of an animation, from a place between 0 and 1 on.
FLOAT AActor::GetAnimDuration(FName SequenceName, FLOAT PlayAnimRate, FLOAT CurrentFrame)
{
	UMeshInstance* const Instance = InstanceOf(this);
	if (!Instance)
		return 0.f;
	const HMeshAnim Sequence = Instance->GetAnimNamed(SequenceName);
	const FLOAT Frames = Instance->AnimGetFrameCount(Sequence);
	const FLOAT Rate = Instance->AnimGetRate(Sequence) * PlayAnimRate;
	return Rate ? (Frames - CurrentFrame * Frames) / Rate : 0.f;
}

/*-----------------------------------------------------------------------------
	Channels. Several animations play at a time, each on a part of the skeleton.
-----------------------------------------------------------------------------*/

#define CHANNEL_VALUE(Function, Type) \
	void AActor::Function(INT Channel, Type Value) \
	{ \
		SetInChannel<Type>(this, &USkeletalMeshInstance::Function, &AActor::Function, Channel, Value); \
	}

CHANNEL_VALUE(SetAnimSequence, FName)
CHANNEL_VALUE(SetAnimRate, FLOAT)
CHANNEL_VALUE(ScaleAnimRate, FLOAT)
CHANNEL_VALUE(SetOrigRate, FLOAT)
CHANNEL_VALUE(SetOldAnimRate, FLOAT)
CHANNEL_VALUE(SetTweenRate, FLOAT)
CHANNEL_VALUE(SetTweenProgress, FLOAT)
CHANNEL_VALUE(SetAnimLast, FLOAT)
CHANNEL_VALUE(SetAnimLoop, UBOOL)
CHANNEL_VALUE(SetAnimFinished, UBOOL)
CHANNEL_VALUE(SetAnimNotify, UBOOL)
CHANNEL_VALUE(SetNotifyIgnore, UBOOL)
CHANNEL_VALUE(SetMeshAnimIndex, INT)
CHANNEL_VALUE(SetStartBone, INT)
CHANNEL_VALUE(SetGlobalPose, UBOOL)
CHANNEL_VALUE(SetCachedSeq, FName)
CHANNEL_VALUE(SetCachedFrame, FLOAT)
CHANNEL_VALUE(SetBlendAlpha, FLOAT)
CHANNEL_VALUE(SetBlendInTime, FLOAT)
CHANNEL_VALUE(SetBlendOutTime, FLOAT)
CHANNEL_VALUE(SetBlendTargetAlpha, FLOAT)
CHANNEL_VALUE(SetBlendTargetInterval, FLOAT)
CHANNEL_VALUE(SetTimedBlend, UBOOL)
#undef CHANNEL_VALUE

void AActor::UpdateBlendAlpha(INT Channel, FLOAT GoalAlpha, FLOAT StepSize)
{
	ForMirrors(this, [&](AActor* Attachment) { Attachment->UpdateBlendAlpha(Channel, GoalAlpha, StepSize); });
	if (USkeletalMeshInstance* const Skeleton = Cast<USkeletalMeshInstance>(MeshInstance))
		Skeleton->UpdateBlendAlpha(Channel, GoalAlpha, StepSize);
}

void AActor::BlendToAlpha(INT Channel, FLOAT TargetAlpha, FLOAT TimeInterval)
{
	ForMirrors(this, [&](AActor* Attachment) { Attachment->BlendToAlpha(Channel, TargetAlpha, TimeInterval); });
	if (USkeletalMeshInstance* const Skeleton = SkeletonOf(this))
		Skeleton->BlendToAlpha(Channel, TargetAlpha, TimeInterval);
}

UBOOL AActor::SetBlendParams(INT Channel, FLOAT BlendAlpha, FLOAT InTime, FLOAT OutTime, FName StartBoneName, UBOOL bGlobalPose)
{
	ForMirrors(this, [&](AActor* Attachment) { Attachment->SetBlendParams(Channel, BlendAlpha, InTime, OutTime, StartBoneName, bGlobalPose); });
	USkeletalMeshInstance* const Skeleton = SkeletonOf(this);
	return Skeleton && Skeleton->SetBlendParams(Channel, BlendAlpha, InTime, OutTime, StartBoneName, bGlobalPose);
}

UBOOL AActor::EnableChannelNotify(INT Channel, INT Switch)
{
	ForMirrors(this, [&](AActor* Attachment) { Attachment->EnableChannelNotify(Channel, Switch); });
	USkeletalMeshInstance* const Skeleton = Cast<USkeletalMeshInstance>(MeshInstance);
	return Skeleton && Skeleton->EnableChannelNotify(Channel, Switch);
}

// Without another actor it is a copy into another channel of the same one.
void AActor::CopyAnimation(INT SrcChannel, INT DestChannel, AActor* DestActor)
{
	// The attachments go first: with one and the same target the animation of the actor itself has to stay.
	ForMirrors(this, [&](AActor* Attachment) { Attachment->CopyAnimation(SrcChannel, DestChannel, DestActor); });
	USkeletalMeshInstance* const Skeleton = Cast<USkeletalMeshInstance>(MeshInstance);
	if (Skeleton && (!DestActor || Cast<USkeletalMeshInstance>(DestActor->MeshInstance)))
		Skeleton->CopyAnimation(SrcChannel, DestChannel, DestActor);
}

/*-----------------------------------------------------------------------------
	Functions of the scripts.
-----------------------------------------------------------------------------*/

namespace Natives
{

// Meshes.

static FString GetMeshName(AActor* Actor)
{
	return Actor->Mesh ? Actor->Mesh->GetName() : TEXT("");
}

static void LinkSkelAnim(AActor* Actor, UMeshAnimation* Animation, USkeletalMesh* NewMesh)
{
	USkeletalMeshInstance* const Skeleton = SkeletonOf(Actor);
	if (!Skeleton)
		debugf(NAME_Warning, TEXT("%s has no skeleton that could get the animations %s"), Actor->GetName(), Animation ? Animation->GetName() : TEXT("None"));
	else if (!Skeleton->SetSkelAnim(Animation, NewMesh))
		debugf(TEXT("The animations %s do not fit to %s"), Animation ? Animation->GetName() : TEXT("None"), Actor->GetName());
}

// With bKeepAnim the new mesh goes on with the animation of the old one.
static void LinkMesh(AActor* Actor, UMesh* NewMesh, UBOOL bKeepAnim)
{
	if (Actor->Mesh == NewMesh)
		return;
	if (bKeepAnim && NewMesh && NewMesh->IsA(USkeletalMesh::StaticClass()))
		if (USkeletalMeshInstance* const Skeleton = SkeletonOf(Actor))
			Skeleton->SetMesh(NewMesh);
	Actor->Mesh = NewMesh;
	Actor->bNetDirty = 1;
}

// Animations.

static void PlayAnim(AActor* Actor, FName Sequence, Script::Optional<FLOAT> Rate, FLOAT TweenTime, INT Channel)
{
	if (Sequence != NAME_None)
		Actor->PlayAnim(Channel, Sequence, Rate.Or(1.f), TweenTime, 0);
}

static void LoopAnim(AActor* Actor, FName Sequence, Script::Optional<FLOAT> Rate, FLOAT TweenTime, INT Channel)
{
	if (Sequence != NAME_None)
		Actor->PlayAnim(Channel, Sequence, Rate.Or(1.f), TweenTime, 1);
}

static void TweenAnim(AActor* Actor, FName Sequence, FLOAT TweenTime, INT Channel)
{
	if (Sequence != NAME_None)
		Actor->PlayAnim(Channel, Sequence, 0.f, TweenTime, 0);
}

static void SetAnimFrame(AActor* Actor, FLOAT Frame, INT Channel, INT UnitFlag)
{
	Actor->SetAnimFrame(Channel, Frame, UnitFlag);
}

static UBOOL IsTweening(AActor* Actor, INT Channel)
{
	UMeshInstance* const Instance = InstanceOf(Actor);
	return Instance && Instance->IsAnimTweening(Channel);
}

static UBOOL HasAnim(AActor* Actor, FName Sequence, FFrame& Stack)
{
	UMeshInstance* const Instance = InstanceOf(Actor);
	if (!Instance)
		Stack.Logf(TEXT("HasAnim: %s has no mesh"), Actor->GetName());
	return Instance && Instance->GetAnimNamed(Sequence) != NULL;
}

static FLOAT GetAnimDuration(AActor* Actor, FName Sequence, Script::Optional<FLOAT> Rate, FLOAT CurrentFrame)
{
	return Actor->GetAnimDuration(Sequence, Rate.Or(1.f), CurrentFrame);
}

static void GetAnimParams(AActor* Actor, INT Channel, FName& Sequence, FLOAT& Frame, FLOAT& Rate, FLOAT& Alpha)
{
	UMeshInstance* const Instance = InstanceOf(Actor);
	USkeletalMeshInstance* const Skeleton = Cast<USkeletalMeshInstance>(Instance);
	Sequence = Instance ? Instance->GetActiveAnimSequence(Channel) : FName(NAME_None);
	Frame = Instance ? Instance->GetActiveAnimFrame(Channel) : 0.f;
	Rate = Instance ? Instance->GetActiveAnimRate(Channel) : 0.f;
	Alpha = Skeleton ? Skeleton->GetBlendAlpha(Channel) : 0.f;
}

// Whether the animation that a channel plays belongs to a group.
static UBOOL AnimIsInGroup(AActor* Actor, INT Channel, FName Group)
{
	UMeshInstance* const Instance = InstanceOf(Actor);
	const FName Sequence = Instance ? Instance->GetActiveAnimSequence(Channel) : FName(NAME_None);
	const HMeshAnim Found = Sequence != NAME_None ? Instance->GetAnimNamed(Sequence) : NULL;
	return Found && Instance->AnimIsInGroup(Found, Group);
}

static void AnimBlendParams(AActor* Actor, INT Channel, FLOAT Alpha, FLOAT InTime, FLOAT OutTime, FName BoneName, UBOOL bGlobalPose)
{
	Actor->SetBlendParams(Channel, Alpha, InTime, OutTime, BoneName, bGlobalPose);
}

static void AnimBlendToAlpha(AActor* Actor, INT Channel, FLOAT TargetAlpha, FLOAT TimeInterval)
{
	Actor->BlendToAlpha(Channel, TargetAlpha, TimeInterval);
}

static void GetBlendAlphaInfo(AActor* Actor, INT Channel, FLOAT& Alpha, FLOAT& TargetAlpha, FLOAT& RemainingTime)
{
	Alpha = TargetAlpha = RemainingTime = 0.f;
	USkeletalMeshInstance* const Skeleton = SkeletonOf(Actor);
	if (!Skeleton || !Skeleton->ValidateAnimChannel(Channel))
		return;
	const MeshAnimChannel& Blend = Skeleton->Blends(Channel);
	Alpha = Blend.BlendAlpha;
	TargetAlpha = Blend.BlendTargetAlpha;
	RemainingTime = Blend.BlendTargetInterval;
}

static void CopyAnimation(AActor* Actor, INT Source, INT Target, Script::Optional<AActor*> TargetActor)
{
	Actor->CopyAnimation(Source, Target, TargetActor.Or(Actor));
}

// Events of animations.

static void EnableChannelNotify(AActor* Actor, INT Channel, Script::Optional<INT> Switch)
{
	Actor->EnableChannelNotify(Channel, Switch.Or(1));
}

// The channel of the last one.
static INT GetNotifyChannel(AActor* Actor)
{
	USkeletalMeshInstance* const Skeleton = SkeletonOf(Actor);
	return Skeleton ? Skeleton->LastNotifyStage : 0;
}

// Bones.

static void BoneRefresh(AActor* Actor)
{
	if (USkeletalMeshInstance* const Skeleton = SkeletonOf(Actor))
		Skeleton->ForceBoneRefresh();
	else
		debugf(TEXT("%s has no skeleton for BoneRefresh"), Actor->GetName());
}

static UBOOL HasBone(AActor* Actor, FName BoneName)
{
	USkeletalMeshInstance* const Skeleton = SkeletonOf(Actor);
	return Skeleton && Skeleton->MatchRefBone(BoneName) >= 0;
}

// An unknown bone is the root.
static FCoords GetBoneCoords(AActor* Actor, FName BoneName)
{
	USkeletalMeshInstance* const Skeleton = SkeletonOf(Actor);
	return Skeleton ? Skeleton->GetBoneCoords(Max(Skeleton->MatchRefBone(BoneName), 0)) : GMath.UnitCoords;
}

static FRotator GetBoneRotation(AActor* Actor, FName BoneName, INT Space)
{
	USkeletalMeshInstance* const Skeleton = SkeletonOf(Actor);
	if (!Skeleton)
		return FRotator(0, 0, 0);
	const INT Bone = Skeleton->MatchRefBone(BoneName);
	if (Bone >= 0)
		return Skeleton->GetBoneRotation((DWORD)Bone, Space);
	debugf(TEXT("GetBoneRotation: %s has no bone %s"), Actor->GetName(), *BoneName);
	return FRotator(0, 0, 0);
}

static FVector GetRootLocation(AActor* Actor)
{
	USkeletalMeshInstance* const Skeleton = SkeletonOf(Actor);
	return Skeleton ? Skeleton->GetRootLocation() : FVector(0, 0, 0);
}

static void SetBoneScale(AActor* Actor, INT Slot, Script::Optional<FLOAT> Scale, FName BoneName)
{
	if (USkeletalMeshInstance* const Skeleton = SkeletonOf(Actor))
		Skeleton->SetBoneScale(Slot, Scale.Or(1.f), BoneName);
}

static void SetBoneLocation(AActor* Actor, FName BoneName, FVector Move, Script::Optional<FLOAT> Alpha)
{
	if (USkeletalMeshInstance* const Skeleton = SkeletonOf(Actor))
		Skeleton->SetBoneLocation(BoneName, Move, Alpha.Or(1.f));
}

static void SetBoneRotation(AActor* Actor, FName BoneName, FRotator Turn, INT Space, Script::Optional<FLOAT> Alpha)
{
	if (USkeletalMeshInstance* const Skeleton = SkeletonOf(Actor))
		Skeleton->SetBoneRotation(BoneName, Turn, Space, Alpha.Or(1.f));
}

static void SetBoneDirection(AActor* Actor, FName BoneName, FRotator Turn, FVector Move, Script::Optional<FLOAT> Alpha, INT Space)
{
	if (USkeletalMeshInstance* const Skeleton = SkeletonOf(Actor))
		Skeleton->SetBoneDirection(BoneName, Turn, Move, Alpha.Or(1.f), Space);
}

// Whether a bone or one of its parents is scaled to nothing. The root does not count.
static bool IsBoneGone(USkeletalMeshInstance* Skeleton, USkeletalMesh* Mesh, INT Bone)
{
	for (; Bone > 0; Bone = Mesh->RefSkeleton(Bone).ParentIndex)
		for (INT Index = 0; Index < Skeleton->Scalers.Num(); ++Index)
			if (Skeleton->Scalers(Index).Bone == Bone && Skeleton->Scalers(Index).ScaleUniform == 0.f)
				return true;
	return false;
}

// The nearest one of the named bones to a place, or to a line that starts there and goes in the direction of Ray. PreferredBone
// wins if it is within PreferredDistance.
static FName GetClosestBone(AActor* Actor, FVector Place, FVector Ray, FLOAT& Distance, FName PreferredBone, FLOAT PreferredDistance)
{
	const FVector Direction = Ray.SafeNormal();
	const auto SquaredDistance = [&](const FVector& Point)
	{
		const FVector Way = Point - Place;
		return (Way - Direction * Max(Way | Direction, 0.f)).SizeSquared();
	};
	FName Best = NAME_None;
	FLOAT BestSquared = 1.e12f;

	if (USkeletalMeshInstance* const Skeleton = SkeletonOf(Actor))
	{
		USkeletalMesh* const Mesh = (USkeletalMesh*)Actor->Mesh;
		if (!Skeleton->SpaceBases.Num() || Skeleton->LastGTicks < GTicks)
		{
			INT Vertices;
			Skeleton->GetFrame(Actor, NULL, NULL, 0, Vertices, GF_BonesOnly);
		}
		const FMatrix ToWorld = Skeleton->MeshToWorld();
		for (INT Index = 0; Index < Mesh->TagAliases.Num(); ++Index)
		{
			const FName Name = Mesh->TagAliases(Index);
			const INT Bone = Skeleton->MatchRefBone(Name);
			if (Bone < 0 || Bone >= Skeleton->SpaceBases.Num() || IsBoneGone(Skeleton, Mesh, Bone))
				continue;
			const FLOAT Squared = SquaredDistance(ToWorld.TransformFVector(Skeleton->SpaceBases(Bone).Origin));
			const bool bPreferred = PreferredBone != NAME_None && Name == PreferredBone && Squared <= Square(PreferredDistance);
			if (Squared < BestSquared || bPreferred)
			{
				Best = Name;
				BestSquared = Squared;
			}
			if (bPreferred)
				break;
		}
	}
	else if (UMeshInstance* const Instance = InstanceOf(Actor))
	{
		// Other meshes have places for attachments instead.
		for (INT Index = 0; Index < Instance->GetAttachCount(); ++Index)
		{
			FName Name;
			FMatrix Matrix;
			if (!Instance->GetAttachIdx(Index, Name, Matrix))
				continue;
			const FLOAT Squared = (Matrix.GetOrigin() - Place).SizeSquared();
			if (Squared < BestSquared)
			{
				Best = Name;
				BestSquared = Squared;
			}
		}
	}
	if (Best != NAME_None)
		Distance = appSqrt(BestSquared);
	return Best;
}

} // namespace Natives

SCRIPT_CODE(AActor, GetMeshName)
SCRIPT_CODE(AActor, LinkSkelAnim)
SCRIPT_CODE(AActor, LinkMesh)
SCRIPT_CODE(AActor, PlayAnim)
SCRIPT_CODE(AActor, LoopAnim)
SCRIPT_CODE(AActor, TweenAnim)
SCRIPT_BODY(AActor, IsAnimating)
SCRIPT_BODY(AActor, StopAnimating)
SCRIPT_BODY(AActor, FreezeAnimAt)
SCRIPT_CODE(AActor, SetAnimFrame)
SCRIPT_CODE(AActor, IsTweening)
SCRIPT_CODE(AActor, HasAnim)
SCRIPT_CODE(AActor, GetAnimDuration)
SCRIPT_CODE(AActor, GetAnimParams)
SCRIPT_CODE(AActor, AnimIsInGroup)
SCRIPT_CODE(AActor, AnimBlendParams)
SCRIPT_CODE(AActor, AnimBlendToAlpha)
SCRIPT_CODE(AActor, GetBlendAlphaInfo)
SCRIPT_CODE(AActor, CopyAnimation)
SCRIPT_CODE(AActor, EnableChannelNotify)
SCRIPT_CODE(AActor, GetNotifyChannel)
SCRIPT_CODE(AActor, BoneRefresh)
SCRIPT_CODE(AActor, HasBone)
SCRIPT_CODE(AActor, GetBoneCoords)
SCRIPT_CODE(AActor, GetBoneRotation)
SCRIPT_CODE(AActor, GetRootLocation)
SCRIPT_CODE(AActor, SetBoneScale)
SCRIPT_CODE(AActor, SetBoneLocation)
SCRIPT_CODE(AActor, SetBoneRotation)
SCRIPT_CODE(AActor, SetBoneDirection)
SCRIPT_CODE(AActor, GetClosestBone)
