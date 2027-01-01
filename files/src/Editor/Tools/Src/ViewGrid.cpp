// The grid behind a view without a sky, and the bounds of the world.
#include "EditorTools.h"
#include "LineDrawing.h"
#include "SceneNodes.h"

enum
{
	LEAST_DISTANCE	= 4,			// Between two lines, in pixels.
	STRONG_LINE		= 8,			// Every eighth line is stronger.
	GROUND_LINES	= 64,			// On the ground of a view that is not flat.
};

static FColor Mix(FColor From, FColor To, FLOAT Amount)
{
	const auto MixPart = [Amount](BYTE A, BYTE B) { return (BYTE)appRound(A + (B - A) * Clamp(Amount, 0.f, 1.f)); };
	return FColor(MixPart(From.R, To.R), MixPart(From.G, To.G), MixPart(From.B, To.B));
}

// The lines across one axis. From a distance only every second one is left, then every second of these, and so on. Those
// that go next fade out first.
static void DrawFlatLines(FLineBatcher& Lines, const FVector& Least, const FVector& Most, INT Axis, INT Other, FLOAT Step, FLOAT UnitsPerPixel, FColor Background)
{
	if (Step <= 0.f)
		return;
	FLOAT Distance = Step / UnitsPerPixel;
	INT Every = 1;
	for (; Distance < LEAST_DISTANCE; Distance *= 2.f)
		Every *= 2;
	const FLOAT Strength = Min(Distance / LEAST_DISTANCE - 1.f, 1.f);		// 0 to 1 until there are twice as many.
	const FColor Strong = Mix(Background, FColor(127, 127, 127), 0.5f), Weak = Mix(Background, Strong, 0.5f);

	const INT First = appCeil(Least.Component(Axis) / (Step * Every)), Last = appFloor(Most.Component(Axis) / (Step * Every));
	for (const UBOOL bStrong : { 0, 1 })
		for (INT Line = First; Line <= Last; ++Line)
		{
			if ((Line % STRONG_LINE == 0) != (bStrong != 0))
				continue;
			FVector From(0, 0, 0), To(0, 0, 0);
			From.Component(Axis) = To.Component(Axis) = Line * Step * Every;
			From.Component(Other) = Least.Component(Other);
			To.Component(Other) = Most.Component(Other);
			Lines.DrawLine(From, To, bStrong ? Mix(Weak, Strong, Strength) : Mix(Background, Weak, Line % 2 ? Strength : 1.f));
		}
}

static void DrawFlatGrid(UViewport* View, FRenderInterface* RI, const FVector& Step, FColor Background, FColor AxisColor)
{
	const FFlatAxes Axes(View);
	const FLOAT UnitsPerPixel = FFlatAxes::UnitsPerPixel(View);
	const FVector Half = Axes.Move(View->SizeX * UnitsPerPixel / 2.f, View->SizeY * UnitsPerPixel / 2.f);
	FVector Least = View->Actor->Location, Most = Least;
	for (const INT Axis : { Axes.Across, Axes.Down })
	{
		Least.Component(Axis) = Max<FLOAT>(Least.Component(Axis) - Abs(Half.Component(Axis)), -HALF_WORLD_MAX);
		Most.Component(Axis) = Min<FLOAT>(Most.Component(Axis) + Abs(Half.Component(Axis)), HALF_WORLD_MAX);
	}
	FLineBatcher Lines(RI, 0);
	DrawFlatLines(Lines, Least, Most, Axes.Across, Axes.Down, Step.Component(Axes.Across), UnitsPerPixel, Background);
	DrawFlatLines(Lines, Least, Most, Axes.Down, Axes.Across, Step.Component(Axes.Down), UnitsPerPixel, Background);
	for (const INT Axis : { Axes.Across, Axes.Down })
	{
		FVector From(0, 0, 0), To(0, 0, 0);
		From.Component(Axis) = -HALF_WORLD_MAX;
		To.Component(Axis) = HALF_WORLD_MAX;
		Lines.DrawLine(From, To, AxisColor);
	}
}

// Fixed to the world, so that one sees how the camera moves.
static void DrawGround(FRenderInterface* RI, FColor Color, FColor Highlight)
{
	FLineBatcher Lines(RI, 0);
	const FLOAT Size = WORLD_MAX / 8.f;
	for (const UBOOL bStrong : { 0, 1 })
		for (INT Line = 0; Line <= GROUND_LINES; ++Line)
		{
			if ((Line % STRONG_LINE == 0) != (bStrong != 0))
				continue;
			const FLOAT Place = Size * (2.f * Line / GROUND_LINES - 1.f);
			Lines.DrawLine(FVector(Place, -Size, 0), FVector(Place, Size, 0), bStrong ? Highlight : Color);
			Lines.DrawLine(FVector(-Size, Place, 0), FVector(Size, Place, 0), bStrong ? Highlight : Color);
		}
}

void DrawGrid(UViewport* View, FCameraSceneNode& Scene, FRenderInterface* RI, const FVector& Step)
{
	guard(DrawGrid);
	const UEngine& Colors = *GUnrealEd;
	if (View->IsOrtho())
		DrawFlatGrid(View, RI, Step, Colors.C_OrthoBackground, Colors.C_WireGridAxis);
	else
		DrawGround(RI, Colors.C_GroundPlane, Colors.C_GroundHighlight);
	if (View->Actor->ShowFlags & SHOW_Frame)
	{
		FLineBatcher Lines(RI, 0);
		const FVector Corner(HALF_WORLD_MAX, HALF_WORLD_MAX, HALF_WORLD_MAX);
		Lines.DrawBox(FBox(-Corner, Corner), Colors.C_WorldBox);
	}
	unguard;
}
