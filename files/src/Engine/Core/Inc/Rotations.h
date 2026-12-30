// Rotations as three angles and as quaternions, and the constants and functions of angles.
#pragma once

// 65536 units are a full turn. Sines and cosines know only every fourth unit, as the tables of the first engines did;
// the paths of players and the scripts count on it.
class FRotator
{
public:
	enum { UnitsKnown = 0xFFFC };

	INT Pitch, Yaw, Roll;

	FRotator() {}
	FRotator(INT InPitch, INT InYaw, INT InRoll) : Pitch(InPitch), Yaw(InYaw), Roll(InRoll) {}

	FRotator operator+(const FRotator& R) const		{ return FRotator(Pitch + R.Pitch, Yaw + R.Yaw, Roll + R.Roll); }
	FRotator operator-(const FRotator& R) const		{ return FRotator(Pitch - R.Pitch, Yaw - R.Yaw, Roll - R.Roll); }
	FRotator operator*(FLOAT Scale) const			{ return FRotator((INT)(Pitch * Scale), (INT)(Yaw * Scale), (INT)(Roll * Scale)); }
	friend FRotator operator*(FLOAT Scale, const FRotator& R)	{ return R * Scale; }
	FRotator& operator+=(const FRotator& R)			{ return *this = *this + R; }
	FRotator& operator-=(const FRotator& R)			{ return *this = *this - R; }
	FRotator& operator*=(FLOAT Scale)				{ return *this = *this * Scale; }
	UBOOL operator==(const FRotator& R) const		{ return Pitch == R.Pitch && Yaw == R.Yaw && Roll == R.Roll; }
	UBOOL operator!=(const FRotator& R) const		{ return !(*this == R); }

	UBOOL IsZero() const							{ return !((Pitch | Yaw | Roll) & 0xFFFF); }
	FRotator Reduce() const							{ return FRotator(Pitch & UnitsKnown, Yaw & UnitsKnown, Roll & UnitsKnown); }
	// Every angle from 0 to 65535, and from -32768 to 32767.
	FRotator Denormalize() const					{ return FRotator(Pitch & 0xFFFF, Yaw & 0xFFFF, Roll & 0xFFFF); }
	FRotator Normalize() const						{ return FRotator((SWORD)Pitch, (SWORD)Yaw, (SWORD)Roll); }

	FRotator Add(INT DeltaPitch, INT DeltaYaw, INT DeltaRoll)
	{
		return *this += FRotator(DeltaPitch, DeltaYaw, DeltaRoll);
	}
	// For a camera: pitch and roll stop at a quarter of a turn.
	FRotator AddBounded(INT DeltaPitch, INT DeltaYaw, INT DeltaRoll)
	{
		Pitch = TurnUpToQuarter(Pitch, DeltaPitch);
		Yaw += DeltaYaw;
		Roll = TurnUpToQuarter(Roll, DeltaRoll);
		return *this;
	}
	// Turns an angle, but not past a quarter of a turn to either side. One that is past it already may turn back freely.
	static INT TurnUpToQuarter(INT Angle, INT Delta)
	{
		const INT Limit = Delta > 0 ? 16384 : 49152;
		const INT Room = (Delta > 0 ? Limit - Angle : Angle - Limit) & 65535;
		return (Delta != 0 && Abs(Delta) >= Room ? Limit : Angle + Delta) & 65535;
	}
	FRotator GridSnap(const FRotator& Grid) const
	{
		return FRotator((INT)FSnap(Pitch, Grid.Pitch), (INT)FSnap(Yaw, Grid.Yaw), (INT)FSnap(Roll, Grid.Roll));
	}
	// The way it looks.
	CORE_API FVector Vector() const;

	friend FArchive& operator<<(FArchive& Ar, FRotator& R)	{ return Ar << R.Pitch << R.Yaw << R.Roll; }
};

class FQuat
{
public:
	FLOAT X, Y, Z, W;

	FQuat() {}
	FQuat(FLOAT InX, FLOAT InY, FLOAT InZ, FLOAT InW) : X(InX), Y(InY), Z(InZ), W(InW) {}

	FQuat operator-() const							{ return FQuat(X, Y, Z, -W); }		// The rotation back.
	FQuat operator+(const FQuat& Q) const			{ return FQuat(X + Q.X, Y + Q.Y, Z + Q.Z, W + Q.W); }
	FQuat operator-(const FQuat& Q) const			{ return FQuat(X - Q.X, Y - Q.Y, Z - Q.Z, W - Q.W); }
	FQuat operator*(FLOAT Scale) const				{ return FQuat(X * Scale, Y * Scale, Z * Scale, W * Scale); }
	FQuat operator*(const FQuat& Q) const
	{
		return FQuat(
			W * Q.X + X * Q.W + Y * Q.Z - Z * Q.Y,
			W * Q.Y - X * Q.Z + Y * Q.W + Z * Q.X,
			W * Q.Z + X * Q.Y - Y * Q.X + Z * Q.W,
			W * Q.W - X * Q.X - Y * Q.Y - Z * Q.Z);
	}
	UBOOL operator!=(const FQuat& Q) const			{ return X != Q.X || Y != Q.Y || Z != Q.Z || W != Q.W; }

	FLOAT SizeSquared() const						{ return X * X + Y * Y + Z * Z + W * W; }
	UBOOL Normalize()		// Next to nothing becomes no rotation, and the result is 0.
	{
		const FLOAT Square = SizeSquared();
		const UBOOL Good = Square >= DELTA;
		*this = Good ? *this * (1.f / appSqrt(Square)) : FQuat(0.f, 0.f, 0.f, 1.f);
		return Good;
	}
	FVector RotateVector(const FVector& V) const
	{
		const FVector Axis(X, Y, Z);
		return 2.f * W * (Axis ^ V) + (W * W - (Axis | Axis)) * V + 2.f * (Axis | V) * Axis;
	}

	friend FArchive& operator<<(FArchive& Ar, FQuat& Q)	{ return Ar << Q.X << Q.Y << Q.Z << Q.W; }
};

// Between two rotations, along the shorter way. Those whose cosine is at least Straight are blended without the sines.
inline FQuat BlendQuats(const FQuat& A, const FQuat& B, FLOAT Alpha, FLOAT Straight)
{
	const FLOAT Dot = A.X * B.X + A.Y * B.Y + A.Z * B.Z + A.W * B.W, Cosine = Dot < 0.f ? -Dot : Dot;
	FLOAT PartA = 1.f - Alpha, PartB = Alpha;
	if (Cosine < Straight)
	{
		const FLOAT Angle = appAcos(Cosine), InvSine = 1.f / appSin(Angle);
		PartA = appSin(PartA * Angle) * InvSine;
		PartB = appSin(PartB * Angle) * InvSine;
	}
	return A * PartA + B * (Dot < 0.f ? -PartB : PartB);
}
inline FQuat SlerpQuat(const FQuat& A, const FQuat& B, FLOAT Alpha)
{
	return BlendQuats(A, B, Alpha, 0.9999f);
}
// For the keys of animations, which lie close together. The result has the length 1.
inline void FastSlerpNormQuat(const FQuat* A, const FQuat* B, FLOAT Alpha, FQuat* Result)
{
	*Result = BlendQuats(*A, *B, Alpha, 0.55f);
	Result->Normalize();
}

// Position, rotation and speed of a player in the form that goes over the network.
struct FCompressedPosition
{
	FVector Location;
	FRotator Rotation;
	FVector Velocity;
};
