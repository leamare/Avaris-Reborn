// How the bones of a skeleton move: keys in packages, and what is between them.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "Engine.h"
#include <algorithm>

// Since then the keys stand in one block.
enum { VER_KeyBlock = 147, VER_ManyPositions = 130, VER_NoBoneIndices = 149 };

// =====================================================================================================================
//  Between two keys
// =====================================================================================================================

// The keys around a moment.
struct FKeyPair
{
	INT		A, B;
	FLOAT	Alpha;

	// End is when the first key comes again after the last one. Shorter intervals than Smallest are not divided.
	template <class T> FKeyPair(const TArray<T>& Times, INT NumKeys, FLOAT Time, FLOAT End, FLOAT Smallest) : A(0), B(0), Alpha(0.f)
	{
		if (NumKeys < 2)
			return;
		if (Times.Num())
		{
			// The last key that is not behind the moment.
			const T* const After = std::upper_bound(Times.begin() + 1, Times.end(), Time, [](FLOAT Value, T Key) { return Value < Key; });
			A = After - Times.begin() - 1;
		}
		else
			A = Clamp(appTrunc(Time), 0, NumKeys - 1);
		B = A + 1 < NumKeys ? A + 1 : 0;
		const FLOAT Start = Times.Num() ? (FLOAT)Times(A) : A;
		const FLOAT Length = B ? Abs((Times.Num() ? (FLOAT)Times(B) : B) - Start) : End - Start;
		Alpha = Length > Smallest ? (Time - Start) / Length : 1.f;
	}

	FQuat Between(const FQuat& First, const FQuat& Second) const
	{
		FQuat Result;
		FastSlerpNormQuat(&First, &Second, Alpha, &Result);
		return Result;
	}
	FVector Between(const TArray<FVector>& Positions, const FVector& Reference) const
	{
		if (Positions.Num() < 2)
			return Positions.Num() ? Positions(0) : Reference;
		const FVector& First = Positions(Min(A, Positions.Num() - 1));
		return Alpha == 0.f ? First : First + (Positions(Min(B, Positions.Num() - 1)) - First) * Alpha;
	}
};

void AnalogTrack::GetKey(FLOAT Time, FLOAT TrackTime, const FVector& Reference, FQuat& Rotation, FVector& Position) const
{
	const FKeyPair Pair(KeyTime, KeyTime.Num(), Time, TrackTime, 0.0001f);
	const INT Last = KeyQuat.Num() - 1;
	if (Last < 0)
		Rotation = FQuat(0.f, 0.f, 0.f, 1.f);
	else if (Pair.Alpha == 0.f)
		Rotation = KeyQuat(Min(Pair.A, Last));
	else
		Rotation = Pair.Between(KeyQuat(Min(Pair.A, Last)), KeyQuat(Min(Pair.B, Last)));
	Position = Pair.Between(KeyPos, Reference);
}

void FBoneTrack::GetKey(FLOAT Time, const FVector& Reference, FQuat& Result, FVector& Position) const
{
	const INT Last = NumRotations() - 1;
	const INT NumKeys = Times.Num() ? Times.Num() : Last + 1;
	const FKeyPair Pair(Times, NumKeys, Time, Times.Num() ? Times.Last() + 1 : NumKeys, 0.00001f);
	if (Last < 0)
		Result = FQuat(0.f, 0.f, 0.f, 1.f);
	else if (Pair.Alpha == 0.f)
		Result = Rotation(Min(Pair.A, Last));
	else
		Result = Pair.Between(Rotation(Min(Pair.A, Last)), Rotation(Min(Pair.B, Last)));
	Position = Pair.Between(Positions, Reference);
}

void MotionChunk::GetKey(INT Track, FLOAT Time, const FVector& Reference, FQuat& Rotation, FVector& Position) const
{
	if (BoneTracks.IsValidIndex(Track))
		BoneTracks(Track).GetKey(Time, Reference, Rotation, Position);
	else if (AnimTracks.IsValidIndex(Track))
		AnimTracks(Track).GetKey(Time, TrackTime, Reference, Rotation, Position);
	else
	{
		Rotation = FQuat(0.f, 0.f, 0.f, 1.f);
		Position = Reference;
	}
}

// =====================================================================================================================
//  Packing
// =====================================================================================================================

void AnalogTrack::Erase()
{
	KeyQuat.Empty();
	KeyPos.Empty();
	KeyTime.Empty();
}

void MotionChunk::Erase()
{
	AnimTracks.Empty();
	BoneTracks.Empty();
}

void FBoneTrack::Empty()
{
	Format = TRACK_Empty;
	FullRotations.Empty();
	Rotations.Empty();
	Positions.Empty();
	Times.Empty();
}

void FBoneTrack::SetStatic(const FQuat& Rotation)
{
	Empty();
	Format = TRACK_FullStatic;
	FullRotations.AddItem(FQuatPacked(Rotation));
}

// So little that nobody sees it.
static UBOOL IsNoTurn(const FQuat& Q)
{
	return Max3(Abs(Q.X), Abs(Q.Y), Abs(Q.Z)) < 0.001f * appSqrt(Q.SizeSquared());
}

void FBoneTrack::Pack(const AnalogTrack& Source, FLOAT TrackTime)
{
	Empty();
	const INT NumKeys = Source.KeyTime.Num() == 1 ? 1 : Source.KeyQuat.Num();
	if (!Source.KeyQuat.Num() || (NumKeys == 1 && !Source.KeyPos.Num() && IsNoTurn(Source.KeyQuat(0))))
		return;
	Rotations.Empty(NumKeys);
	for (INT Key = 0; Key < NumKeys; ++Key)
		Rotations.AddItem(FQuat16::Normalized(Source.KeyQuat(Key)));
	if (NumKeys == 1)
	{
		Format = Source.KeyPos.Num() ? TRACK_PackedStatic : TRACK_PackedStaticTurn;
		if (Source.KeyPos.Num())
			Positions.AddItem(Source.KeyPos(0));
		return;
	}
	Format = !Source.KeyPos.Num() ? TRACK_PackedTurnOnly : Source.KeyPos.Num() == 1 ? TRACK_PackedTurn : TRACK_Packed;
	Positions = Source.KeyPos;
	if (Source.KeyTime.Num() == NumKeys && (INT)TrackTime != NumKeys)
	{
		Times.Empty(NumKeys);
		for (INT Key = 0; Key < NumKeys; ++Key)
			Times.AddItem((_WORD)(INT)Source.KeyTime(Key));
	}
}

UBOOL FBoneTrack::Repack()
{
	if (Format == TRACK_FullStatic && FullRotations.Num())
	{
		const FQuat Old = FullRotations(0).GetQuat();
		FullRotations.Empty();
		if (!Positions.Num() && IsNoTurn(Old))
			Empty();
		else
		{
			Format = Positions.Num() ? TRACK_PackedStatic : TRACK_PackedStaticTurn;
			Rotations.AddItem(FQuat16::Normalized(Old));
		}
		return 1;
	}
	if (Format == TRACK_PackedTurn && !Positions.Num())
	{
		Format = TRACK_PackedTurnOnly;
		return 1;
	}
	return 0;
}

INT FBoneTrack::Footprint() const
{
	return sizeof(*this) + FullRotations.Num() * sizeof(FQuatPacked) + Rotations.Num() * sizeof(FQuat16)
		+ Positions.Num() * sizeof(FVector) + Times.Num() * sizeof(_WORD);
}

// =====================================================================================================================
//  Packages
// =====================================================================================================================

UBOOL FKeyBlock::Next(DWORD& Size)
{
	if (Ar)
		*Ar << Size;
	return Ar && Ar->IsLoading();
}

void FKeyBlock::Copy(const void* Data, DWORD Size)
{
	if (!Ar && Size)
		appMemcpy(&Bytes(Bytes.Add(Size)), Data, Size);
}

void FKeyBlock::Take(void* Data, DWORD Size, DWORD Whole)
{
	// The disc does not have the keys of every movement.
	const DWORD Left = Offset < (DWORD)Bytes.Num() ? Bytes.Num() - Offset : 0;
	if (Size && Whole <= Left)
		appMemcpy(Data, &Bytes(Offset), Size);
	else if (Size)
		appMemzero(Data, Size);
	Offset += Whole;
}

void AnalogTrack::Keys(FKeyBlock& Block)
{
	Block.Keys(KeyQuat);
	Block.Keys(KeyPos);
	Block.Keys(KeyTime);
}

FArchive& operator<<(FArchive& Ar, AnalogTrack& T)
{
	Ar << T.Flags;
	if (Ar.Ver() < VER_KeyBlock)
		Ar << T.KeyQuat << T.KeyPos << T.KeyTime;
	return Ar;
}

void FBoneTrack::Keys(FKeyBlock& Block)
{
	if (Format == TRACK_Empty)
		return;
	if (IsFull())
		Block.Keys(FullRotations);
	else
		Block.Keys(Rotations);
	if (HasPositions())
		Block.Keys(Positions);
	if (!IsStatic())
		Block.Keys(Times);
}

FArchive& operator<<(FArchive& Ar, FBoneTrack& T)
{
	if (!Ar.IsLoading())
		return Ar.IsSaving() ? Ar << T.Format : Ar;
	T.Empty();
	Ar << T.Format;
	if (T.Format < TRACK_Empty || T.Format >= TRACK_MAX)
		appThrowf(TEXT("%s"), *FString::Printf(TEXT("Unknown format %i of an animation track"), T.Format));
	if (Ar.Ver() >= VER_KeyBlock || T.Format == TRACK_Empty || T.Format > TRACK_PackedTurn)
		return Ar;
	if (T.Format == TRACK_FullStatic)
	{
		FQuatPacked Rotation;
		Ar << Rotation;
		T.FullRotations.AddItem(Rotation);
	}
	else if (T.Format == TRACK_Full)
		Ar << T.FullRotations;
	else
		Ar << T.Rotations;
	if (T.Format == TRACK_PackedTurn)
		Ar << T.Times;
	if (Ar.Ver() < VER_ManyPositions && (T.Format == TRACK_FullStatic || T.Format == TRACK_PackedTurn))
	{
		FVector Position;
		Ar << Position;
		T.Positions.AddItem(Position);
	}
	else
		Ar << T.Positions;
	if (T.Format == TRACK_Full || T.Format == TRACK_Packed)
		Ar << T.Times;
	return Ar;
}

void MotionChunk::Keys(FKeyBlock& Block)
{
	for (AnalogTrack& Track : AnimTracks)
		Track.Keys(Block);
	RootTrack.Keys(Block);
	for (FBoneTrack& Track : BoneTracks)
		Track.Keys(Block);
}

// Version 3 had the tracks a second time, with full numbers. Nobody wants them.
struct FUnusedTrack
{
	friend FArchive& operator<<(FArchive& Ar, FUnusedTrack&)
	{
		TArray<FQuatPacked> Rotations;
		TArray<FVector> Positions;
		TArray<_WORD> Times;
		return Ar.Ver() < VER_KeyBlock ? Ar << Rotations << Positions << Times : Ar;
	}
};

FArchive& operator<<(FArchive& Ar, MotionChunk& M)
{
	if (Ar.IsSaving())
		M.InternalVersion = MESHANIM_VERSION;
	Ar << M.RootSpeed3D << M.TrackTime << M.StartBone << M.InternalVersion;
	if (Ar.IsLoading() && Ar.Ver() < VER_NoBoneIndices)
	{
		TArray<INT> BoneIndices;
		Ar << BoneIndices;
	}
	Ar << M.AnimTracks << M.RootTrack;
	if (M.InternalVersion >= 3)
		Ar << M.BoneTracks;
	if (M.InternalVersion == 3 && Ar.IsLoading())
	{
		TLazyArray<FUnusedTrack> Unused;
		Ar << Unused;
	}
	return Ar;
}
