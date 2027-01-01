// Text on the canvas.
//
// OpenUT2k4 by GloriousEggroll and contributors (https://github.com/GloriousEggroll/OpenUT2k4, MIT License)
// was used as closest reference implementation.
#include "Engine.h"
#include "NativeBinding.h"
#include "LineBreaking.h"
#include "CanvasParts.h"

namespace
{

// Says that the next character is a picture of a button.
constexpr TCHAR BUTTON_FOLLOWS = 2;

// The font of the canvas, or one that is always there.
UFont* FontOf(UCanvas* Canvas)
{
	if (!Canvas->Font)
		Canvas->Font = LoadObject<UFont>(NULL, TEXT("WarfareFonts.DefaultFont"), NULL, LOAD_NoWarn, NULL);
	return Canvas->Font;
}

// The space after a character.
FLOAT GapOf(const UCanvas* Canvas, const UFont* Font)
{
	return Canvas->SpaceX + Font->Kerning;
}

struct FTextLook
{
	UFont*	Font;
	FLOAT	ScaleX, ScaleY;
	FPlane	Color;
	UBOOL	bClip;			// To the clipping size. What does not fit becomes an ellipsis.
	UBOOL	bHotKeys;
};

void PaintCharacter(UCanvas* Canvas, const FTextLook& Look, TCHAR Character, const FFontCharacter& Cell, UTexture* Picture, FLOAT Width, FLOAT X, FLOAT Y)
{
	FLOAT U = 0.f, V = 0.f, UL = Width, VL = Cell.VSize, XL = UL * Look.ScaleX, YL = VL * Look.ScaleY;
	if (Look.bClip)
	{
		ClipToAxis(X, XL, U, UL, Canvas->ClipX);
		ClipToAxis(Y, YL, V, VL, Canvas->ClipY);
	}
	X += Canvas->OrgX;
	Y += Canvas->OrgY;
	if (!FOutlineText::Draw(Canvas, Look.Font, Character, X, Y, XL, YL, U, V, UL, VL, Look.Color))
		Canvas->DrawTile(Picture, X, Y, XL, YL, Cell.StartU + U, Cell.StartV + V, UL, VL, 0.f, Look.Color);
}

// Draws a line of text at a place that counts from the origin.
void PaintLine(UCanvas* Canvas, const FTextLook& Look, FLOAT X, FLOAT Y, const TCHAR* Text)
{
	guard(PaintLine);

	UFont* const Font = Look.Font;
	if (!Canvas->pCanvasUtil || !Font)
		return;

	FLOAT DotWidth, DotHeight;
	Font->GetCharSize('.', DotWidth, DotHeight);
	const FLOAT EllipsisWidth = (DotWidth * 3 + Font->Kerning * 2) * Look.ScaleX;
	const FLOAT Gap = GapOf(Canvas, Font);
	UBOOL bMayShorten = Look.bClip && Font != Canvas->XBoxButtonFont;

	const TCHAR* Rest = Text;
	TCHAR Character;
	UBOOL bUnderlined;
	while (*Text)
	{
		const FLetterPage Page(Text);
		if (!NextCharacter(Text, Look.bHotKeys, Character, bUnderlined))
			break;
		const TCHAR* const Remaining = Rest;
		Rest = Text;
		const auto IsVisible = [&](FLOAT Width, FLOAT Height)
		{
			return !Look.bClip || (X + Width * Look.ScaleX > 0.f && X <= Canvas->ClipX && Y + Height * Look.ScaleY > 0.f && Y <= Canvas->ClipY);
		};

		if (const FButtonGlyph* Glyph = FButtonGlyph::Find(Font, Character))
		{
			if (IsVisible(Glyph->Width, Glyph->Height))
				Glyph->Draw(Canvas, X, Y, Look.ScaleX, Look.ScaleY, Look.Color);
			X += (Glyph->Width + Gap) * Look.ScaleX;
			continue;
		}

		FFontCharacter Cell;
		if (!FindCell(Font, Character, Cell))
			continue;
		FLOAT Width;
		FOutlineText::GetCell(Font, Character, Cell, Width);
		UTexture* const Picture = PictureOf(Font, Cell);
		if (!Picture)
			continue;

		if (IsVisible(Width, Cell.VSize))
		{
			// At the last place where an ellipsis would fit it is time to decide.
			if (bMayShorten && *Text && X + EllipsisWidth + Width * Look.ScaleX > Canvas->ClipX)
			{
				bMayShorten = 0;
				FLOAT RestWidth, RestHeight;
				Canvas->ClippedStrLen(Font, Look.ScaleX, Look.ScaleY, RestWidth, RestHeight, Remaining);
				if (appFloor(X + RestWidth) > appRound(Canvas->ClipX))
				{
					FTextLook Dots = Look;
					Dots.bClip = Dots.bHotKeys = 0;
					PaintLine(Canvas, Dots, X, Y, TEXT("..."));
					return;
				}
			}
			PaintCharacter(Canvas, Look, Character, Cell, Picture, Width, X, Y);

			if (bUnderlined && FindCell(Font, '_', Cell))
			{
				FLOAT LineWidth;
				FOutlineText::GetCell(Font, '_', Cell, LineWidth);
				if (UTexture* LinePicture = PictureOf(Font, Cell))
					PaintCharacter(Canvas, Look, '_', Cell, LinePicture, Min(Width, LineWidth), X, Y);
			}
		}
		X += (Width + Gap) * Look.ScaleX;
	}

	unguard;
}

// Sets origin and clipping to a box while one line of text is drawn in it.
class FTextBox
{
public:
	FTextBox(UCanvas* InCanvas, FLOAT X1, FLOAT Y1, FLOAT X2, FLOAT Y2)
		: Canvas(InCanvas), OrgX(InCanvas->OrgX), OrgY(InCanvas->OrgY), ClipX(InCanvas->ClipX), ClipY(InCanvas->ClipY)
	{
		Canvas->OrgX = X1;
		Canvas->OrgY = Y1;
		Canvas->ClipX = X2 - X1;
		Canvas->ClipY = Y2 - Y1;
	}
	~FTextBox()
	{
		Canvas->OrgX = OrgX;
		Canvas->OrgY = OrgY;
		Canvas->ClipX = ClipX;
		Canvas->ClipY = ClipY;
	}

	// Where a line of this width begins. One that is too long for the middle begins at the left.
	FLOAT Start(BYTE Justification, FLOAT Width) const
	{
		const FLOAT Free = Canvas->ClipX - Width;
		return Justification == 1 ? Max(Free, 0.f) * 0.5f : Justification == 2 ? Free : 0.f;
	}

private:
	UCanvas* Canvas;
	FLOAT OrgX, OrgY, ClipX, ClipY;
};

// The font and the sizes for the width of a character, which is asked for while a text is broken into lines.
struct FLineFont
{
	UFont*	Font;
	UFont*	ButtonFont;
	FLOAT	Scale, ButtonScale;
	UBOOL	bButtonFollows;
	UBOOL	bMarked;			// There are letters of another alphabet.
	INT		Page;				// Of the next letter, 0 for the own one.
};
FLineFont LineFont;

FLOAT LineCharacterWidth(UNICHAR Character, UBOOL bFollowed)
{
	FLOAT Width, Height;
	if (LineFont.bMarked && (Character == LETTER_Cyrillic || Character == LETTER_Western))
	{
		LineFont.Page = Character == LETTER_Cyrillic ? 1251 : 1252;
		return 0.f;
	}
	if (LineFont.ButtonFont && Character == BUTTON_FOLLOWS)
	{
		LineFont.bButtonFollows = 1;
		return 0.f;
	}
	if (LineFont.bButtonFollows)
	{
		LineFont.bButtonFollows = 0;
		LineFont.ButtonFont->GetCharSize(Character, Width, Height);
		return Width * LineFont.ButtonScale;
	}
	const INT Before = appSetLetterPage(LineFont.Page);
	LineFont.Page = 0;
	LineFont.Font->GetCharSize(Character, Width, Height);
	appSetLetterPage(Before);
	return (Width + (bFollowed ? LineFont.Font->Kerning : 0)) * LineFont.Scale;
}

} // namespace

/*-----------------------------------------------------------------------------
	Wrapped text.
-----------------------------------------------------------------------------*/

void UCanvas::WrappedPrint(ERenderStyle PrintStyle, FLOAT& XL, FLOAT& YL, UFont* PrintFont, FLOAT ScaleX, FLOAT ScaleY, UBOOL bCentered, const TCHAR* Text)
{
	guard(UCanvas::WrappedPrint);

	XL = YL = 0.f;
	if (!PrintFont)
		PrintFont = FontOf(this);
	if (ClipX < 0.f || ClipY < 0.f || !PrintFont)
		return;

	const FTextLook Look = { PrintFont, ScaleX, ScaleY, Color, 0, 0 };
	const FLOAT Gap = GapOf(this, PrintFont);
	do
	{
		// The line ends after the last word that fits. A first word that is too long is cut.
		INT Length = 0;
		FLOAT Width = 0.f, Height = 0.f;
		FLOAT End = CurX, Tallest = 0.f;
		UBOOL bHasWord = 0;
		for (INT i = 0; Text[i] && Text[i] != '\n';)
		{
			FLOAT CharWidth, CharHeight;
			const TCHAR* Letter = Text + i;
			const FLetterPage Page(Letter);
			PrintFont->GetCharSize(*Letter, CharWidth, CharHeight);
			End += (CharWidth + (Letter[1] ? Gap : 0.f)) * ScaleX;
			Tallest = Max(Tallest, (CharHeight + SpaceY) * ScaleY);
			if (End > ClipX)
				break;
			i = (INT)(Letter + 1 - Text);
			const UBOOL bWordEnds = !Text[i] || Text[i] == ' ' || Text[i] == '\n';
			if (bWordEnds || !bHasWord)
			{
				Length = i;
				Width = End;
				Height = Tallest;
				bHasWord |= bWordEnds;
			}
		}
		// Also the end of the text: the game never shows what comes after a new line character.
		if (!Length)
			break;

		const FLOAT Top = OrgY + CurY;
		if (PrintStyle != STY_None && Top + Height > 0.f && Top < Max(SizeY, Viewport ? Viewport->SizeY : 0))
			PaintLine(this, Look, bCentered ? CurX + (ClipX - Width) * 0.5f : CurX, CurY, *FString(Text).Left(Length));

		CurX = 0.f;
		CurY += Height;
		YL += Height;
		XL = Max(XL, Width);
		Text += Length;
		while (*Text == ' ')
			++Text;
	}
	while (*Text);

	unguard;
}

void VARARGS UCanvas::WrappedPrintf(UFont* PrintFont, UBOOL bCentered, const TCHAR* Format, ...)
{
	TCHAR Text[4096];
	GET_VARARGS(Text, ARRAY_COUNT(Text), Format, Format);
	FLOAT XL, YL;
	WrappedPrint(STY_Normal, XL, YL, PrintFont, 1.f, 1.f, bCentered, Text);
}

void VARARGS UCanvas::WrappedStrLenf(UFont* PrintFont, FLOAT& XL, FLOAT& YL, const TCHAR* Format, ...)
{
	TCHAR Text[4096];
	GET_VARARGS(Text, ARRAY_COUNT(Text), Format, Format);
	WrappedPrint(STY_None, XL, YL, PrintFont, 1.f, 1.f, 0, Text);
}

void UCanvas::WrapStringToArray(const TCHAR* Text, TArray<FString>* Lines, FLOAT Width, UFont* InFont, FLOAT ScaleX, TCHAR LineEnd)
{
	guard(UCanvas::WrapStringToArray);

	LineFont.Font = InFont ? InFont : FontOf(this);
	if (!Text || !Lines || !LineFont.Font)
		return;
	LineFont.Scale = LineFont.ButtonScale = ScaleX;
	LineFont.ButtonFont = appStrchr(Text, BUTTON_FOLLOWS) ? XBoxButtonFont : NULL;
	LineFont.bButtonFollows = LineFont.bMarked = LineFont.Page = 0;
	for (const TCHAR* Letter = Text; *Letter; ++Letter)
		LineFont.bMarked |= appIsMarked(Letter);
	if (LineFont.ButtonFont)
	{
		// The pictures are as high as the text.
		FLOAT Ignored, Height, ButtonHeight;
		LineFont.Font->GetCharSize('A', Ignored, Height);
		LineFont.ButtonFont->GetCharSize('A', Ignored, ButtonHeight);
		if (Height > 0.f && ButtonHeight > 0.f)
			LineFont.ButtonScale *= Height / ButtonHeight;
	}

	TArray<UNICHAR> Unicode(appStrlen(Text) + 1);
	appToUnicode(Text, &Unicode(0));
	TArray<FTextLine> Found;
	BreakIntoLines(&Unicode(0), Width, (BYTE)LineEnd, LineCharacterWidth, Found);
	for (INT i = 0; i < Found.Num(); ++i)
	{
		// A word that is longer than the line may have been cut behind a mark, which belongs to the letter after it.
		INT Start = Found(i).Start, End = Start + Found(i).Length;
		if (Start > 0 && appIsMarked(Text + Start - 1))
			--Start;
		if (End > Start && appIsMarked(Text + End - 1))
			--End;
		new(*Lines) FString(FString(Text).Mid(Start, End - Start));
	}

	unguard;
}

/*-----------------------------------------------------------------------------
	Single lines.
-----------------------------------------------------------------------------*/

void UCanvas::ClippedPrint(UFont* PrintFont, FLOAT ScaleX, FLOAT ScaleY, const TCHAR* Text)
{
	const FTextLook Look = { PrintFont ? PrintFont : FontOf(this), ScaleX, ScaleY, Color, 1, 0 };
	PaintLine(this, Look, CurX, CurY, Text);
}

void UCanvas::ClippedStrLen(UFont* PrintFont, FLOAT ScaleX, FLOAT ScaleY, FLOAT& XL, FLOAT& YL, const TCHAR* Text)
{
	XL = YL = 0.f;
	if (!PrintFont)
		PrintFont = Font;
	if (!PrintFont)
		return;

	const FLOAT Gap = GapOf(this, PrintFont);
	for (; *Text; ++Text)
	{
		const FLetterPage Page(Text);
		FLOAT Width, Height;
		PrintFont->GetCharSize(*Text, Width, Height);
		XL += (Width + (Text[1] ? Gap : 0.f)) * ScaleX;
		YL = Max(YL, Height * ScaleY);
	}
}

void VARARGS UCanvas::DrawTextJustified(BYTE Justification, FLOAT X1, FLOAT Y1, FLOAT X2, FLOAT Y2, FLOAT ScaleX, FLOAT ScaleY, const TCHAR* Format, ...)
{
	guard(UCanvas::DrawTextJustified);

	TCHAR Text[4096];
	GET_VARARGS(Text, ARRAY_COUNT(Text), Format, Format);

	FLOAT XL, YL;
	ClippedStrLen(Font, ScaleX, ScaleY, XL, YL, Text);
	const FTextBox Box(this, X1, Y1, X2, Y2);
	CurX = Box.Start(Justification, XL);
	CurY = (ClipY - YL) * 0.5f;
	ClippedPrint(Font, ScaleX, ScaleY, Text);

	unguard;
}

void UCanvas::XBoxClippedStrLen(UFont* PrintFont, FLOAT ScaleX, FLOAT ScaleY, FLOAT& XL, FLOAT& YL, const TCHAR* Text)
{
	guard(UCanvas::XBoxClippedStrLen);

	XL = YL = 0.f;
	if (!PrintFont || !XBoxButtonFont)
		return;

	FLOAT TextWidth = 0.f, TextHeight = 0.f, ButtonWidth = 0.f, ButtonHeight = 0.f, Width, Height;
	const FLOAT Gap = GapOf(this, PrintFont);
	for (; *Text; ++Text)
	{
		const FLetterPage Page(Text);
		if (*Text == BUTTON_FOLLOWS)
		{
			if (!*++Text)
				break;
			XBoxButtonFont->GetCharSize(*Text, Width, Height);
			ButtonWidth += Width;
			ButtonHeight = Max(ButtonHeight, Height);
		}
		else
		{
			PrintFont->GetCharSize(*Text, Width, Height);
			TextWidth += Width + (Text[1] ? Gap : 0.f);
			TextHeight = Max(TextHeight, Height);
		}
	}
	if (TextHeight == 0.f)
		PrintFont->GetCharSize('A', Width, TextHeight);

	// The buttons are drawn as high as the text.
	if (ButtonHeight > 0.f && TextHeight > 0.f)
		ButtonWidth *= TextHeight / ButtonHeight;
	XL = (TextWidth + ButtonWidth) * ScaleX;
	YL = TextHeight * ScaleY;

	unguard;
}

void VARARGS UCanvas::DrawXboxTextJustified(BYTE Justification, FLOAT X1, FLOAT Y1, FLOAT X2, FLOAT Y2, FLOAT ScaleX, FLOAT ScaleY, BYTE ButtonAlpha,
	const TCHAR* Format, ...)
{
	guard(UCanvas::DrawXboxTextJustified);

	TCHAR Text[4096];
	GET_VARARGS(Text, ARRAY_COUNT(Text), Format, Format);

	FLOAT XL, LineHeight;
	XBoxClippedStrLen(Font, ScaleX, ScaleY, XL, LineHeight, Text);
	const FTextBox Box(this, X1, Y1, X2, Y2);
	CurX = Box.Start(Justification, XL);

	// Text and buttons in turn. A button is placed before it is made as small as the text, so it is a bit higher.
	const FLOAT Middle = ClipY * 0.5f;
	const BYTE TextAlpha = Color.A;
	const TCHAR* Part = Text;
	while (TCHAR* Mark = appStrchr(Part, BUTTON_FOLLOWS))
	{
		FLOAT YL;
		*Mark = 0;
		ClippedStrLen(Font, ScaleX, ScaleY, XL, YL, Part);
		CurY = Max(0.f, Middle - YL * 0.5f);
		ClippedPrint(Font, ScaleX, ScaleY, Part);
		CurX += XL;

		const TCHAR Button[2] = { Mark[1], 0 };
		Part = Mark + 1;
		if (!*Button)
			break;
		++Part;
		ClippedStrLen(XBoxButtonFont, ScaleX, ScaleY, XL, YL, Button);
		if (YL <= 0.f)
			continue;
		CurY = Max(0.f, Middle - YL * 0.5f);
		const FLOAT Fitting = LineHeight / YL;
		Color.A = ButtonAlpha * ForcedAlpha;
		ClippedPrint(XBoxButtonFont, ScaleX * Fitting, ScaleY * Fitting, Button);
		Color.A = TextAlpha;
		CurX += XL * Fitting;
	}
	CurY = Max(0.f, Middle - LineHeight * 0.5f);
	ClippedPrint(Font, ScaleX, ScaleY, Part);

	unguard;
}

/*-----------------------------------------------------------------------------
	Script functions.
-----------------------------------------------------------------------------*/

namespace Natives
{

static void StrLen(UCanvas* Canvas, FString Text, FLOAT& XL, FLOAT& YL)
{
	const FLOAT X = Canvas->CurX, Y = Canvas->CurY;
	Canvas->CurX = Canvas->CurY = 0.f;
	Canvas->WrappedPrint(STY_None, XL, YL, Canvas->Font, 1.f, 1.f, 0, *Text);
	Canvas->CurX = X;
	Canvas->CurY = Y;
}

static void TextSize(UCanvas* Canvas, FString Text, FLOAT& XL, FLOAT& YL, Script::Optional<FLOAT> ScaleX, Script::Optional<FLOAT> ScaleY)
{
	Canvas->ClippedStrLen(FontOf(Canvas), ScaleX.Or(1.f), ScaleY.Or(1.f), XL, YL, *Text);
}

static void DrawText(UCanvas* Canvas, FString Text, Script::Optional<UBOOL> bNewLine, Script::Optional<FLOAT> ScaleX, Script::Optional<FLOAT> ScaleY)
{
	if (Canvas->Style == STY_None)
		return;
	FLOAT XL, YL;
	Canvas->WrappedPrint((ERenderStyle)Canvas->Style, XL, YL, FontOf(Canvas), ScaleX.Or(1.f), ScaleY.Or(1.f), Canvas->bCenter, *Text);
	Canvas->CurX += XL;
	Canvas->CurYL = Max(Canvas->CurYL, YL);
	if (bNewLine.Or(1))
	{
		Canvas->CurX = 0.f;
		Canvas->CurY += Canvas->CurYL;
		Canvas->CurYL = 0.f;
	}
}

static void DrawTextClipped(UCanvas* Canvas, FString Text, UBOOL bHotKeys, Script::Optional<FLOAT> ScaleX, Script::Optional<FLOAT> ScaleY, FFrame& Stack)
{
	if (!Canvas->Font)
	{
		Stack.Logf(TEXT("DrawTextClipped: No font"));
		return;
	}
	const FTextLook Look = { Canvas->Font, ScaleX.Or(1.f), ScaleY.Or(1.f), Canvas->Color, 1, bHotKeys };
	PaintLine(Canvas, Look, Canvas->CurX, Canvas->CurY, *Text);
}

static void DrawTextJustified(UCanvas* Canvas, FString Text, BYTE Justification, FLOAT X1, FLOAT Y1, FLOAT X2, FLOAT Y2)
{
	Canvas->DrawTextJustified(Justification, X1, Y1, X2, Y2, 1.f, 1.f, TEXT("%s"), *Text);
}

static void WrapStringToArray(UCanvas* Canvas, FString Text, TArray<FString>& Lines, FLOAT Width, Script::Optional<FLOAT> ScaleX, Script::Optional<FString> LineEnd)
{
	Canvas->WrapStringToArray(*Text, &Lines, Width, Canvas->Font, ScaleX.Or(1.f), LineEnd.Given ? **LineEnd.Value : '|');
}

// A word after a '%' is written in the other font, that of the buttons. With a width the text is wrapped between words.
static void DrawTextDualFont(UCanvas* Canvas, FString Text, UFont* ButtonFont, Script::Optional<FLOAT> OptionalScaleX, Script::Optional<FLOAT> OptionalScaleY,
	FLOAT Width, FString LineEnds)
{
	UFont* const TextFont = FontOf(Canvas);
	if (Canvas->Style == STY_None || !TextFont)
		return;
	if (!ButtonFont)
		ButtonFont = TextFont;

	const FLOAT ScaleX = OptionalScaleX.Or(1.f), ScaleY = OptionalScaleY.Or(1.f);
	FLOAT Ignored, LineHeight;
	TextFont->GetCharSize('A', Ignored, LineHeight);
	// A button may be half as high again as the text.
	const auto FittingScale = [&](FLOAT Height) { return Height > LineHeight * 1.5f ? LineHeight * 1.5f / Height : 1.f; };
	const TCHAR LineEnd = **LineEnds ? **LineEnds : '\n';
	const auto EndsLine = [&](TCHAR Character) { return Character == '\n' || Character == LineEnd; };
	const FLOAT Left = Canvas->CurX, Right = Left + Width;

	// Single lines are in the middle with the width they have on a gamepad. Keys are wider, so these start further left.
	if (Width <= 0.f)
	{
		FLOAT Extra = 0.f;
		UBOOL bButton = 0, bWordStarts = 1;
		for (const TCHAR* C = *Text; *C; ++C)
		{
			if (bWordStarts && *C == '%')
				bButton = 1;
			else if (*C == ' ')
				bButton = 0;
			else if (bButton)
			{
				FLOAT CharWidth, CharHeight;
				ButtonFont->GetCharSize(*C, CharWidth, CharHeight);
				Extra += FButtonGlyph::Overhang(ButtonFont, *C) * ScaleX * FittingScale(CharHeight * ScaleY);
			}
			bWordStarts = *C == ' ';
		}
		Canvas->CurX -= Clamp(Extra * 0.5f, 0.f, Max(Canvas->CurX, 0.f));
	}

	for (const TCHAR* C = *Text; *C;)
	{
		if (EndsLine(*C))
		{
			Canvas->CurX = Left;
			Canvas->CurY += LineHeight;
			++C;
			continue;
		}

		const UBOOL bButton = *C == '%';
		if (bButton)
			++C;
		UFont* const Font = bButton ? ButtonFont : TextFont;
		// The kerning of the button font looks bad here.
		const FLOAT Gap = Canvas->SpaceX + (bButton ? 0 : TextFont->Kerning);
		FString Word;
		FLOAT WordWidth = 0.f, WordHeight = 0.f, CharWidth, CharHeight;
		for (; *C && *C != ' ' && !EndsLine(*C); ++C)
		{
			if (appIsMarked(C))
				Word += *C;
			const FLetterPage Page(C);
			Font->GetCharSize(*C, CharWidth, CharHeight);
			WordWidth += (CharWidth + Gap) * ScaleX;
			WordHeight = Max(WordHeight, CharHeight * ScaleY);
			Word += *C;
		}
		const UBOOL bNextLine = Width > 0.f && Canvas->CurX + WordWidth > Right;

		// The spaces after it, as far as they fit.
		for (; !bButton && *C == ' '; ++C)
		{
			TextFont->GetCharSize(' ', CharWidth, CharHeight);
			const FLOAT SpaceWidth = (CharWidth + Gap) * ScaleX;
			if (Width <= 0.f || bNextLine || Canvas->CurX + WordWidth + SpaceWidth <= Right)
			{
				Word += ' ';
				WordWidth += SpaceWidth;
			}
		}

		if (bNextLine)
		{
			Canvas->CurX = Left;
			Canvas->CurY += LineHeight;
		}
		const FLOAT Fitting = bButton ? FittingScale(WordHeight) : 1.f;
		const FLOAT Up = Fitting < 1.f ? (WordHeight * Fitting - LineHeight) * 0.5f : 0.f;
		const FTextLook Look = { Font, ScaleX * Fitting, ScaleY * Fitting, Canvas->Color, 0, 0 };
		PaintLine(Canvas, Look, Canvas->CurX, Canvas->CurY - Up, *Word);
		Canvas->CurX += WordWidth * Fitting;
	}
	Canvas->CurYL = Max(Canvas->CurYL, LineHeight);
}

} // namespace Natives

SCRIPT_CODE(UCanvas, StrLen)
SCRIPT_CODE(UCanvas, TextSize)
SCRIPT_CODE(UCanvas, DrawText)
SCRIPT_CODE(UCanvas, DrawTextClipped)
SCRIPT_CODE(UCanvas, DrawTextJustified)
SCRIPT_CODE(UCanvas, DrawTextDualFont)
SCRIPT_CODE(UCanvas, WrapStringToArray)

IMPLEMENT_FUNCTION(UCanvas, 464, execStrLen);
IMPLEMENT_FUNCTION(UCanvas, 465, execDrawText);
IMPLEMENT_FUNCTION(UCanvas, 469, execDrawTextClipped);
IMPLEMENT_FUNCTION(UCanvas, 470, execTextSize);
IMPLEMENT_FUNCTION(UCanvas, INDEX_NONE, execDrawTextJustified);
IMPLEMENT_FUNCTION(UCanvas, INDEX_NONE, execDrawTextDualFont);
IMPLEMENT_FUNCTION(UCanvas, INDEX_NONE, execWrapStringToArray);
