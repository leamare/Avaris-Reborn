// Vectors, planes and spheres, and the small forms in which meshes store positions and normals.
#pragma once

// A normal in 32 bits: 11 for X, 11 for Y and 10 for Z.
class FPackedNormal
{
public:
	DWORD dwPacked;

	FPackedNormal() : dwPacked(0) {}
	FPackedNormal(DWORD Packed) : dwPacked(Packed) {}
	FPackedNormal(const FVector& Normal);
	FVector Unpack() const;

	FLOAT operator|(const FVector& V) const;
	FVector operator*(const FVector& V) const;
	FVector operator*(FLOAT Scale) const;
	FVector operator/(FLOAT Scale) const;
	FVector operator+(const FVector& V) const;
	FVector operator-(const FVector& V) const;

	friend CORE_API FArchive& operator<<(FArchive& Ar, FPackedNormal& Normal);
};

// A position in 48 bits, relative to the box of its mesh. Whoever reads or writes one names the box first.
#pragma pack(push, 1)
class FPackedPosition
{
public:
	SWORD X, Y, Z;

	FPackedPosition() : X(0), Y(0), Z(0) {}
	FPackedPosition(const FVector& Position);
	FVector Unpack() const;

	static void SetCompressionVectors(const FVector* Scale, const FVector* InvScale, const FVector* Offset)
	{
		BoxScale = Scale;
		BoxInvScale = InvScale;
		BoxOffset = Offset;
	}
	static void ClearCompressionVectors()		{ SetCompressionVectors(NULL, NULL, NULL); }

	FLOAT operator|(const FVector& V) const;
	FVector operator*(const FVector& V) const;
	FVector operator*(FLOAT Scale) const;
	FVector operator/(FLOAT Scale) const;
	FVector operator+(const FVector& V) const;
	FVector operator-(const FVector& V) const;

	friend CORE_API FArchive& operator<<(FArchive& Ar, FPackedPosition& Position);

private:
	CORE_API static const FVector *BoxScale, *BoxInvScale, *BoxOffset;
};
#pragma pack(pop)

class FVector
{
public:
	FLOAT X, Y, Z;

	FVector() {}
	FVector(FLOAT InX, FLOAT InY, FLOAT InZ) : X(InX), Y(InY), Z(InZ) {}
	FVector(const FPackedNormal& Packed) { Unpack(Packed.dwPacked); }
	FVector(const FPackedPosition& Packed) { *this = Packed.Unpack(); }

	FVector operator-() const						{ return FVector(-X, -Y, -Z); }
	FVector operator+(const FVector& V) const		{ return FVector(X + V.X, Y + V.Y, Z + V.Z); }
	FVector operator-(const FVector& V) const		{ return FVector(X - V.X, Y - V.Y, Z - V.Z); }
	FVector operator*(const FVector& V) const		{ return FVector(X * V.X, Y * V.Y, Z * V.Z); }
	FVector operator*(FLOAT Scale) const			{ return FVector(X * Scale, Y * Scale, Z * Scale); }
	FVector operator/(FLOAT Scale) const			{ return *this * (1.f / Scale); }
	friend FVector operator*(FLOAT Scale, const FVector& V)	{ return V * Scale; }

	FVector& operator+=(const FVector& V)			{ return *this = FVector(X + V.X, Y + V.Y, Z + V.Z); }
	FVector& operator-=(const FVector& V)			{ return *this = FVector(X - V.X, Y - V.Y, Z - V.Z); }
	FVector& operator*=(const FVector& V)			{ return *this = FVector(X * V.X, Y * V.Y, Z * V.Z); }
	FVector& operator/=(const FVector& V)			{ return *this = FVector(X / V.X, Y / V.Y, Z / V.Z); }
	FVector& operator*=(FLOAT Scale)				{ return *this = FVector(X * Scale, Y * Scale, Z * Scale); }
	FVector& operator/=(FLOAT Scale)				{ return *this *= 1.f / Scale; }

	// The dot product and the cross product.
	FLOAT operator|(const FVector& V) const			{ return X * V.X + Y * V.Y + Z * V.Z; }
	FVector operator^(const FVector& V) const		{ return FVector(Y * V.Z - Z * V.Y, Z * V.X - X * V.Z, X * V.Y - Y * V.X); }

	UBOOL operator==(const FVector& V) const		{ return X == V.X && Y == V.Y && Z == V.Z; }
	UBOOL operator!=(const FVector& V) const		{ return !(*this == V); }

	FLOAT& Component(INT Index)						{ return (&X)[Index]; }
	FLOAT Component(INT Index) const				{ return (&X)[Index]; }
	FLOAT& operator[](INT Index)					{ check(Index >= 0 && Index < 3); return Component(Index); }

	FLOAT GetMax() const							{ return Max(Max(X, Y), Z); }
	FLOAT GetMin() const							{ return Min(Min(X, Y), Z); }
	FLOAT GetAbsMax() const							{ return Max(Max(Abs(X), Abs(Y)), Abs(Z)); }
	FLOAT SizeSquared() const						{ return X * X + Y * Y + Z * Z; }
	FLOAT SizeSquared2D() const						{ return X * X + Y * Y; }
	FLOAT Size() const								{ return appSqrt(SizeSquared()); }
	FLOAT Size2D() const							{ return appSqrt(SizeSquared2D()); }

	UBOOL IsZero() const							{ return X == 0.f && Y == 0.f && Z == 0.f; }
	UBOOL IsNearlyZero() const
	{
		return Abs(X) < KINDA_SMALL_NUMBER && Abs(Y) < KINDA_SMALL_NUMBER && Abs(Z) < KINDA_SMALL_NUMBER;
	}
	UBOOL IsUniform() const							{ return Abs(X - Y) < KINDA_SMALL_NUMBER && Abs(Y - Z) < KINDA_SMALL_NUMBER; }

	// The same direction with the length 1. Next to nothing has no direction: Normalize leaves it and gives 0,
	// the others give a zero vector.
	UBOOL Normalize()
	{
		const FLOAT Square = SizeSquared();
		if (!(Square >= SMALL_NUMBER))
			return 0;
		*this *= 1.f / appSqrt(Square);
		return 1;
	}
	FVector SafeNormal() const
	{
		const FLOAT Square = SizeSquared();
		return Square < SMALL_NUMBER ? FVector(0.f, 0.f, 0.f) : *this * appInvSqrt(Square);
	}
	FVector GetNormalized() const					{ return SafeNormal(); }
	FVector UnsafeNormal() const					{ return *this * appInvSqrt(SizeSquared()); }

	// One of the axes, never the one along which this vector lies.
	FVector GetNonParallel() const
	{
		return Abs(X) > 0.57f ? FVector(0, 1, 0) : Abs(Y) > 0.57f ? FVector(0, 0, 1) : FVector(1, 0, 0);
	}
	FVector GridSnap(const FVector& Grid) const		{ return FVector(FSnap(X, Grid.X), FSnap(Y, Grid.Y), FSnap(Z, Grid.Z)); }
	FVector BoundToCube(FLOAT Radius) const
	{
		return FVector(Clamp(X, -Radius, Radius), Clamp(Y, -Radius, Radius), Clamp(Z, -Radius, Radius));
	}
	void AddBounded(const FVector& V, FLOAT Radius = MAXSWORD)	{ *this = (*this + V).BoundToCube(Radius); }
	FVector ProjectOnTo(const FVector& V) const		{ return (*this | V) / (V | V) * V; }
	FVector MirrorByVector(const FVector& Normal) const	{ return *this - Normal * (2.f * (*this | Normal)); }

	FVector TransformPointBy(const FCoords& Coords) const;
	FVector TransformVectorBy(const FCoords& Coords) const;
	FVector TransformVectorByTranspose(const FCoords& Coords) const;
	FVector PivotTransform(const FCoords& Coords) const;

	CORE_API FRotator Rotation() const;
	CORE_API FVector RotateAngleAxis(INT Angle, const FVector& Axis) const;
	// Two vectors that stand upright on this one and on each other.
	CORE_API void FindBestAxisVectors(FVector& Axis1, FVector& Axis2) const;
	// How much this points the way of a direction, seen from above and seen from the side.
	CORE_API void Dot2D(const FVector& Direction, FLOAT& Lateral, FLOAT& Vertical) const;

	void Unpack(DWORD Packed)
	{
		X = (INT(Packed << 21) >> 21) * (1.f / 1023.f);
		Y = (INT(Packed << 10) >> 21) * (1.f / 1023.f);
		Z = (INT(Packed) >> 22) * (1.f / 511.f);
	}
	DWORD Pack() const
	{
		return ((DWORD)(INT)(Z * 511.f) & 0x3ff) << 22 | ((DWORD)(INT)(Y * 1023.f) & 0x7ff) << 11 | ((DWORD)(INT)(X * 1023.f) & 0x7ff);
	}

	friend FArchive& operator<<(FArchive& Ar, FVector& V)	{ return Ar << V.X << V.Y << V.Z; }
};

inline FPackedNormal::FPackedNormal(const FVector& Normal) : dwPacked(Normal.Pack()) {}
inline FVector FPackedNormal::Unpack() const						{ return FVector(*this); }
inline FLOAT FPackedNormal::operator|(const FVector& V) const		{ return Unpack() | V; }
inline FVector FPackedNormal::operator*(const FVector& V) const		{ return Unpack() * V; }
inline FVector FPackedNormal::operator*(FLOAT Scale) const			{ return Unpack() * Scale; }
inline FVector FPackedNormal::operator/(FLOAT Scale) const			{ return Unpack() / Scale; }
inline FVector FPackedNormal::operator+(const FVector& V) const		{ return Unpack() + V; }
inline FVector FPackedNormal::operator-(const FVector& V) const		{ return Unpack() - V; }

inline FPackedPosition::FPackedPosition(const FVector& Position)
{
	check(BoxInvScale && BoxOffset);
	const FVector Share = (Position - *BoxOffset) * *BoxInvScale;		// From -1 to 1.
	X = appRound(32767.f * Share.X);
	Y = appRound(32767.f * Share.Y);
	Z = appRound(32767.f * Share.Z);
}
inline FVector FPackedPosition::Unpack() const
{
	check(BoxScale && BoxOffset);
	return FVector(X, Y, Z) * (1.f / 32767.f) * *BoxScale + *BoxOffset;
}
inline FLOAT FPackedPosition::operator|(const FVector& V) const		{ return Unpack() | V; }
inline FVector FPackedPosition::operator*(const FVector& V) const	{ return Unpack() * V; }
inline FVector FPackedPosition::operator*(FLOAT Scale) const		{ return Unpack() * Scale; }
inline FVector FPackedPosition::operator/(FLOAT Scale) const		{ return Unpack() / Scale; }
inline FVector FPackedPosition::operator+(const FVector& V) const	{ return Unpack() + V; }
inline FVector FPackedPosition::operator-(const FVector& V) const	{ return Unpack() - V; }

// The points P with (P | Normal) == W. Also used for any four numbers.
class FPlane : public FVector
{
public:
	FLOAT W;

	FPlane() {}
	FPlane(const FVector& V) : FVector(V), W(0) {}
	FPlane(FLOAT InX, FLOAT InY, FLOAT InZ, FLOAT InW) : FVector(InX, InY, InZ), W(InW) {}
	FPlane(const FVector& Normal, FLOAT InW) : FVector(Normal), W(InW) {}
	FPlane(const FVector& Base, const FVector& Normal) : FVector(Normal), W(Base | Normal) {}
	FPlane(const FVector& A, const FVector& B, const FVector& C) : FVector(((B - A) ^ (C - A)).SafeNormal())	{ W = A | *this; }

	FLOAT PlaneDot(const FVector& P) const			{ return X * P.X + Y * P.Y + Z * P.Z - W; }
	FPlane Flip() const								{ return FPlane(-X, -Y, -Z, -W); }

	FPlane operator+(const FPlane& P) const			{ return FPlane(X + P.X, Y + P.Y, Z + P.Z, W + P.W); }
	FPlane operator-(const FPlane& P) const			{ return FPlane(X - P.X, Y - P.Y, Z - P.Z, W - P.W); }
	FPlane operator*(const FPlane& P) const			{ return FPlane(X * P.X, Y * P.Y, Z * P.Z, W * P.W); }
	FPlane operator*(FLOAT Scale) const				{ return FPlane(X * Scale, Y * Scale, Z * Scale, W * Scale); }
	FPlane operator/(FLOAT Scale) const				{ return *this * (1.f / Scale); }
	FPlane& operator+=(const FPlane& P)				{ return *this = *this + P; }
	FPlane& operator-=(const FPlane& P)				{ return *this = *this - P; }
	FPlane& operator*=(const FPlane& P)				{ return *this = *this * P; }
	FPlane& operator*=(FLOAT Scale)					{ return *this = *this * Scale; }
	FPlane& operator/=(FLOAT Scale)					{ return *this = *this / Scale; }
	UBOOL operator==(const FPlane& P) const			{ return X == P.X && Y == P.Y && Z == P.Z && W == P.W; }
	UBOOL operator!=(const FPlane& P) const			{ return !(*this == P); }

	FPlane TransformBy(const FCoords& Coords) const;
	FPlane TransformBy(const FMatrix& M) const;
	// For many planes and one matrix, with what M.TransposeAdjoint() and M.Determinant() give.
	FPlane TransformByUsingAdjointT(const FMatrix& M, const FMatrix& Adjoint) const;
	FPlane TransformByUsingAdjointT(const FMatrix& M, FLOAT Determinant, const FMatrix& Adjoint) const;

	friend FArchive& operator<<(FArchive& Ar, FPlane& P)	{ return Ar << P.X << P.Y << P.Z << P.W; }
};

// The centre, and the radius in W.
class FSphere : public FPlane
{
public:
	FSphere() {}
	FSphere(INT) : FPlane(0, 0, 0, 0) {}
	FSphere(const FVector& Center, FLOAT Radius) : FPlane(Center, Radius) {}
	CORE_API FSphere(const FVector* Points, INT Count);

	FSphere TransformBy(const FMatrix& M) const;

	friend FArchive& operator<<(FArchive& Ar, FSphere& S)
	{
		return Ar.Ver() <= 61 ? Ar << (FVector&)S : Ar << (FPlane&)S;
	}
};

class FEdge
{
public:
	FVector Vertex[2];

	FEdge() {}
	FEdge(const FVector& A, const FVector& B) : Vertex{A, B} {}

	// The direction does not matter.
	UBOOL operator==(const FEdge& E) const
	{
		return (Vertex[0] == E.Vertex[0] && Vertex[1] == E.Vertex[1]) || (Vertex[0] == E.Vertex[1] && Vertex[1] == E.Vertex[0]);
	}
};

// A corner of a brush that is selected in the editor.
class FVertexHit
{
public:
	class ABrush* pBrush;
	INT PolyIndex, VertexIndex;

	FVertexHit(class ABrush* Brush = NULL, INT Poly = 0, INT Vertex = 0) : pBrush(Brush), PolyIndex(Poly), VertexIndex(Vertex) {}
	UBOOL operator==(const FVertexHit& V) const
	{
		return pBrush == V.pBrush && PolyIndex == V.PolyIndex && VertexIndex == V.VertexIndex;
	}
	UBOOL operator!=(const FVertexHit& V) const		{ return !(*this == V); }
};
