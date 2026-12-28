// What the components of the menus have in common when they draw.
#pragma once

#include "GUI.h"

// A text without meaning that is as high as a line can get: capital letters with accents.
#define TALL_TEXT TEXT("\xC5\xC7" "A0")

// Leaves the canvas as it was before a component has drawn. If a component draws itself once more meanwhile, the canvas
// is only restored after the first time.
class FKeepCanvas
{
public:
	FKeepCanvas(UGUIComponent* InComponent, UCanvas* InCanvas)
	:	Component(InComponent), Canvas(InCanvas)
	,	CurX(Canvas->CurX), CurY(Canvas->CurY), Color(Canvas->Color), Style(Canvas->Style), Font(Canvas->Font)
	{
		++Component->SavedCanvasStateDepth;
	}
	~FKeepCanvas()
	{
		if (--Component->SavedCanvasStateDepth > 0)
			return;
		Canvas->CurX = CurX;
		Canvas->CurY = CurY;
		Canvas->Color = Color;
		Canvas->Style = Style;
		Canvas->Font = Font;
	}

private:
	UGUIComponent*	Component;
	UCanvas*		Canvas;
	FLOAT			CurX, CurY;
	FColor			Color;
	BYTE			Style;
	UFont*			Font;
};

// Makes everything drawn during its life more transparent.
class FFade
{
public:
	FFade(UCanvas* InCanvas, FLOAT Share) : Canvas(InCanvas), Before(InCanvas->ForcedAlpha)	{ Canvas->ForcedAlpha *= Share; }
	~FFade()																			{ Canvas->ForcedAlpha = Before; }

private:
	UCanvas*	Canvas;
	FLOAT		Before;
};

// Buttons are shown as the menus use them, not as the player has bound them for the game.
struct FMenuPrompts
{
	FMenuPrompts()		{ FButtonGlyph::InMenu = 1; }
	~FMenuPrompts()		{ FButtonGlyph::InMenu = 0; }
};

inline void DrawWhole(UCanvas* Canvas, UMaterial* Material, FLOAT X, FLOAT Y)
{
	const FLOAT Width = Material->MaterialUSize(), Height = Material->MaterialVSize();
	Canvas->DrawTile(Material, X, Y, Width, Height, 0, 0, Width, Height, 0, Canvas->Color.Plane());
}

inline UBOOL IsClippedAway(const UCanvas* Canvas, const FArea& Place)
{
	return Place.X > Canvas->ClipX || Place.Right() < Canvas->OrgX || Place.Y > Canvas->ClipY || Place.Bottom() < Canvas->OrgY;
}
