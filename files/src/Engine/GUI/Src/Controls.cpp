// UScriptGUI.cpp of OpenUT2k4 by GloriousEggroll and contributors (https://github.com/GloriousEggroll/OpenUT2k4, MIT
// License) was used as closest reference implementation.

// The simple components: pictures, labels, buttons, boxes for text, scroll bars, and labels with a component beside them.
#include "Drawing.h"

IMPLEMENT_CLASS(UGUIImage);
IMPLEMENT_CLASS(UGUILabel);
IMPLEMENT_CLASS(UGUIButton);
IMPLEMENT_CLASS(UGUICheckBoxButton);
IMPLEMENT_CLASS(UGUIEditBox);
IMPLEMENT_CLASS(UGUIScrollBarBase);
IMPLEMENT_CLASS(UGUIVertScrollZone);
IMPLEMENT_CLASS(UGUIVertScrollButton);
IMPLEMENT_CLASS(UGUIVertGripButton);
IMPLEMENT_CLASS(UGUIVertScrollBar);
IMPLEMENT_CLASS(UGUIMenuOption);

/*-----------------------------------------------------------------------------
	Pictures.
-----------------------------------------------------------------------------*/

void UGUIImage::Layout(UCanvas* Canvas)
{
	Super::Layout(Canvas);
	// A movie that was not to be seen for a frame starts again.
	bReset = bReset || bSkippedDraw;
	bSkippedDraw = 1;
}

void UGUIImage::Paint(UCanvas* Canvas)
{
	guard(UGUIImage::Paint);
	if (!bVisible || !IsUsable())
		return;
	Super::Paint(Canvas);
	if (!Image)
		return;

	if (bReset && Image->GetClass() == UMovieMaterial::StaticClass())
		((UMovieMaterial*)Image)->bReset = 1;
	bSkippedDraw = bReset = 0;

	FArea Place = Area();
	if (Style)
	{
		Style->PaintImage(Canvas, MenuState, Place, Image, OwnColor());
		return;
	}
	Canvas->Style = ImageRenderStyle;
	Canvas->Color = ComponentColor;

	// The part of the picture to be shown. What is not set, is from the corner as far as the component reaches.
	const FLOAT PartX = U == -1 ? 0 : U, PartY = V == -1 ? 0 : V;
	const FLOAT PartW = UL == -1 ? Min<FLOAT>(Place.W, Image->MaterialUSize()) : UL;
	const FLOAT PartH = VL == -1 ? Min<FLOAT>(Place.H, Image->MaterialVSize()) : VL;
	const UBOOL bCenter = ImageAlign == IMGA_Center;

	if (ImageStyle == ISTY_Normal || ImageStyle == ISTY_Stretched)
	{
		if (bCenter)
		{
			Place.X -= PartW / 2;
			Place.Y -= PartH / 2;
		}
		else if (ImageAlign == IMGA_BottomRight)
		{
			Place.X = Place.Right() - PartW;
			Place.Y = Place.Bottom() - PartH;
		}
		if (ImageStyle == ISTY_Normal)
			Canvas->DrawTile(Image, Place.X, Place.Y, PartW, PartH, PartX, PartY, PartW, PartH, 0, Canvas->Color.Plane());
		else
			Canvas->DrawTileStretchedUV(Image, Place.X, Place.Y, Place.W, Place.H, PartX, PartY, PartW, PartH);
	}
	else if (ImageStyle == ISTY_Scaled)
	{
		if (bCenter)
		{
			Place.X -= Place.W / 2;
			Place.Y -= Place.H / 2;
		}
		if (U < 0 && V < 0 && UL < 0 && VL < 0)
			Canvas->DrawTileScaleBound(Image, Place.X, Place.Y, Place.W, Place.H);
		else
			Canvas->DrawTile(Image, Place.X, Place.Y, Place.W, Place.H, PartX, PartY, PartW, PartH, 0, Canvas->Color.Plane());
	}
	else if (ImageStyle == ISTY_Bound)
		Canvas->DrawTileBound(Image, Place.X, Place.Y, Place.W, Place.H);
	else if (ImageStyle == ISTY_Justified)
		Canvas->DrawTileJustified(Image, Place.X, Place.Y, Place.W, Place.H, ImageAlign);
	unguardobj;
}

/*-----------------------------------------------------------------------------
	Labels.
-----------------------------------------------------------------------------*/

UFont* UGUILabel::LabelFont()
{
	if (UFont* Font = StyleFont())
		return Font;
	if (!ActualTextFont)
		ActualTextFont = Controller->GetMenuFont(TextFont);
	return ActualTextFont ? ActualTextFont->GetFont(Controller->ResX) : NULL;
}

void UGUILabel::Break(UCanvas* Canvas, UFont* Font, FLOAT Width, TCHAR LineEnd)
{
	CaptionLines.Empty();
	if (Caption.Len() == 0)
		return;
	if (bMultiLine)
		Canvas->WrapStringToArray(*Caption, &CaptionLines, Width, Font, ScaleX, LineEnd);
	else
		new(CaptionLines) FString(Caption);
}

// A limit of -1 is none. Limits that contradict each other are none either.
static FLOAT KeepWithin(FLOAT Size, FLOAT Smallest, FLOAT Largest)
{
	const UBOOL bSmallest = Smallest != -1.f, bLargest = Largest != -1.f;
	if (bSmallest && bLargest && Largest <= Smallest)
		return Size;
	if (bSmallest && Size < Smallest)
		return Smallest;
	return bLargest && Size > Largest ? Largest : Size;
}

void UGUILabel::Layout(UCanvas* Canvas)
{
	guard(UGUILabel::Layout);
	if (!IsUsable())
		return;
	Super::Layout(Canvas);
	UFont* Font = LabelFont();
	if (!Font)
		return;
	Canvas->Font = Font;

	const FLOAT WidthBefore = ActualWidth(), HeightBefore = ActualHeight();
	if (!bAutoSizeHorz && !bAutoSizeVert)
	{
		Break(Canvas, Font, Interior().W, '|');
	}
	else
	{
		FLOAT TextWidth = 0.f, LineHeight = 0.f;
		Canvas->XBoxClippedStrLen(Font, ScaleX, ScaleY, TextWidth, LineHeight, *Caption);
		const UBOOL bBorder = Style && Style->Fonts[MenuState];
		FLOAT Width = TextWidth + (bBorder ? Style->BorderOffsets[0] + Style->BorderOffsets[2] : 0);
		FLOAT Height = LineHeight + (bBorder ? Style->BorderOffsets[1] + Style->BorderOffsets[3] : 0);

		if (bAutoSizeHorz)
		{
			Width += ActualWidth(AutoSizePadding[0]) + ActualWidth(AutoSizePadding[2]);
			Width = KeepWithin(Width, AutoHorzRange.Min == -1.f ? -1.f : ActualWidth(AutoHorzRange.Min),
				AutoHorzRange.Max == -1.f ? -1.f : ActualWidth(AutoHorzRange.Max));
			// The menus are written for labels that only get wider if no character ends a line.
			Break(Canvas, Font, Width, TCHAR(1));
		}
		else
		{
			Break(Canvas, Font, Interior().W, '|');
			Height += LineHeight * Max(CaptionLines.Num() - 1, 0);
		}
		if (bAutoSizeVert)
		{
			Height += ActualHeight(AutoSizePadding[1]) + ActualHeight(AutoSizePadding[3]);
			Height = KeepWithin(Height, AutoVertRange.Min == -1.f ? -1.f : ActualHeight(AutoVertRange.Min),
				AutoVertRange.Max == -1.f ? -1.f : ActualHeight(AutoVertRange.Max));
		}

		if (!bAutoSizeHorz)
			Width = WinWidth;
		if (!bAutoSizeVert)
			Height = WinHeight;
		WinWidth = ScalingType == SCALE_All || ScalingType == SCALE_X ? RelativeWidth(Width) : ActualWidth(Width);
		WinHeight = ScalingType == SCALE_All || ScalingType == SCALE_Y ? RelativeHeight(Height) : ActualHeight(Height);
	}

	const FLOAT Tolerance = 0.00001f;
	if (Abs(ActualWidth() - WidthBefore) >= Tolerance || Abs(ActualHeight() - HeightBefore) >= Tolerance)
	{
		UpdateBounds();
		eventlayoutChanged(Canvas);
	}
	unguardobj;
}

void UGUILabel::Paint(UCanvas* Canvas)
{
	guard(UGUILabel::Paint);
	if (!bVisible || !IsUsable())
		return;
	Super::Paint(Canvas);
	const FArea Box = Frame();
	if (IsClippedAway(Canvas, Box))
		return;

	const FColor* Own = OwnColor();
	if (!bTransparent)
	{
		if (Style)
			Style->PaintBox(Canvas, MenuState, Box, Own);
		else
			Canvas->DrawTile(Controller->DefaultPens[0], Box.X, Box.Y, Box.W, Box.H, 0, 0, 32, 32, 0, BackColor.Plane());
	}
	UFont* Font = LabelFont();
	if (!Font)
		return;

	Canvas->Font = Font;
	Canvas->Color = Style && !Own ? Style->FontColors[MenuState] : ComponentColor;
	Canvas->Style = Style ? Style->RStyles[MenuState] : TextStyle;

	FLOAT Unused, LineHeight;
	Canvas->ClippedStrLen(Font, ScaleX, ScaleY, Unused, LineHeight, TALL_TEXT);
	const FArea Inside = Interior();
	FLOAT Y = Inside.Y;
	for (INT Line = 0; Line < CaptionLines.Num(); ++Line)
	{
		// The first line is always shown, others only if they fit in.
		if (Line > 0 && appFloor(Y + LineHeight) > appRound(ClientBounds[3]))
			break;
		Canvas->DrawXboxTextJustified(TextAlign, Inside.X, Y, Inside.Right(), Y + LineHeight, ScaleX, ScaleY,
			Own ? ComponentColor.A : 255, TEXT("%s"), *CaptionLines(Line));
		Y += LineHeight;
	}
	unguardobj;
}

/*-----------------------------------------------------------------------------
	Buttons.
-----------------------------------------------------------------------------*/

void UGUIButton::Paint(UCanvas* Canvas)
{
	guard(UGUIButton::Paint);
	if (!bVisible || !Style || !IsUsable())
		return;
	Super::Paint(Canvas);
	Style->PaintBoxFading(Canvas, MenuState, Frame(), this, TRANS_Box, OwnColor());
	if (Caption.Len() > 0)
		Style->PaintText(Canvas, MenuState, Interior(), TXTA_Center, *Caption, OwnColor());
	if (Graphic)
		PaintGraphic(Canvas, bClientBound ? Interior() : Area());
	unguardobj;
}

void UGUIButton::PaintGraphic(UCanvas* Canvas, const FArea& Place)
{
	guard(UGUIButton::PaintGraphic);
	Canvas->Color = ComponentColor;
	switch (Position)
	{
	case ICP_Stretched:
		Canvas->DrawTileStretched(Graphic, Place.X, Place.Y, Place.W, Place.H);
		break;
	case ICP_Scaled:
		Canvas->DrawTileScaleBound(Graphic, Place.X, Place.Y, Place.W, Place.H);
		break;
	case ICP_Bound:
		Canvas->DrawTileBound(Graphic, Place.X, Place.Y, Place.W, Place.H);
		break;
	case ICP_Aligned:
	{
		// Shows the middle of a picture that is larger than the button.
		const FLOAT Width = Graphic->MaterialUSize(), Height = Graphic->MaterialVSize();
		const FLOAT ShownW = Min(Place.W, Width), ShownH = Min(Place.H, Height);
		FLOAT X = Place.X, Y = Place.Y;
		if (Alignment == ICA_Center)
		{
			X += (Place.W - ShownW) / 2;
			Y += (Place.H - ShownH) / 2;
		}
		if (Alignment == ICA_UpperRight || Alignment == ICA_LowerRight)
			X = Place.Right() - Width;
		if (Alignment == ICA_LowerLeft || Alignment == ICA_LowerRight)
			Y = Place.Bottom() - Height;
		Canvas->DrawTile(Graphic, X, Y, ShownW, ShownH, (Width - ShownW) / 2, (Height - ShownH) / 2, ShownW, ShownH, 0, Canvas->Color.Plane());
		break;
	}
	default:
		Style->PaintImage(Canvas, MenuState, Place, Graphic, OwnColor());
		break;
	}
	unguardobj;
}

// The picture is the box with the tick in it: from the middle on, more and more of it appears. The empty box is drawn in the
// same way as the picture, or its lines would jump when the tick is there.
void UGUICheckBoxButton::Paint(UCanvas* Canvas)
{
	guard(UGUICheckBoxButton::Paint);
	if (!bVisible || !Style || !IsUsable())
		return;
	UMaterial* const Tick = Graphic;
	BYTE& BoxStyle = Style->ImgStyle[Min<INT>(MenuState, MSAT_Disabled)];
	const BYTE OwnBoxStyle = BoxStyle;
	if (Tick && Position == ICP_Scaled && BoxStyle == ISTY_Stretched)
		BoxStyle = ISTY_Scaled;
	Graphic = NULL;
	Super::Paint(Canvas);
	Graphic = Tick;
	BoxStyle = OwnBoxStyle;

	const FLOAT Share = Transition(this, TRANS_Tick, bChecked, TickSeconds);
	if (!Tick || Share <= 0.f)
		return;
	const FArea Place = bClientBound ? Interior() : Area();
	if (Share >= 1.f || Position != ICP_Scaled)
	{
		FFade Fade(Canvas, Share);
		PaintGraphic(Canvas, Place);
		return;
	}
	const FLOAT Shown = 0.2f + 0.8f * Share, Edge = (1.f - Shown) / 2;
	const FLOAT Width = Tick->MaterialUSize(), Height = Tick->MaterialVSize();
	Canvas->Color = ComponentColor;
	FFade Fade(Canvas, Share);
	Canvas->DrawTile(Tick, Place.X + Place.W * Edge, Place.Y + Place.H * Edge, Place.W * Shown, Place.H * Shown,
		Width * Edge, Height * Edge, Width * Shown, Height * Shown, 0, Canvas->Color.Plane());
	unguardobj;
}

/*-----------------------------------------------------------------------------
	Boxes for text.
-----------------------------------------------------------------------------*/

void UGUIEditBox::Paint(UCanvas* Canvas)
{
	guard(UGUIEditBox::Paint);
	if (!bVisible || !Style || !IsUsable())
		return;
	Super::Paint(Canvas);

	FString Text = TextStr;
	for (INT Index = 0; bMaskText && Index < Text.Len(); ++Index)
		Text[Index] = '#';
	const FArea Inside = Interior();
	Canvas->Color = Style->FontColors[MenuState];

	// Scroll the text so that the caret can be seen.
	FLOAT Width = 0.f, Height = 0.f;
	if (Text.Len() != LastLength || CaretPos != LastCaret)
	{
		if (CaretPos <= FirstVis)
			FirstVis = Max(0, CaretPos - 1);
		else
		{
			for (;; ++FirstVis)
			{
				Style->Measure(Canvas, MenuState, *Text.Mid(FirstVis, CaretPos - FirstVis), Width, Height);
				if (Width <= Inside.W || FirstVis >= Text.Len())
					break;
			}
		}
	}
	LastLength = Text.Len();
	if (bReadOnly)
		FirstVis = 0;
	const FString Shown = Text.Mid(FirstVis, Text.Len() - FirstVis);

	if (!bReadOnly && bHasFocus && Canvas->Font)
	{
		if (FirstVis == CaretPos || Shown.Len() == 0)
		{
			Canvas->ClippedStrLen(Canvas->Font, 1, 1, Width, Height, TALL_TEXT);
			Width = 0.f;
			bAllSelected = 0;
		}
		else
			Canvas->ClippedStrLen(Canvas->Font, 1, 1, Width, Height, *Shown.Mid(0, CaretPos - FirstVis));

		// Either the caret behind the text or a box over all of it.
		const FLOAT Y = ActualTop() + ActualHeight() / 2 - Height / 2;
		Canvas->Style = STY_Alpha;
		Canvas->Color = FColor(255, 255, 255, bAllSelected ? 0.5f * Controller->CursorFade : Controller->CursorFade);
		Canvas->DrawTile(Controller->DefaultPens[0], bAllSelected ? Inside.X : Inside.X + Width, Y, bAllSelected ? Width : 3.f, Height,
			0, 0, 3, 1, 0, Canvas->Color.Plane());
	}

	const FLOAT ClipX = Canvas->ClipX, ClipY = Canvas->ClipY;
	Canvas->CurX = Inside.X;
	Canvas->CurY = Bounds[1];
	Canvas->ClipX = Inside.Right();
	Canvas->ClipY = Bounds[3];
	Style->PaintText(Canvas, MenuState, Inside, TXTA_Left, *Shown);
	Canvas->ClipX = ClipX;
	Canvas->ClipY = ClipY;
	unguardobj;
}

/*-----------------------------------------------------------------------------
	Scroll bars.
-----------------------------------------------------------------------------*/

void UGUIVertScrollZone::Paint(UCanvas* Canvas)
{
	if (!bVisible || !Style || !IsUsable() || ActualWidth() <= 1 || ActualHeight() <= 1)
		return;
	Super::Paint(Canvas);
	Style->PaintBox(Canvas, MenuState, Frame());
}

void UGUIVertScrollBar::LayoutControls(UCanvas* Canvas)
{
	guard(UGUIVertScrollBar::LayoutControls);
	if (!bVisible || !MyList || MyList->Elements.Num() == 0)
		return;

	// The buttons are squares, unless a picture is higher. The lower button is at least as high as the upper one.
	const FArea Place = Area();
	FLOAT ButtonHeight = Place.W;
	auto PlaceButton = [&](UGUIVertScrollButton* Button, UBOOL bAtBottom)
	{
		if (!Button)
			return;
		if (UMaterial* Picture = Button->Graphic)
			ButtonHeight = Max(ButtonHeight, (FLOAT)Picture->MaterialVSize());
		Button->SetDims(Place.W, ButtonHeight, Place.X, bAtBottom ? Place.Bottom() - ButtonHeight : Place.Y);
	};
	PlaceButton(MyUpButton, 0);
	PlaceButton(MyDownButton, 1);

	FLOAT ZoneTop = 0.f, ZoneHeight = 0.f;
	if (MyScrollZone)
	{
		MyScrollZone->SetDims(Place.W, Place.H - 2 * ButtonHeight, Place.X, Place.Y + ButtonHeight);
		ZoneTop = MyScrollZone->ActualTop();
		ZoneHeight = MyScrollZone->ActualHeight();
	}
	for (INT Index = 0; Index < Controls.Num(); ++Index)
		if (Controls(Index) != MyGripButton)
			PrepareControl(Canvas, Controls(Index));

	const FLOAT ShownShare = (FLOAT)MyList->ItemsPerPage / MyList->Elements.Num();
	GripHeight = Max(6.f, ZoneHeight * ShownShare);
	if (MyGripButton)
	{
		MyGripButton->SetDims(Place.W, GripHeight, Place.X, ZoneTop + (ZoneHeight - GripHeight) * GripTop);
		PrepareControl(Canvas, MyGripButton);
	}
	unguardobj;
}

/*-----------------------------------------------------------------------------
	A label with a component. "Flipped" is with the component first.
-----------------------------------------------------------------------------*/

static FLOAT Justify(BYTE Justification, FLOAT From, FLOAT To, FLOAT Size)
{
	if (Justification == TXTA_Left)
		return From;
	if (Justification == TXTA_Right)
		return To - Size;
	return From + (To - From) / 2 - Size / 2;
}

void UGUIMenuOption::PlaceBelow(const FArea& Place)
{
	MyLabel->WinLeft = MyComponent->WinLeft = Place.X;
	MyLabel->WinHeight = CaptionWidth <= 1.f ? Max(Place.H * CaptionWidth, 0.f) : CaptionWidth;
	if (!MyLabel->bAutoSizeHorz)
		MyLabel->WinWidth = Place.W;

	if (ComponentWidth == -1.f)
		MyComponent->WinHeight = Max(Place.H - MyLabel->ActualHeight(), 0.f);
	else if (bSquare && (ComponentWidth < 0.f || ComponentWidth > 1.f))
		MyComponent->WinHeight = Max(ComponentWidth, 0.f);
	else if (bSquare || ComponentWidth > 0.f)
		MyComponent->WinHeight = Max(Place.H * ComponentWidth, 0.f);
	MyComponent->WinWidth = bSquare ? MyComponent->WinHeight : Max(Place.W, 0.f);

	// The first of the two leaves room for the second, which then gets the rest.
	UGUIComponent* First = bFlipped ? MyComponent : MyLabel;
	UGUIComponent* Second = bFlipped ? MyLabel : MyComponent;
	const BYTE FirstAlign = bFlipped ? ComponentJustification : VertLabelJustification;
	const BYTE SecondAlign = bFlipped ? VertLabelJustification : ComponentJustification;
	First->WinTop = Justify(FirstAlign, Place.Y, Place.Bottom() - Second->WinHeight, First->WinHeight);
	Second->WinTop = Justify(SecondAlign, First->WinTop + First->WinHeight, Place.Bottom(), Second->WinHeight);
	if (SecondAlign != TXTA_Right)
		Second->WinTop = Max(Second->WinTop, 0.f);
}

void UGUIMenuOption::PlaceBeside(const FArea& Place)
{
	// In the row of a list, a square keeps clear of the border around the row.
	const FScriptedRow* const Row = bSquare ? FScriptedRow::Current : NULL;
	const FLOAT Square = Row ? Clamp(Row->Place.H - 2 * RowBorder, 0.f, Max(Place.H, 0.f)) : Max(Place.H, 0.f);
	MyLabel->WinTop = MyComponent->WinTop = Place.Y;
	MyLabel->WinHeight = MyComponent->WinHeight = Place.H;
	MyLabel->WinWidth = CaptionWidth <= 1.f ? Max(Place.W * CaptionWidth, 0.f) : CaptionWidth;

	FLOAT Width = 0.f;
	if (ComponentWidth == -1.f)
		Width = Max(Place.W - MyLabel->ActualWidth(), 0.f);
	else if (ComponentWidth > 0.f)
		Width = Max(Place.W * ComponentWidth, 0.f);
	MyComponent->WinWidth = bSquare ? Square : Width;
	if (Row)
	{
		MyComponent->WinHeight = Square;
		MyComponent->WinTop = Row->Place.Y + (Row->Place.H - Square) / 2;
	}

	if (bFlipped)
	{
		MyLabel->WinLeft = Max(bSquare ? Place.X + Width : Place.Right() - MyLabel->WinWidth, 0.f);
		MyComponent->WinLeft = Justify(ComponentJustification, Place.X, MyLabel->WinLeft, MyComponent->WinWidth);
	}
	else
	{
		const FLOAT LabelRight = Place.X + MyLabel->WinWidth;
		MyLabel->WinLeft = Place.X;
		MyComponent->WinLeft = Justify(ComponentJustification, LabelRight, Place.Right(), MyComponent->WinWidth);
		if (ComponentJustification == TXTA_Center)
			MyComponent->WinLeft = Max(MyComponent->WinLeft, LabelRight);
	}
}

void UGUIMenuOption::LayoutControls(UCanvas* Canvas)
{
	guard(UGUIMenuOption::LayoutControls);
	if (!MyLabel || !MyComponent)
		return;
	for (INT Index = 0; Index < Controls.Num(); ++Index)
		if (Controls(Index) != MyLabel && Controls(Index) != MyComponent)
			PrepareControl(Canvas, Controls(Index));

	if (bVerticalLayout)
		PlaceBelow(Area());
	else
		PlaceBeside(Area());
	PrepareControl(Canvas, MyLabel);
	PrepareControl(Canvas, MyComponent);
	unguardobj;
}

// Does not look at bVisible: the menus hide the label and the component themselves.
void UGUIMenuOption::Paint(UCanvas* Canvas)
{
	UGUIComponent::Paint(Canvas);
	if (Style)
		Style->PaintBox(Canvas, MenuState, Frame(), OwnColor());
	PaintControls(Canvas);
}

// For scripts that draw the component as a part of something else.
void UGUIMenuOption::PreDraw(UCanvas* Canvas)
{
	if (!IsUsable())
		return;
	FKeepCanvas Keep(this, Canvas);
	Layout(Canvas);
	UpdateBounds();
}
void UGUIMenuOption::Draw(UCanvas* Canvas)
{
	if (!bVisible || !IsUsable())
		return;
	FKeepCanvas Keep(this, Canvas);
	Paint(Canvas);
}
SCRIPT_BODY(UGUIMenuOption, PreDraw)
SCRIPT_BODY(UGUIMenuOption, Draw)
