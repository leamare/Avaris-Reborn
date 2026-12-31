// Lines in the world: for the editor and for finding mistakes.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"

ENGINE_API FTempLineBatcher* GTempLineBatcher;

/*-----------------------------------------------------------------------------
	FLineBatcher.
-----------------------------------------------------------------------------*/

INT FLineBatcher::GetComponents(FVertexComponent* Components)
{
	Components[0] = {CT_Float3, FVF_Position};
	Components[1] = {CT_Color, FVF_Diffuse};
	return 2;
}

void FLineBatcher::Flush()
{
	guard(FLineBatcher::Flush);

	if (!Vertices.Num())
		return;

	static FSolidColorTexture White(FColor(255, 255, 255));
	DECLARE_STATIC_UOBJECT(UProxyBitmapMaterial, WhiteMaterial, WhiteMaterial->SetTextureInterface(&White));
	DECLARE_STATIC_UOBJECT(UFinalBlend, LineMaterial, LineMaterial->Material = WhiteMaterial);
	LineMaterial->ZTest = ZTest;

	const INT First = RI->SetDynamicStream(VS_FixedFunction, this);
	RI->EnableLighting(0, 1);
	RI->SetMaterial(LineMaterial);
	RI->SetIndexBuffer(NULL, 0);
	RI->DrawPrimitive(PT_LineList, First, Vertices.Num() / 2, 0, Vertices.Num() - 1);

	Vertices.Empty();

	unguard;
}

void FLineBatcher::DrawLine(const FVector& Start, const FVector& End, FColor Color)
{
	new(Vertices) FLineVertex(Start, Color);
	new(Vertices) FLineVertex(End, Color);
}

// The corners are numbered by a bit for each axis, an edge joins two that differ in one of them.
void FLineBatcher::DrawBox(const FBox& Box, FColor Color)
{
	FVector Corners[8];
	for (INT i = 0; i < 8; i++)
		Corners[i] = FVector(i & 1 ? Box.Max.X : Box.Min.X, i & 2 ? Box.Max.Y : Box.Min.Y, i & 4 ? Box.Max.Z : Box.Min.Z);

	for (INT i = 0; i < 8; i++)
		for (INT Axis = 1; Axis < 8; Axis <<= 1)
			if (!(i & Axis))
				DrawLine(Corners[i], Corners[i | Axis], Color);
}

void FLineBatcher::DrawCircle(const FVector& Base, const FVector& X, const FVector& Y, FColor Color, FLOAT Radius, INT NumSides)
{
	FVector Last = Base + X * Radius;
	for (INT Side = 1; Side <= NumSides; Side++)
	{
		const FLOAT Angle = 2.f * PI * Side / NumSides;
		const FVector Next = Base + (X * appCos(Angle) + Y * appSin(Angle)) * Radius;
		DrawLine(Last, Next, Color);
		Last = Next;
	}
}

// Circles of latitude at equal distances, and circles through both poles.
void FLineBatcher::DrawSphere(const FVector& Base, FLOAT Radius, FColor Color, INT NumDivisions)
{
	const FVector X(1, 0, 0), Y(0, 1, 0), Z(0, 0, 1);

	const INT Half = NumDivisions / 2;
	for (INT Ring = 1 - Half; Ring < Half; Ring++)
	{
		const FLOAT Height = 2.f * Radius * Ring / NumDivisions;
		DrawCircle(Base + Z * Height, X, Y, Color, appSqrt(Square(Radius) - Square(Height)), NumDivisions);
	}
	for (INT Turn = 0; Turn < Half; Turn++)
	{
		const FLOAT Angle = PI * Turn / Half;
		DrawCircle(Base, Z, X * appCos(Angle) + Y * appSin(Angle), Color, Radius, NumDivisions);
	}
}

void FLineBatcher::DrawCylinder(const FVector& Base, const FVector& X, const FVector& Y, const FVector& Z, FColor Color, FLOAT Radius, FLOAT HalfHeight, INT NumSides)
{
	const FVector Up = Z * HalfHeight;
	DrawCircle(Base - Up, X, Y, Color, Radius, NumSides);
	DrawCircle(Base + Up, X, Y, Color, Radius, NumSides);
	for (INT Side = 0; Side < NumSides; Side++)
	{
		const FLOAT Angle = 2.f * PI * Side / NumSides;
		const FVector Edge = Base + (X * appCos(Angle) + Y * appSin(Angle)) * Radius;
		DrawLine(Edge - Up, Edge + Up, Color);
	}
}

void FLineBatcher::DrawDirectionalArrow(const FVector& Location, FRotator Rotation, FColor Color, FLOAT DrawScale)
{
	const FCoords Axes = GMath.UnitCoords / Rotation;
	const FLOAT Length = 48.f * DrawScale, Head = 16.f * DrawScale;
	const FVector Tip = Location + Axes.XAxis * Length;
	const FVector Neck = Location + Axes.XAxis * Head;

	DrawLine(Tip, Location, Color);
	DrawLine(Tip, Neck + Axes.YAxis * Head, Color);
	DrawLine(Tip, Neck - Axes.YAxis * Head, Color);
	DrawLine(Tip, Neck + Axes.ZAxis * Head, Color);
	DrawLine(Tip, Neck - Axes.ZAxis * Head, Color);
}

// Each side is a square as large as the world, cut by all other planes.
void FLineBatcher::DrawConvexVolume(const FConvexVolume& Volume, FColor Color)
{
	for (INT Side = 0; Side < Volume.NumPlanes; Side++)
	{
		const FPlane& Plane = Volume.BoundingPlanes[Side];
		FVector X, Y;
		FPoly Face;
		Face.Init();
		Face.Normal = Plane;
		Face.Normal.FindBestAxisVectors(X, Y);
		X *= HALF_WORLD_MAX;
		Y *= HALF_WORLD_MAX;
		const FVector Middle = Face.Normal * Plane.W;
		Face.NumVertices = 4;
		Face.Vertex[0] = Middle + X + Y;
		Face.Vertex[1] = Middle - X + Y;
		Face.Vertex[2] = Middle - X - Y;
		Face.Vertex[3] = Middle + X - Y;

		for (INT Other = 0; Other < Volume.NumPlanes && Face.NumVertices; Other++)
			if (Other != Side && !Face.Split(-FVector(Volume.BoundingPlanes[Other]), Volume.BoundingPlanes[Other] * Volume.BoundingPlanes[Other].W))
				Face.NumVertices = 0;

		for (INT i = 0; i < Face.NumVertices; i++)
			DrawLine(Face.Vertex[i], Face.Vertex[(i + 1) % Face.NumVertices], Color);
	}
}

/*-----------------------------------------------------------------------------
	FTempLineBatcher.
-----------------------------------------------------------------------------*/

void FTempLineBatcher::Add(EShape Kind, const FVector& First, const FVector& Second, FLOAT Radius, INT NumDivisions, FColor Color, INT NumFrames)
{
	if (!NumFrames)
		return;
	FShape& Shape = Shapes(Shapes.Add());
	Shape.Kind = Kind;
	Shape.Points[0] = First;
	Shape.Points[1] = Second;
	Shape.Radius = Radius;
	Shape.NumDivisions = NumDivisions;
	Shape.Color = Color;
	Shape.FramesLeft = NumFrames;
}

void FTempLineBatcher::AddLine(const FVector& Start, const FVector& End, FColor Color, INT NumFrames)
{
	Add(SHAPE_Line, Start, End, 0.f, 0, Color, NumFrames);
}

void FTempLineBatcher::AddBox(const FBox& Box, FColor Color, INT NumFrames)
{
	Add(SHAPE_Box, Box.Min, Box.Max, 0.f, 0, Color, NumFrames);
}

void FTempLineBatcher::AddSphere(const FVector& Center, FLOAT Radius, FColor Color, INT NumDivisions, INT NumFrames)
{
	Add(SHAPE_Sphere, Center, Center, Radius, NumDivisions, Color, NumFrames);
}

void FTempLineBatcher::Render(FRenderInterface* RI, UBOOL ZTest)
{
	guard(FTempLineBatcher::Render);

	FLineBatcher Lines(RI, ZTest);
	INT NumStaying = 0;
	for (INT i = 0; i < Shapes.Num(); i++)
	{
		FShape Shape = Shapes(i);
		if (Shape.Kind == SHAPE_Line)
			Lines.DrawLine(Shape.Points[0], Shape.Points[1], Shape.Color);
		else if (Shape.Kind == SHAPE_Box)
			Lines.DrawBox(FBox(Shape.Points[0], Shape.Points[1]), Shape.Color);
		else
			Lines.DrawSphere(Shape.Points[0], Shape.Radius, Shape.Color, Shape.NumDivisions);

		if (Shape.FramesLeft > 0)
			Shape.FramesLeft--;
		if (Shape.FramesLeft)
			Shapes(NumStaying++) = Shape;
	}
	Shapes.Remove(NumStaying, Shapes.Num() - NumStaying);

	unguard;
}
