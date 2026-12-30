// The mathematics of the engine. The names, the way the values lie in memory and the order of the calculations are those
// that the rest of the engine, the content and the compiled scripts expect.
//
// The Math folder of SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#pragma once

#include <math.h>

#undef PI
#define PI							(3.1415926535897932)
#define SMALL_NUMBER				(1.e-8)
#define KINDA_SMALL_NUMBER			(1.e-4)
#define DELTA						(0.00001f)
#define ONE_OVER_255				(1.f / 255.f)

// How far apart things may be and still count as the same.
#define THRESH_POINT_ON_PLANE			(0.10f)
#define THRESH_POINT_ON_SIDE			(0.20f)
#define THRESH_POINTS_ARE_SAME			(0.002f)
#define THRESH_POINTS_ARE_NEAR			(0.015f)
#define THRESH_NORMALS_ARE_SAME			(0.00002f)
#define THRESH_VECTORS_ARE_NEAR			(0.0004f)
#define THRESH_SPLIT_POLY_WITH_PLANE	(0.25f)
#define THRESH_SPLIT_POLY_PRECISELY		(0.01f)
#define THRESH_ZERO_NORM_SQUARED		(0.0001f)
#define THRESH_VECTORS_ARE_PARALLEL		(0.02f)
#define FLOAT_NORMAL_THRESH				(0.0001f)

class FVector;
class FPlane;
class FRotator;
class FScale;
class FCoords;
class FMatrix;

// The nearest point of a grid. A grid of 0 is no grid.
inline FLOAT FSnap(FLOAT Location, FLOAT Grid)
{
	return Grid == 0.f ? Location : appFloor((Location + 0.5 * Grid) / Grid) * Grid;
}

// Numbers with 16 bits behind the point.
inline INT Fix(INT Value)				{ return Value << 16; }
inline INT Fix(FLOAT Value)				{ return (INT)(Value * 65536.f); }
inline INT Unfix(INT Value)				{ return Value >> 16; }

inline UBOOL FIsPowerOfTwo(DWORD Value)	{ return !(Value & (Value - 1)); }

// For numbers that are known to be positive: the bits are in the same order as the numbers.
inline UBOOL SmallerPositiveFloat(const FLOAT& A, const FLOAT& B)		{ return *(const DWORD*)&A < *(const DWORD*)&B; }
inline UBOOL SmallerEqPositiveFloat(const FLOAT& A, const FLOAT& B)	{ return *(const DWORD*)&A <= *(const DWORD*)&B; }

#include "Vectors.h"
#include "Rotations.h"
#include "Coordinates.h"
#include "Ranges.h"
#include "Geometry.h"
