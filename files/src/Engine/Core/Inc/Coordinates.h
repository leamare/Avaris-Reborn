// Coordinate systems, scales and matrices.
#pragma once

enum ESheerAxis
{
	SHEER_None,
	SHEER_XY,
	SHEER_XZ,
	SHEER_YX,
	SHEER_YZ,
	SHEER_ZX,
	SHEER_ZY,
};

// The scale of a brush: one factor for each axis, and how much one axis leans along another.
class FScale
{
public:
	FVector Scale;
	FLOAT SheerRate;
	BYTE SheerAxis;

	FScale() {}
	FScale(const FVector& InScale, FLOAT InSheerRate, ESheerAxis InSheerAxis) : Scale(InScale), SheerRate(InSheerRate), SheerAxis(InSheerAxis) {}

	UBOOL operator==(const FScale& S) const			{ return Scale == S.Scale && SheerRate == S.SheerRate && SheerAxis == S.SheerAxis; }
	FLOAT Orientation() const						{ return Sgn(Scale.X * Scale.Y * Scale.Z); }		// -1 for a mirror.

	friend FArchive& operator<<(FArchive& Ar, FScale& S)	{ return Ar << S.Scale << S.SheerRate << S.SheerAxis; }
};

// A coordinate system, seen from the one outside of it: V.TransformPointBy(Coords) takes a point into it.
// Coords * X is the system in which X has been done after what Coords does, Coords / X undoes X.
class FCoords
{
public:
	FVector Origin, XAxis, YAxis, ZAxis;

	FCoords() {}
	FCoords(const FVector& InOrigin) : Origin(InOrigin), XAxis(1, 0, 0), YAxis(0, 1, 0), ZAxis(0, 0, 1) {}
	FCoords(const FVector& InOrigin, const FVector& X, const FVector& Y, const FVector& Z) : Origin(InOrigin), XAxis(X), YAxis(Y), ZAxis(Z) {}

	FCoords& operator*=(const FCoords& C)
	{
		return *this = FCoords(Origin.TransformPointBy(C), XAxis.TransformVectorBy(C), YAxis.TransformVectorBy(C), ZAxis.TransformVectorBy(C));
	}
	FCoords& operator*=(const FVector& Point)		{ Origin -= Point; return *this; }
	FCoords& operator/=(const FVector& Point)		{ Origin += Point; return *this; }
	CORE_API FCoords& operator*=(const FRotator& Rotation);
	CORE_API FCoords& operator/=(const FRotator& Rotation);
	CORE_API FCoords& operator*=(const FScale& Scale);
	CORE_API FCoords& operator/=(const FScale& Scale);
	template <class T> FCoords operator*(const T& Other) const		{ return FCoords(*this) *= Other; }
	template <class T> FCoords operator/(const T& Other) const		{ return FCoords(*this) /= Other; }

	// The system outside of this one, for axes of the length 1 that stand upright on each other.
	FCoords Transpose() const
	{
		return FCoords(-Origin.TransformVectorBy(*this), FVector(XAxis.X, YAxis.X, ZAxis.X), FVector(XAxis.Y, YAxis.Y, ZAxis.Y), FVector(XAxis.Z, YAxis.Z, ZAxis.Z));
	}
	// The same for any axes.
	FCoords Inverse() const
	{
		FCoords Result(-Origin.TransformVectorBy(*this));
		InvertAxes(Result);
		return Result;
	}

	// The systems of bones: their origin counts after the axes, not before.
	FCoords PivotInverse() const
	{
		FCoords Result;
		InvertAxes(Result);
		Result.Origin = (-Origin).TransformVectorBy(Result);
		return Result;
	}
	FCoords ApplyPivot(const FCoords& Base) const
	{
		return FCoords(Base.Origin + Origin.TransformVectorBy(Base),
			Base.XAxis.TransformVectorBy(*this), Base.YAxis.TransformVectorBy(*this), Base.ZAxis.TransformVectorBy(*this));
	}
	// What ApplyPivot gives, for a Base whose rotation is the other way round.
	void ApplyBase(FCoords& Result, const FCoords& Base) const
	{
		const FVector Move(XAxis | Base.Origin, YAxis | Base.Origin, ZAxis | Base.Origin);
		Result = FCoords(Origin + Move, Base.OutOf(XAxis), Base.OutOf(YAxis), Base.OutOf(ZAxis));
	}

	CORE_API FRotator OrthoRotation() const;
	CORE_API FMatrix Matrix() const;

	friend FArchive& operator<<(FArchive& Ar, FCoords& C)	{ return Ar << C.Origin << C.XAxis << C.YAxis << C.ZAxis; }

private:
	FVector OutOf(const FVector& V) const			{ return XAxis * V.X + YAxis * V.Y + ZAxis * V.Z; }
	CORE_API void InvertAxes(FCoords& Result) const;
	friend class FVector;
};

inline FVector FVector::TransformVectorBy(const FCoords& C) const	{ return FVector(*this | C.XAxis, *this | C.YAxis, *this | C.ZAxis); }
inline FVector FVector::TransformPointBy(const FCoords& C) const	{ return (*this - C.Origin).TransformVectorBy(C); }
inline FVector FVector::PivotTransform(const FCoords& C) const		{ return C.Origin + TransformVectorBy(C); }
inline FVector FVector::TransformVectorByTranspose(const FCoords& C) const	{ return C.OutOf(*this); }

inline FPlane FPlane::TransformBy(const FCoords& C) const
{
	return FPlane((*this * W).TransformPointBy(C), TransformVectorBy(C).SafeNormal());
}

// How the points of a brush go into the level, and how its normals do.
class FModelCoords
{
public:
	FCoords PointXform, VectorXform;

	FModelCoords() {}
	FModelCoords(const FCoords& Point, const FCoords& Vector) : PointXform(Point), VectorXform(Vector) {}
	FModelCoords Inverse() const					{ return FModelCoords(VectorXform.Transpose(), PointXform.Transpose()); }
};

// Vectors are rows: V * A * B does A first.
class FMatrix
{
public:
	CORE_API static FMatrix Identity;

	FLOAT M[4][4];

	FMatrix() {}
	FMatrix(const FPlane& X, const FPlane& Y, const FPlane& Z, const FPlane& W)
	{
		const FPlane* const Rows[4] = {&X, &Y, &Z, &W};
		for (INT Row = 0; Row < 4; ++Row)
			SetRow(Row, *Rows[Row]);
	}
	CORE_API FMatrix(const FVector& Origin, const FRotator& Rotation);

	void SetIdentity()								{ *this = FMatrix(FPlane(1, 0, 0, 0), FPlane(0, 1, 0, 0), FPlane(0, 0, 1, 0), FPlane(0, 0, 0, 1)); }

	FMatrix operator*(const FMatrix& Other) const
	{
		FMatrix Result;
		for (INT Row = 0; Row < 4; ++Row)
			for (INT Column = 0; Column < 4; ++Column)
				Result.M[Row][Column] = M[Row][0] * Other.M[0][Column] + M[Row][1] * Other.M[1][Column]
					+ M[Row][2] * Other.M[2][Column] + M[Row][3] * Other.M[3][Column];
		return Result;
	}
	void operator*=(const FMatrix& Other)			{ *this = *this * Other; }
	UBOOL operator==(const FMatrix& Other) const
	{
		for (INT Index = 0; Index < 16; ++Index)
			if (M[Index / 4][Index % 4] != Other.M[Index / 4][Index % 4])
				return 0;
		return 1;
	}
	UBOOL operator!=(const FMatrix& Other) const	{ return !(*this == Other); }

	FPlane TransformFPlane(const FPlane& P) const
	{
		return FPlane(
			P.X * M[0][0] + P.Y * M[1][0] + P.Z * M[2][0] + P.W * M[3][0],
			P.X * M[0][1] + P.Y * M[1][1] + P.Z * M[2][1] + P.W * M[3][1],
			P.X * M[0][2] + P.Y * M[1][2] + P.Z * M[2][2] + P.W * M[3][2],
			P.X * M[0][3] + P.Y * M[1][3] + P.Z * M[2][3] + P.W * M[3][3]);
	}
	FVector TransformFVector(const FVector& V) const	{ return TransformFPlane(FPlane(V, 1.f)); }
	FPlane TransformNormal(const FVector& V) const		{ return TransformFPlane(FPlane(V, 0.f)); }

	FMatrix Transpose() const
	{
		FMatrix Result;
		for (INT Row = 0; Row < 4; ++Row)
			Result.SetRow(Row, FPlane(M[0][Row], M[1][Row], M[2][Row], M[3][Row]));
		return Result;
	}
	FLOAT Determinant() const						{ return M[0][0] * Minor(0, 0) - M[1][0] * Minor(1, 0) + M[2][0] * Minor(2, 0) - M[3][0] * Minor(3, 0); }
	CORE_API FMatrix Inverse() const;				// The identity if there is none.
	CORE_API FMatrix TransposeAdjoint() const;		// Of the 3 x 3 part; turns normals. The rest is the identity.
	CORE_API FMatrix& RemoveScaling();

	FVector GetOrigin() const						{ return FVector(M[3][0], M[3][1], M[3][2]); }
	FVector GetAxis(INT Row) const					{ checkSlow(Row >= 0 && Row <= 2); return FVector(M[Row][0], M[Row][1], M[Row][2]); }
	FCoords Coords() const
	{
		return FCoords(GetOrigin(), FVector(M[0][0], M[1][0], M[2][0]), FVector(M[0][1], M[1][1], M[2][1]), FVector(M[0][2], M[1][2], M[2][2]));
	}
	CORE_API FRotator Rotator() const;

	friend FArchive& operator<<(FArchive& Ar, FMatrix& Matrix)
	{
		for (FLOAT (&Row)[4] : Matrix.M)
			for (FLOAT& Value : Row)
				Ar << Value;
		return Ar;
	}

protected:
	void SetRow(INT Row, const FPlane& P)			{ M[Row][0] = P.X; M[Row][1] = P.Y; M[Row][2] = P.Z; M[Row][3] = P.W; }

private:
	// The determinant of what is left without a row and a column.
	FLOAT Minor(INT Row, INT Column) const
	{
		const FLOAT *const A = M[Row == 0], *const B = M[Row <= 1 ? 2 : 1], *const C = M[Row == 3 ? 2 : 3];
		const INT X = Column == 0, Y = Column <= 1 ? 2 : 1, Z = Column == 3 ? 2 : 3;
		return A[X] * (B[Y] * C[Z] - B[Z] * C[Y]) - B[X] * (A[Y] * C[Z] - A[Z] * C[Y]) + C[X] * (A[Y] * B[Z] - A[Z] * B[Y]);
	}
};

inline FPlane FPlane::TransformByUsingAdjointT(const FMatrix& Matrix, FLOAT Determinant, const FMatrix& Adjoint) const
{
	const FVector Normal = FVector(Adjoint.TransformNormal(*this)).SafeNormal();
	return FPlane(Matrix.TransformFVector(*this * W), Determinant < 0.f ? -Normal : Normal);
}
inline FPlane FPlane::TransformByUsingAdjointT(const FMatrix& Matrix, const FMatrix& Adjoint) const
{
	return TransformByUsingAdjointT(Matrix, Matrix.Determinant(), Adjoint);
}
inline FPlane FPlane::TransformBy(const FMatrix& Matrix) const		{ return TransformByUsingAdjointT(Matrix, Matrix.TransposeAdjoint()); }

inline FSphere FSphere::TransformBy(const FMatrix& Matrix) const
{
	const FLOAT Stretch = Max(Matrix.GetAxis(0).SizeSquared(), Max(Matrix.GetAxis(1).SizeSquared(), Matrix.GetAxis(2).SizeSquared()));
	return FSphere(Matrix.TransformFVector(*this), appSqrt(Stretch) * W);
}

// Angles are half of the view, in radians. The nearest visible depth becomes 0 and the farthest 1.
class FPerspectiveMatrix : public FMatrix
{
public:
	FPerspectiveMatrix(FLOAT AngleX, FLOAT AngleY, FLOAT ScaleX, FLOAT ScaleY, FLOAT MinZ, FLOAT MaxZ)
	{
		Set(ScaleX / appTan(AngleX), ScaleY / appTan(AngleY), MinZ, MaxZ);
	}
	FPerspectiveMatrix(FLOAT Angle, FLOAT Width, FLOAT Height, FLOAT MinZ, FLOAT MaxZ)
	{
		Set(1.f / appTan(Angle), Width / appTan(Angle) / Height, MinZ, MaxZ);
	}

private:
	void Set(FLOAT X, FLOAT Y, FLOAT MinZ, FLOAT MaxZ)
	{
		const FLOAT Depth = MaxZ / (MaxZ - MinZ);
		(FMatrix&)*this = FMatrix(FPlane(X, 0, 0, 0), FPlane(0, Y, 0, 0), FPlane(0, 0, Depth, 1), FPlane(0, 0, -MinZ * Depth, 0));
	}
};

class FOrthoMatrix : public FMatrix
{
public:
	FOrthoMatrix(FLOAT Width, FLOAT Height, FLOAT ZScale, FLOAT ZOffset)
		: FMatrix(FPlane(1.f / Width, 0, 0, 0), FPlane(0, 1.f / Height, 0, 0), FPlane(0, 0, ZScale, 0), FPlane(0, 0, ZOffset * ZScale, 1)) {}
};

class FTranslationMatrix : public FMatrix
{
public:
	FTranslationMatrix(const FVector& Move) : FMatrix(FPlane(1, 0, 0, 0), FPlane(0, 1, 0, 0), FPlane(0, 0, 1, 0), FPlane(Move, 1)) {}
};

class FScaleMatrix : public FMatrix
{
public:
	FScaleMatrix(const FVector& Scale) : FMatrix(FPlane(Scale.X, 0, 0, 0), FPlane(0, Scale.Y, 0, 0), FPlane(0, 0, Scale.Z, 0), FPlane(0, 0, 0, 1)) {}
};

class FRotationMatrix : public FMatrix
{
public:
	CORE_API FRotationMatrix(const FRotator& Rotation);
};

class FInverseRotationMatrix : public FMatrix
{
public:
	CORE_API FInverseRotationMatrix(const FRotator& Rotation);
};

// The coordinate system of a rotation, and the rotation of a coordinate system.
class FQuaternionCoords : public FCoords
{
public:
	FQuaternionCoords(const FQuat& Q, const FVector& Position = FVector(0, 0, 0))
	{
		const FLOAT X2 = Q.X + Q.X, Y2 = Q.Y + Q.Y, Z2 = Q.Z + Q.Z;
		const FLOAT XX = Q.X * X2, XY = Q.X * Y2, XZ = Q.X * Z2, YY = Q.Y * Y2, YZ = Q.Y * Z2, ZZ = Q.Z * Z2;
		const FLOAT WX = Q.W * X2, WY = Q.W * Y2, WZ = Q.W * Z2;
		Origin = Position;
		XAxis = FVector(1.f - (YY + ZZ), XY - WZ, XZ + WY);
		YAxis = FVector(XY + WZ, 1.f - (XX + ZZ), YZ - WX);
		ZAxis = FVector(XZ - WY, YZ + WX, 1.f - (XX + YY));
	}
};
inline void FastQuatToFCoords(const FQuat& Q, const FVector& Position, FCoords& Result)		{ Result = FQuaternionCoords(Q, Position); }

class FCoordsQuaternion : public FQuat
{
public:
	CORE_API FCoordsQuaternion(const FCoords& Coords);
};

// Constants, and sines of angles in the units of FRotator.
class FGlobalMath
{
public:
	const FCoords UnitCoords = FCoords(FVector(0, 0, 0));
	const FScale UnitScale = FScale(FVector(1, 1, 1), 0.f, SHEER_ZX);
	const FSphere ZeroSphere = FSphere(0);
	const FVector ZeroVector = FVector(0, 0, 0);

	FLOAT SinTab(INT Angle) const					{ return appSin(Turns(Angle) * (2. * PI)); }
	FLOAT CosTab(INT Angle) const					{ return appCos(Turns(Angle) * (2. * PI)); }
	FLOAT SinFloat(FLOAT Radians) const				{ return appSin(Radians); }
	FLOAT CosFloat(FLOAT Radians) const				{ return appCos(Radians); }

	// A curve from A to B that leaves with the speed SpeedA and arrives with SpeedB.
	FVector CubicHermiteInterp(FLOAT Alpha, const FVector& A, const FVector& B, const FVector& SpeedA, const FVector& SpeedB) const
	{
		const FLOAT Square = appPow(Alpha, 2), Cube = appPow(Alpha, 3);
		return (2 * Cube - 3 * Square + 1) * A + (Cube - 2 * Square + Alpha) * SpeedA + (Cube - Square) * SpeedB + (-2 * Cube + 3 * Square) * B;
	}

private:
	static FLOAT Turns(INT Angle)					{ return (Angle >> 2 & 0x3FFF) / 16384.f; }
};

inline INT ReduceAngle(INT Angle)					{ return Angle & FRotator::UnitsKnown; }
