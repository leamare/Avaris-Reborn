// Curves over the life of a particle or along a beam.
#pragma once

namespace Particles
{

// Finds the two points around a position from 0 to 1. A curve begins with First at 0. Beyond its last point it says
// nothing: then the result is 0.
template<class TPoint, class TValue> UBOOL FindCurveSection(const TArray<TPoint>& Points, FLOAT TPoint::*Position, TValue TPoint::*Value,
	FLOAT At, TValue& From, TValue& To, FLOAT& Alpha)
{
	FLOAT Start = 0.f;
	for (INT Index = 0; Index < Points.Num(); ++Index)
	{
		const TPoint& Point = Points(Index);
		if (Point.*Position >= At)
		{
			To = Point.*Value;
			Alpha = Point.*Position ? (At - Start) / (Point.*Position - Start) : 1.f;
			return 1;
		}
		From = Point.*Value;
		Start = Point.*Position;
	}
	return 0;
}

// Leaves Result as it is where the curve says nothing. Repeats is how often the curve starts again.
template<class TPoint, class TValue> void FollowCurve(const TArray<TPoint>& Points, FLOAT TPoint::*Position, TValue TPoint::*Value,
	FLOAT At, FLOAT Repeats, const TValue& First, TValue& Result)
{
	TValue From = First, To;
	FLOAT Alpha;
	if (FindCurveSection(Points, Position, Value, appFractional(At * (Repeats + 1)), From, To, Alpha))
		Result = Lerp(From, To, Alpha);
}

}
