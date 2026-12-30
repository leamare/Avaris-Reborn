// The larger functions of the mathematics.
//
// The Math folder of SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "CorePrivate.h"

FMatrix FMatrix::Identity(FPlane(1, 0, 0, 0), FPlane(0, 1, 0, 0), FPlane(0, 0, 1, 0), FPlane(0, 0, 0, 1));

// ---- Normals and positions of meshes ----

const FVector* FPackedPosition::BoxScale = NULL;
const FVector* FPackedPosition::BoxInvScale = NULL;
const FVector* FPackedPosition::BoxOffset = NULL;

// The content of the game has them packed. Other packages have whole vectors, which are packed when they are read.
template <class T, class F> static void SerializePacked(FArchive& Ar, T& Value, F&& SerializeFields)
{
	const UBOOL Packed = Ar.LicenseeVer() == XBOX_PACKAGE_FORMAT;
	check(Packed || !Ar.IsSaving() || PACKAGE_FILE_VERSION_LICENSEE == XBOX_PACKAGE_FORMAT);
	if (!Packed && Ar.IsLoading())
	{
		FVector Whole;
		Ar << Whole;
		Value = T(Whole);
	}
	else
		SerializeFields();
}
FArchive& operator<<(FArchive& Ar, FPackedNormal& Normal)
{
	SerializePacked(Ar, Normal, [&] { Ar << Normal.dwPacked; });
	return Ar;
}
FArchive& operator<<(FArchive& Ar, FPackedPosition& Position)
{
	SerializePacked(Ar, Position, [&] { Ar << Position.X << Position.Y << Position.Z; });
	return Ar;
}

// ---- Vectors ----

FRotator FVector::Rotation() const
{
	// 65535 and not 65536 to a full turn, as it has always been.
	const auto Units = [](FLOAT Radians) { return appTrunc(Radians * (FLOAT)MAXWORD / (2.f * PI)); };
	return FRotator(Units(appAtan2(Z, Size2D())), Units(appAtan2(Y, X)), 0);
}

FVector FVector::RotateAngleAxis(INT Angle, const FVector& Axis) const
{
	const FLOAT S = GMath.SinTab(Angle), C = GMath.CosTab(Angle), Rest = 1.f - C;
	const FLOAT XY = Rest * (Axis.X * Axis.Y), YZ = Rest * (Axis.Y * Axis.Z), ZX = Rest * (Axis.Z * Axis.X);
	const FVector Same = Rest * (Axis * Axis) + FVector(C, C, C), Side = Axis * S;
	return FVector(
		Same.X * X + (XY - Side.Z) * Y + (ZX + Side.Y) * Z,
		(XY + Side.Z) * X + Same.Y * Y + (YZ - Side.X) * Z,
		(ZX - Side.Y) * X + (YZ + Side.X) * Y + Same.Z * Z);
}

void FVector::FindBestAxisVectors(FVector& Axis1, FVector& Axis2) const
{
	const UBOOL Steep = Abs(Z) > Abs(X) && Abs(Z) > Abs(Y);
	const FVector Start = Steep ? FVector(1, 0, 0) : FVector(0, 0, 1);
	Axis1 = (Start - *this * (Start | *this)).SafeNormal();
	Axis2 = Axis1 ^ *this;
}

void FVector::Dot2D(const FVector& Direction, FLOAT& Lateral, FLOAT& Vertical) const
{
	const FVector Seen = TransformVectorBy(GMath.UnitCoords / Direction.Rotation());
	FVector Above(Seen.X, Seen.Y, 0.f), Aside(Seen.X, 0.f, Seen.Z);
	Above.Normalize();
	Aside.Normalize();
	Lateral = Above.X;
	Vertical = Aside.X;
}

FSphere::FSphere(const FVector* Points, INT Count) : FPlane(0, 0, 0, 0)
{
	if (!Count)
		return;
	const FBox Box(Points, Count);
	(FVector&)*this = (Box.Min + Box.Max) / 2;
	for (INT Index = 0; Index < Count; ++Index)
		W = Max(W, FDistSquared(Points[Index], *this));
	W = appSqrt(W) * 1.001f;
}

FVector FRotator::Vector() const
{
	return (GMath.UnitCoords / *this).XAxis;
}

// ---- Coordinate systems ----

template <class F> static FCoords& EachVector(FCoords& Coords, F&& Change)
{
	Change(Coords.Origin);
	Change(Coords.XAxis);
	Change(Coords.YAxis);
	Change(Coords.ZAxis);
	return Coords;
}

// Turns the plane of the axes A and B by an angle.
static void Turn(FCoords& Coords, FLOAT FVector::*A, FLOAT FVector::*B, INT Angle, FLOAT Way)
{
	const FLOAT Sine = Way * GMath.SinTab(Angle), Cosine = GMath.CosTab(Angle);
	EachVector(Coords, [=](FVector& V)
	{
		const FLOAT OldA = V.*A, OldB = V.*B;
		V.*A = OldA * Cosine + OldB * Sine;
		V.*B = OldB * Cosine - OldA * Sine;
	});
}
FCoords& FCoords::operator*=(const FRotator& Rotation)
{
	Turn(*this, &FVector::X, &FVector::Y, Rotation.Yaw, 1.f);
	Turn(*this, &FVector::X, &FVector::Z, Rotation.Pitch, 1.f);
	Turn(*this, &FVector::Z, &FVector::Y, Rotation.Roll, 1.f);
	return *this;
}
FCoords& FCoords::operator/=(const FRotator& Rotation)
{
	Turn(*this, &FVector::Z, &FVector::Y, Rotation.Roll, -1.f);
	Turn(*this, &FVector::X, &FVector::Z, Rotation.Pitch, -1.f);
	Turn(*this, &FVector::X, &FVector::Y, Rotation.Yaw, -1.f);
	return *this;
}

// The editor's mouse is not exact: the rate stays at 0 and at one half for a while. Older maps count on it.
static FLOAT SnapSheer(FLOAT Rate)
{
	const FLOAT Size = Abs(Rate);
	const FLOAT Snapped = Size > 0.65f ? Size - 0.15f : Size > 0.55f ? 0.5f : Size > 0.05f ? Size - 0.05f : 0.f;
	return Rate < 0.f ? -Snapped : Snapped;
}
static void Sheer(FCoords& Coords, const FScale& Scale, FLOAT Way)
{
	static const struct { FLOAT FVector::*Changed; FLOAT FVector::*Along; } Pairs[] =
	{
		{&FVector::X, &FVector::Y}, {&FVector::X, &FVector::Z}, {&FVector::Y, &FVector::X},
		{&FVector::Y, &FVector::Z}, {&FVector::Z, &FVector::X}, {&FVector::Z, &FVector::Y},
	};
	if (Scale.SheerAxis < SHEER_XY || Scale.SheerAxis > SHEER_ZY)
		return;
	const auto Pair = Pairs[Scale.SheerAxis - SHEER_XY];
	const FLOAT Rate = Way * SnapSheer(Scale.SheerRate);
	EachVector(Coords, [=](FVector& V) { V.*Pair.Changed += V.*Pair.Along * Rate; });
}
FCoords& FCoords::operator*=(const FScale& Scale)
{
	Sheer(*this, Scale, 1.f);
	Origin /= Scale.Scale;
	XAxis *= Scale.Scale;
	YAxis *= Scale.Scale;
	ZAxis *= Scale.Scale;
	return *this;
}
FCoords& FCoords::operator/=(const FScale& Scale)
{
	Origin *= Scale.Scale;
	XAxis /= Scale.Scale;
	YAxis /= Scale.Scale;
	ZAxis /= Scale.Scale;
	Sheer(*this, Scale, -1.f);
	return *this;
}

void FCoords::InvertAxes(FCoords& Result) const
{
	const FVector YZ = YAxis ^ ZAxis, ZX = ZAxis ^ XAxis, XY = XAxis ^ YAxis;
	const FLOAT Determinant = XAxis | YZ, Scale = Determinant ? 1.f / Determinant : 1.f;
	Result.XAxis = FVector(YZ.X, ZX.X, XY.X) * Scale;
	Result.YAxis = FVector(YZ.Y, ZX.Y, XY.Y) * Scale;
	Result.ZAxis = FVector(YZ.Z, ZX.Z, XY.Z) * Scale;
}

// The two angles that the X axis tells, and what the other axes are then still rolled by.
template <class F> static FRotator AnglesOfAxes(const FVector& X, const FVector& Y, const FVector& Z, INT (*Whole)(DOUBLE), F&& YAxisOf)
{
	const auto Units = [=](FLOAT Radians) { return Whole(Radians * 32768.f / PI); };
	FRotator Result(Units(appAtan2(X.Z, X.Size2D())), Units(appAtan2(X.Y, X.X)), 0);
	const FVector Unrolled = YAxisOf(Result);
	Result.Roll = Units(appAtan2(Z | Unrolled, Y | Unrolled));
	return Result;
}
FRotator FCoords::OrthoRotation() const
{
	return AnglesOfAxes(XAxis, YAxis, ZAxis, [](DOUBLE Value) { return (INT)Value; },
		[](const FRotator& R) { return (GMath.UnitCoords / R).YAxis; });
}
FRotator FMatrix::Rotator() const
{
	return AnglesOfAxes(GetAxis(0), GetAxis(1), GetAxis(2), [](DOUBLE Value) { return (INT)appRound(Value); },
		[](const FRotator& R) { return FRotationMatrix(R).GetAxis(1); });
}

FMatrix FCoords::Matrix() const
{
	const FVector Back = -Origin;
	return FMatrix(FPlane(XAxis.X, YAxis.X, ZAxis.X, 0), FPlane(XAxis.Y, YAxis.Y, ZAxis.Y, 0), FPlane(XAxis.Z, YAxis.Z, ZAxis.Z, 0),
		FPlane(XAxis | Back, YAxis | Back, ZAxis | Back, 1));
}

// ---- Matrices ----

FMatrix::FMatrix(const FVector& Origin, const FRotator& Rotation)
{
	*this = FRotationMatrix(Rotation) * FTranslationMatrix(Origin);
}

FMatrix FMatrix::Inverse() const
{
	const FLOAT Whole = Determinant();
	if (Whole == 0.f)
		return Identity;
	const FLOAT Scale = 1.f / Whole;
	FMatrix Result;
	for (INT Row = 0; Row < 4; ++Row)
		for (INT Column = 0; Column < 4; ++Column)
			Result.M[Row][Column] = ((Row + Column) & 1 ? -Scale : Scale) * Minor(Column, Row);
	return Result;
}

FMatrix FMatrix::TransposeAdjoint() const
{
	const FVector X = GetAxis(0), Y = GetAxis(1), Z = GetAxis(2);
	return FMatrix(FPlane(Y ^ Z, 0), FPlane(Z ^ X, 0), FPlane(X ^ Y, 0), FPlane(0, 0, 0, 1));
}

FMatrix& FMatrix::RemoveScaling()
{
	for (INT Row = 0; Row < 3; ++Row)
	{
		const FVector Axis = GetAxis(Row);
		if (Axis.SizeSquared() > SMALL_NUMBER)
			SetRow(Row, FPlane(Axis.UnsafeNormal(), M[Row][3]));
	}
	return *this;
}

FRotationMatrix::FRotationMatrix(const FRotator& Rotation)
{
	const FLOAT SR = GMath.SinTab(Rotation.Roll), CR = GMath.CosTab(Rotation.Roll);
	const FLOAT SP = GMath.SinTab(Rotation.Pitch), CP = GMath.CosTab(Rotation.Pitch);
	const FLOAT SY = GMath.SinTab(Rotation.Yaw), CY = GMath.CosTab(Rotation.Yaw);
	SetRow(0, FPlane(CP * CY, CP * SY, SP, 0));
	SetRow(1, FPlane(SR * SP * CY - CR * SY, SR * SP * SY + CR * CY, -SR * CP, 0));
	SetRow(2, FPlane(-(CR * SP * CY + SR * SY), CY * SR - CR * SP * SY, CR * CP, 0));
	SetRow(3, FPlane(0, 0, 0, 1));
}

FInverseRotationMatrix::FInverseRotationMatrix(const FRotator& Rotation)
{
	// The angles are cut down to what sines know after the sign is changed, so this is not quite a transposed FRotationMatrix.
	const FRotator Back(-Rotation.Pitch, -Rotation.Yaw, -Rotation.Roll);
	(FMatrix&)*this = FRotationMatrix(FRotator(0, Back.Yaw, 0)) * FRotationMatrix(FRotator(Back.Pitch, 0, 0)) * FRotationMatrix(FRotator(0, 0, Back.Roll));
}

FCoordsQuaternion::FCoordsQuaternion(const FCoords& Coords)
{
	const FVector &X_ = Coords.XAxis, &Y_ = Coords.YAxis, &Z_ = Coords.ZAxis;
	const FVector Turned(Z_.Y - Y_.Z, X_.Z - Z_.X, Y_.X - X_.Y);
	const FLOAT Trace = X_.X + Y_.Y + Z_.Z + 1.f;
	if (Trace > 0.001f)
	{
		const FLOAT Scale = 0.5f * appInvSqrt(Trace);
		(FQuat&)*this = FQuat(Turned.X * Scale, Turned.Y * Scale, Turned.Z * Scale, 0.25f / Scale);
		return;
	}
	// Nearly half a turn, where W is too small to divide by: from the part that is largest.
	const FLOAT XY = X_.Y + Y_.X, ZX = X_.Z + Z_.X, YZ = Y_.Z + Z_.Y;
	const INT Largest = X_.X > Y_.Y && X_.X > Z_.Z ? 0 : Y_.Y > Z_.Z ? 1 : 2;
	const FLOAT Own = Largest == 0 ? 1.f + X_.X - Y_.Y - Z_.Z : Largest == 1 ? 1.f + Y_.Y - X_.X - Z_.Z : 1.f + Z_.Z - X_.X - Y_.Y;
	const FLOAT Scale = 0.5f * appInvSqrt(Own), Part = 0.25f / Scale;
	(FQuat&)*this = Largest == 0 ? FQuat(Part, XY * Scale, ZX * Scale, Turned.X * Scale)
		: Largest == 1 ? FQuat(XY * Scale, Part, YZ * Scale, Turned.Y * Scale)
		: FQuat(ZX * Scale, YZ * Scale, Part, Turned.Z * Scale);
}

// ---- Curves ----

void FInterpCurve::AddPoint(FLOAT In, FLOAT Out)
{
	INT Place = 0;
	while (Place < Points.Num() && Points(Place).InVal < In)
		++Place;
	Points.Insert(Place);
	Points(Place) = FInterpCurvePoint(In, Out);
}

FLOAT FInterpCurve::Eval(FLOAT In) const
{
	const INT Count = Points.Num();
	if (Count < 2 || !(In >= Points(0).InVal && In <= Points(Count - 1).InVal))
		return 0.f;
	INT Next = 1;
	while (Points(Next).InVal < In)
		++Next;
	const FInterpCurvePoint &A = Points(Next - 1), &B = Points(Next);
	// Two points at the same place are a step.
	return A.InVal == B.InVal ? A.OutVal : Lerp(A.OutVal, B.OutVal, (In - A.InVal) / (B.InVal - A.InVal));
}

// ---- Crossings ----

UBOOL FLineExtentBoxIntersection(const FBox& SmallBox, const FVector& Start, const FVector& End, const FVector& Extent,
	FVector& HitLocation, FVector& HitNormal, FLOAT& HitTime)
{
	const FBox Box = SmallBox.ExpandBy(Extent);
	const FVector Direction = End - Start;
	FVector Way, Time(0, 0, 0);
	for (INT Axis = 0; Axis < 3; ++Axis)
	{
		if (!FWayToBox(Start.Component(Axis), Direction.Component(Axis), Box.Min.Component(Axis), Box.Max.Component(Axis), Way.Component(Axis)))
			return 0;
		if (Way.Component(Axis) != 0.f)
			Time.Component(Axis) = Way.Component(Axis) / Direction.Component(Axis);
	}
	if (Way.IsZero())		// It starts inside.
	{
		HitLocation = Start;
		HitNormal = FVector(0, 0, 1);
		HitTime = 0.f;
		return 1;
	}

	// It is in the box once it has passed the last of the sides.
	INT Last = Time.Y > Time.Z ? 1 : 2;
	if (Time.X > Time.Component(Last))
		Last = 0;
	HitTime = Time.Component(Last);
	HitNormal = FVector(0, 0, 0);
	HitNormal.Component(Last) = Way.Component(Last) > 0.f ? -1.f : 1.f;
	if (!(HitTime <= 1.f))
		return 0;
	HitLocation = Start + Direction * HitTime;
	return FOnBox(HitLocation, Box);
}

void FTexCoordsToVectors(FVector V0, FVector UV0, FVector V1, FVector UV1, FVector V2, FVector UV2, FVector* Base, FVector* U, FVector* V)
{
	// Coordinates that do not change between two of the points could leave nothing to solve; a nudge helps.
	if (UV0.X == UV1.X || UV1.X == UV2.X || UV2.X == UV0.X || UV0.Y == UV1.Y || UV1.Y == UV2.Y || UV2.Y == UV0.Y)
	{
		UV1 += FVector(0.004173f, 0.004123f, 0.f);
		UV2 += FVector(0.003173f, 0.003123f, 0.f);
	}
	const FVector Zero(0, 0, 0), Normal = ((V0 - V1) ^ (V2 - V0)).SafeNormal();
	const FCoords ToEdges = FCoords(Zero, V1 - V0, V2 - V0, Normal).Inverse();
	*U = FVector(UV1.X - UV0.X, UV2.X - UV0.X, 0).TransformVectorBy(ToEdges);
	*V = FVector(UV1.Y - UV0.Y, UV2.Y - UV0.Y, 0).TransformVectorBy(ToEdges);
	const FVector Start(UV0.X - (*U | V0), UV0.Y - (*V | V0), 0);
	*Base = -Start.TransformVectorBy(FCoords(Zero, *U, *V, Normal).Inverse());
}
