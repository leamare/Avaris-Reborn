// Sets of movements: what an editor and importers do with them.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "Engine.h"

// =====================================================================================================================
//  The list
// =====================================================================================================================

INT UMeshAnimation::SortSequencesByName()
{
	guard(UMeshAnimation::SortSequencesByName);
	if (AnimSeqs.Num() < 2 || AnimSeqs.Num() != Moves.Num())
		return 0;
	TArray<INT> Order;
	for (INT Index = 0; Index < AnimSeqs.Num(); ++Index)
		Order.AddItem(Index);
	Sort(Order.GetData(), Order.Num(), [this](INT A, INT B) { return appStricmp(*AnimSeqs(A).Name, *AnimSeqs(B).Name); });
	TArray<FMeshAnimSeq> NewSeqs;
	TArray<MotionChunk> NewMoves;
	for (INT Index : Order)
	{
		NewSeqs.AddItem(AnimSeqs(Index));
		NewMoves.AddItem(Moves(Index));
	}
	ExchangeArray(AnimSeqs, NewSeqs);
	ExchangeArray(Moves, NewMoves);
	return Moves.Num();
	unguard;
}

// The ones between make room. Returns the new place, or INDEX_NONE.
INT UMeshAnimation::MoveSequenceByIndex(INT Source, INT Target)
{
	guard(UMeshAnimation::MoveSequenceByIndex);
	if (Source == Target || !Moves.IsValidIndex(Source) || !Moves.IsValidIndex(Target) || AnimSeqs.Num() != Moves.Num())
		return INDEX_NONE;
	const INT Step = Source < Target ? 1 : -1;
	for (INT Index = Source; Index != Target; Index += Step)
	{
		Exchange(AnimSeqs(Index), AnimSeqs(Index + Step));
		Exchange(Moves(Index), Moves(Index + Step));
	}
	return Target;
	unguard;
}

// =====================================================================================================================
//  Memory
// =====================================================================================================================

static INT Footprint(const AnalogTrack& Track)
{
	return sizeof(Track) + Track.KeyQuat.Num() * sizeof(FQuat) + Track.KeyPos.Num() * sizeof(FVector) + Track.KeyTime.Num() * sizeof(FLOAT);
}

INT MotionChunk::CalculateMemFootprint() const
{
	INT Bytes = Footprint(RootTrack);
	for (const AnalogTrack& Track : AnimTracks)
		Bytes += Footprint(Track);
	for (const FBoneTrack& Track : BoneTracks)
		Bytes += Track.Footprint();
	return Bytes;
}

INT UMeshAnimation::MemFootprint()
{
	INT Bytes = 0;
	for (const MotionChunk& Move : Moves)
		Bytes += Move.CalculateMemFootprint();
	return Bytes;
}

INT UMeshAnimation::SequenceMemFootprint(FName Name)
{
	const MotionChunk* const Move = GetMovement(Name);
	return Move ? Move->CalculateMemFootprint() : 0;
}

// =====================================================================================================================
//  Bones
// =====================================================================================================================

// Turns and shifts the root in a whole movement.
UBOOL UMeshAnimation::AdjustMovement(FName Name, FCoords Adjustment)
{
	guard(UMeshAnimation::AdjustMovement);
	MotionChunk* const Move = GetMovement(Name);
	if (!Move)
		return 0;
	const auto Turn = [&](const FQuat& Rotation) { return FQuat(FCoordsQuaternion(FQuaternionCoords(Rotation) * Adjustment)); };
	if (Move->AnimTracks.Num())
	{
		AnalogTrack& Root = Move->AnimTracks(0);
		for (FQuat& Rotation : Root.KeyQuat)
			Rotation = Turn(Rotation);
		for (FVector& Position : Root.KeyPos)
			Position += Adjustment.Origin;
	}
	if (Move->BoneTracks.Num())
	{
		FBoneTrack& Root = Move->BoneTracks(0);
		for (FQuatPacked& Rotation : Root.FullRotations)
		{
			const FQuat16 New = FQuat16::Normalized(Turn(Rotation.GetQuat()));
			Rotation = FQuatPacked(New.GetQuat());
		}
		for (FQuat16& Rotation : Root.Rotations)
			Rotation = FQuat16::Normalized(Turn(Rotation.GetQuat()));
		for (FVector& Position : Root.Positions)
			Position += Adjustment.Origin;
	}
	return 1;
	unguard;
}

static INT FindBone(const TArray<FNamedBone>& Bones, FName Name)
{
	for (INT Bone = 0; Bone < Bones.Num(); ++Bone)
		if (Bones(Bone).Name == Name)
			return Bone;
	return INDEX_NONE;
}

// A bone that stays as it is in a mesh.
static AnalogTrack StillTrack(FName Name, const USkeletalMesh* Mesh)
{
	const INT Bone = Mesh ? Mesh->MatchRefBone(Name) : INDEX_NONE;
	AnalogTrack Track;
	Track.Flags = 0;
	Track.KeyQuat.AddItem(Bone == INDEX_NONE ? FQuat(0.f, 0.f, 0.f, 1.f) : Mesh->RefSkeleton(Bone).BonePos.Orientation);
	Track.KeyTime.AddItem(0.f);
	return Track;
}

static FBoneTrack StillBoneTrack(FName Name, const USkeletalMesh* Mesh)
{
	FBoneTrack Track;
	Track.Pack(StillTrack(Name, Mesh), 1.f);
	return Track;
}

// Brings the bones of this set into the order of another one. Those that only this set has come behind them.
void UMeshAnimation::ConformBones(UMeshAnimation* Target, USkeletalMesh* ReferenceMesh)
{
	guard(UMeshAnimation::ConformBones);
	if (!Target)
		return;
	TArray<FNamedBone> NewBones = Target->RefBones;
	TArray<INT> OldNumber;
	for (const FNamedBone& Bone : NewBones)
		OldNumber.AddItem(FindBone(RefBones, Bone.Name));
	const INT NumCommon = NewBones.Num();
	for (INT Bone = 0; Bone < RefBones.Num(); ++Bone)
		if (FindBone(Target->RefBones, RefBones(Bone).Name) == INDEX_NONE)
		{
			NewBones.AddItem(RefBones(Bone));
			OldNumber.AddItem(Bone);
		}
	for (INT Bone = NumCommon; Bone < NewBones.Num(); ++Bone)
		if (RefBones.IsValidIndex(NewBones(Bone).ParentIndex))
			NewBones(Bone).ParentIndex = FindBone(NewBones, RefBones(NewBones(Bone).ParentIndex).Name);

	UBOOL bSame = NewBones.Num() == RefBones.Num();
	for (INT Bone = 0; Bone < OldNumber.Num() && bSame; ++Bone)
		bSame = OldNumber(Bone) == Bone;
	if (bSame)
		return;
	for (MotionChunk& Move : Moves)
	{
		TArray<AnalogTrack> Tracks;
		TArray<FBoneTrack> Packed;
		for (INT Bone = 0; Bone < NewBones.Num(); ++Bone)
		{
			const INT Old = OldNumber(Bone);
			if (Move.AnimTracks.Num())
				Tracks.AddItem(Move.AnimTracks.IsValidIndex(Old) ? Move.AnimTracks(Old) : StillTrack(NewBones(Bone).Name, ReferenceMesh));
			if (Move.BoneTracks.Num())
				Packed.AddItem(Move.BoneTracks.IsValidIndex(Old) ? Move.BoneTracks(Old) : StillBoneTrack(NewBones(Bone).Name, ReferenceMesh));
		}
		ExchangeArray(Move.AnimTracks, Tracks);
		ExchangeArray(Move.BoneTracks, Packed);
	}
	debugf(TEXT("%s: %i movements brought from %i to %i bones"), GetName(), Moves.Num(), RefBones.Num(), NewBones.Num());
	ExchangeArray(RefBones, NewBones);
	unguard;
}

// Gives each movement tracks for the bones that another set has behind the ones of this set.
void UMeshAnimation::ConformMoves(UMeshAnimation* Source, USkeletalMesh* ReferenceMesh)
{
	guard(UMeshAnimation::ConformMoves);
	for (MotionChunk& Move : Moves)
	{
		const UBOOL bPacked = Move.BoneTracks.Num() > 0;
		for (INT Bone = bPacked ? Move.BoneTracks.Num() : Move.AnimTracks.Num(); Bone < Source->RefBones.Num(); ++Bone)
		{
			if (bPacked)
				Move.BoneTracks.AddItem(StillBoneTrack(Source->RefBones(Bone).Name, ReferenceMesh));
			else
				Move.AnimTracks.AddItem(StillTrack(Source->RefBones(Bone).Name, ReferenceMesh));
		}
	}
	unguard;
}
