// Distances and crossings of points, lines, planes and boxes.
#pragma once

inline FLOAT FDistSquared(const FVector& A, const FVector& B)	{ return (B - A).SizeSquared(); }
inline FLOAT FDist(const FVector& A, const FVector& B)			{ return (B - A).Size(); }
inline UBOOL FPointsAreNear(const FVector& A, const FVector& B, FLOAT Distance)
{
	return !(Abs(A.X - B.X) >= Distance || Abs(A.Y - B.Y) >= Distance || Abs(A.Z - B.Z) >= Distance);
}
inline UBOOL FPointsAreSame(const FVector& A, const FVector& B)	{ return FPointsAreNear(A, B, THRESH_POINTS_ARE_SAME); }

// How far a point is in front of a plane.
inline FLOAT FPointPlaneDist(const FVector& Point, const FVector& Base, const FVector& Normal)
{
	return (Point - Base) | Normal;
}
inline UBOOL FCoplanar(const FVector& Base1, const FVector& Normal1, const FVector& Base2, const FVector& Normal2)
{
	return Abs((Normal1 | Normal2) - 1.f) <= THRESH_VECTORS_ARE_PARALLEL && !(FPointPlaneDist(Base2, Base1, Normal1) > THRESH_POINT_ON_PLANE);
}
// How far the middle of a box must stay away from a plane so that the box does not cross it.
inline FLOAT FBoxPushOut(const FVector& Normal, const FVector& Extent)
{
	return Abs(Normal.X * Extent.X) + Abs(Normal.Y * Extent.Y) + Abs(Normal.Z * Extent.Z);
}

// A random direction.
inline FVector VRand()
{
	FVector Result;
	do
		for (INT Axis = 0; Axis < 3; ++Axis)
			Result.Component(Axis) = appFrand() * 2 - 1;
	while (Result.SizeSquared() > 1.f);
	return Result.UnsafeNormal();
}

// Where a line, longer than from A to B if need be, crosses a plane.
inline FVector FLinePlaneIntersection(const FVector& A, const FVector& B, const FVector& Base, const FVector& Normal)
{
	return A + (B - A) * (((Base - A) | Normal) / ((B - A) | Normal));
}
inline FVector FLinePlaneIntersection(const FVector& A, const FVector& B, const FPlane& Plane)
{
	return A + (B - A) * ((Plane.W - (A | Plane)) / ((B - A) | Plane));
}
// The point that three planes share, and the line that two share: a point of it and its direction. 0 if there is none.
inline UBOOL FIntersectPlanes3(FVector& Point, const FPlane& P1, const FPlane& P2, const FPlane& P3)
{
	const FLOAT Determinant = (P1 ^ P2) | P3;
	const UBOOL Crossing = !(Square(Determinant) < Square(0.001f));
	Point = Crossing ? (P1.W * (P2 ^ P3) + P2.W * (P3 ^ P1) + P3.W * (P1 ^ P2)) / Determinant : FVector(0, 0, 0);
	return Crossing;
}
inline UBOOL FIntersectPlanes2(FVector& Point, FVector& Direction, const FPlane& P1, const FPlane& P2)
{
	Direction = P1 ^ P2;
	const FLOAT Size = Direction.SizeSquared();
	const UBOOL Crossing = !(Size < Square(0.001f));
	Point = Crossing ? (P1.W * (P2 ^ Direction) + P2.W * (Direction ^ P1)) / Size : FVector(0, 0, 0);
	if (Crossing)
		Direction.Normalize();
	else
		Direction = Point;
	return Crossing;
}

inline UBOOL FPointBoxIntersection(const FVector& Point, const FBox& Box)		{ return Box.PointInBox(Point); }

// Along one axis: the way from a start to the side of the box through which a line has to come in, 0 between the sides.
// The result is 0 if the line does not go that way.
inline UBOOL FWayToBox(FLOAT Start, FLOAT Direction, FLOAT Min, FLOAT Max, FLOAT& Way)
{
	Way = Start < Min ? Min - Start : Start > Max ? Max - Start : 0.f;
	return Way == 0.f || (Way > 0.f ? Direction > 0.f : Direction < 0.f);
}
// Whether a point that was found on a side of the box belongs to it. Allows for some rounding.
inline UBOOL FOnBox(const FVector& P, const FBox& Box)
{
	const FLOAT Slack = 0.1f;
	return P.X > Box.Min.X - Slack && P.X < Box.Max.X + Slack && P.Y > Box.Min.Y - Slack && P.Y < Box.Max.Y + Slack
		&& P.Z > Box.Min.Z - Slack && P.Z < Box.Max.Z + Slack;
}
// When a line comes to a box: 0 for a start inside of it. Direction is End - Start, and the caller has worked out
// 1 / Direction for many boxes.
FORCEINLINE UBOOL FLineBoxIntersection(const FBox& Box, const FVector& Start, const FVector& Direction, const FVector& OneOverDirection, FLOAT& Time)
{
	Time = 0.f;
	FVector Way;
	if (!FWayToBox(Start.X, Direction.X, Box.Min.X, Box.Max.X, Way.X) || !FWayToBox(Start.Y, Direction.Y, Box.Min.Y, Box.Max.Y, Way.Y)
		|| !FWayToBox(Start.Z, Direction.Z, Box.Min.Z, Box.Max.Z, Way.Z))
		return 0;
	if (Way.IsZero())
		return 1;
	for (INT Axis = 0; Axis < 3; ++Axis)
		if (Way.Component(Axis) != 0.f)
			Time = Max(Time, Way.Component(Axis) * OneOverDirection.Component(Axis));
	return Time <= 1.f && FOnBox(Start + Direction * Time, Box);
}
FORCEINLINE UBOOL FLineBoxIntersection(const FBox& Box, const FVector& Start, const FVector& End, const FVector& Direction, const FVector& OneOverDirection)
{
	FLOAT Time;
	return FLineBoxIntersection(Box, Start, Direction, OneOverDirection, Time);
}
// The same for a box that moves along the line, with where, when (from 0 to 1) and on which side it hits.
CORE_API UBOOL FLineExtentBoxIntersection(const FBox& Box, const FVector& Start, const FVector& End, const FVector& Extent,
	FVector& HitLocation, FVector& HitNormal, FLOAT& HitTime);

// From the texture coordinates at three points of a plane: the point where both are 0, and the directions in which they grow.
CORE_API void FTexCoordsToVectors(FVector V0, FVector UV0, FVector V1, FVector UV1, FVector V2, FVector UV2, FVector* Base, FVector* U, FVector* V);
// Moves a texture from the plane of its directions onto another one, straight along its own normal.
inline void FProjectTextureToPlane(FVector& Base, FVector& U, FVector& V, const FPlane& Plane)
{
	const FVector Normal = (U ^ V).SafeNormal();
	const FLOAT Ratio = 1.f / (Normal | Plane);
	Base = Base - Normal * Plane.PlaneDot(Base) * Ratio;
	U = U - Normal * (U | Plane) * Ratio;
	V = V - Normal * (V | Plane) * Ratio;
}
