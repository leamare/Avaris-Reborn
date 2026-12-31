// How the bones of a skeleton move: rotations and positions at moments of a movement.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#pragma once

// 3: packed tracks. 4: without a second copy of them.
#define MESHANIM_VERSION 4

#pragma pack(push, 4)

// A rotation in 48 bits. The fourth number follows from the others and is never negative.
struct FQuat16
{
	_WORD X, Y, Z;

	FQuat16() {}
	explicit FQuat16(const FQuat& Q) : X(Pack(Q.X)), Y(Pack(Q.Y)), Z(Pack(Q.Z)) {}

	// Of any length and sign.
	static FQuat16 Normalized(const FQuat& Q)
	{
		const DOUBLE Square = (DOUBLE)Q.X * Q.X + (DOUBLE)Q.Y * Q.Y + (DOUBLE)Q.Z * Q.Z + (DOUBLE)Q.W * Q.W;
		const DOUBLE Scale = Square < 1.e-20 ? 0. : (Q.W < 0.f ? -1. : 1.) / appSqrt(Square);
		return FQuat16(FQuat(Q.X * Scale, Q.Y * Scale, Q.Z * Scale, 0.f));
	}

	FQuat GetQuat() const
	{
		const FLOAT A = Unpack(X), B = Unpack(Y), C = Unpack(Z);
		return FQuat(A, B, C, appSqrt(Max(0., 1. - A * A - B * B - C * C)));
	}

	friend FArchive& operator<<(FArchive& Ar, FQuat16& Q)		{ return Ar << Q.X << Q.Y << Q.Z; }

private:
	enum { One = 32767 };

	static _WORD Pack(DOUBLE Value)								{ return (INT)(Value * One) + One; }
	static FLOAT Unpack(_WORD Value)							{ return ((INT)Value - One) / (FLOAT)One; }
};

// The same with full numbers.
struct FQuatPacked
{
	FLOAT X, Y, Z;

	FQuatPacked() {}
	explicit FQuatPacked(const FQuat& Q) : X(Q.X), Y(Q.Y), Z(Q.Z) {}

	FQuat GetQuat() const
	{
		return FQuat(X, Y, Z, appSqrt(Max(0.f, 1.f - X * X - Y * Y - Z * Z)));
	}

	friend FArchive& operator<<(FArchive& Ar, FQuatPacked& Q)	{ return Ar << Q.X << Q.Y << Q.Z; }
};

#pragma pack(pop)

// The keys of all tracks of an animation set stand in one block in the package, and their sizes behind everything else.
class FKeyBlock
{
public:
	// Fills the block, or with an archive reads the arrays from it or writes their sizes.
	FKeyBlock(TArray<BYTE>& InBytes, FArchive* InAr = NULL) : Bytes(InBytes), Ar(InAr), Offset(0) {}

	template <class T> void Keys(TArray<T>& Array)
	{
		DWORD Size = Array.Num() * sizeof(T);
		if (!Next(Size))
			Copy(Array.GetData(), Size);
		else
		{
			Array.Empty(Size / sizeof(T));
			Array.Add(Size / sizeof(T));
			Take(Array.GetData(), Array.Num() * sizeof(T), Size);
		}
		if (Ar)
			Array.CountBytes(*Ar);
	}

private:
	TArray<BYTE>&	Bytes;
	FArchive*		Ar;
	DWORD			Offset;

	UBOOL Next(DWORD& Size);		// Whether the keys shall be taken from the block.
	void Copy(const void* Data, DWORD Size);
	void Take(void* Data, DWORD Size, DWORD Whole);
};

// The keys of one bone as an importer made them. The last ones are followed by the first ones.
struct ENGINE_API AnalogTrack
{
	DWORD			Flags;
	TArray<FQuat>	KeyQuat;
	TArray<FVector>	KeyPos;		// One if the bone does not move, none for the place it has in the mesh.
	TArray<FLOAT>	KeyTime;

	void Erase();
	void GetKey(FLOAT Time, FLOAT TrackTime, const FVector& Reference, FQuat& Rotation, FVector& Position) const;
	void Keys(FKeyBlock& Block);

	friend ENGINE_API FArchive& operator<<(FArchive& Ar, AnalogTrack& T);
};

// How the keys of a bone are packed. The numbers stand in packages.
enum EBoneTrackFormat
{
	TRACK_Empty			= 0,	// The bone stays as it is in the mesh, but without a rotation.
	TRACK_FullStatic	= 1,	// One full rotation, one position or none.
	TRACK_Full			= 2,
	TRACK_Packed		= 3,
	TRACK_PackedTurn	= 4,	// One position or none.
	TRACK_PackedTurnOnly	= 5,
	TRACK_PackedStatic	= 6,	// One rotation, one position.
	TRACK_PackedStaticTurn	= 7,
	TRACK_MAX			= 8,
};

class ENGINE_API FBoneTrack
{
public:
	INT					Format;
	TArray<FQuatPacked>	FullRotations;	// Of the formats with full numbers,
	TArray<FQuat16>		Rotations;		// and of all others.
	TArray<FVector>		Positions;
	TArray<_WORD>		Times;			// Frames. None if there is a key for each of them.

	FBoneTrack() : Format(TRACK_Empty) {}

	void Empty();
	void SetStatic(const FQuat& Rotation);

	// Packs the keys of an importer. Those of a bone that stands still are left out.
	void Pack(const AnalogTrack& Source, FLOAT TrackTime);
	// Brings the keys of older packages to the smallest format. Returns whether anything changed.
	UBOOL Repack();

	void GetKey(FLOAT Time, const FVector& Reference, FQuat& Rotation, FVector& Position) const;
	void Keys(FKeyBlock& Block);
	INT Footprint() const;

	friend ENGINE_API FArchive& operator<<(FArchive& Ar, FBoneTrack& T);

private:
	INT NumRotations() const			{ return FullRotations.Num() + Rotations.Num(); }
	FQuat Rotation(INT Index) const		{ return FullRotations.Num() ? FullRotations(Index).GetQuat() : Rotations(Index).GetQuat(); }
	UBOOL IsFull() const				{ return Format == TRACK_FullStatic || Format == TRACK_Full; }
	UBOOL IsStatic() const				{ return Format == TRACK_FullStatic || Format >= TRACK_PackedStatic; }
	UBOOL HasPositions() const			{ return Format != TRACK_PackedTurnOnly && Format != TRACK_PackedStaticTurn; }
};

// The movement of a whole skeleton. It has a track for each bone of its set, either imported or packed ones.
class ENGINE_API MotionChunk
{
public:
	FVector				RootSpeed3D;
	FLOAT				TrackTime;			// In frames.
	INT					StartBone;
	INT					InternalVersion;
	TArray<AnalogTrack>	AnimTracks;
	AnalogTrack			RootTrack;
	TArray<FBoneTrack>	BoneTracks;

	void Erase();
	void GetKey(INT Track, FLOAT Time, const FVector& Reference, FQuat& Rotation, FVector& Position) const;
	void Keys(FKeyBlock& Block);
	INT CalculateMemFootprint(UBOOL bOnlyDrawn = 0);

	friend ENGINE_API FArchive& operator<<(FArchive& Ar, MotionChunk& M);
};
