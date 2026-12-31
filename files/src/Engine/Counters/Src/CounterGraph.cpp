// The console command GRAPH.
#include "Engine.h"

FStatGraph GStatGraph;

FStatGraph::FStatGraph()
	: NumCurves(0)
	, bVisible(0), bNames(1), bSameScale(0)
	, X(100.f), Y(200.f), Width(250.f), Height(150.f)
	, NumShown(100)
	, Brightness(100)
{
	Filter[0] = 0;
}

void FStatGraph::Reset()
{
	for (INT i = 0; i < NumCurves; ++i)
	{
		appMemzero(Curves[i].Values, sizeof(Curves[i].Values));
		Curves[i].Highest = 0.f;
	}
}

UBOOL FStatGraph::IsShown(const FCurve& Curve) const
{
	return !*Filter || FStats::NameOf(Curve.Counter).Caps().InStr(FString(Filter).Caps()) != INDEX_NONE;
}

UBOOL FStatGraph::Exec(const TCHAR* Cmd, FOutputDevice& Ar)
{
	guard(FStatGraph::Exec);

	if (!ParseCommand(&Cmd, TEXT("GRAPH")))
		return 0;

	if (ParseCommand(&Cmd, TEXT("SHOW")))
		bVisible = !bVisible;
	else if (ParseCommand(&Cmd, TEXT("KEY")))
		bNames = !bNames;
	else if (ParseCommand(&Cmd, TEXT("LOCKSCALE")))
		bSameScale = !bSameScale;
	else if (ParseCommand(&Cmd, TEXT("RESCALE")))
	{
		for (INT i = 0; i < NumCurves; ++i)
		{
			Curves[i].Highest = 0.f;
			for (INT k = 0; k < HISTORY; ++k)
				Curves[i].Highest = Max(Curves[i].Highest, Curves[i].Values[k]);
		}
	}
	else
	{
		Parse(Cmd, TEXT("XRANGE="), NumShown);
		NumShown = Clamp<INT>(NumShown, 1, HISTORY);
		Parse(Cmd, TEXT("XSIZE="), Width);
		Parse(Cmd, TEXT("YSIZE="), Height);
		Parse(Cmd, TEXT("XPOS="), X);
		Parse(Cmd, TEXT("YPOS="), Y);
		Parse(Cmd, TEXT("ALPHA="), Brightness);
		if (Parse(Cmd, TEXT("FILTER="), Filter, ARRAY_COUNT(Filter)) && !appStricmp(Filter, TEXT("None")))
			Filter[0] = 0;

		FString Name;
		if (Parse(Cmd, TEXT("ADDSTAT="), Name))
		{
			const INT Counter = FStats::Find(*Name);
			if (Counter == INDEX_NONE)
				Ar.Logf(TEXT("There is no counter \"%s\", they are called \"Section Label\" like \"Frame Render\""), *Name);
			else if (NumCurves < MAX_CURVES)
			{
				FCurve& Curve = Curves[NumCurves++];
				appMemzero(&Curve, sizeof(Curve));
				Curve.Counter = Counter;
			}
		}
	}
	return 1;

	unguard;
}

void FStatGraph::Render(UViewport* Viewport)
{
	guard(FStatGraph::Render);

	UCanvas* const Canvas = Viewport->Canvas;
	FCanvasUtil* const Util = Canvas ? Canvas->GetCanvasUtil() : NULL;
	if (!bVisible || !NumCurves || !Util)
		return;

	FLOAT HighestOfAll = 0.f;
	for (INT i = 0; i < NumCurves; ++i)
	{
		FCurve& Curve = Curves[i];
		const FLOAT Value = FStats::ValueOf(Curve.Counter, GStats.DWORDOldStats(Curve.Counter));
		Curve.Values[Curve.Next] = Value;
		Curve.Next = (Curve.Next + 1) % HISTORY;
		Curve.Highest = Max(Curve.Highest, Value);
		if (IsShown(Curve))
			HighestOfAll = Max(HighestOfAll, Curve.Highest);
	}

	// Darker behind the curves and their names.
	constexpr FLOAT Border = 12.f, Space = 8.f, NamesWidth = 230.f, LineHeight = 10.f;
	DECLARE_STATIC_UOBJECT(UConstantColor, Gray, {});
	DECLARE_STATIC_UOBJECT(UFinalBlend, Shade, {});
	Gray->Color = FColor(Brightness, Brightness, Brightness);
	Shade->Material = Gray;
	Shade->FrameBufferBlending = FB_Modulate;
	const FLOAT Left = X - Border, Top = Y - Height - Border, FullHeight = Height + 2.f * Border;
	const FLOAT NamesLeft = X + Width + Border + Space;
	Canvas->SetClip(0, 0, Viewport->SizeX, Viewport->SizeY);
	Util->DrawTile(Left, Top, Left + Width + 2.f * Border, Top + FullHeight, 0.f, 0.f, 0.f, 0.f, 0.f, Shade, FColor(255, 255, 255));
	if (bNames)
		Util->DrawTile(NamesLeft, Top, NamesLeft + NamesWidth + 2.f * Border, Top + FullHeight, 0.f, 0.f, 0.f, 0.f, 0.f, Shade, FColor(255, 255, 255));
	Util->DrawLine(X, Y, X, Y - Height, FColor(255, 255, 255));
	Util->DrawLine(X, Y, X + Width, Y, FColor(255, 255, 255));

	INT NumNames = 0;
	for (INT i = 0; i < NumCurves; ++i)
	{
		const FCurve& Curve = Curves[i];
		if (!IsShown(Curve))
			continue;
		const FColor Color(FGetHSV((i * 40) % 255, 128, 255));
		if (bNames)
		{
			Canvas->CurX = NamesLeft + Border;
			Canvas->CurY = Y - Height + LineHeight * NumNames++;
			Canvas->Color = Color;
			Canvas->WrappedPrintf(Canvas->SmallFont, 0, TEXT("%s: %f"), *FStats::NameOf(Curve.Counter), Curve.Highest);
		}

		// The newest value is at the right.
		const FLOAT Highest = bSameScale ? HighestOfAll : Curve.Highest, Scale = Highest > 0.f ? Height / Highest : 0.f;
		const auto PlaceOf = [&](INT Age) { return Y - Curve.Values[(Curve.Next + HISTORY - 1 - Age) % HISTORY] * Scale; };
		const FLOAT Step = Width / NumShown;
		for (INT Age = 1; Age < NumShown; ++Age)
			Util->DrawLine(X + Width - Step * Age, PlaceOf(Age), X + Width - Step * (Age - 1), PlaceOf(Age - 1), Color);
	}

	unguard;
}
