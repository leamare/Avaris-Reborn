// Flat outlines and the surfaces of a brush that are made of them.
#include "Outlines.h"

void RefreshBrush(ABrush* Brush)
{
	Brush->Brush->BuildBound();
	if (!Brush->IsStaticBrush())
		GUnrealEd->csgPrepMovingBrush(Brush);
}

void KeepForUndo(ABrush* Brush)
{
	Brush->Modify();
	Brush->Brush->Modify();
	Brush->Brush->Polys->Element.ModifyAllItems();
}

static UBOOL IsLeftTurn(const FVector& A, const FVector& B, const FVector& C, const FVector& Normal, FLOAT Least)
{
	return (((B - A) ^ (C - B)) | Normal) > Least;
}

static UBOOL IsConvex(const TArray<FVector>& Points, const FVector& Normal)
{
	const INT Count = Points.Num();
	for (INT Index = 0; Index < Count; ++Index)
		if (!IsLeftTurn(Points(Index), Points((Index + 1) % Count), Points((Index + 2) % Count), Normal, -0.01f))
			return 0;
	return 1;
}

// Takes one corner after another from the outline, then puts the triangles together as far as they stay convex.
std::vector<TArray<FVector>> SplitOutline(TArray<FVector> Points, const FVector& Normal)
{
	guard(SplitOutline);
	std::vector<TArray<FVector>> Parts;
	while (Points.Num() >= 3)
	{
		INT Ear = INDEX_NONE;
		const INT Count = Points.Num();
		for (INT Index = 0; Index < Count && Ear == INDEX_NONE; ++Index)
		{
			const FVector A = Points((Index + Count - 1) % Count), B = Points(Index), C = Points((Index + 1) % Count);
			if (Count > 3 && !IsLeftTurn(A, B, C, Normal, 0.01f))
				continue;
			UBOOL bEmpty = 1;
			for (INT Other = 0; Other < Count && bEmpty; ++Other)
			{
				const FVector Point = Points(Other);
				if (Point != A && Point != B && Point != C)
					bEmpty = !(IsLeftTurn(A, B, Point, Normal, -0.01f) && IsLeftTurn(B, C, Point, Normal, -0.01f) && IsLeftTurn(C, A, Point, Normal, -0.01f));
			}
			if (bEmpty || Count == 3)
				Ear = Index;
		}
		if (Ear == INDEX_NONE)
			return std::vector<TArray<FVector>>();		// Its lines cross.
		TArray<FVector> Triangle;
		Triangle.AddItem(Points((Ear + Count - 1) % Count));
		Triangle.AddItem(Points(Ear));
		Triangle.AddItem(Points((Ear + 1) % Count));
		if (IsLeftTurn(Triangle(0), Triangle(1), Triangle(2), Normal, 0.01f))
			Parts.push_back(Triangle);
		Points.Remove(Ear);
	}
	for (UBOOL bAgain = 1; bAgain; )
	{
		bAgain = 0;
		for (size_t First = 0; First < Parts.size() && !bAgain; ++First)
			for (size_t Second = First + 1; Second < Parts.size() && !bAgain; ++Second)
			{
				const TArray<FVector>& One = Parts[First];
				const TArray<FVector>& Two = Parts[Second];
				if (One.Num() + Two.Num() - 2 > FPoly::MAX_VERTICES)
					continue;
				for (INT I = 0; I < One.Num() && !bAgain; ++I)
					for (INT J = 0; J < Two.Num() && !bAgain; ++J)
					{
						if (One(I) != Two((J + 1) % Two.Num()) || One((I + 1) % One.Num()) != Two(J))
							continue;
						TArray<FVector> Both;
						for (INT K = 1; K <= One.Num(); ++K)
							Both.AddItem(One((I + K) % One.Num()));
						for (INT K = 2; K < Two.Num(); ++K)
							Both.AddItem(Two((J + K) % Two.Num()));
						if (!IsConvex(Both, Normal))
							continue;
						Parts[First] = Both;
						Parts.erase(Parts.begin() + Second);
						bAgain = 1;
					}
			}
	}
	return Parts;
	unguard;
}

void AddFace(TTransArray<FPoly>& Polys, const TArray<FVector>& Points, const FVector& Normal, DWORD Flags)
{
	FPoly Poly;
	Poly.Init();
	Poly.NumVertices = Points.Num();
	for (INT Index = 0; Index < Points.Num(); ++Index)
		Poly.Vertex[Index] = Points(Index);
	Poly.Base = Points(0);
	Poly.CalcNormal(1);
	if ((Poly.Normal | Normal) < 0.f)
		Poly.Reverse();
	Poly.PolyFlags = Flags;
	Poly.Material = GUnrealEd->CurrentMaterial;
	if (!Poly.Finalize(1))
		Polys.AddItem(Poly);
}
