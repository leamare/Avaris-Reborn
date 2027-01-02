// Shapes that are drawn from the side: their files and the brushes made of them.
#include "ShapeTools.h"
#include "Outlines.h"

static FVector GetCurvePoint(const FVector& A, const FVector& B, const FVector& C, const FVector& D, FLOAT Part)
{
	const FLOAT Rest = 1.f - Part;
	return A * (Rest * Rest * Rest) + B * (3.f * Rest * Rest * Part) + C * (3.f * Rest * Part * Part) + D * (Part * Part * Part);
}

TArray<FVector> TraceOutline(const FOutline& Outline)
{
	guard(TraceOutline);
	TArray<FVector> Points;
	for (size_t Index = 0; Index < Outline.size(); ++Index)
	{
		const FShapeCorner& Corner = Outline[Index];
		const FVector Next = Outline[(Index + 1) % Outline.size()].Place;
		Points.AddItem(Corner.Place);
		for (INT Part = 1; Corner.bCurved && Part < Corner.Detail; ++Part)
			Points.AddItem(GetCurvePoint(Corner.Place, Corner.Handles[0], Corner.Handles[1], Next, Part / (FLOAT)Corner.Detail));
	}
	// Two at the same place would make a side without a length.
	for (INT Index = Points.Num() - 1; Index >= 0 && Points.Num() > 1; --Index)
		if ((Points(Index) - Points((Index + 1) % Points.Num())).SizeSquared() < 0.01f)
			Points.Remove(Index);
	return Points;
	unguard;
}

void SetCurved(FOutline& Outline, INT Side, UBOOL bCurved)
{
	guard(SetCurved);
	FShapeCorner& Corner = Outline[Side];
	if (bCurved && !Corner.bCurved)
	{
		const FVector Way = Outline[(Side + 1) % Outline.size()].Place - Corner.Place;
		Corner.Handles[0] = Corner.Place + Way / 3.f;
		Corner.Handles[1] = Corner.Place + Way * (2.f / 3.f);
	}
	Corner.bCurved = bCurved;
	Corner.Chosen &= CHOSEN_Corner | CHOSEN_Side;
	unguard;
}

FVector GetSideMiddle(const FOutline& Outline, INT Side)
{
	guard(GetSideMiddle);
	const FShapeCorner& Corner = Outline[Side];
	const FVector Next = Outline[(Side + 1) % Outline.size()].Place;
	return Corner.bCurved ? GetCurvePoint(Corner.Place, Corner.Handles[0], Corner.Handles[1], Next, 0.5f) : (Corner.Place + Next) / 2.f;
	unguard;
}

void SplitSide(FOutline& Outline, INT Side, const FVector& Place)
{
	guard(SplitSide);
	const FVector Next = Outline[(Side + 1) % Outline.size()].Place;
	FShapeCorner& Corner = Outline[Side];
	FShapeCorner Middle(Place);
	Middle.bCurved = Corner.bCurved;
	Middle.Detail = Corner.Detail;
	Middle.Chosen = CHOSEN_Corner;
	if (Corner.bCurved)
	{
		// Both halves together are the same curve.
		const FVector First = (Corner.Place + Corner.Handles[0]) / 2.f, Between = (Corner.Handles[0] + Corner.Handles[1]) / 2.f;
		const FVector Last = (Corner.Handles[1] + Next) / 2.f;
		Corner.Handles[0] = First;
		Corner.Handles[1] = (First + Between) / 2.f;
		Middle.Handles[0] = (Between + Last) / 2.f;
		Middle.Handles[1] = Last;
	}
	Corner.Chosen = 0;
	Outline.insert(Outline.begin() + Side + 1, Middle);
	unguard;
}

/*-----------------------------------------------------------------------------
	Files.
-----------------------------------------------------------------------------*/

// How a side is written: where it starts and ends, both handles, what it is, and its parts.
struct FSavedSide
{
	FVector	Ends[2], Handles[2];
	INT		bCurved, Detail;
};

static void SerializeSide(FArchive& Ar, FSavedSide& Side)
{
	Ar << Side.Ends[0] << Side.Ends[1] << Side.Handles[0] << Side.Handles[1] << Side.bCurved << Side.Detail;
}

UBOOL LoadShapes(const TCHAR* Path, FShapeDrawing& Drawing)
{
	guard(LoadShapes);
	FArchive* const Ar = GFileManager->CreateFileReader(Path);
	if (!Ar)
		return 0;
	const INT SideSize = 14 * 4, Total = Ar->TotalSize();
	FShapeDrawing Loaded;
	INT NumOutlines = 0;
	*Ar << Loaded.Origin.X << Loaded.Origin.Y << NumOutlines;
	UBOOL bGood = NumOutlines >= 0 && NumOutlines <= Total / SideSize;
	for (INT Index = 0; Index < NumOutlines && bGood; ++Index)
	{
		INT NumSides = 0;
		*Ar << NumSides;
		bGood = NumSides >= 0 && NumSides <= (Total - Ar->Tell()) / SideSize;
		if (!bGood)
			break;
		std::vector<FSavedSide> Sides(NumSides);
		for (FSavedSide& Side : Sides)
			SerializeSide(*Ar, Side);
		// They can be in any order, each one starts where another ends.
		FOutline Outline;
		for (size_t Next = 0; Next < Sides.size(); )
		{
			const FSavedSide Side = Sides[Next];
			Sides.erase(Sides.begin() + Next);
			FShapeCorner Corner(FVector(Side.Ends[0].X, Side.Ends[0].Y, 0.f));
			Corner.bCurved = Side.bCurved != 0;
			Corner.Detail = Clamp(Side.Detail, 1, 100);
			for (INT Handle = 0; Handle < 2; ++Handle)
				Corner.Handles[Handle] = FVector(Side.Handles[Handle].X, Side.Handles[Handle].Y, 0.f);
			Outline.push_back(Corner);
			for (Next = 0; Next < Sides.size() && (Sides[Next].Ends[0] - Side.Ends[1]).SizeSquared() > 0.01f; )
				++Next;
		}
		if (Outline.size() >= 3)
			Loaded.Outlines.push_back(Outline);
	}
	bGood = bGood && !Ar->IsError();
	delete Ar;
	if (bGood)
		Drawing = Loaded;
	return bGood;
	unguard;
}

UBOOL SaveShapes(const TCHAR* Path, const FShapeDrawing& Drawing)
{
	guard(SaveShapes);
	FArchive* const Ar = GFileManager->CreateFileWriter(Path);
	if (!Ar)
		return 0;
	FVector Origin = Drawing.Origin;
	INT NumOutlines = Drawing.Outlines.size();
	*Ar << Origin.X << Origin.Y << NumOutlines;
	for (const FOutline& Outline : Drawing.Outlines)
	{
		INT NumSides = Outline.size();
		*Ar << NumSides;
		for (INT Index = 0; Index < NumSides; ++Index)
		{
			const FShapeCorner& Corner = Outline[Index];
			FSavedSide Side = { { Corner.Place, Outline[(Index + 1) % NumSides].Place }, { Corner.Handles[0], Corner.Handles[1] }, Corner.bCurved, Corner.Detail };
			SerializeSide(*Ar, Side);
		}
	}
	const UBOOL bGood = Ar->Close();
	delete Ar;
	return bGood;
	unguard;
}

/*-----------------------------------------------------------------------------
	Brushes.
-----------------------------------------------------------------------------*/

// Surfaces that wait until all of them are known to be good.
class FShapeFaces
{
public:
	void Add(const TArray<FVector>& Points, const FVector& Normal, DWORD Flags = 0)
	{
		Faces.push_back({ Points, Normal, Flags });
	}

	// From a side of the outline to where it is on the other end.
	void AddBetween(const FVector& From, const FVector& To, const FVector& FarTo, const FVector& FarFrom, const FVector& Normal)
	{
		TArray<FVector> Points;
		for (const FVector& Point : { From, To, FarTo, FarFrom })
			if (!Points.Num() || ((Point - Points.Last()).SizeSquared() > 0.01f && (Point - Points(0)).SizeSquared() > 0.01f))
				Points.AddItem(Point);
		if (Points.Num() >= 3)
			Add(Points, Normal);
	}

	void Build(ABrush* Brush, const FRotator& Turn) const
	{
		const FCoords Axes = GMath.UnitCoords * Turn;
		TTransArray<FPoly>& Polys = Brush->Brush->Polys->Element;
		Polys.Empty();
		for (const FFace& Face : Faces)
		{
			TArray<FVector> Points = Face.Points;
			for (INT Index = 0; Index < Points.Num(); ++Index)
				Points(Index) = Points(Index).TransformVectorBy(Axes);
			AddFace(Polys, Points, Face.Normal.TransformVectorBy(Axes), Face.Flags);
		}
	}

private:
	struct FFace
	{
		TArray<FVector>	Points;
		FVector			Normal;
		DWORD			Flags;
	};
	std::vector<FFace>	Faces;
};

static FVector TurnAround(const FVector& Point, FLOAT Turns)
{
	return Point.TransformVectorBy(GMath.UnitCoords * FRotator(appRound(Turns * 65536.f), 0, 0));
}

template<class T> static TArray<FVector> ChangePoints(const TArray<FVector>& Points, const T& Change)
{
	TArray<FVector> Result;
	for (INT Index = 0; Index < Points.Num(); ++Index)
		Result.AddItem(Change(Points(Index)));
	return Result;
}

static void AddRevolved(FShapeFaces& Faces, const TArray<FVector>& Points, const std::vector<TArray<FVector>>& Parts, const FShapeBrush& Shape, UBOOL bLeft)
{
	const INT Sides = Clamp(Shape.Sides, 1, Shape.SidesPerTurn);
	const FVector Up(0, 0, 1);
	if (Sides < Shape.SidesPerTurn)
	{
		const FLOAT End = Sides / (FLOAT)Shape.SidesPerTurn;
		const FVector Way = TurnAround(FVector(bLeft ? -1.f : 1.f, 0, 0), 0.25f);
		for (const TArray<FVector>& Part : Parts)
		{
			Faces.Add(Part, -Way);
			Faces.Add(ChangePoints(Part, [&](const FVector& Point) { return TurnAround(Point, End); }), TurnAround(Way, End));
		}
	}
	for (INT Side = 0; Side < Sides; ++Side)
	{
		const FLOAT From = Side / (FLOAT)Shape.SidesPerTurn, To = (Side + 1) / (FLOAT)Shape.SidesPerTurn;
		for (INT Index = 0; Index < Points.Num(); ++Index)
		{
			const FVector A = Points(Index), B = Points((Index + 1) % Points.Num());
			Faces.AddBetween(TurnAround(A, From), TurnAround(B, From), TurnAround(B, To), TurnAround(A, To), TurnAround((B - A) ^ Up, (From + To) / 2.f));
		}
	}
}

static void AddStraight(FShapeFaces& Faces, const TArray<FVector>& Points, const std::vector<TArray<FVector>>& Parts, const FShapeBrush& Shape)
{
	const FVector Up(0, 0, 1);
	if (Shape.Kind == SHAPE_Sheet)
	{
		for (const TArray<FVector>& Part : Parts)
			Faces.Add(Part, Up, PF_NotSolid);
		return;
	}
	const UBOOL bExtrude = Shape.Kind == SHAPE_Extrude;
	const FLOAT Size = bExtrude ? 1.f : Shape.Kind == SHAPE_Point ? 0.f : 1.f - Shape.CapHeight / (FLOAT)Shape.PointHeight;
	const FLOAT Bottom = bExtrude ? Shape.Depth / -2.f : 0.f;
	const FLOAT Top = bExtrude ? Shape.Depth / 2.f : Shape.Kind == SHAPE_Point ? Shape.Depth : Shape.CapHeight;
	const auto ToBottom = [&](const FVector& Point) { return FVector(Point.X, Point.Y, Bottom); };
	const auto ToTop = [&](const FVector& Point) { return FVector(Point.X * Size, Point.Y * Size, Top); };
	for (const TArray<FVector>& Part : Parts)
	{
		Faces.Add(ChangePoints(Part, ToBottom), -Up);
		if (Size > 0.f)
			Faces.Add(ChangePoints(Part, ToTop), Up);
	}
	for (INT Index = 0; Index < Points.Num(); ++Index)
	{
		const FVector A = Points(Index), B = Points((Index + 1) % Points.Num());
		// A side that leans over the origin looks up or down.
		FVector Normal = (ToBottom(B) - ToBottom(A)) ^ (ToTop(A) - ToBottom(A));
		if ((Normal | ((B - A) ^ Up)) < 0.f)
			Normal = -Normal;
		Faces.AddBetween(ToBottom(A), ToBottom(B), ToTop(B), ToTop(A), Normal);
	}
}

FString MakeShapeBrush(const FShapeDrawing& Drawing, const FShapeBrush& Shape)
{
	guard(MakeShapeBrush);
	if (!Drawing.Outlines.size())
		return TEXT("There is no shape");
	if (Shape.Kind == SHAPE_Bevel && (Shape.CapHeight < 1 || Shape.CapHeight >= Shape.PointHeight))
		return TEXT("The cut has to be lower than the point");
	if (Shape.Kind == SHAPE_Revolve && Shape.SidesPerTurn < 3)
		return TEXT("A whole turn needs three sides at least");

	FShapeFaces Faces;
	UBOOL bLeft = 0, bRight = 0;
	for (INT Pass = 0; Pass < 2; ++Pass)
		for (const FOutline& Outline : Drawing.Outlines)
		{
			// Y of the level goes down when it is looked at from above.
			TArray<FVector> Points = ChangePoints(TraceOutline(Outline), [&](const FVector& Point)
			{
				return FVector(Point.X - Drawing.Origin.X, Drawing.Origin.Y - Point.Y, 0.f);
			});
			if (!Pass)
			{
				for (INT Index = 0; Index < Points.Num(); ++Index)
				{
					bLeft |= Points(Index).X < -0.01f;
					bRight |= Points(Index).X > 0.01f;
				}
				continue;
			}
			FLOAT Area = 0.f;
			for (INT Index = 0; Index < Points.Num(); ++Index)
				Area += (Points(Index) ^ Points((Index + 1) % Points.Num())).Z;
			if (Area < 0.f)
				for (INT Index = 0; Index < Points.Num() / 2; ++Index)
					Exchange(Points(Index), Points(Points.Num() - 1 - Index));
			const std::vector<TArray<FVector>> Parts = SplitOutline(Points, FVector(0, 0, 1));
			if (Parts.empty())
				return TEXT("The lines of a shape cross each other");
			if (Shape.Kind != SHAPE_Revolve)
				AddStraight(Faces, Points, Parts, Shape);
			else if (bLeft && bRight)
				return TEXT("The origin has to be on the left or on the right of everything that is turned around it");
			else
				AddRevolved(Faces, Points, Parts, Shape, bLeft);
		}

	ABrush* const Brush = GUnrealEd->Level->Brush();
	GUnrealEd->Trans->Begin(TEXT("Brush from Shape"));
	KeepForUndo(Brush);
	// The brush stays where its middle was.
	Brush->Location += (-Brush->PrePivot).TransformVectorBy(GMath.UnitCoords * Brush->Rotation);
	GUnrealEd->Constraints.Snap(Brush->Location, FVector(0, 0, 0));
	Brush->PrePivot = FVector(0, 0, 0);
	Brush->Rotation = FRotator(0, 0, 0);
	static const FRotator Turns[3] = { FRotator(0, 16384, 16384), FRotator(0, 0, 16384), FRotator(0, 0, 0) };
	Faces.Build(Brush, Turns[Clamp(Shape.Axis, 0, 2)]);
	RefreshBrush(Brush);
	GUnrealEd->SelectNone(GUnrealEd->Level, 0);
	GUnrealEd->SelectActor(GUnrealEd->Level, Brush);
	GUnrealEd->SetPivot(Brush->Location, 0, 0, 0);
	GUnrealEd->Trans->End();
	GUnrealEd->RedrawLevel(GUnrealEd->Level);
	return TEXT("");
	unguard;
}
