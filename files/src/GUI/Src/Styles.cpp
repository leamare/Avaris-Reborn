// Starting point: UScriptGUI.cpp of OpenUT2k4 by GloriousEggroll (https://github.com/GloriousEggroll/OpenUT2k4, MIT License).
// The systems of Unreal Championship 2 were written anew for Avaris Reborn, no code was copied.

// Fonts and styles: how boxes, pictures and texts look in each state of a component.
#include "Drawing.h"

IMPLEMENT_CLASS(UGUIFont);
IMPLEMENT_CLASS(UGUIStyles);

// A font consists of several fonts of the engine, one for each range of resolutions. They are loaded when needed.
UFont* UGUIFont::GetFont(INT XRes)
{
	guard(UGUIFont::GetFont);
	static const INT Widths[] = { 800, 1024, 1280, 1600 };
	INT Size = 0;
	while (!bFixedSize && Size < ARRAY_COUNT(Widths) && XRes >= Widths[Size])
		++Size;
	Size = Min(Size, FontArrayNames.Num() - 1);
	if (Size < 0)
		return NULL;

	if (FontArrayFonts.Num() <= Size)
		FontArrayFonts.AddZeroed(Size + 1 - FontArrayFonts.Num());
	UFont*& Font = FontArrayFonts(Size);
	if (!Font)
	{
		const TCHAR* Name = *FontArrayNames(Size);
		Font = Cast<UFont>(StaticLoadObject(UFont::StaticClass(), NULL, Name, NULL, LOAD_NoWarn, NULL));
		if (!Font)
			warnf(TEXT("%s could not load the font %s"), GetName(), Name);
	}
	return Font;
	unguardobj;
}
SCRIPT_BODY(UGUIFont, GetFont)

UFont* UGUIStyles::FontOf(BYTE MenuState, INT ScreenWidth) const
{
	UGUIFont* Font = MenuState < ARRAY_COUNT(Fonts) ? Fonts[MenuState] : NULL;
	return Font ? Font->GetFont(ScreenWidth) : NULL;
}

FArea UGUIStyles::WithoutBorder(const FArea& Place) const
{
	return FArea(Place.X + BorderOffsets[0], Place.Y + BorderOffsets[1],
		Place.W - BorderOffsets[0] - BorderOffsets[2], Place.H - BorderOffsets[1] - BorderOffsets[3]);
}

void UGUIStyles::PaintBox(UCanvas* Canvas, BYTE MenuState, const FArea& Place, const FColor* OwnColor)
{
	if (MenuState < ARRAY_COUNT(Images))
		PaintImage(Canvas, MenuState, Place, Images[MenuState], OwnColor);
}

void UGUIStyles::PaintImage(UCanvas* Canvas, BYTE MenuState, const FArea& Place, UMaterial* Image, const FColor* OwnColor)
{
	guard(UGUIStyles::PaintImage);
	if (MenuState >= ARRAY_COUNT(ImgStyle))
		return;
	if (DELEGATE_IS_SET(OnDraw) && delegateOnDraw(Canvas, MenuState, Place.X, Place.Y, Place.W, Place.H))
		return;
	if (!Image)
		return;

	Canvas->Style = RStyles[MenuState];
	Canvas->Color = OwnColor ? *OwnColor : ImgColors[MenuState];
	if (ImgStyle[MenuState] == ISTY_Normal)
		DrawWhole(Canvas, Image, Place.X, Place.Y);
	else if (ImgStyle[MenuState] == ISTY_Stretched)
		Canvas->DrawTileStretched(Image, Place.X, Place.Y, Place.W, Place.H);
	else if (ImgStyle[MenuState] == ISTY_Scaled)
		Canvas->DrawTileScaleBound(Image, Place.X, Place.Y, Place.W, Place.H);
	unguardobj;
}

void UGUIStyles::PaintText(UCanvas* Canvas, BYTE MenuState, const FArea& Place, BYTE Align, const TCHAR* Text, const FColor* OwnColor)
{
	guard(UGUIStyles::PaintText);
	const FArea Whole(appRound(Place.X), appRound(Place.Y), appRound(Place.W), appRound(Place.H));
	if (IsClippedAway(Canvas, Whole) || MenuState >= ARRAY_COUNT(Fonts) || !Fonts[MenuState])
		return;
	if (DELEGATE_IS_SET(OnDrawText) && delegateOnDrawText(Canvas, MenuState, Whole.X, Whole.Y, Whole.W, Whole.H, Align, Text))
		return;
	UFont* Font = FontOf(MenuState, Canvas->SizeX);
	if (!Font)
		return;

	const BYTE CanvasStyle = Canvas->Style;
	const FColor CanvasColor = Canvas->Color;
	UFont* const CanvasFont = Canvas->Font;
	Canvas->Style = RStyles[MenuState];
	Canvas->Color = OwnColor ? *OwnColor : FontColors[MenuState];
	Canvas->Font = Font;
	Canvas->DrawXboxTextJustified(Align, Whole.X, Whole.Y, Whole.Right(), Whole.Bottom(), 1.f, 1.f,
		OwnColor ? OwnColor->A : 255, TEXT("%s"), Text);
	Canvas->Style = CanvasStyle;
	Canvas->Color = CanvasColor;
	Canvas->Font = CanvasFont;
	unguardobj;
}

// The canvas keeps the font: callers go on with it.
void UGUIStyles::Measure(UCanvas* Canvas, BYTE MenuState, const TCHAR* Text, FLOAT& Width, FLOAT& Height, FLOAT ScaleX, FLOAT ScaleY)
{
	guard(UGUIStyles::Measure);
	Canvas->Font = FontOf(MenuState, Canvas->SizeX);
	if (!Canvas->Font)
		return;
	if (*Text)
	{
		Canvas->XBoxClippedStrLen(Canvas->Font, ScaleX, ScaleY, Width, Height, Text);
		return;
	}
	Canvas->ClippedStrLen(Canvas->Font, ScaleX, ScaleY, Width, Height, TALL_TEXT);
	Width = 0.f;
	unguardobj;
}

void UGUIStyles::Draw(UCanvas* Canvas, BYTE MenuState, FLOAT Left, FLOAT Top, FLOAT Width, FLOAT Height)
{
	PaintBox(Canvas, MenuState, FArea(Left, Top, Width, Height));
}
void UGUIStyles::DrawText(UCanvas* Canvas, BYTE MenuState, FLOAT Left, FLOAT Top, FLOAT Width, FLOAT Height, BYTE Align,
	FString Text, Script::Optional<FColor> OverrideColor)
{
	// The scripts pass on colors that nobody has set.
	const UBOOL bOwnColor = OverrideColor.Given && OverrideColor.Value != FColor(0, 0, 0, 0);
	PaintText(Canvas, MenuState, FArea(Left, Top, Width, Height), Align, *Text, bOwnColor ? &OverrideColor.Value : NULL);
}
void UGUIStyles::TextSize(UCanvas* Canvas, BYTE MenuState, FString Text, FLOAT& Width, FLOAT& Height,
	Script::Optional<FLOAT> ScaleX, Script::Optional<FLOAT> ScaleY)
{
	Measure(Canvas, MenuState, *Text, Width, Height, ScaleX.Or(1.f), ScaleY.Or(1.f));
}
SCRIPT_BODY(UGUIStyles, Draw)
SCRIPT_BODY(UGUIStyles, DrawText)
SCRIPT_BODY(UGUIStyles, TextSize)
