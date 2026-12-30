// Ranges of numbers, boxes and curves.
#pragma once

// From Min to Max. The constructor sorts them; the operators that change a range do not.
class FRange
{
public:
	FLOAT Min, Max;

	FRange() {}
	FRange(FLOAT Value) : Min(Value), Max(Value) {}
	FRange(FLOAT A, FLOAT B) : Min(::Min(A, B)), Max(::Max(A, B)) {}

	FRange operator-() const						{ return FRange(-Min, -Max); }
	FRange operator+(const FRange& R) const			{ return FRange(Min + R.Min, Max + R.Max); }
	FRange operator-(const FRange& R) const			{ return FRange(Min - R.Min, Max - R.Max); }
	FRange operator*(const FRange& R) const			{ return FRange(Min * R.Min, Max * R.Max); }
	FRange operator*(FLOAT Scale) const				{ return *this * FRange(Scale); }
	FRange operator/(FLOAT Scale) const				{ return *this * FRange(1.0 / Scale); }
	friend FRange operator*(FLOAT Scale, const FRange& R)	{ return R * Scale; }

	FRange& operator+=(const FRange& R)				{ Min += R.Min; Max += R.Max; return *this; }
	FRange& operator-=(const FRange& R)				{ Min -= R.Min; Max -= R.Max; return *this; }
	FRange& operator*=(const FRange& R)				{ Min *= R.Min; Max *= R.Max; return *this; }
	FRange& operator/=(const FRange& R)				{ Min /= R.Min; Max /= R.Max; return *this; }
	FRange& operator*=(FLOAT Scale)					{ return *this *= FRange(Scale); }
	FRange& operator/=(FLOAT Scale)					{ return *this *= FRange(1.0 / Scale); }

	UBOOL operator==(const FRange& R) const			{ return Min == R.Min && Max == R.Max; }
	UBOOL operator!=(const FRange& R) const			{ return !(*this == R); }

	FLOAT GetMin() const							{ return ::Min(Min, Max); }
	FLOAT GetMax() const							{ return ::Max(Min, Max); }
	FLOAT Size() const								{ return GetMax() - GetMin(); }
	FLOAT GetCenter() const							{ return (Max + Min) / 2.f; }
	UBOOL IsZero() const							{ return Min == 0.f && Max == 0.f; }
	UBOOL IsNearlyZero() const						{ return Abs(Min) < KINDA_SMALL_NUMBER && Abs(Max) < KINDA_SMALL_NUMBER; }

	FLOAT GetRangeValue(FLOAT Alpha) const			{ return Min + (Max - Min) * Alpha; }

	// A number of the range. A range of one number takes nothing from the random numbers.
	FLOAT GetRand() const							{ return Min == Max ? Max : Max + (Min - Max) * appFrand(); }
	FLOAT GetSRand() const							{ return Min == Max ? Max : Max + (Min - Max) * appSRand(); }		// The same ones in every run.

	friend FArchive& operator<<(FArchive& Ar, FRange& R)	{ return Ar << R.Min << R.Max; }
};

class FRangeVector
{
public:
	FRange X, Y, Z;

	FRangeVector() {}
	FRangeVector(const FRange& InX, const FRange& InY, const FRange& InZ) : X(InX), Y(InY), Z(InZ) {}
	FRangeVector(const FVector& V) : X(V.X), Y(V.Y), Z(V.Z) {}

	FRangeVector operator-() const						{ return FRangeVector(-X, -Y, -Z); }
	FRangeVector operator+(const FRangeVector& R) const	{ return FRangeVector(X + R.X, Y + R.Y, Z + R.Z); }
	FRangeVector operator-(const FRangeVector& R) const	{ return FRangeVector(X - R.X, Y - R.Y, Z - R.Z); }
	FRangeVector operator*(const FRangeVector& R) const	{ return FRangeVector(X * R.X, Y * R.Y, Z * R.Z); }
	FRangeVector operator*(FLOAT Scale) const			{ return FRangeVector(X * Scale, Y * Scale, Z * Scale); }
	FRangeVector operator/(FLOAT Scale) const			{ return FRangeVector(X / Scale, Y / Scale, Z / Scale); }
	friend FRangeVector operator*(FLOAT Scale, const FRangeVector& R)	{ return R * Scale; }

	FRangeVector& operator+=(const FRangeVector& R)		{ X += R.X; Y += R.Y; Z += R.Z; return *this; }
	FRangeVector& operator-=(const FRangeVector& R)		{ X -= R.X; Y -= R.Y; Z -= R.Z; return *this; }
	FRangeVector& operator*=(const FRangeVector& R)		{ X *= R.X; Y *= R.Y; Z *= R.Z; return *this; }
	FRangeVector& operator/=(const FRangeVector& R)		{ X /= R.X; Y /= R.Y; Z /= R.Z; return *this; }
	FRangeVector& operator*=(FLOAT Scale)				{ X *= Scale; Y *= Scale; Z *= Scale; return *this; }
	FRangeVector& operator/=(FLOAT Scale)				{ X /= Scale; Y /= Scale; Z /= Scale; return *this; }

	UBOOL operator==(const FRangeVector& R) const		{ return X == R.X && Y == R.Y && Z == R.Z; }
	UBOOL operator!=(const FRangeVector& R) const		{ return !(*this == R); }

	UBOOL IsZero() const							{ return X.IsZero() && Y.IsZero() && Z.IsZero(); }
	UBOOL IsNearlyZero() const						{ return X.IsNearlyZero() && Y.IsNearlyZero() && Z.IsNearlyZero(); }
	FVector GetCenter() const						{ return FVector(X.GetCenter(), Y.GetCenter(), Z.GetCenter()); }
	FVector GetMax() const							{ return FVector(X.GetMax(), Y.GetMax(), Z.GetMax()); }
	FVector GetRand() const							{ return PickRandom<&FRange::GetRand>(); }
	FVector GetSRand() const						{ return PickRandom<&FRange::GetSRand>(); }

	friend FArchive& operator<<(FArchive& Ar, FRangeVector& R)	{ return Ar << R.X << R.Y << R.Z; }

private:
	// Always X, Y, Z in this order, whatever the compiler does with the arguments of a call.
	template <FLOAT (FRange::*Pick)() const> FVector PickRandom() const
	{
		FVector Result;
		Result.X = (X.*Pick)();
		Result.Y = (Y.*Pick)();
		Result.Z = (Z.*Pick)();
		return Result;
	}
};

// A box along the axes. One with only zeros is empty: it has not got its first point yet.
class FBox
{
public:
	FVector Min, Max;

	FBox() {}
	FBox(INT)										{ Init(); }
	FBox(const FVector& InMin, const FVector& InMax) : Min(InMin), Max(InMax) {}
	FBox(const FVector* Points, INT Count)
	{
		Init();
		for (INT Index = 0; Index < Count; ++Index)
			*this += Points[Index];
	}

	void Init()										{ Min = Max = FVector(0.f, 0.f, 0.f); }
	UBOOL IsValid() const							{ return !Min.IsZero() || !Max.IsZero(); }

	// Grows it so that it holds the point, or the other box.
	FBox& operator+=(const FVector& Point)
	{
		if (IsValid())
			return Unite(Point, Point);
		const FLOAT Little = KINDA_SMALL_NUMBER;		// In place of the zero point, with which it would stay empty.
		Min = Max = Point.IsZero() ? FVector(Little, Little, Little) : Point;
		return *this;
	}
	FBox& operator+=(const FBox& Other)
	{
		return !Other.IsValid() ? *this : IsValid() ? Unite(Other.Min, Other.Max) : *this = Other;
	}
	FBox operator+(const FVector& Point) const		{ return FBox(*this) += Point; }
	FBox operator+(const FBox& Other) const			{ return FBox(*this) += Other; }

	// 0 is Min and 1 is Max.
	FVector& GetExtrema(INT Index)					{ return Index ? Max : Min; }
	const FVector& GetExtrema(INT Index) const		{ return Index ? Max : Min; }
	FVector& operator[](INT Index)					{ check(Index == 0 || Index == 1); return GetExtrema(Index); }

	// The box around the corners in another place.
	FBox TransformBy(const FMatrix& Matrix) const
	{
		return AroundCorners([&](const FVector& Corner) { return Matrix.TransformFVector(Corner); });
	}
	FBox TransformBy(const FCoords& Coords) const
	{
		return AroundCorners([&](const FVector& Corner) { return Corner.TransformPointBy(Coords); });
	}
	FBox ExpandBy(const FVector& Extent) const		{ return FBox(Min - Extent, Max + Extent); }
	FBox ExpandBy(FLOAT Extent) const				{ return ExpandBy(FVector(Extent, Extent, Extent)); }

	FVector GetCenter() const						{ return (Min + Max) * 0.5f; }
	FVector GetExtent() const						{ return (Max - Min) * 0.5f; }
	void GetCenterAndExtents(FVector& Center, FVector& Extent) const
	{
		Extent = GetExtent();
		Center = Min + Extent;
	}

	bool Intersect(const FBox& Other) const
	{
		return !(Min.X > Other.Max.X || Other.Min.X > Max.X || Min.Y > Other.Max.Y || Other.Min.Y > Max.Y || Min.Z > Other.Max.Z || Other.Min.Z > Max.Z);
	}
	UBOOL PointInBox(const FVector& P) const
	{
		return P.X >= Min.X && P.X <= Max.X && P.Y >= Min.Y && P.Y <= Max.Y && P.Z >= Min.Z && P.Z <= Max.Z;
	}
	UBOOL PointInBox(const FVector& P, FLOAT Extent) const	{ return ExpandBy(Extent).PointInBox(P); }

	friend FArchive& operator<<(FArchive& Ar, FBox& Box)
	{
		Ar << Box.Min << Box.Max;
		if (Ar.IsLoading() && Ar.Ver() < 146)
		{
			BYTE Valid;			// Older packages say outright whether it is empty.
			Ar << Valid;
		}
		return Ar;
	}

private:
	FBox& Unite(const FVector& Low, const FVector& High)
	{
		Min = FVector(::Min(Min.X, Low.X), ::Min(Min.Y, Low.Y), ::Min(Min.Z, Low.Z));
		Max = FVector(::Max(Max.X, High.X), ::Max(Max.Y, High.Y), ::Max(Max.Z, High.Z));
		return *this;
	}
	template <class F> FBox AroundCorners(F&& Move) const
	{
		FBox Result(0);
		for (INT Corner = 0; Corner < 8; ++Corner)
			Result += Move(FVector(GetExtrema(Corner >> 2 & 1).X, GetExtrema(Corner >> 1 & 1).Y, GetExtrema(Corner & 1).Z));
		return Result;
	}
};

class FInterpCurvePoint
{
public:
	FLOAT InVal, OutVal;

	FInterpCurvePoint() {}
	FInterpCurvePoint(FLOAT In, FLOAT Out) : InVal(In), OutVal(Out) {}
	UBOOL operator==(const FInterpCurvePoint& P) const	{ return InVal == P.InVal && OutVal == P.OutVal; }

	friend FArchive& operator<<(FArchive& Ar, FInterpCurvePoint& P)	{ return Ar << P.InVal << P.OutVal; }
};

// A curve of straight pieces, its points sorted by InVal. Scripts have it as a structure, so it is not cleared here.
class FInterpCurve
{
public:
	TArrayNoInit<FInterpCurvePoint> Points;

	CORE_API void AddPoint(FLOAT In, FLOAT Out);
	CORE_API FLOAT Eval(FLOAT In) const;			// 0 outside of the curve, and for one of less than two points.
	void operator=(const FInterpCurve& Other)		{ Points = Other.Points; }

	friend FArchive& operator<<(FArchive& Ar, FInterpCurve& Curve)	{ return Ar << Curve.Points; }
};

// The same as a variable of C++.
class FInterpCurveInit : public FInterpCurve
{
public:
	FInterpCurveInit()								{ appMemzero(&Points, sizeof(Points)); }
};
