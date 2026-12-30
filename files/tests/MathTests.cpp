// Vectors, rotations, matrices, boxes and crossings. The numbers of the long runs are those of the mathematics the engine
// had before: positions, paths and the content depend on the last bit of them.
#ifndef _WIN32
#include <errno.h>
#endif
#include <math.h>
#include <initializer_list>
#include "CorePrivate.h"
#include "SystemMalloc.h"
#include "FFeedbackContextAnsi.h"

#include <stdio.h>

static INT Failures = 0;

static void Expect(bool Condition, const ANSICHAR* What)
{
	if (!Condition)
	{
		fprintf(stderr, "FAIL: %s\n", What);
		++Failures;
	}
}

// ---- The same numbers in every run and on every system ----

static DWORD RandomState = 1;
static DWORD Random()
{
	RandomState = RandomState * 1664525u + 1013904223u;
	RandomState ^= RandomState >> 13;
	return RandomState >> 3;
}
static FLOAT Share()			{ return (INT)(Random() % 2000001) / 1000000.f - 1.f; }		// From -1 to 1.
static FLOAT Number()			// Of any size, and often one of those that make trouble.
{
	switch (Random() % 6)
	{
	case 0:		return 0.f;
	case 1:		return (FLOAT)((INT)(Random() % 2001) - 1000);
	case 2:		return Share() * 0.001f;
	case 3:		return Share() * 30000.f;
	default:	return Share() * 200.f;
	}
}
static FVector Point()
{
	const FLOAT X = Number(), Y = Number(), Z = Number();
	return FVector(X, Y, Z);
}
static FPlane Four()
{
	const FVector V = Point();
	return FPlane(V, Number());
}
static FMatrix AnyMatrix()
{
	const FPlane A = Four(), B = Four(), C = Four(), D = Four();
	return FMatrix(A, B, C, D);
}
static FCoords AnyCoords()
{
	const FVector A = Point(), B = Point(), C = Point(), D = Point();
	return FCoords(A, B, C, D);
}
static FBox AnyBox()
{
	const FVector A = Point(), B = Point();
	return Random() % 10 ? FBox(A, A) + B : FBox(0);
}
static FRotator Turn()
{
	const INT Pitch = (INT)(Random() % 400000) - 200000, Yaw = (INT)(Random() % 400000) - 200000, Roll = (INT)(Random() % 400000) - 200000;
	return FRotator(Pitch, Yaw, Roll);
}
static FVector Direction()
{
	FVector V;
	do
	{
		V.X = Share();
		V.Y = Share();
		V.Z = Share();
	} while (V.SizeSquared() < 0.01f);
	return V.SafeNormal();
}

// ---- What came out, as one number ----

static DWORD Hash;
static void Note(FLOAT Value)
{
	Value += 0.f;					// There is only one zero.
	DWORD Bits = 0x7fc00000;		// And only one "not a number".
	if (Value == Value)
		appMemcpy(&Bits, &Value, 4);
	Hash = (Hash ^ Bits) * 16777619u;
	Hash ^= Hash >> 15;
}
static void Note(const FVector& V)		{ Note(V.X); Note(V.Y); Note(V.Z); }
static void Note(const FPlane& P)		{ Note((const FVector&)P); Note(P.W); }
static void Note(const FCoords& C)		{ Note(C.Origin); Note(C.XAxis); Note(C.YAxis); Note(C.ZAxis); }
static void Note(const FBox& B)			{ Note(B.Min); Note(B.Max); }
static void Note(const FMatrix& M)
{
	for (INT Index = 0; Index < 16; ++Index)
		Note(M.M[Index / 4][Index % 4]);
}

template <class F> static void Same(const ANSICHAR* What, DWORD Before, F&& Step)
{
	Hash = 2166136261u;
	RandomState = 1;
	for (INT Index = 0; Index < 20000; ++Index)
		Step();
	if (Hash != Before)
	{
		fprintf(stderr, "FAIL: %s gives 0x%08x and not 0x%08x\n", What, Hash, Before);
		++Failures;
	}
}

static void TestSameNumbers()
{
	Same("vectors", 0x264d0d5c, []
	{
		FVector A = Point(), B = Point();
		FLOAT Scale = Number();
		Scale = Scale == 0.f ? 3.f : Scale;
		Note(A + B); Note(A - B); Note(A * B); Note(A * Scale); Note(A / Scale); Note(A | B); Note(A ^ B);
		Note(A.Size()); Note(A.Size2D()); Note(A.GetAbsMax()); Note(A.GetNonParallel()); Note(A.BoundToCube(Abs(Scale)));
		Note(A.GridSnap(FVector(16.f, 0.f, 3.f))); Note(FDist(A, B)); Note(FBoxPushOut(A, B)); Note(A.IsNearlyZero());
	});
	Same("coordinate systems", 0xde96302f, []
	{
		const FCoords A = AnyCoords(), B = AnyCoords();
		const FVector V = Point();
		FCoords Based;
		A.ApplyBase(Based, B);
		Note(A * B); Note(A * V); Note(A / V); Note(A.Transpose()); Note(A.Inverse()); Note(A.ApplyPivot(B)); Note(Based); Note(A.Matrix());
		Note(V.TransformPointBy(A)); Note(V.TransformVectorBy(A)); Note(V.TransformVectorByTranspose(A)); Note(V.PivotTransform(A));
	});
	Same("scales", 0xee059ae8, []
	{
		const FCoords A = AnyCoords();
		FVector Factors = Point();
		for (INT Axis = 0; Axis < 3; ++Axis)
			Factors.Component(Axis) = Factors.Component(Axis) == 0.f ? 1.f : Factors.Component(Axis);
		const FLOAT Rate = Share() * 1.5f;
		FScale Scale(Factors, Rate, (ESheerAxis)(Random() % 7));
		Note(A * Scale); Note(A / Scale); Note(Scale.Orientation());
	});
	Same("matrices", 0x6a691cb6, []
	{
		FMatrix A = AnyMatrix();
		const FMatrix B = AnyMatrix();
		const FPlane P = Four();
		Note(A * B); Note(A.Transpose()); Note(A.Determinant()); Note(A.Inverse()); Note(A.TransposeAdjoint()); Note(A.Coords());
		Note(A.TransformFPlane(P)); Note(A.TransformFVector(P)); Note(A.TransformNormal(P));
	});
	Same("boxes", 0xe5a18649, []
	{
		const FBox A = AnyBox(), B = AnyBox();
		const FVector P = Point();
		Note(A + B); Note(A + P); Note(A.ExpandBy(P)); Note(A.GetCenter()); Note(A.GetExtent()); Note(A.Intersect(B)); Note(FBox(A).PointInBox(P));
		Note(A.TransformBy(AnyCoords())); Note(A.TransformBy(AnyMatrix()));
	});
	Same("lines and boxes", 0xbc786102, []
	{
		const FBox Box = AnyBox();
		const FVector Start = Point(), End = Point(), Way = End - Start, Extent = Point() * 0.1f;
		const FVector Large(Abs(Extent.X), Abs(Extent.Y), Abs(Extent.Z));
		Note(FLineBoxIntersection(Box, Start, End, Way, FVector(1.f / Way.X, 1.f / Way.Y, 1.f / Way.Z)));
		FVector Location, Normal;
		FLOAT Time;
		const UBOOL Hit = FLineExtentBoxIntersection(Box, Start, End, Large, Location, Normal, Time);
		Note(Hit);
		if (Hit)
		{
			Note(Location); Note(Normal); Note(Time);
		}
	});
	Same("quaternions", 0x55aaa53d, []
	{
		const FPlane A = Four(), B = Four();
		FQuat P(A.X, A.Y, A.Z, A.W);
		const FQuat Q(B.X, B.Y, B.Z, B.W), R = P * Q;
		FCoords Coords;
		FVector Origin = Point();
		FastQuatToFCoords(P, Origin, Coords);
		Note(FPlane(R.X, R.Y, R.Z, R.W)); Note(P.RotateVector(B)); Note(Coords);
	});
	Same("ranges", 0xe6697bb8, []
	{
		const FPlane P = Four();
		FRange A(P.X, P.Y);
		const FRange B(P.Z, P.W);
		for (const FRange& R : {A + B, A - B, A * B, A * P.W, -A, A += B, A -= B, A *= B})
		{
			Note(R.Min); Note(R.Max); Note(R.Size()); Note(R.GetCenter());
		}
	});
	Same("curves", 0x33f5aa9e, []
	{
		FInterpCurveInit Curve;
		for (INT Left = Random() % 6; Left > 0; --Left)
		{
			const FLOAT In = (FLOAT)(Random() % 100000) + Left / 16.f;		// Never two at the same place.
			Curve.AddPoint(In, Number());
		}
		for (INT Index = 0; Index < 4; ++Index)
			Note(Curve.Eval((FLOAT)(Random() % 100000)));
	});
}

// ---- What must hold for any mathematics ----

static bool Near(FLOAT A, FLOAT B, FLOAT Slack = 0.001f)						{ return Abs(A - B) <= Slack; }
static bool Near(const FVector& A, const FVector& B, FLOAT Slack = 0.001f)		{ return (A - B).Size() <= Slack; }
static bool Near(const FCoords& A, const FCoords& B, FLOAT Slack = 0.001f)
{
	return Near(A.Origin, B.Origin, Slack) && Near(A.XAxis, B.XAxis, Slack) && Near(A.YAxis, B.YAxis, Slack) && Near(A.ZAxis, B.ZAxis, Slack);
}

static void TestRotations()
{
	RandomState = 1;
	bool Undone = true, Told = true, Looked = true, Matrix = true, Turned = true, Around = true, Between = true;
	for (INT Index = 0; Index < 20000; ++Index)
	{
		const FRotator R = Turn();
		const FVector V = Direction() * 100.f;
		const FCoords Coords = GMath.UnitCoords / R;
		Undone &= Near(Coords * R, GMath.UnitCoords);
		Told &= Near(GMath.UnitCoords / Coords.OrthoRotation(), Coords, 0.01f);
		Looked &= Near(FRotator(R).Vector(), Coords.XAxis) && Near((V / 100.f).Rotation().Vector(), V / 100.f);

		FRotationMatrix There(R);
		FInverseRotationMatrix Back(R);
		const FVector Moved = There.TransformFVector(V);
		Matrix &= Near(Moved, V.TransformVectorByTranspose(Coords), 0.01f) && Near(Back.TransformFVector(Moved), V, 0.1f)
			&& Near(GMath.UnitCoords / There.Rotator(), Coords, 0.01f);

		FQuat Q = FCoordsQuaternion(Coords);
		Turned &= Near(FQuaternionCoords(Q), Coords) && Near(Q.RotateVector(V), V.TransformVectorBy(Coords), 0.1f);

		const FVector Axis = Direction();
		const INT Angle = Random() % 65536;
		const FVector Half = V.RotateAngleAxis(Angle, Axis);
		Around &= Near(Half | Axis, V | Axis, 0.01f) && Near(Half.Size(), 100.f, 0.01f) && Near(Half.RotateAngleAxis(-(Angle & ~3), Axis), V, 0.05f);

		FQuat P = FCoordsQuaternion(GMath.UnitCoords / Turn()), Middle;
		FastSlerpNormQuat(&P, &Q, 0.f, &Middle);
		const bool Start = Near(FQuaternionCoords(Middle), FQuaternionCoords(P));
		FastSlerpNormQuat(&P, &Q, 1.f, &Middle);
		Between &= Start && Near(FQuaternionCoords(Middle), Coords) && Near(FQuaternionCoords(SlerpQuat(P, Q, 1.f)), Coords, 0.01f);
	}
	Expect(Undone, "a rotation and the same one back cancel out");
	Expect(Told, "the angles of a coordinate system give it again");
	Expect(Looked, "a direction and its rotation belong together");
	Expect(Matrix, "matrices of rotations agree with coordinate systems");
	Expect(Turned, "quaternions agree with coordinate systems");
	Expect(Around, "turning around an axis keeps the axis and the length, and can be undone");
	Expect(Between, "a blend of two rotations starts at one and ends at the other");

	Expect(GMath.SinTab(16384) == 1.f && GMath.SinTab(16387) == 1.f && GMath.SinTab(0) == 0.f && GMath.CosTab(65536) == 1.f, "sines of the units");
	Expect(FRotator(40000, -70000, 65535).Normalize() == FRotator(-25536, -4464, -1) && FRotator(65536, -1, 0).Denormalize() == FRotator(0, 65535, 0),
		"angles are brought into their range");
	FRotator Camera(16000, 65000, 0);
	Camera.AddBounded(1000, 1000, -20000);
	Expect(Camera == FRotator(16384, 66000, 49152), "a camera stops when it looks straight up");
	Camera.AddBounded(-100, 0, 100);
	Expect(Camera == FRotator(16284, 66000, 49252), "and moves on from there");
	Camera = FRotator(40000, 0, 20000);
	Camera.AddBounded(100, 0, 0);
	Expect(Camera == FRotator(40100, 0, 20000), "one that looks backwards does not jump");
	Expect(FRotator(65536, 0, -131072).IsZero() && !FRotator(1, 0, 0).IsZero(), "full turns are no rotation");
}

static void TestInverses()
{
	RandomState = 1;
	bool Coords = true, Pivots = true, Matrices = true, Planes = true;
	for (INT Index = 0; Index < 20000; ++Index)
	{
		const FVector Origin = Direction() * 50.f, V = Direction() * 10.f, Stretch(0.5f + Abs(Share()), 0.5f + Abs(Share()), -0.5f - Abs(Share()));
		const FCoords A = (FCoords(Origin) / Turn()) * FScale(Stretch, 0.f, SHEER_None);
		Coords &= Near(V.TransformPointBy(A).TransformPointBy(A.Inverse()), V, 0.01f);
		Pivots &= Near(V.PivotTransform(A).PivotTransform(A.PivotInverse()), V, 0.01f);

		FMatrix M = FScaleMatrix(Stretch) * FMatrix(Origin, Turn());
		const FVector Moved = M.TransformFVector(V);
		Matrices &= Near(M.Inverse().TransformFVector(Moved), V, 0.01f);
		// A plane goes along with the points on it, in a mirror too.
		const FPlane Plane(V, Direction()), Changed = Plane.TransformBy(M);
		const FVector Ahead = M.TransformFVector(V + FVector(Plane));
		Planes &= Near(Changed.PlaneDot(Moved), 0.f, 0.01f) && Near(Changed.Size(), 1.f) && Changed.PlaneDot(Ahead) > 0.f;
	}
	Expect(Coords, "the inverse of a coordinate system leads back");
	Expect(Pivots, "the inverse of a bone leads back");
	Expect(Matrices, "the inverse of a matrix leads back");
	Expect(Planes, "planes stay with their points");
	FMatrix Flat = FScaleMatrix(FVector(1, 0, 1));
	Expect(Flat.Inverse() == FMatrix::Identity, "a matrix without an inverse gives the identity");
}

static void TestPacked()
{
	RandomState = 1;
	bool Normals = true, Positions = true;
	const FVector Scale(100.f, 250.f, 30.5f), InvScale(1.f / 100.f, 1.f / 250.f, 1.f / 30.5f), Offset(3.f, -7.f, 0.25f);
#ifdef OLD_MATHEMATICS
	FPackedPosition::SetCompressionVectors((FVector*)&Scale, (FVector*)&InvScale, (FVector*)&Offset);
#else
	FPackedPosition::SetCompressionVectors(&Scale, &InvScale, &Offset);
#endif
	for (INT Index = 0; Index < 20000; ++Index)
	{
		FVector Normal = Direction(), Position = Normal * Scale + Offset;
		FPackedNormal SmallNormal(Normal);
		FPackedPosition SmallPosition(Position);
		Normals &= Near(FVector(SmallNormal), Normal, 0.003f);
		Positions &= Near(FVector(SmallPosition), Position, 0.01f);
	}
	Expect(Normals && Positions, "packed normals and positions come back");
	Expect(sizeof(FPackedNormal) == 4 && sizeof(FPackedPosition) == 6 && sizeof(FVector) == 12 && sizeof(FPlane) == 16 && sizeof(FScale) == 20
		&& sizeof(FCoords) == 48 && sizeof(FMatrix) == 64 && sizeof(FBox) == 24 && sizeof(FRangeVector) == 24, "the layout that scripts and meshes expect");
}

static void TestCorners()
{
	const FLOAT Little = KINDA_SMALL_NUMBER;
	Expect(!FBox(0).IsValid() && (FBox(0) + FVector(0, 0, 0)).Min == FVector(Little, Little, Little), "a box with only the zero point is not empty");
	Expect((FBox(0) + FBox(0)).IsValid() == 0, "two empty boxes are empty");

	FVector Points[3] = {FVector(1, 0, 0), FVector(-1, 0, 0), FVector(0, 0.5f, 0)};
	const FSphere Sphere(Points, 3);
	Expect(Near(Sphere, FVector(0, 0.25f, 0)) && Near(Sphere.W, 1.0308f * 1.001f), "a sphere around points");

	FVector Crossing, Along;
	Expect(FIntersectPlanes3(Crossing, FPlane(1, 0, 0, 5), FPlane(0, 1, 0, 6), FPlane(0, 0, 1, 7)) && Near(Crossing, FVector(5, 6, 7)), "three planes meet");
	Expect(!FIntersectPlanes3(Crossing, FPlane(1, 0, 0, 5), FPlane(0, 1, 0, 6), FPlane(1, 0, 0, 7)) && Crossing.IsZero(), "parallel planes do not meet");
	Expect(FIntersectPlanes2(Crossing, Along, FPlane(1, 0, 0, 5), FPlane(0, 1, 0, 6)) && Near(Crossing, FVector(5, 6, 0)) && Near(Along, FVector(0, 0, 1)), "two planes meet");
	Expect(Near(FLinePlaneIntersection(FVector(0, 0, 0), FVector(0, 0, 10), FPlane(0, 0, 1, 4)), FVector(0, 0, 4)), "a line meets a plane");

	FVector Base, U, V;
	FTexCoordsToVectors(FVector(0, 0, 3), FVector(0, 0.5f, 0), FVector(10, 0, 3), FVector(1, 0.2f, 0), FVector(0, 10, 3), FVector(0.4f, 1.5f, 0), &Base, &U, &V);
	Expect(Near((FVector(10, 0, 3) - Base) | U, 1.f, 0.01f) && Near((FVector(10, 0, 3) - Base) | V, 0.2f, 0.01f)
		&& Near((FVector(0, 10, 3) - Base) | U, 0.4f, 0.01f) && Near((FVector(0, 10, 3) - Base) | V, 1.5f, 0.01f), "a texture lies as its three points say");

	bool Long = true;
	for (INT Index = 0; Index < 1000; ++Index)
		Long &= Near(VRand().Size(), 1.f);
	Expect(Long, "random directions have the length 1");

#ifndef OLD_MATHEMATICS			// Mistakes that the old one had.
	FCoords Half(FVector(0, 0, 0));
	Half.YAxis = FVector(0, -1, 0);
	Half.ZAxis = FVector(0, 0, -1);
	for (const FCoords& Turned : {Half, Half * FRotator(0, 0, 4), Half * FRotator(0, 4, 0), Half * FRotator(0, 16384, 0), Half * FRotator(16384, 0, 0), Half * FRotator(0, 32768, 0)})
		Expect(Near(FQuaternionCoords(FCoordsQuaternion(Turned)), Turned, 0.01f), "a quaternion of half a turn");
	FInterpCurveInit Step;
	Step.AddPoint(1, 5);
	Step.AddPoint(1, 7);
	Expect(Step.Eval(1) == 5 || Step.Eval(1) == 7, "two points of a curve at the same place are a step");
	Expect((FRangeVector(FVector(1, 2, 3)) * 2.f).Z == FRange(6.f), "all three ranges are scaled");
#endif
}

static FSystemMalloc Malloc;
static FFeedbackContextAnsi Warn;

int main()
{
	GMalloc = &Malloc;
	GWarn = &Warn;
	TestSameNumbers();
	TestRotations();
	TestInverses();
	TestPacked();
	TestCorners();
	return Failures != 0;
}
