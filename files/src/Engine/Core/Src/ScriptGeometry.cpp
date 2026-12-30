// Operators and functions of script for vectors, rotations, quaternions, curves and colours.
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "CorePrivate.h"
#include "Color.h"
#include "ScriptLimits.h"
#include "ScriptNatives.h"

/*-----------------------------------------------------------------------------
	Vectors.
-----------------------------------------------------------------------------*/

// Fills three vectors with the axes of Coords.
static void SetAxes(const FCoords& Coords, FVector& X, FVector& Y, FVector& Z)
{
	X = Coords.XAxis;
	Y = Coords.YAxis;
	Z = Coords.ZAxis;
}

static FVector Mirror(const FVector& Vector, const FVector& Normal)
{
	const FVector N = Normal.SafeNormal();
	return Vector - 2.f * N * (N | Vector);
}

SCRIPT_FUNCTION(0x80 + 83, Subtract_PreVector, FVector, (FVector A), -A)
SCRIPT_FUNCTION(0x80 + 84, Multiply_VectorFloat, FVector, (FVector A, FLOAT B), A * B)
SCRIPT_FUNCTION(0x80 + 85, Multiply_FloatVector, FVector, (FLOAT A, FVector B), A * B)
SCRIPT_FUNCTION(296, Multiply_VectorVector, FVector, (FVector A, FVector B), A * B)
SCRIPT_FUNCTION(0x80 + 86, Divide_VectorFloat, FVector, (FVector A, FLOAT B, FFrame& Stack), DivideOrWarn(Stack, A, B, FVector(0, 0, 0)))
SCRIPT_FUNCTION(0x80 + 87, Add_VectorVector, FVector, (FVector A, FVector B), A + B)
SCRIPT_FUNCTION(0x80 + 88, Subtract_VectorVector, FVector, (FVector A, FVector B), A - B)
SCRIPT_FUNCTION(275, LessLess_VectorRotator, FVector, (FVector A, FRotator B), A.TransformVectorBy(GMath.UnitCoords / B))
SCRIPT_FUNCTION(276, GreaterGreater_VectorRotator, FVector, (FVector A, FRotator B), A.TransformVectorBy(GMath.UnitCoords * B))
SCRIPT_FUNCTION(0x80 + 89, EqualEqual_VectorVector, UBOOL, (FVector A, FVector B), A.X == B.X && A.Y == B.Y && A.Z == B.Z)
SCRIPT_FUNCTION(0x80 + 90, NotEqual_VectorVector, UBOOL, (FVector A, FVector B), A.X != B.X || A.Y != B.Y || A.Z != B.Z)
SCRIPT_FUNCTION(0x80 + 91, Dot_VectorVector, FLOAT, (FVector A, FVector B), A | B)
SCRIPT_FUNCTION(0x80 + 92, Cross_VectorVector, FVector, (FVector A, FVector B), A ^ B)
SCRIPT_FUNCTION(0x80 + 93, MultiplyEqual_VectorFloat, FVector, (FVector& A, FLOAT B), A *= B)
SCRIPT_FUNCTION(297, MultiplyEqual_VectorVector, FVector, (FVector& A, FVector B), A *= B)
SCRIPT_FUNCTION(0x80 + 94, DivideEqual_VectorFloat, FVector, (FVector& A, FLOAT B, FFrame& Stack), A = DivideOrWarn(Stack, A, B, FVector(0, 0, 0)))
SCRIPT_FUNCTION(0x80 + 95, AddEqual_VectorVector, FVector, (FVector& A, FVector B), A += B)
SCRIPT_FUNCTION(0x80 + 96, SubtractEqual_VectorVector, FVector, (FVector& A, FVector B), A -= B)
SCRIPT_FUNCTION(0x80 + 97, VSize, FLOAT, (FVector A), A.Size())
SCRIPT_FUNCTION(1002, VSizeSq, FLOAT, (FVector A), A.SizeSquared())
SCRIPT_FUNCTION(0x80 + 98, Normal, FVector, (FVector A), A.SafeNormal())
SCRIPT_FUNCTION(0x80 + 99, Invert, void, (FVector& X, FVector& Y, FVector& Z), SetAxes(FCoords(FVector(0, 0, 0), X, Y, Z).Inverse(), X, Y, Z))
SCRIPT_FUNCTION(0x80 + 124, VRand, FVector, (), VRand())
SCRIPT_FUNCTION(300, MirrorVectorByNormal, FVector, (FVector A, FVector Normal), Mirror(A, Normal))
SCRIPT_FUNCTION(1500, ProjectOnTo, FVector, (FVector A, FVector B), A.ProjectOnTo(B))
SCRIPT_FUNCTION(1501, IsZero, UBOOL, (FVector A), A.X == 0 && A.Y == 0 && A.Z == 0)
SCRIPT_FUNCTION(INDEX_NONE, Dot2D, void, (FVector A, FVector B, FLOAT& Lateral, FLOAT& Vertical), A.Dot2D(B, Lateral, Vertical))
SCRIPT_FUNCTION(INDEX_NONE, CubicHermiteInterp, FVector, (FLOAT Alpha, FVector A, FVector B, FVector SpeedA, FVector SpeedB),
	GMath.CubicHermiteInterp(Alpha, A, B, SpeedA, SpeedB))

/*-----------------------------------------------------------------------------
	Rotations.
-----------------------------------------------------------------------------*/

static FRotator RandomRotation(UBOOL bRoll)
{
	// 15 bits, as many as the numbers have on Windows.
	const auto Angle = [] { return 2 * (appRand() & 0x7fff) % 65535; };
	FRotator Rotation(0, 0, 0);
	Rotation.Yaw = Angle();
	Rotation.Pitch = Angle();
	if (bRoll)
		Rotation.Roll = Angle();
	return Rotation;
}

// Whether the shorter way from B to A goes to higher numbers.
static UBOOL IsClockwise(INT A, INT B)
{
	A &= 0xffff;
	B &= 0xffff;
	return Abs(A - B) > 0x8000 ? A < B : A > B;
}

SCRIPT_FUNCTION(0x80 + 14, EqualEqual_RotatorRotator, UBOOL, (FRotator A, FRotator B), A.Pitch == B.Pitch && A.Yaw == B.Yaw && A.Roll == B.Roll)
SCRIPT_FUNCTION(0x80 + 75, NotEqual_RotatorRotator, UBOOL, (FRotator A, FRotator B), A.Pitch != B.Pitch || A.Yaw != B.Yaw || A.Roll != B.Roll)
SCRIPT_FUNCTION(287, Multiply_RotatorFloat, FRotator, (FRotator A, FLOAT B), A * B)
SCRIPT_FUNCTION(288, Multiply_FloatRotator, FRotator, (FLOAT A, FRotator B), B * A)
SCRIPT_FUNCTION(289, Divide_RotatorFloat, FRotator, (FRotator A, FLOAT B, FFrame& Stack), A * DivideOrWarn(Stack, 1.f, B, 0.f))
SCRIPT_FUNCTION(290, MultiplyEqual_RotatorFloat, FRotator, (FRotator& A, FLOAT B), A *= B)
SCRIPT_FUNCTION(291, DivideEqual_RotatorFloat, FRotator, (FRotator& A, FLOAT B, FFrame& Stack), A *= DivideOrWarn(Stack, 1.f, B, 0.f))
SCRIPT_FUNCTION(316, Add_RotatorRotator, FRotator, (FRotator A, FRotator B), A + B)
SCRIPT_FUNCTION(317, Subtract_RotatorRotator, FRotator, (FRotator A, FRotator B), A - B)
SCRIPT_FUNCTION(318, AddEqual_RotatorRotator, FRotator, (FRotator& A, FRotator B), A += B)
SCRIPT_FUNCTION(319, SubtractEqual_RotatorRotator, FRotator, (FRotator& A, FRotator B), A -= B)
SCRIPT_FUNCTION(320, RotRand, FRotator, (UBOOL bRoll), RandomRotation(bRoll))
SCRIPT_FUNCTION(0x80 + 101, GetAxes, void, (FRotator A, FVector& X, FVector& Y, FVector& Z), SetAxes(GMath.UnitCoords / A, X, Y, Z))
SCRIPT_FUNCTION(0x80 + 102, GetUnAxes, void, (FRotator A, FVector& X, FVector& Y, FVector& Z), SetAxes(GMath.UnitCoords * A, X, Y, Z))
SCRIPT_FUNCTION(INDEX_NONE, OrthoRotation, FRotator, (FVector X, FVector Y, FVector Z), FCoords(FVector(0, 0, 0), X, Y, Z).OrthoRotation())
SCRIPT_FUNCTION(INDEX_NONE, Normalize, FRotator, (FRotator A), A.Normalize())
SCRIPT_FUNCTION(INDEX_NONE, Denormalize, FRotator, (FRotator A), A.Denormalize())
SCRIPT_FUNCTION(INDEX_NONE, ClockwiseFrom_IntInt, UBOOL, (INT A, INT B), IsClockwise(A, B))

/*-----------------------------------------------------------------------------
	Quaternions.
-----------------------------------------------------------------------------*/

// Around an axis of the length 1.
static FQuat AxisAngle(const FVector& Axis, FLOAT Angle)
{
	const FLOAT Sine = appSin(0.5f * Angle);
	return FQuat(Sine * Axis.X, Sine * Axis.Y, Sine * Axis.Z, appCos(0.5f * Angle));
}

// The shortest way from one direction to another. Along the same line there is none, not for opposite ones either.
static FQuat FindBetween(const FVector& A, const FVector& B)
{
	const FVector Axis = A ^ B;
	const FLOAT Sine = Axis.Size();
	if (Sine < KINDA_SMALL_NUMBER)
		return FQuat(0, 0, 0, 1);
	const FLOAT Angle = appAsin(Min(Sine, 1.f));
	return AxisAngle(Axis / Sine, (A | B) < 0.f ? PI - Angle : Angle);
}

SCRIPT_FUNCTION(INDEX_NONE, QuatProduct, FQuat, (FQuat A, FQuat B), A * B)
SCRIPT_FUNCTION(INDEX_NONE, QuatInvert, FQuat, (FQuat A), FQuat(-A.X, -A.Y, -A.Z, A.W))
SCRIPT_FUNCTION(INDEX_NONE, QuatRotateVector, FVector, (FQuat A, FVector B), A.RotateVector(B))
SCRIPT_FUNCTION(INDEX_NONE, QuatFindBetween, FQuat, (FVector A, FVector B), FindBetween(A, B))
SCRIPT_FUNCTION(INDEX_NONE, QuatFromAxisAndAngle, FQuat, (FVector Axis, FLOAT Angle), AxisAngle(Axis.SafeNormal(), Angle))
SCRIPT_FUNCTION(INDEX_NONE, QuatFromRotator, FQuat, (FRotator A), FCoordsQuaternion(GMath.UnitCoords / A))
SCRIPT_FUNCTION(INDEX_NONE, QuatToRotator, FRotator, (FQuat A), FQuaternionCoords(A).OrthoRotation())

/*-----------------------------------------------------------------------------
	Curves and colours.
-----------------------------------------------------------------------------*/

// The lowest and highest number of the points of a curve, zeros for less than two points.
static void FindLimits(const FInterpCurve& Curve, FLOAT FInterpCurvePoint::*Number, FLOAT& Low, FLOAT& High)
{
	Low = High = 0.f;
	if (Curve.Points.Num() < 2)
		return;
	Low = High = Curve.Points(0).*Number;
	for (const FInterpCurvePoint& Point : Curve.Points)
	{
		Low = Min(Low, Point.*Number);
		High = Max(High, Point.*Number);
	}
}

static FColor MixColors(FLOAT Alpha, const FColor& A, const FColor& B)
{
	FColor Color;
	Color.Lerp(A, B, Alpha);
	return Color;
}

SCRIPT_FUNCTION(INDEX_NONE, InterpCurveEval, FLOAT, (const FInterpCurveInit& Curve, FLOAT Input), Curve.Eval(Input))
SCRIPT_FUNCTION(INDEX_NONE, InterpCurveGetInputDomain, void, (const FInterpCurveInit& Curve, FLOAT& Low, FLOAT& High),
	FindLimits(Curve, &FInterpCurvePoint::InVal, Low, High))
SCRIPT_FUNCTION(INDEX_NONE, InterpCurveGetOutputRange, void, (const FInterpCurveInit& Curve, FLOAT& Low, FLOAT& High),
	FindLimits(Curve, &FInterpCurvePoint::OutVal, Low, High))
SCRIPT_FUNCTION(INDEX_NONE, ColorLerp, FColor, (FLOAT Alpha, FColor A, FColor B), MixColors(Alpha, A, B))
