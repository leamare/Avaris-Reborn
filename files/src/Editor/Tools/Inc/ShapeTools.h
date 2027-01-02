// Outlines that are drawn on a grid and become the builder brush.
#pragma once

#include <vector>

#include "EditorTools.h"

enum EShapeChoice
{
	CHOSEN_Corner		= 1,
	CHOSEN_Handle		= 2,		// Twice this is the second one.
	CHOSEN_Side			= 8			// From this corner to the next.
};

struct FShapeCorner
{
	FVector		Place = FVector(0, 0, 0);		// Y goes up, Z is not used.
	UBOOL		bCurved = 0;					// The side to the next corner.
	INT			Detail = 10;					// A curve has as many straight parts.
	FVector		Handles[2] = { FVector(0, 0, 0), FVector(0, 0, 0) };	// They pull the curve, the first one near this corner.
	DWORD		Chosen = 0;						// CHOSEN_...

	FShapeCorner() {}
	FShapeCorner(const FVector& InPlace) : Place(InPlace) {}
};

typedef std::vector<FShapeCorner> FOutline;		// Closed.

struct FShapeDrawing
{
	FVector					Origin = FVector(0, 0, 0);	// Where the brush has its middle.
	std::vector<FOutline>	Outlines;
};

enum EShapeKind
{
	SHAPE_Sheet,
	SHAPE_Extrude,
	SHAPE_Point,				// Ends in one point over the origin.
	SHAPE_Bevel,				// The same, but the top is cut off.
	SHAPE_Revolve				// Turned around a line that goes up through the origin.
};

struct FShapeBrush
{
	EShapeKind	Kind = SHAPE_Extrude;
	INT			Axis = 1;		// That the drawing is looked at along.
	INT			Depth = 256;
	INT			PointHeight = 128, CapHeight = 32;
	INT			SidesPerTurn = 12, Sides = 3;
};

// All points of the line, those of the curves as well.
UNREALED_API TArray<FVector> TraceOutline(const FOutline& Outline);
UNREALED_API void SetCurved(FOutline& Outline, INT Side, UBOOL bCurved);
// Puts a corner into the middle of a side, or at a place.
UNREALED_API void SplitSide(FOutline& Outline, INT Side, const FVector& Place);
UNREALED_API FVector GetSideMiddle(const FOutline& Outline, INT Side);
// Files of the old shape editor (.2ds).
UNREALED_API UBOOL LoadShapes(const TCHAR* Path, FShapeDrawing& Drawing);
UNREALED_API UBOOL SaveShapes(const TCHAR* Path, const FShapeDrawing& Drawing);
// The text says what is wrong with the drawing. It is empty if there is a new builder brush.
UNREALED_API FString MakeShapeBrush(const FShapeDrawing& Drawing, const FShapeBrush& Shape);
