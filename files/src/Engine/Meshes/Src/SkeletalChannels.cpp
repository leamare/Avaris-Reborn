// Skeletons: linked sets of movements, and playing them on channels.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "Engine.h"

IMPLEMENT_CLASS(USkeletalMeshInstance)

enum
{
	MAX_CHANNELS	= 256,
	MAX_CONTROLLERS	= 256,
};

static const FMeshAnimSeq* Sequence(HMeshAnim Anim)		{ return (const FMeshAnimSeq*)Anim; }

void USkeletalMeshInstance::Serialize(FArchive& Ar)
{
	guard(USkeletalMeshInstance::Serialize);
	Super::Serialize(Ar);
	if (!Ar.IsPersistent())
	{
		Ar << Blends << Scalers << Directors << CurrentLODLevel << LastLodFactor;
		Ar << CachedOrientations << CachedPositions << DebugPivots << DebugParents << SpaceBases;
	}
	unguardobj;
}

// The movements go on with the bones of the new mesh.
void USkeletalMeshInstance::SetMesh(UMesh* Mesh)
{
	Super::SetMesh(Mesh);
	CachedOrientations.Empty();
	CachedPositions.Empty();
	SpaceBases.Empty();
	Scalers.Empty();
	Directors.Empty();
	WorldSpacers.Empty();
	CacheActive = 0;
	if (OurMesh)
		ActualizeAnimLinkups();
}

// =====================================================================================================================
//  Sets of movements
// =====================================================================================================================

void USkeletalMeshInstance::LinkBones(MeshAnimLinkup& Linkup)
{
	guard(USkeletalMeshInstance::LinkBones);
	const TArray<FMeshBone>& Bones = SkelMesh()->RefSkeleton;
	const TArray<FNamedBone>& Tracks = Linkup.Anim->RefBones;
	TArray<INT> Missing;
	Linkup.Mesh = OurMesh;
	Linkup.CachedLinks.Empty(Bones.Num());
	for (INT Bone = 0; Bone < Bones.Num(); ++Bone)
	{
		INT Track = 0;
		while (Track < Tracks.Num() && Tracks(Track).Name != Bones(Bone).Name)
			++Track;
		if (Track == Tracks.Num())
		{
			Track = INDEX_NONE;
			Missing.AddItem(Bone);
		}
		Linkup.CachedLinks.AddItem(Track);
	}
	if (Missing.Num() == Bones.Num())
		debugf(TEXT("Warning: %s has no movements for any bone of %s"), Linkup.Anim->GetName(), OurMesh->GetName());
	else if (GIsEditor)
		for (INT Index = 0; Index < Missing.Num(); ++Index)
			debugf(TEXT("%s has no movements for bone %i (%s) of %s"), Linkup.Anim->GetName(), Missing(Index), *Bones(Missing(Index)).Name, OurMesh->GetName());
	unguard;
}

void USkeletalMeshInstance::ActualizeAnimLinkups()
{
	for (INT Index = 0; Index < AnimLinkups.Num(); ++Index)
		if (AnimLinkups(Index).Anim && AnimLinkups(Index).Mesh != OurMesh)
			LinkBones(AnimLinkups(Index));
}

UBOOL USkeletalMeshInstance::SetSkelAnim(UMeshAnimation* Animation, USkeletalMesh* ReferenceMesh)
{
	guard(USkeletalMeshInstance::SetSkelAnim);
	if (!Animation)
		return 1;
	for (INT Index = 0; Index < AnimLinkups.Num(); ++Index)
		if (AnimLinkups(Index).Anim == Animation)
		{
			ActualizeAnimLinkups();
			return 1;
		}
	MeshAnimLinkup& New = AnimLinkups(AnimLinkups.AddZeroed());
	New.Anim = Animation;
	New.RefMesh = ReferenceMesh;
	ActualizeAnimLinkups();
	return 1;
	unguard;
}

void USkeletalMeshInstance::ClearSkelAnims()			{ AnimLinkups.Empty(); }

void USkeletalMeshInstance::VerifyAnimationPresent()
{
	if (!AnimLinkups.Num() && OurMesh && SkelMesh()->DefaultAnim)
		SetSkelAnim(SkelMesh()->DefaultAnim, SkelMesh()->DefaultRefMesh);
}

INT USkeletalMeshInstance::FindLinkup(FName Name)
{
	VerifyAnimationPresent();
	for (INT Index = 0; Index < AnimLinkups.Num(); ++Index)
		if (AnimLinkups(Index).Anim && AnimLinkups(Index).Anim->FindSequence(Name) != INDEX_NONE)
			return Index;
	return INDEX_NONE;
}

UMeshAnimation* USkeletalMeshInstance::FindAnimObjectForSequence(FName Name)
{
	const INT Index = FindLinkup(Name);
	return Index == INDEX_NONE ? NULL : AnimLinkups(Index).Anim;
}

UMeshAnimation* USkeletalMeshInstance::CurrentSkelAnim(INT Channel)
{
	VerifyAnimationPresent();
	const INT Index = Blends.IsValidIndex(Channel) ? Blends(Channel).MeshAnimIndex : INDEX_NONE;
	return AnimLinkups.IsValidIndex(Index) && AnimLinkups(Index).Anim ? AnimLinkups(Index).Anim : SkelMesh()->DefaultAnim;
}

FMeshAnimSeq* USkeletalMeshInstance::GetAnimSeq(FName Name)
{
	UMeshAnimation* const Set = FindAnimObjectForSequence(Name);
	return Set ? Set->GetAnimSeq(Name) : NULL;
}

INT USkeletalMeshInstance::GetAnimCount()
{
	VerifyAnimationPresent();
	INT Count = 0;
	for (INT Index = 0; Index < AnimLinkups.Num(); ++Index)
		if (AnimLinkups(Index).Anim)
			Count += AnimLinkups(Index).Anim->AnimSeqs.Num();
	return Count;
}

// Only those of one set.
HMeshAnim USkeletalMeshInstance::GetAnimIndexed(INT Index)
{
	UMeshAnimation* const Set = CurrentSkelAnim(0);
	return Set && Set->AnimSeqs.IsValidIndex(Index) ? &Set->AnimSeqs(Index) : NULL;
}

HMeshAnim USkeletalMeshInstance::GetAnimNamed(FName Name)								{ return GetAnimSeq(Name); }
FName USkeletalMeshInstance::AnimGetName(HMeshAnim Anim)								{ return Anim ? Sequence(Anim)->Name : FName(NAME_None); }
FName USkeletalMeshInstance::AnimGetGroup(HMeshAnim Anim)								{ return Anim && Sequence(Anim)->Groups.Num() ? Sequence(Anim)->Groups(0) : FName(NAME_None); }
UBOOL USkeletalMeshInstance::AnimIsInGroup(HMeshAnim Anim, FName Group)					{ return Anim && Sequence(Anim)->Groups.FindItemIndex(Group) != INDEX_NONE; }
FLOAT USkeletalMeshInstance::AnimGetFrameCount(HMeshAnim Anim)							{ return Anim ? Sequence(Anim)->NumFrames : 0; }
FLOAT USkeletalMeshInstance::AnimGetRate(HMeshAnim Anim)								{ return Anim ? Sequence(Anim)->Rate : 0.f; }
INT USkeletalMeshInstance::AnimGetNotifyCount(HMeshAnim Anim)							{ return Anim ? Sequence(Anim)->Notifys.Num() : 0; }
FLOAT USkeletalMeshInstance::AnimGetNotifyTime(HMeshAnim Anim, INT Index)				{ return Anim ? Sequence(Anim)->Notifys(Index).Time : 0.f; }
const TCHAR* USkeletalMeshInstance::AnimGetNotifyText(HMeshAnim Anim, INT Index)		{ return Anim ? *Sequence(Anim)->Notifys(Index).Function : NULL; }
UAnimNotify* USkeletalMeshInstance::AnimGetNotifyObject(HMeshAnim Anim, INT Index)		{ return Anim ? Sequence(Anim)->Notifys(Index).NotifyObject : NULL; }

// =====================================================================================================================
//  Channels. A value that is set for the actor goes to the actors that show the same movements, too.
// =====================================================================================================================

UBOOL USkeletalMeshInstance::ValidateAnimChannel(INT Channel)
{
	if (Channel < 0 || Channel > MAX_CHANNELS)
		return 0;
	if (Blends.Num() <= Channel)
		Blends.AddZeroed(Channel + 1 - Blends.Num());
	return 1;
}

FName USkeletalMeshInstance::GetAnimSequence(INT Channel)			{ return Blends.IsValidIndex(Channel) ? Blends(Channel).AnimSequence : FName(NAME_None); }
FLOAT USkeletalMeshInstance::GetAnimFrame(INT Channel)				{ return Blends.IsValidIndex(Channel) ? Blends(Channel).AnimFrame : 0.f; }
FLOAT USkeletalMeshInstance::GetBlendAlpha(INT Channel)				{ return Blends.IsValidIndex(Channel) ? Blends(Channel).BlendAlpha : 0.f; }
FName USkeletalMeshInstance::GetActiveAnimSequence(INT Channel)		{ return GetAnimSequence(Channel); }
FLOAT USkeletalMeshInstance::GetActiveAnimRate(INT Channel)			{ return Blends.IsValidIndex(Channel) ? Blends(Channel).AnimRate : 0.f; }
FLOAT USkeletalMeshInstance::GetActiveAnimFrame(INT Channel)		{ return GetAnimFrame(Channel); }
UBOOL USkeletalMeshInstance::IsAnimLooping(INT Channel)				{ return Blends.IsValidIndex(Channel) && Blends(Channel).bAnimLoop; }
UBOOL USkeletalMeshInstance::IsAnimPastLastFrame(INT Channel)		{ return Blends.IsValidIndex(Channel) && Blends(Channel).AnimFrame >= Blends(Channel).AnimLast; }
UBOOL USkeletalMeshInstance::IsAnimTweening(INT Channel)			{ return IsAnimating(Channel) && Blends(Channel).AnimFrame < 0.f; }

UBOOL USkeletalMeshInstance::IsAnimating(INT Channel)
{
	if (!Blends.IsValidIndex(Channel) || Blends(Channel).AnimSequence == NAME_None)
		return 0;
	return (Blends(Channel).AnimFrame >= 0.f ? Blends(Channel).AnimRate : Blends(Channel).TweenRate) != 0.f;
}

FLOAT USkeletalMeshInstance::GetAnimRateOnChannel(INT Channel)
{
	const FMeshAnimSeq* const Playing = GetAnimSeq(GetAnimSequence(Channel));
	return Playing && Playing->Rate != 0.f ? Playing->Rate : 30.f;
}

void USkeletalMeshInstance::SetAnimSequence(INT Channel, FName Name)
{
	guard(USkeletalMeshInstance::SetAnimSequence);
	if (!Blends.IsValidIndex(Channel))
		return;
	Blends(Channel).AnimSequence = Name;
	const FMeshAnimSeq* const New = GetAnimSeq(Name);
	OurActor->SetOrigRate(Channel, New && New->NumFrames ? New->Rate / New->NumFrames : 0.f);
	if (!New && Name != NAME_None)
		debugf(TEXT("SetAnimSequence: there is no '%s' for mesh '%s' (channel %i)"), *Name, OurMesh->GetName(), Channel);
	unguard;
}

void USkeletalMeshInstance::SetAnimFrame(INT Channel, FLOAT Frame, INT bFrameNumber)
{
	const FMeshAnimSeq* const Playing = bFrameNumber ? GetAnimSeq(GetAnimSequence(Channel)) : NULL;
	SetValue(Channel, &MeshAnimChannel::AnimFrame, Playing && Playing->NumFrames > 1 ? Frame / (Playing->NumFrames - 1) : Frame);
}

void USkeletalMeshInstance::ScaleAnimRate(INT Channel, FLOAT Scale)
{
	if (Blends.IsValidIndex(Channel))
		Blends(Channel).AnimRate = Scale * Blends(Channel).OrigRate;
}

void USkeletalMeshInstance::SetBlendAlpha(INT Channel, FLOAT Alpha)
{
	SetValue(Channel, &MeshAnimChannel::BlendAlpha, Clamp(Alpha, 0.f, 1.f));
}

UBOOL USkeletalMeshInstance::SetBlendParams(INT Channel, FLOAT BlendAlpha, FLOAT InTime, FLOAT OutTime, FName StartBoneName, UBOOL bGlobalPose)
{
	guard(USkeletalMeshInstance::SetBlendParams);
	if (!ValidateAnimChannel(Channel))
		return 0;
	if (!Channel)
	{
		debugf(TEXT("Warning: channel 0 of %s cannot be blended"), GetName());
		return 0;
	}
	// Below 0 it stays as it is.
	if (BlendAlpha >= 0.f)
		OurActor->SetBlendAlpha(Channel, BlendAlpha);
	OurActor->SetBlendInTime(Channel, Min(InTime, 1.f));
	OurActor->SetBlendOutTime(Channel, Min(OutTime, 1.f));
	OurActor->SetStartBone(Channel, Max(MatchRefBone(StartBoneName), 0));
	OurActor->SetGlobalPose(Channel, bGlobalPose != 0);
	OurActor->SetTimedBlend(Channel, 0);
	return 1;
	unguard;
}

void USkeletalMeshInstance::BlendToAlpha(INT Channel, FLOAT TargetAlpha, FLOAT Interval)
{
	if (!Blends.IsValidIndex(Channel))
		return;
	const UBOOL bTimed = Interval != 0.f && TargetAlpha != Blends(Channel).BlendAlpha;
	if (Interval == 0.f)
		OurActor->SetBlendAlpha(Channel, TargetAlpha);
	if (bTimed)
	{
		OurActor->SetBlendTargetAlpha(Channel, TargetAlpha);
		OurActor->SetBlendTargetInterval(Channel, Interval);
	}
	OurActor->SetTimedBlend(Channel, bTimed);
}

void USkeletalMeshInstance::UpdateBlendAlpha(INT Channel, FLOAT GoalAlpha, FLOAT StepSize)
{
	if (!Blends.IsValidIndex(Channel))
		return;
	const FLOAT Alpha = Blends(Channel).BlendAlpha;
	if (Abs(Alpha - GoalAlpha) <= StepSize)
		OurActor->SetBlendAlpha(Channel, GoalAlpha);
	else
		OurActor->SetBlendAlpha(Channel, GoalAlpha > Alpha ? Alpha + StepSize : Alpha - StepSize);
}

// The part of the skeleton and what is kept for the next movement stay those of the target.
void USkeletalMeshInstance::CopyAnimation(INT Source, INT Target, AActor* TargetActor)
{
	guard(USkeletalMeshInstance::CopyAnimation);
	USkeletalMeshInstance* const Other = Cast<USkeletalMeshInstance>((TargetActor ? TargetActor : OurActor)->MeshInstance);
	if (!Blends.IsValidIndex(Source) || !Other || !Other->ValidateAnimChannel(Target))
		return;
	const MeshAnimChannel& From = Blends(Source);
	MeshAnimChannel& To = Other->Blends(Target);
	To.AnimSequence = From.AnimSequence;
	To.MeshAnimIndex = From.MeshAnimIndex;
	To.AnimFrame = From.AnimFrame;
	To.AnimLast = From.AnimLast;
	To.AnimRate = From.AnimRate;
	To.OrigRate = From.OrigRate;
	To.OldAnimRate = From.OldAnimRate;
	To.TweenRate = From.TweenRate;
	To.bAnimNotify = From.bAnimNotify;
	To.bAnimFinished = From.bAnimFinished;
	To.bAnimLoop = From.bAnimLoop;
	To.BlendAlpha = From.BlendAlpha;
	To.bTimedBlend = From.bTimedBlend;
	To.BlendTargetAlpha = From.BlendTargetAlpha;
	To.BlendTargetInterval = From.BlendTargetInterval;
	unguard;
}

UBOOL USkeletalMeshInstance::EnableChannelNotify(INT Channel, INT Switch)
{
	if (!ValidateAnimChannel(Channel))
		return 0;
	OurActor->SetNotifyIgnore(Channel, !Switch);
	return 1;
}

// =====================================================================================================================
//  Playing
// =====================================================================================================================

UBOOL USkeletalMeshInstance::PlayAnim(INT Channel, FName Name, FLOAT Rate, FLOAT TweenTime, UBOOL bLoop)
{
	guard(USkeletalMeshInstance::PlayAnim);
	if (!ValidateAnimChannel(Channel))
	{
		debugf(TEXT("PlayAnim: %s has no channel %i"), GetName(), Channel);
		return 0;
	}
	const INT Set = FindLinkup(Name);
	const FMeshAnimSeq* const New = Set == INDEX_NONE ? NULL : AnimLinkups(Set).Anim->GetAnimSeq(Name);
	if (!New)
		debugf(TEXT("PlayAnim: there is no '%s' for mesh '%s'"), *Name, OurMesh->GetName());
	if (!New || !OurActor || New->NumFrames <= 0 || (!bLoop && Rate < 0.f))
		return 0;

	const MeshAnimChannel Old = Blends(Channel);
	const FLOAT Frames = New->NumFrames;
	const FLOAT OrigRate = New->Rate / Frames;
	const UBOOL bPose = !bLoop && Rate == 0.f;
	const UBOOL bStill = bPose || New->NumFrames == 1;
	const UBOOL bNotify = !bStill && New->Notifys.Num();
	const FLOAT NewRate = bStill ? 0.f : Rate * OrigRate;
	OurActor->SetMeshAnimIndex(Channel, Set);

	// A loop only goes on with another speed.
	const UBOOL bGoesOn = bLoop && Old.AnimSequence == Name && Old.bAnimLoop && OurActor->IsAnimating(Channel);
	if (!bGoesOn)
	{
		OurActor->SetAnimSequence(Channel, Name);
		OurActor->SetAnimLast(Channel, bPose ? 0.f : 1.f - 1.f / Frames);
		OurActor->SetAnimNotify(Channel, bNotify);
		OurActor->SetAnimLoop(Channel, bLoop != 0);
	}
	OurActor->SetOrigRate(Channel, OrigRate);
	OurActor->SetAnimRate(Channel, bGoesOn ? Rate * OrigRate : NewRate);
	OurActor->SetOldAnimRate(Channel, bGoesOn ? Rate * OrigRate : NewRate);
	OurActor->SetAnimFinished(Channel, 0);
	if (bGoesOn)
		return 1;

	// First the bones go over to the first frame. -1 does it as fast as the last movement was.
	if (!bLoop && !bPose && Old.AnimSequence == NAME_None)
		TweenTime = 0;
	FLOAT TweenRate = 0;
	if (bStill && !bPose)
		TweenRate = TweenTime > 0.f ? 1.f / TweenTime : 10.f;
	else if (TweenTime > 0.f)
		TweenRate = 1.f / (TweenTime * Frames);
	else if (TweenTime == -1.f && !bPose)
	{
		if (Old.OldAnimRate > 0.f)
			TweenRate = Old.OldAnimRate;
		else if (Old.OldAnimRate < 0.f)
			TweenRate = Max(0.5f * NewRate, OurActor->Velocity.Size() * -Old.OldAnimRate);
		else
			TweenRate = 1.f / (0.025f * Frames);
	}
	OurActor->SetTweenRate(Channel, TweenRate);
	OurActor->SetAnimFrame(Channel, TweenRate != 0.f ? -1.f / Frames : bPose ? 0.f : bLoop ? 0.0001f : 0.001f);
	return 1;
	unguard;
}

UBOOL USkeletalMeshInstance::AnimStopLooping(INT Channel)
{
	if (!Blends.IsValidIndex(Channel))
		return 0;
	OurActor->SetAnimFinished(Channel, 0);
	OurActor->SetAnimLoop(Channel, 0);
	return 1;
}

// Holds the bones where they are. With bClearAll only channel 0 keeps its movement, and nothing else turns bones.
UBOOL USkeletalMeshInstance::StopAnimating(UBOOL bClearAll)
{
	guard(USkeletalMeshInstance::StopAnimating);
	for (INT Channel = 0; Channel < Blends.Num(); ++Channel)
	{
		OurActor->SetAnimRate(Channel, 0.f);
		OurActor->SetTweenRate(Channel, 0.f);
		if (bClearAll && Channel)
		{
			OurActor->SetBlendAlpha(Channel, 0.f);
			OurActor->SetAnimSequence(Channel, NAME_None);
		}
	}
	if (bClearAll)
	{
		Directors.Empty();
		WorldSpacers.Empty();
	}
	return 1;
	unguard;
}

// Time counts frames.
UBOOL USkeletalMeshInstance::FreezeAnimAt(FLOAT Time, INT Channel)
{
	if (!Blends.IsValidIndex(Channel))
		return 0;
	const FMeshAnimSeq* const Playing = GetAnimSeq(Blends(Channel).AnimSequence);
	if (Playing && Playing->NumFrames > 0)
		Time /= Playing->NumFrames;
	Blends(Channel).AnimFrame = Clamp(Time, 0.f, 1.f);
	Blends(Channel).AnimRate = Blends(Channel).TweenRate = 0;
	return 1;
}

// Shows a moment of a movement. Delta says how far it is from the last one, for what happens in between.
UBOOL USkeletalMeshInstance::AnimForcePose(FName Name, FLOAT Frame, FLOAT Delta, INT Channel)
{
	guard(USkeletalMeshInstance::AnimForcePose);
	const INT Set = ValidateAnimChannel(Channel) ? FindLinkup(Name) : INDEX_NONE;
	if (Set == INDEX_NONE)
		return 0;
	FMeshAnimSeq* const New = AnimLinkups(Set).Anim->GetAnimSeq(Name);
	const FLOAT Before = Frame - Delta;
	for (INT Index = 0; Index < New->Notifys.Num(); ++Index)
	{
		const FMeshAnimNotify& Notify = New->Notifys(Index);
		const UBOOL bForward = Delta > 0.f && ((Notify.Time > Before && Notify.Time <= Frame) || Notify.Time > Before + 1.f);
		const UBOOL bBackward = Delta < 0.f && Notify.Time >= Frame && Notify.Time < Before;
		if ((bForward || bBackward) && Notify.NotifyObject)
			Notify.NotifyObject->Notify(this, OurActor);
	}
	Blends(Channel).MeshAnimIndex = Set;
	OurActor->SetAnimFrame(Channel, Frame);
	OurActor->SetAnimSequence(Channel, Name);
	return 1;
	unguard;
}

UBOOL USkeletalMeshInstance::UpdateAnimation(FLOAT DeltaSeconds)
{
	guard(USkeletalMeshInstance::UpdateAnimation);
	// Who takes the bones of another actor has nothing to do. Else functions of scripts may change the mesh meanwhile.
	const AActor* const Owner = OurActor->bAnimByOwner ? OurActor->Owner : NULL;
	if (!Owner || !Owner->Mesh || !Owner->Mesh->IsA(USkeletalMesh::StaticClass()))
	{
		SetStatus(MINST_InUse);
		for (INT Channel = 0; Channel < Blends.Num() && !(GetStatus() & MINST_DeleteMe); ++Channel)
		{
			OurActor->SetAnimFrame(Channel, Blends(Channel).AnimFrame);
			if (Blends(Channel).MeshAnimIndex < 0 || DeltaSeconds <= 0.f)
				continue;
			if (Blends(Channel).bTimedBlend)
				Blend(Channel, DeltaSeconds);
			Advance(Channel, DeltaSeconds);
		}
	}
	if (GetStatus() & MINST_DeleteMe)
		delete this;
	else
		SetStatus(0);
	return 1;
	unguard;
}

void USkeletalMeshInstance::Blend(INT Channel, FLOAT DeltaSeconds)
{
	const MeshAnimChannel& C = Blends(Channel);
	const FLOAT Rest = Max(C.BlendTargetInterval - DeltaSeconds, 0.f);
	const FLOAT Part = Rest > 0.f ? DeltaSeconds / C.BlendTargetInterval : 1.f;
	OurActor->SetBlendAlpha(Channel, C.BlendAlpha + (C.BlendTargetAlpha - C.BlendAlpha) * Part);
	OurActor->SetBlendTargetInterval(Channel, Rest);
	if (Rest == 0.f)
		OurActor->SetTimedBlend(Channel, 0);
}

void USkeletalMeshInstance::Advance(INT Channel, FLOAT DeltaSeconds)
{
	guard(USkeletalMeshInstance::Advance);
	const auto AtEnd = [&]
	{
		LastAnimEndStage = Channel;
		if (!Blends(Channel).bNotifyIgnore)
			OurActor->NotifyAnimEnd(Channel);
	};

	for (INT Step = 0; Step < 4 && DeltaSeconds > 0.f && !(GetStatus() & MINST_DeleteMe); ++Step)
	{
		if (Blends(Channel).MeshAnimIndex < 0 || !OurActor->IsAnimating(Channel))
			break;
		const MeshAnimChannel C = Blends(Channel);
		const FLOAT Before = C.AnimFrame;
		FLOAT Speed = Before < 0.f ? C.TweenRate : C.AnimRate;
		// A negative rate depends on how fast the actor is.
		if (Before >= 0.f && Speed < 0.f)
			Speed = Max(0.3f, OurActor->Velocity.Size() * -Speed);
		const FLOAT Frame = Before + Speed * DeltaSeconds;

		// Goes to a moment on the way. The time behind it is left for the next step.
		const auto StopAt = [&](FLOAT Moment, FLOAT GoOnFrom)
		{
			DeltaSeconds *= (Frame - Moment) / (Frame - Before);
			OurActor->SetAnimFrame(Channel, GoOnFrom);
		};

		if (Before < 0.f)
		{
			if (Frame < 0.f)
			{
				OurActor->SetAnimFrame(Channel, Frame);
				break;
			}
			StopAt(0.f, 0.f);
			if (C.AnimRate == 0.f)
				AtEnd();
			continue;
		}

		// The first thing that happens on the way.
		const FMeshAnimSeq* const Playing = C.bAnimNotify && !C.bNotifyIgnore && OurActor->Mesh ? GetAnimSeq(C.AnimSequence) : NULL;
		const FMeshAnimNotify* Next = NULL;
		for (INT Index = 0; Playing && Index < Playing->Notifys.Num(); ++Index)
		{
			const FMeshAnimNotify& Notify = Playing->Notifys(Index);
			if (Before < Notify.Time && Frame >= Notify.Time && (!Next || Notify.Time < Next->Time))
				Next = &Notify;
		}
		if (Next)
		{
			StopAt(Next->Time, Next->Time);
			if (Next->NotifyObject)
			{
				LastNotifyStage = Channel;
				Next->NotifyObject->Notify(this, OurActor);
			}
		}
		else if (Frame < C.AnimLast)
		{
			OurActor->SetAnimFrame(Channel, Frame);
			break;
		}
		else if (!C.bAnimLoop)
		{
			StopAt(C.AnimLast, C.AnimLast);
			OurActor->SetAnimRate(Channel, 0.f);
			LastAnimEndStage = Channel;
			if (C.AnimRate > 0.f)
				AtEnd();
		}
		else
		{
			// The last frame goes over into the first one.
			if (Frame >= 1.f)
				StopAt(1.f, 0.f);
			else
			{
				OurActor->SetAnimFrame(Channel, Frame);
				DeltaSeconds = 0;
			}
			if (Before < C.AnimLast)
				AtEnd();
		}
	}
	unguard;
}

// =====================================================================================================================
//  Bones that something else turns, shifts or scales
// =====================================================================================================================

INT USkeletalMeshInstance::MatchRefBone(FName Name)			{ return SkelMesh()->MatchRefBone(Name); }

UBOOL USkeletalMeshInstance::SetBoneScale(INT Slot, FLOAT Scale, FName BoneName)
{
	if (Slot < 0 || Slot > MAX_CONTROLLERS)
		return 0;
	while (Scalers.Num() <= Slot)
		Scalers(Scalers.AddZeroed()).Bone = INDEX_NONE;
	MeshBoneScaler& Scaler = Scalers(Slot);
	if (Scale == 1.f || BoneName == NAME_None)
	{
		Scaler.Bone = INDEX_NONE;
		Scaler.BoneName = NAME_None;
		return 1;
	}
	const INT Bone = MatchRefBone(BoneName);
	if (Bone >= 0)
	{
		Scaler.Bone = Bone;
		Scaler.BoneName = BoneName;
		Scaler.ScaleUniform = Scale;
	}
	return 1;
}

MeshBoneDirector* USkeletalMeshInstance::DirectorFor(TArray<MeshBoneDirector>& List, FName BoneName)
{
	for (INT Index = 0; Index < List.Num(); ++Index)
		if (List(Index).BoneName == BoneName)
			return &List(Index);
	const INT Bone = MatchRefBone(BoneName);
	if (Bone < 0 || List.Num() >= MAX_CONTROLLERS)
		return NULL;
	MeshBoneDirector& New = List(List.AddZeroed());
	New.Bone = Bone;
	New.BoneName = BoneName;
	return &New;
}

UBOOL USkeletalMeshInstance::SetBoneLocation(FName BoneName, FVector Move, FLOAT Alpha)
{
	MeshBoneDirector* const Director = DirectorFor(Directors, BoneName);
	if (!Director)
		return 0;
	Director->Trans = Move;
	Director->TransAlpha = Alpha;
	return 1;
}

UBOOL USkeletalMeshInstance::SetBoneRotation(FName BoneName, FRotator Turn, INT Space, FLOAT Alpha)
{
	MeshBoneDirector* const Director = DirectorFor(Directors, BoneName);
	if (!Director)
		return 0;
	Director->Turn = Turn;
	Director->TurnAlpha = Alpha;
	Director->Flags = Space;
	return 1;
}

UBOOL USkeletalMeshInstance::SetBoneDirection(FName BoneName, FRotator Turn, FVector Move, FLOAT Alpha, INT Space)
{
	MeshBoneDirector* const Director = DirectorFor(WorldSpacers, BoneName);
	if (!Director)
		return 0;
	Director->Turn = Turn;
	Director->Trans = Move;
	Director->TurnAlpha = Director->TransAlpha = Alpha;
	Director->Flags = Space;
	return 1;
}
