// Polygons that stand for themselves.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "Engine.h"

IMPLEMENT_CLASS(UPolys);

void UPolys::Serialize(FArchive& Ar)
{
	guard(UPolys::Serialize);
	Super::Serialize(Ar);
	if (Ar.IsTrans())
	{
		Ar << Element;
		return;
	}
	Element.CountBytes(Ar);
	INT Num = Element.Num();
	INT Max = Num;
	Ar << Num << Max;
	if (Ar.IsLoading())
	{
		Element.Empty(Num);
		Element.AddZeroed(Num);
	}
	for (INT Index = 0; Index < Element.Num(); ++Index)
		Ar << Element(Index);
	unguard;
}

/*-----------------------------------------------------------------------------
	Shape.
-----------------------------------------------------------------------------*/

void FPoly::Init()
{
	Base = Normal = TextureU = TextureV = SaveNormal = FVector(0, 0, 0);
	for (FVector& Place : UV)
		Place = FVector(0, 0, 0);
	PolyFlags = SmoothingMask = 0;
	Actor = NULL;
	Material = NULL;
	ItemName = NAME_None;
	NumVertices = 0;
	iLink = iBrushPoly = SavePolyIndex = INDEX_NONE;
	LightMapScale = 32.f;
}

UBOOL FPoly::operator==(const FPoly& Other) const
{
	if (NumVertices != Other.NumVertices)
		return 0;
	for (INT Index = 0; Index < NumVertices; ++Index)
		if (Vertex[Index] != Other.Vertex[Index])
			return 0;
	return 1;
}

void FPoly::RemoveVertex(INT Index)
{
	for (--NumVertices; Index < NumVertices; ++Index)
		Vertex[Index] = Vertex[Index + 1];
}

void FPoly::InsertVertex(INT InPos, FVector InVtx)
{
	guard(FPoly::InsertVertex);
	check(InPos >= 0 && InPos <= NumVertices && NumVertices < MAX_VERTICES);
	for (INT Index = NumVertices++; Index > InPos; --Index)
		Vertex[Index] = Vertex[Index - 1];
	Vertex[InPos] = InVtx;
	unguard;
}

INT FPoly::Fix()
{
	guard(FPoly::Fix);
	INT Kept = 0;
	FVector Last = NumVertices ? Vertex[NumVertices - 1] : FVector(0, 0, 0);
	for (INT Index = 0; Index < NumVertices; ++Index)
	{
		if (FPointsAreSame(Vertex[Index], Last))
		{
			debugf(NAME_Warning, TEXT("Polygon with a double vertex"));
			continue;
		}
		Last = Vertex[Kept++] = Vertex[Index];
	}
	return NumVertices = Kept >= 3 ? Kept : 0;
	unguard;
}

// Works for vertices on a straight edge as well.
INT FPoly::CalcNormal(UBOOL bSilent)
{
	guard(FPoly::CalcNormal);
	Normal = FVector(0, 0, 0);
	for (INT Index = 2; Index < NumVertices; ++Index)
		Normal += (Vertex[Index - 1] - Vertex[0]) ^ (Vertex[Index] - Vertex[0]);
	if (Normal.SizeSquared() < THRESH_ZERO_NORM_SQUARED)
	{
		if (!bSilent)
			debugf(NAME_Warning, TEXT("Polygon without an area"));
		return 1;
	}
	Normal.Normalize();
	return 0;
	unguard;
}

INT FPoly::Finalize(INT NoError)
{
	guard(FPoly::Finalize);
	const TCHAR* Problem = NULL;
	const INT Before = NumVertices;
	if (Fix() < 3)
		Problem = TEXT("too few vertices");
	else if (Normal.IsZero() && CalcNormal())
		Problem = TEXT("no normal");
	if (Problem)
	{
		debugf(NAME_Warning, TEXT("Polygon of %i vertices has %s"), Before, Problem);
		if (!NoError)
			appErrorf(TEXT("Polygon of %i vertices has %s"), Before, Problem);
		return -1;
	}

	// The texture goes along an edge if nothing else is known.
	if (TextureU.IsZero() && TextureV.IsZero())
		for (INT Index = 1; Index < NumVertices; ++Index)
		{
			TextureU = ((Vertex[0] - Vertex[Index]) ^ Normal).SafeNormal();
			TextureV = (Normal ^ TextureU).SafeNormal();
			if (!TextureU.IsZero() && !TextureV.IsZero())
				break;
		}
	return 0;
	unguard;
}

void FPoly::Reverse()
{
	Normal *= -1.f;
	for (INT Index = 0; Index < NumVertices / 2; ++Index)
		Exchange(Vertex[Index], Vertex[NumVertices - 1 - Index]);
}

void FPoly::Transform(const FModelCoords& Coords, const FVector& PreSubtract, const FVector& PostAdd, FLOAT Orientation)
{
	guard(FPoly::Transform);
	TextureU = TextureU.TransformVectorBy(Coords.VectorXform);
	TextureV = TextureV.TransformVectorBy(Coords.VectorXform);
	Base = (Base - PreSubtract).TransformVectorBy(Coords.PointXform) + PostAdd;
	for (INT Index = 0; Index < NumVertices; ++Index)
		Vertex[Index] = (Vertex[Index] - PreSubtract).TransformVectorBy(Coords.PointXform) + PostAdd;
	if (Orientation < 0.f)			// Mirrored, so the vertices would go around the wrong way.
		Reverse();
	Normal = (Orientation < 0.f ? -Normal : Normal).TransformVectorBy(Coords.VectorXform).SafeNormal();
	unguard;
}

INT FPoly::RemoveColinears()
{
	guard(FPoly::RemoveColinears);
	// For the edge that ends at each vertex: the direction out of the polygon.
	FVector Outwards[MAX_VERTICES];
	for (INT Index = 0; Index < NumVertices;)
	{
		Outwards[Index] = (Vertex[Index] - Vertex[Index ? Index - 1 : NumVertices - 1]) ^ Normal;
		if (Outwards[Index].Normalize())
			++Index;
		else
			RemoveVertex(Index);
	}
	for (INT Index = 0; Index < NumVertices && NumVertices >= 3;)
	{
		if (FPointsAreNear(Outwards[Index], Outwards[Index + 1 < NumVertices ? Index + 1 : 0], FLOAT_NORMAL_THRESH))
		{
			RemoveVertex(Index);
			for (INT Next = Index; Next < NumVertices; ++Next)
				Outwards[Next] = Outwards[Next + 1];
			continue;
		}
		const INT Side = SplitWithPlane(Vertex[Index], Outwards[Index], NULL, NULL, 0);
		if (Side == SP_Front || Side == SP_Split)
			return 0;
		++Index;
	}
	if (NumVertices < 3)
		NumVertices = 0;
	return NumVertices != 0;
	unguard;
}

/*-----------------------------------------------------------------------------
	Cutting.
-----------------------------------------------------------------------------*/

INT FPoly::SplitWithPlane(const FVector& PlaneBase, const FVector& PlaneNormal, FPoly* FrontPoly, FPoly* BackPoly, INT VeryPrecise) const
{
	guard(FPoly::SplitWithPlane);
	check(NumVertices >= 3 && NumVertices <= MAX_VERTICES);
	const FLOAT Slack = VeryPrecise ? THRESH_SPLIT_POLY_PRECISELY : THRESH_SPLIT_POLY_WITH_PLANE;

	FLOAT Distances[MAX_VERTICES];
	FLOAT Highest = -1.e30f;
	FLOAT Lowest = 1.e30f;
	UBOOL bFront = 0;					// The side of the last vertex. One in the plane is on that of the vertex before it.
	for (INT Index = 0; Index < NumVertices; ++Index)
	{
		const FLOAT Distance = Distances[Index] = FPointPlaneDist(Vertex[Index], PlaneBase, PlaneNormal);
		Highest = Max(Highest, Distance);
		Lowest = Min(Lowest, Distance);
		if (Abs(Distance) > Slack)
			bFront = Distance > 0.f;
	}
	if (Highest < Slack)
		return Lowest > -Slack ? SP_Coplanar : SP_Back;
	if (Lowest > -Slack)
		return SP_Front;
	if (!FrontPoly)
		return SP_Split;

	FPoly* const Parts[2] = {BackPoly, FrontPoly};
	for (FPoly* Part : Parts)
	{
		*Part = *this;
		Part->PolyFlags |= PF_EdCut;
		Part->NumVertices = 0;
	}
	for (INT Index = 0, Last = NumVertices - 1; Index < NumVertices; Last = Index++)
	{
		const UBOOL bWasFront = bFront;
		if (Abs(Distances[Index]) > Slack)
			bFront = Distances[Index] > 0.f;
		if (bFront != bWasFront)
		{
			if (Distances[Last] >= -Slack && Distances[Last] < Slack)
				Parts[bFront]->AddVertex(Vertex[Last]);
			else
			{
				const FVector Crossing = FLinePlaneIntersection(Vertex[Last], Vertex[Index], PlaneBase, PlaneNormal);
				FrontPoly->AddVertex(Crossing);
				BackPoly->AddVertex(Crossing);
			}
		}
		Parts[bFront]->AddVertex(Vertex[Index]);
	}

	// A part can turn out to be too thin.
	if (FrontPoly->Fix() < 3)
		return SP_Back;
	return BackPoly->Fix() < 3 ? SP_Front : SP_Split;
	unguard;
}

INT FPoly::SplitWithNode(const UModel* Model, INT iNode, FPoly* FrontPoly, FPoly* BackPoly, INT VeryPrecise) const
{
	guard(FPoly::SplitWithNode);
	const FBspNode& Node = Model->Nodes(iNode);
	return SplitWithPlane(Model->Points(Model->Verts(Node.iVertPool).pVertex), Model->Vectors(Model->Surfs(Node.iSurf).vNormal), FrontPoly, BackPoly, VeryPrecise);
	unguard;
}

// For the game: every vertex is in front or behind, and parts may be thin. Only the shape and the flags are filled in.
INT FPoly::SplitWithPlaneFast(const FPlane Plane, FPoly* FrontPoly, FPoly* BackPoly) const
{
	guard(FPoly::SplitWithPlaneFast);
	FLOAT Distances[MAX_VERTICES];
	UBOOL bAnyFront = 0;
	UBOOL bAnyBack = 0;
	for (INT Index = 0; Index < NumVertices; ++Index)
	{
		Distances[Index] = Plane.PlaneDot(Vertex[Index]);
		bAnyFront |= Distances[Index] > THRESH_SPLIT_POLY_WITH_PLANE;
		bAnyBack |= Distances[Index] < -THRESH_SPLIT_POLY_WITH_PLANE;
	}
	if (!bAnyFront)
		return bAnyBack ? SP_Back : SP_Coplanar;
	if (!bAnyBack)
		return SP_Front;
	if (!FrontPoly)
		return SP_Split;

	FPoly* const Parts[2] = {BackPoly, FrontPoly};
	for (FPoly* Part : Parts)
	{
		Part->Base = Base;
		Part->Normal = Normal;
		Part->PolyFlags = PolyFlags;
		Part->NumVertices = 0;
	}
	for (INT Index = 0, Last = NumVertices - 1; Index < NumVertices; Last = Index++)
	{
		const UBOOL bFront = Distances[Index] >= 0.f;
		if (bFront != (Distances[Last] >= 0.f))
		{
			const FVector Crossing = FLinePlaneIntersection(Vertex[Last], Vertex[Index], Plane);
			FrontPoly->AddVertex(Crossing);
			BackPoly->AddVertex(Crossing);
		}
		Parts[bFront]->AddVertex(Vertex[Index]);
	}
	return SP_Split;
	unguard;
}

INT FPoly::Split(const FVector& PlaneNormal, const FVector& PlaneBase, INT NoOverflow)
{
	guard(FPoly::Split);
	const FPlane Plane(PlaneBase, PlaneNormal);
	const UBOOL bWhole = NoOverflow && NumVertices >= VERTEX_THRESHOLD;		// No room for another vertex, so it stays as it is.
	FPoly Front, Back;
	Front.Init();
	const INT Side = SplitWithPlaneFast(Plane, bWhole ? NULL : &Front, &Back);
	if (Side == SP_Back)
		return 0;
	if (Side == SP_Split && !bWhole)
		*this = Front;
	return NumVertices;
	unguard;
}

void FPoly::SplitInHalf(FPoly* OtherHalf)
{
	guard(FPoly::SplitInHalf);
	if (NumVertices <= 3 || NumVertices > MAX_VERTICES)
		appErrorf(TEXT("Polygon of %i vertices cannot be halved"), NumVertices);
	const INT Middle = NumVertices / 2;
	PolyFlags |= PF_EdCut;
	*OtherHalf = *this;
	OtherHalf->NumVertices = 0;
	for (INT Index = Middle; Index < NumVertices; ++Index)
		OtherHalf->AddVertex(Vertex[Index]);
	OtherHalf->AddVertex(Vertex[0]);
	NumVertices = Middle + 1;
	unguard;
}

/*-----------------------------------------------------------------------------
	Questions.
-----------------------------------------------------------------------------*/

FLOAT FPoly::Area() const
{
	FLOAT Result = 0.f;
	for (INT Index = 2; Index < NumVertices; ++Index)
		Result += ((Vertex[Index - 1] - Vertex[0]) ^ (Vertex[Index] - Vertex[0])).Size();
	return Result;
}

UBOOL FPoly::DoesLineIntersect(FVector Start, FVector End, FVector* Intersect) const
{
	guard(FPoly::DoesLineIntersect);
	const FLOAT From = FPointPlaneDist(Start, Vertex[0], Normal);
	const FLOAT To = FPointPlaneDist(End, Vertex[0], Normal);
	if ((From < 0.f && To < 0.f) || (From > 0.f && To > 0.f))
		return 0;
	const FVector Crossing = FLinePlaneIntersection(Start, End, Vertex[0], Normal);
	if (Intersect)
		*Intersect = Crossing;
	return Crossing != Start && Crossing != End && OnPoly(Crossing);
	unguard;
}

UBOOL FPoly::OnPoly(FVector InVtx) const
{
	guard(FPoly::OnPoly);
	for (INT Index = 0; Index < NumVertices; ++Index)
	{
		FVector Outwards = (Vertex[Index] - Vertex[Index ? Index - 1 : NumVertices - 1]) ^ Normal;
		Outwards.Normalize();
		if (FPointPlaneDist(InVtx, Vertex[Index], Outwards) > THRESH_POINT_ON_PLANE)
			return 0;
	}
	return 1;
	unguard;
}

UBOOL FPoly::OnPlane(FVector InVtx) const
{
	return Abs(FPointPlaneDist(InVtx, Vertex[0], Normal)) < THRESH_POINT_ON_PLANE;
}

UBOOL FPoly::Faces(const FPoly& Test) const
{
	guard(FPoly::Faces);
	if (IsCoplanar(Test))
		return 0;
	UBOOL bInFront = 0;
	for (INT Index = 0; Index < Test.NumVertices; ++Index)
		bInFront |= !IsBackfaced(Test.Vertex[Index]);
	for (INT Index = 0; bInFront && Index < NumVertices; ++Index)
		if (Test.IsBackfaced(Vertex[Index]))
			return 1;
	return 0;
	unguard;
}

FVector FPoly::GetTextureSize() const
{
	return Material ? FVector(Material->MaterialUSize(), Material->MaterialVSize(), 0) : FVector(256, 256, 0);
}
