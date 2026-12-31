// Sets of movements for skeletons.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "Engine.h"

IMPLEMENT_CLASS(UMeshAnimation);
IMPLEMENT_CLASS(UAnimation);

FArchive& operator<<(FArchive& Ar, FNamedBone& B)
{
	Ar << B.Name << B.Flags << B.ParentIndex;
	if (Ar.IsLoading() && Ar.Ver() < 130)
		B.Position = FVector(0.f, 0.f, 0.f);
	else
		Ar << B.Position;
	if (Ar.IsLoading() && Ar.Ver() < 132)
		B.TranslationMethod = BTM_Automatic;
	else
		Ar << B.TranslationMethod;
	return Ar;
}

void UMeshAnimation::Serialize(FArchive& Ar)
{
	guard(UMeshAnimation::Serialize);
	Super::Serialize(Ar);
	if (Ar.IsSaving())
		InternalVersion = MESHANIM_VERSION;
	Ar << InternalVersion << RefBones;
	if (Ar.Ver() < 147)
		Ar << Moves;
	else
	{
		// First the keys of all movements, then the movements without them, then how many bytes each array has.
		TArray<BYTE> Bytes;
		if (Ar.IsSaving())
		{
			FKeyBlock Block(Bytes);
			for (MotionChunk& Move : Moves)
				Move.Keys(Block);
		}
		DWORD Size = Bytes.Num();
		Ar << Size;
		UBOOL bOutside = 0;
		if (IsXboxPackage(Ar))
			Ar << bOutside;
		if (bOutside)
			LoadXboxItems(this, *FString::Printf(ANIM_SET_PF, GetName()), Bytes);
		else if (Ar.IsLoading() && Size)
		{
			if ((INT)Size < 0 || (Ar.TotalSize() >= 0 && (INT)Size > Ar.TotalSize() - Ar.Tell()))
				appThrowf(TEXT("%s"), *FString::Printf(TEXT("%s is cut off"), GetFullName()));
			Bytes.Add(Size);
		}
		if (!bOutside && Bytes.Num())
			Ar.Serialize(&Bytes(0), Bytes.Num());
		Ar << Moves;
		FKeyBlock Block(Bytes, &Ar);
		for (MotionChunk& Move : Moves)
			Move.Keys(Block);
	}
	Ar << AnimSeqs;
	unguardobj;
}

void UMeshAnimation::PostLoad()
{
	guard(UMeshAnimation::PostLoad);
	Super::PostLoad();
	for (FMeshAnimSeq& Sequence : AnimSeqs)
		Sequence.UpdateOldNotifies(GetOuter());
	unguardobj;
}

void UMeshAnimation::Destroy()
{
	guard(UMeshAnimation::Destroy);
	delete DigestHelper;
	DigestHelper = NULL;
	Super::Destroy();
	unguardobj;
}

void UMeshAnimation::InitForDigestion()
{
	if (!DigestHelper)
		DigestHelper = new AnimImportHelpObject;
}

INT UMeshAnimation::FindSequence(FName Name) const
{
	for (INT Index = 0; Index < AnimSeqs.Num(); ++Index)
		if (AnimSeqs(Index).Name == Name)
			return Index;
	return INDEX_NONE;
}

FMeshAnimSeq* UMeshAnimation::GetAnimSeq(FName Name)
{
	const INT Index = FindSequence(Name);
	return Index == INDEX_NONE ? NULL : &AnimSeqs(Index);
}

MotionChunk* UMeshAnimation::GetMovement(FName Name)
{
	const INT Index = FindSequence(Name);
	return Moves.IsValidIndex(Index) ? &Moves(Index) : NULL;
}
