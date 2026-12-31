// Owners and bases: who belongs to whom, and who is carried by whom.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"

void AActor::SetOwner(AActor* NewOwner)
{
	guard(AActor::SetOwner);
	if (Owner)
		Owner->eventLostChild(this);
	Owner = NewOwner;
	if (Owner)
		Owner->eventGainedChild(this);
	bNetDirty = 1;
	unguard;
}

// Whether this actor is, or stands directly or indirectly on, the other one.
UBOOL AActor::IsJoinedTo(const AActor* Other) const
{
	return IsBasedOn(Other);
}

/*-----------------------------------------------------------------------------
	Bases.
-----------------------------------------------------------------------------*/

// The world carries everything without keeping a list.
static bool Carries(const AActor* Base)
{
	return Base && !Base->bWorldGeometry;
}

void AActor::SetBase(AActor* NewBase, const FVector& NewFloor, INT bNotifyActor)
{
	guard(AActor::SetBase);
	if (NewBase && NewBase->IsBasedOn(this))
		return;		// It would carry itself.

	if (NewBase != Base)
	{
		if (Carries(Base))
		{
			AActor* const OldBase = Base;
			OldBase->Attached.RemoveItem(this);
			OldBase->eventDetach(this);
			if (Base != OldBase)
				return;		// The event has already found another base.
			if (bCollideActors || bCollideWorld)
				--OldBase->NumAttachedWithCollision;
			OldBase->NumAttachedWithHardAttach -= bHardAttach;
		}

		Base = NewBase;
		if (Carries(Base))
		{
			if (AttachmentBone == NAME_None && !bOnlyDrawIfAttached)
				MeasureRelation();
			if (bCollideActors || bCollideWorld)
				++Base->NumAttachedWithCollision;
			Base->NumAttachedWithHardAttach += bHardAttach;
			Base->Attached.AddItem(this);
			Base->eventAttach(this);
		}
		if (bNotifyActor)
			eventBaseChange();

		// What a pawn carries has the light of the pawn, or it would stand out.
		for (AActor* Carrier = Base; Carries(Carrier) && Carrier != Level; Carrier = Carrier->Base)
		{
			if (Carrier->bUseLightingFromBase || Carrier->IsAPawn())
			{
				bUseLightingFromBase = 1;
				break;
			}
		}
	}

	if (!Carries(Base) && Level->NetMode != NM_Client)
		AttachmentBone = NAME_None;
	unguard;
}

void APawn::SetBase(AActor* NewBase, const FVector& NewFloor, INT bNotifyActor)
{
	Floor = NewFloor;
	Super::SetBase(NewBase, NewFloor, bNotifyActor);
}

// Keeps the present place and rotation as seen from the base.
void AActor::MeasureRelation()
{
	if (bHardAttach)
	{
		// The actor turns together with the base, so the place has to be seen in the turned base.
		const FMatrix ToWorld = FRotationMatrix(Rotation) * FTranslationMatrix(Location);
		const FMatrix ToBase = FTranslationMatrix(-Base->Location) * FInverseRotationMatrix(Base->Rotation);
		FMatrix Relation = ToWorld * ToBase;
		RelativeLocation = Relation.GetOrigin();
		RelativeRotation = Relation.Rotator();
	}
	else
	{
		RelativeLocation = Location - Base->Location;
		UpdateRelativeRotation();
	}
}

// On a bone the relative rotation is a setting. Everywhere else it follows from the rotations of both.
void AActor::UpdateRelativeRotation()
{
	if (!Carries(Base) || AttachmentBone != NAME_None)
		return;
	const FCoords BaseCoords = GMath.UnitCoords * Base->Rotation;
	const FCoords Relation = (GMath.UnitCoords / Rotation) / BaseCoords.OrthoRotation();
	RelativeRotation = Relation.OrthoRotation();
}

/*-----------------------------------------------------------------------------
	Bones.
-----------------------------------------------------------------------------*/

UBOOL AActor::AttachToBone(AActor* Attachment, FName BoneName)
{
	guard(AActor::AttachToBone);
	const TCHAR* const Name = Attachment ? Attachment->GetName() : TEXT("None");
	if (!Mesh || !Mesh->IsA(USkeletalMesh::StaticClass()))
	{
		debugf(NAME_Warning, TEXT("AttachToBone: %s can not be attached to %s, which has no skeleton"), Name, GetName());
		return 0;
	}
	if (!Attachment || !Attachment->IsValid())
	{
		debugf(TEXT("AttachToBone: nothing to attach to the bone %s of %s"), *BoneName, GetName());
		return 0;
	}
	USkeletalMeshInstance* const Instance = (USkeletalMeshInstance*)Mesh->MeshGetInstance(this);
	if (!Instance)
		return 0;
	if (Instance->MatchRefBone(BoneName) < 0)
	{
		debugf(TEXT("AttachToBone: no bone or socket %s in %s for %s"), *BoneName, GetName(), Name);
		return 0;
	}
	Attachment->AttachmentBone = BoneName;
	Attachment->SetBase(this, FVector(0, 0, 1));
	return 1;
	unguard;
}

UBOOL AActor::DetachFromBone(AActor* Attachment)
{
	guard(AActor::DetachFromBone);
	if (!Attachment || !Mesh || !Mesh->IsA(USkeletalMesh::StaticClass()))
		return 0;
	Attachment->SetBase(NULL, FVector(0, 0, 1));
	Attachment->AttachmentBone = NAME_None;
	return 1;
	unguard;
}
