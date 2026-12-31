// Vertex meshes: what is in the packages, and playing their movements.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "Engine.h"

IMPLEMENT_CLASS(UVertMesh)
IMPLEMENT_CLASS(UVertMeshInstance)

static FMeshAnimSeq& Sequence(HMeshAnim Anim)		{ return *(FMeshAnimSeq*)Anim; }

void UVertMesh::Serialize(FArchive& Ar)
{
	guard(UVertMesh::Serialize);
	Super::Serialize(Ar);
	Ar << VertexStream << AnimVerts << FrameKeys << AnimSeqs << AnimNormals << FrameVerts << AnimFrames;
	Ar << BoundingBoxes << BoundingSpheres;
	unguardobj;
}

void UVertMesh::PostLoad()
{
	guard(UVertMesh::PostLoad);
	Super::PostLoad();
	for (INT Index = 0; Index < AnimSeqs.Num(); ++Index)
		AnimSeqs(Index).UpdateOldNotifies(GetOuter());
	unguard;
}

void UVertMeshInstance::Serialize(FArchive& Ar)
{
	guard(UVertMeshInstance::Serialize);
	Super::Serialize(Ar);
	if (!Ar.IsPersistent())
		Ar << Points << Normals << PointsMesh << PointsSequence << PointsFrame << Arrived;
	unguardobj;
}

UClass* UVertMesh::MeshGetInstanceClass()							{ return UVertMeshInstance::StaticClass(); }
FBox UVertMesh::GetRenderBoundingBox(const AActor* Owner)			{ return MeshGetInstance(Owner)->GetRenderBoundingBox(Owner); }
FSphere UVertMesh::GetRenderBoundingSphere(const AActor* Owner)		{ return MeshGetInstance(Owner)->GetRenderBoundingSphere(Owner); }

// =====================================================================================================================
//  Size
// =====================================================================================================================

FBox UVertMeshInstance::GetRenderBoundingBox(const AActor* Owner)
{
	guard(UVertMeshInstance::GetRenderBoundingBox);
	const FMeshAnimSeq* const Playing = GetAnimSeq(BaseChannel.AnimSequence);
	if (!Playing || Playing->NumFrames <= 0 || BaseChannel.AnimFrame < 0.f)
		return VertMesh()->BoundingBox;
	const INT Frame = appFloor(BaseChannel.AnimFrame * Playing->NumFrames);
	const TArray<FBox>& Boxes = VertMesh()->BoundingBoxes;
	return Boxes(Playing->StartFrame + Frame % Playing->NumFrames) + Boxes(Playing->StartFrame + (Frame + 1) % Playing->NumFrames);
	unguard;
}

FSphere UVertMeshInstance::GetRenderBoundingSphere(const AActor* Owner)
{
	return OurMesh->BoundingSphere;
}

void UVertMeshInstance::SetScale(FVector Scale)
{
	OurMesh->Scale = Scale;
	OurMesh->MeshScaleMax = OurMesh->BoundingSphere.W * Scale.GetAbsMax() / 128.f;
}

void UVertMeshInstance::MeshBuildBounds()
{
	guard(UVertMeshInstance::MeshBuildBounds);
	UVertMesh* const Mesh = VertMesh();
	GWarn->StatusUpdatef(0, 0, TEXT("Bounding mesh"));
	TArray<FVector> All;
	for (INT Frame = 0; Frame < Mesh->AnimFrames; ++Frame)
	{
		for (INT Vertex = 0; Vertex < Mesh->FrameVerts; ++Vertex)
			All.AddItem(Mesh->Verts(Frame * Mesh->FrameVerts + Vertex).Vector());
		Mesh->BoundingBoxes(Frame) = FBox(&All(Frame * Mesh->FrameVerts), Mesh->FrameVerts);
		Mesh->BoundingSpheres(Frame) = FSphere(&All(Frame * Mesh->FrameVerts), Mesh->FrameVerts);
	}
	Mesh->BoundingBox = FBox(&All(0), All.Num());
	Mesh->BoundingSphere = FSphere(&All(0), All.Num());
	const FVector Size = Mesh->BoundingBox.Max - Mesh->BoundingBox.Min;
	debugf(TEXT("%s: %i frames, size %g x %g x %g"), Mesh->GetName(), Mesh->AnimFrames, Size.X, Size.Y, Size.Z);
	unguard;
}

// =====================================================================================================================
//  The movements
// =====================================================================================================================

FMeshAnimSeq* UVertMeshInstance::GetAnimSeq(FName Name)
{
	TArray<FMeshAnimSeq>& List = VertMesh()->AnimSeqs;
	for (INT Index = 0; Index < List.Num(); ++Index)
		if (List(Index).Name == Name)
			return &List(Index);
	return NULL;
}

INT UVertMeshInstance::GetAnimCount()												{ return VertMesh()->AnimSeqs.Num(); }
HMeshAnim UVertMeshInstance::GetAnimIndexed(INT Index)								{ return &VertMesh()->AnimSeqs(Index); }
HMeshAnim UVertMeshInstance::GetAnimNamed(FName Name)								{ return GetAnimSeq(Name); }
FName UVertMeshInstance::AnimGetName(HMeshAnim Anim)								{ return Sequence(Anim).Name; }
FName UVertMeshInstance::AnimGetGroup(HMeshAnim Anim)								{ return Sequence(Anim).Groups.Num() ? Sequence(Anim).Groups(0) : FName(NAME_None); }
UBOOL UVertMeshInstance::AnimIsInGroup(HMeshAnim Anim, FName Group)					{ return Sequence(Anim).Groups.FindItemIndex(Group) != INDEX_NONE; }
FLOAT UVertMeshInstance::AnimGetFrameCount(HMeshAnim Anim)							{ return Sequence(Anim).NumFrames; }
FLOAT UVertMeshInstance::AnimGetRate(HMeshAnim Anim)								{ return Sequence(Anim).Rate; }
INT UVertMeshInstance::AnimGetNotifyCount(HMeshAnim Anim)							{ return Sequence(Anim).Notifys.Num(); }
FLOAT UVertMeshInstance::AnimGetNotifyTime(HMeshAnim Anim, INT Index)				{ return Sequence(Anim).Notifys(Index).Time; }
const TCHAR* UVertMeshInstance::AnimGetNotifyText(HMeshAnim Anim, INT Index)		{ return *Sequence(Anim).Notifys(Index).Function; }
UAnimNotify* UVertMeshInstance::AnimGetNotifyObject(HMeshAnim Anim, INT Index)		{ return Sequence(Anim).Notifys(Index).NotifyObject; }

UBOOL UVertMeshInstance::IsAnimating(INT Channel)
{
	if (!OurActor || Channel || BaseChannel.AnimSequence == NAME_None)
		return 0;
	return (BaseChannel.AnimFrame >= 0.f ? BaseChannel.AnimRate : BaseChannel.TweenRate) != 0.f;
}

UBOOL UVertMeshInstance::IsAnimLooping(INT Channel)									{ return BaseChannel.bAnimLoop; }
UBOOL UVertMeshInstance::IsAnimPastLastFrame(INT Channel)							{ return BaseChannel.AnimFrame < BaseChannel.AnimLast; }
FName UVertMeshInstance::GetActiveAnimSequence(INT Channel)							{ return Channel ? FName(NAME_None) : BaseChannel.AnimSequence; }
FLOAT UVertMeshInstance::GetActiveAnimRate(INT Channel)								{ return Channel ? 0.f : BaseChannel.AnimRate; }
FLOAT UVertMeshInstance::GetActiveAnimFrame(INT Channel)							{ return Channel ? 0.f : BaseChannel.AnimFrame; }

UBOOL UVertMeshInstance::StopAnimating()
{
	if (!OurActor)
		return 0;
	BaseChannel.AnimSequence = NAME_None;
	BaseChannel.AnimFrame = BaseChannel.AnimRate = 0;
	return 1;
}

UBOOL UVertMeshInstance::AnimStopLooping(INT Channel)
{
	BaseChannel.bAnimLoop = BaseChannel.bAnimFinished = 0;
	return 1;
}

UBOOL UVertMeshInstance::AnimForcePose(FName Name, FLOAT Frame, FLOAT Delta, INT Channel)
{
	if (Channel)
	{
		debugf(TEXT("%s: there is no channel %i in a vertex mesh"), GetName(), Channel);
		return 0;
	}
	BaseChannel.AnimSequence = Name;
	BaseChannel.AnimFrame = Frame;
	return 1;
}

void UVertMeshInstance::SetAnimFrame(INT Channel, FLOAT Frame, INT bFrameNumber)
{
	const FMeshAnimSeq* const Playing = bFrameNumber ? GetAnimSeq(BaseChannel.AnimSequence) : NULL;
	BaseChannel.AnimFrame = Playing && Playing->NumFrames > 1 ? Frame / (Playing->NumFrames - 1) : Frame;
}

UBOOL UVertMeshInstance::PlayAnim(INT Channel, FName Name, FLOAT Rate, FLOAT TweenTime, UBOOL bLoop)
{
	guard(UVertMeshInstance::PlayAnim);
	const FMeshAnimSeq* const New = GetAnimSeq(Name);
	if (!New)
		debugf(TEXT("PlayAnim: there is no '%s' in mesh '%s'"), *Name, OurMesh->GetName());
	if (!New || !OurActor || (!bLoop && Rate < 0.f))
		return 0;

	MeshAnimChannel& C = BaseChannel;
	const FLOAT Frames = Max(New->NumFrames, 1);
	const UBOOL bPose = !bLoop && Rate == 0.f;
	if (!bPose)
	{
		C.OrigRate = New->Rate / Frames;
		if (bLoop && C.AnimSequence == Name && C.bAnimLoop && OurActor->IsAnimating(0))
		{
			C.AnimRate = C.OldAnimRate = Rate * C.OrigRate;
			C.bAnimFinished = 0;
			return 1;
		}
		if (!bLoop && C.AnimSequence == NAME_None)
			TweenTime = 0;
	}

	const UBOOL bStill = bPose || New->NumFrames <= 1;
	const FLOAT PreviousRate = C.OldAnimRate;
	C.AnimSequence = Name;
	C.AnimLast = bPose ? 0.f : 1.f - 1.f / Frames;
	C.AnimRate = C.OldAnimRate = bStill ? 0.f : Rate * C.OrigRate;
	C.bAnimNotify = !bStill && New->Notifys.Num();
	C.bAnimFinished = 0;
	C.bAnimLoop = bLoop;

	// First the points go over to the first frame. -1 does it as fast as the last movement was.
	C.AnimFrame = -1.f / Frames;
	if (bStill && !bPose)
		C.TweenRate = TweenTime > 0.f ? 1.f / TweenTime : 10.f;
	else if (TweenTime > 0.f)
		C.TweenRate = 1.f / (TweenTime * Frames);
	else if (TweenTime == -1.f && !bPose)
	{
		if (PreviousRate > 0.f)
			C.TweenRate = PreviousRate;
		else if (PreviousRate < 0.f)
			C.TweenRate = Max(0.5f * C.AnimRate, OurActor->Velocity.Size() * -PreviousRate);
		else
			C.TweenRate = 1.f / (0.025f * Frames);
	}
	else
	{
		C.TweenRate = 0;
		C.AnimFrame = bPose ? 0.f : bLoop ? 0.0001f : 0.001f;
	}
	return 1;
	unguard;
}

UBOOL UVertMeshInstance::UpdateAnimation(FLOAT DeltaSeconds)
{
	guard(UVertMeshInstance::UpdateAnimation);
	// The part of the time that is left behind a moment between two frames.
	MeshAnimChannel& C = BaseChannel;
	FLOAT Before = 0;
	const auto StopAt = [&](FLOAT Moment)
	{
		DeltaSeconds *= (C.AnimFrame - Moment) / (C.AnimFrame - Before);
		C.AnimFrame = Moment;
	};

	SetStatus(MINST_InUse);
	for (INT Step = 0; Step < 4 && DeltaSeconds > 0.f && !(GetStatus() & MINST_DeleteMe) && OurActor->IsAnimating(0); ++Step)
	{
		Before = C.AnimFrame;
		if (Before < 0.f)
		{
			C.AnimFrame += C.TweenRate * DeltaSeconds;
			if (C.AnimFrame < 0.f)
				break;
			StopAt(0);
			if (C.AnimRate == 0.f)
				OurActor->NotifyAnimEnd(0);
			continue;
		}

		// A negative rate depends on how fast the actor is.
		C.AnimFrame += DeltaSeconds * (C.AnimRate >= 0.f ? C.AnimRate : Max(0.3f, OurActor->Velocity.Size() * -C.AnimRate));

		// The first thing that happens on the way.
		const FMeshAnimSeq* const Playing = C.bAnimNotify && OurActor->Mesh ? GetAnimSeq(C.AnimSequence) : NULL;
		const FMeshAnimNotify* Next = NULL;
		for (INT Index = 0; Playing && Index < Playing->Notifys.Num(); ++Index)
		{
			const FMeshAnimNotify& Notify = Playing->Notifys(Index);
			if (Before < Notify.Time && C.AnimFrame >= Notify.Time && (!Next || Notify.Time < Next->Time))
				Next = &Notify;
		}
		if (Next)
		{
			StopAt(Next->Time);
			if (Next->NotifyObject)
				Next->NotifyObject->Notify(this, OurActor);
			continue;
		}

		if (C.AnimFrame < C.AnimLast)
			break;
		if (!C.bAnimLoop)
		{
			StopAt(C.AnimLast);
			C.AnimRate = 0;
			OurActor->NotifyAnimEnd(0);
			continue;
		}
		if (C.AnimFrame < 1.f)
			DeltaSeconds = 0;
		else
		{
			StopAt(1);
			C.AnimFrame = 0;
		}
		if (Before < C.AnimLast)
			OurActor->NotifyAnimEnd(0);
	}

	if (GetStatus() & MINST_DeleteMe)
		delete this;
	else
		SetStatus(0);
	return 1;
	unguard;
}
