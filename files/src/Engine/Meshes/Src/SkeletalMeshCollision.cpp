// Skeletal meshes: what shots hit, and how much room a mesh takes.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "Engine.h"

static UBOOL SharesVisibility(const AActor* Owner)
{
	return Owner->bUseOwnerVis && Owner->Owner && Owner->Owner->Mesh;
}

FBox USkeletalMesh::GetRenderBoundingBox(const AActor* Owner)
{
	return SharesVisibility(Owner) ? Owner->Owner->Mesh->GetRenderBoundingBox(Owner->Owner) : MeshGetInstance(Owner)->GetRenderBoundingBox(Owner);
}

FSphere USkeletalMesh::GetRenderBoundingSphere(const AActor* Owner)
{
	return SharesVisibility(Owner) ? Owner->Owner->Mesh->GetRenderBoundingSphere(Owner->Owner) : MeshGetInstance(Owner)->GetRenderBoundingSphere(Owner);
}

FSkelBoneSphere* USkeletalMesh::FindBoneCollisionSphere(FName BoneName)
{
	for (INT Index = 0; Index < BoneCollisionSpheres.Num(); ++Index)
		if (BoneCollisionSpheres(Index).BoneName == BoneName)
			return &BoneCollisionSpheres(Index);
	return NULL;
}

UBOOL USkeletalMesh::UseCylinderCollision(const AActor* Owner)
{
	return Owner->Physics != PHYS_KarmaRagDoll && !BoneCollisionSpheres.Num() && !BoneCollisionBoxes.Num();
}

static void ComputeBones(USkeletalMeshInstance* Instance, AActor* Owner)
{
	INT Unused = 0;
	Instance->GetFrame(Owner, NULL, NULL, 0, Unused, GF_BonesOnly);
}

static FCoords BonePlace(USkeletalMeshInstance* Instance, FName BoneName)
{
	const INT Bone = Instance->MatchRefBone(BoneName);
	if (Bone == INDEX_NONE)
		appThrowf(TEXT("%s has collision for the bone %s, which it does not have"), Instance->GetMesh()->GetFullName(), *BoneName);
	return Instance->GetBoneCoords(Bone);
}

// Models are checked where their actor is, so it stands at the bone meanwhile.
class FActorAtBone
{
public:
	FActorAtBone(AActor* InActor, const FCoords& Bone)
	:	Actor(InActor), Location(InActor->Location), PrePivot(InActor->PrePivot), Rotation(InActor->Rotation)
	{
		Actor->Location = Bone.Origin;
		Actor->Rotation = Bone.OrthoRotation();
		Actor->PrePivot = FVector(0, 0, 0);
	}
	~FActorAtBone()
	{
		Actor->Location = Location;
		Actor->Rotation = Rotation;
		Actor->PrePivot = PrePivot;
	}

private:
	AActor* const	Actor;
	const FVector	Location, PrePivot;
	const FRotator	Rotation;
};

// Calls Check(Model) for the box of each bone until one says that this is enough.
template <class T> static void ForEachBox(USkeletalMesh* Mesh, USkeletalMeshInstance* Instance, AActor* Owner, T Check)
{
	ComputeBones(Instance, Owner);
	if (Mesh->BoneCollisionBoxModels.Num() != Mesh->BoneCollisionBoxes.Num())
	{
		debugf(TEXT("%s has %i collision boxes, but %i models of them"), Mesh->GetFullName(), Mesh->BoneCollisionBoxes.Num(), Mesh->BoneCollisionBoxModels.Num());
		return;
	}
	for (INT Index = 0; Index < Mesh->BoneCollisionBoxes.Num(); ++Index)
	{
		const FActorAtBone Moved(Owner, BonePlace(Instance, Mesh->BoneCollisionBoxes(Index).BoneName));
		if (Check(Mesh->BoneCollisionBoxModels(Index)))
			return;
	}
}

// Spheres only count for the room the mesh takes. Shots go through them.
UBOOL USkeletalMesh::LineCheck(FCheckResult& Result, AActor* Owner, AActor* Source, const FVector& End, const FVector& Start,
	const FVector& Extent, DWORD ExtraNodeFlags, DWORD TraceFlags)
{
	guard(USkeletalMesh::LineCheck);
	USkeletalMeshInstance* const Instance = Cast<USkeletalMeshInstance>(MeshGetInstance(Owner));
	if (Instance && (BoneCollisionSpheres.Num() || BoneCollisionBoxes.Num()))
	{
		Result.Time = 1.f;
		ForEachBox(this, Instance, Owner, [&](UModel* Model)
		{
			FCheckResult Hit(0.f);
			if (!Model->LineCheck(Hit, Owner, Source, End, Start, Extent, ExtraNodeFlags, TraceFlags) && Hit.Time < Result.Time)
				Result = Hit;
			return false;
		});
		return Result.Time >= 1.f;
	}

	APawn* const Pawn = Cast<APawn>(Owner);
	const UBOOL bBullet = Pawn && (TraceFlags & TRACE_BulletTrace);
	const UBOOL bMelee = Pawn && !bBullet && (TraceFlags & TRACE_Melee);
	TraceFlags &= ~(TRACE_BulletTrace | TRACE_Melee);
	if (!bBullet && !bMelee)
		return Super::LineCheck(Result, Owner, Source, End, Start, Extent, ExtraNodeFlags, TraceFlags);

	// Around a pawn there is a larger cylinder for blades, and one that tells it of shots that pass near by.
	const FVector Larger = bBullet ? Pawn->GetExtendedCylinder() : Pawn->GetMeleeCylinder();
	FCheckResult Near(0.f);
	const UBOOL bFree = Super::LineCheck(Near, Owner, Source, End, Start, Extent + (Larger - Pawn->GetCylinderExtent()), ExtraNodeFlags, TraceFlags);
	if (bFree || bMelee)
	{
		Result = Near;
		return bFree;
	}
	if (!Super::LineCheck(Result, Owner, Source, End, Start, Extent, ExtraNodeFlags, TraceFlags))
		return 0;
	Pawn->eventTraceHitExtendedCyl(Near.Location, Source, Pawn);
	AWeapon* const Weapon = Cast<AWeapon>(Source);
	if (Weapon && Weapon->Instigator && (TraceFlags & TRACE_Weapon))
		Weapon->Instigator->eventTraceHitExtendedCyl(Near.Location, Weapon->Instigator, Pawn);
	return 1;
	unguard;
}

UBOOL USkeletalMesh::PointCheck(FCheckResult& Result, AActor* Owner, const FVector& Location, const FVector& Extent, DWORD ExtraNodeFlags)
{
	guard(USkeletalMesh::PointCheck);
	USkeletalMeshInstance* const Instance = Cast<USkeletalMeshInstance>(MeshGetInstance(Owner));
	if (!Instance || (!BoneCollisionSpheres.Num() && !BoneCollisionBoxes.Num()))
		return Super::PointCheck(Result, Owner, Location, Extent, ExtraNodeFlags);
	UBOOL bFree = 1;
	Result.Time = 1.f;
	ForEachBox(this, Instance, Owner, [&](UModel* Model)
	{
		FCheckResult Hit(0.f);
		if (Model->PointCheck(Hit, Owner, Location, Extent, ExtraNodeFlags))
			return false;
		Result = Hit;
		bFree = 0;
		return true;
	});
	return bFree;
	unguard;
}

FBox USkeletalMesh::GetCollisionBoundingBox(const AActor* Owner) const
{
	guard(USkeletalMesh::GetCollisionBoundingBox);
	USkeletalMeshInstance* const Instance = Cast<USkeletalMeshInstance>(Owner->MeshInstance);
	if (!Instance || (!BoneCollisionSpheres.Num() && !BoneCollisionBoxes.Num()))
		return Super::GetCollisionBoundingBox(Owner);
	ComputeBones(Instance, Instance->GetActor());
	FBox Result(0);
	for (INT Index = 0; Index < BoneCollisionBoxModels.Num() && Index < BoneCollisionBoxes.Num(); ++Index)
		Result += BoneCollisionBoxModels(Index)->BoundingBox.TransformBy(BonePlace(Instance, BoneCollisionBoxes(Index).BoneName).Inverse());
	for (INT Index = 0; Index < BoneCollisionSpheres.Num(); ++Index)
	{
		const FSkelBoneSphere& Sphere = BoneCollisionSpheres(Index);
		const FVector Middle = Sphere.Offset.TransformPointBy(BonePlace(Instance, Sphere.BoneName).Inverse());
		const FVector Radius(Sphere.Radius, Sphere.Radius, Sphere.Radius);
		Result += FBox(Middle - Radius, Middle + Radius);
	}
	return Result;
	unguard;
}
