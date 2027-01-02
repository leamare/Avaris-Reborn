// Flat outlines and the surfaces of a brush that are made of them.
#pragma once

#include <vector>

#include "EditorTools.h"

// The parts are convex and go around the same way as the outline. None if its lines cross.
std::vector<TArray<FVector>> SplitOutline(TArray<FVector> Points, const FVector& Normal);
// Turns the surface around if it does not look along the normal.
void AddFace(TTransArray<FPoly>& Polys, const TArray<FVector>& Points, const FVector& Normal, DWORD Flags = 0);
void KeepForUndo(ABrush* Brush);
void RefreshBrush(ABrush* Brush);
