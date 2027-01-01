// UScriptGUI.cpp of OpenUT2k4 by GloriousEggroll and contributors (https://github.com/GloriousEggroll/OpenUT2k4, MIT
// License) was used as closest reference implementation.

// Lists of all kinds and the boxes that hold a list with its scroll bar.
#include "Drawing.h"

IMPLEMENT_CLASS(UGUIListBoxBase);
IMPLEMENT_CLASS(UGUIListBox);
IMPLEMENT_CLASS(UGUIMultiColumnListBox);
IMPLEMENT_CLASS(UGUIScrollTextBox);
IMPLEMENT_CLASS(UGUIListBase);
IMPLEMENT_CLASS(UGUIVertList);
IMPLEMENT_CLASS(UGUIHorzList);
IMPLEMENT_CLASS(UGUIMultiColumnList);
IMPLEMENT_CLASS(UGUIMultiColumnListHeader);
IMPLEMENT_CLASS(UGUIScrollText);

/*-----------------------------------------------------------------------------
	Boxes.
-----------------------------------------------------------------------------*/

static void Show(UGUIComponent* Component, UBOOL bShow)
{
	if (Component->bVisible != bShow)
		Component->eventSetVisibility(bShow);
}

void UGUIListBoxBase::ShowParts(INT Count)
{
	if (!bVisible)
		return;
	if (!bVisibleWhenEmpty)
		Show(MyList, Count > 0);
	if (MyScrollBar)
		Show(MyScrollBar, !bHideScrollBar && !MyList->bShowAllItems && MyList->ItemsPerPage > 0 && Count > MyList->ItemsPerPage);
}

FLOAT UGUIListBoxBase::HeightOfAll(INT Count) const
{
	return MyList->ItemHeight * Count + MyList->interItemGutter * Max(Count - 1, 0);
}

void UGUIListBoxBase::LayoutControls(UCanvas* Canvas)
{
	guard(UGUIListBoxBase::LayoutControls);
	if (!MyList)
		return;
	const INT Count = MyList->eventItemCount();
	ShowParts(Count);

	FArea Place = Area();
	if (MyList->bShowAllItems)
	{
		Place.H = Max(Place.H, HeightOfAll(Count));
		WinHeight = RelativeHeight(Place.H);
	}
	const FLOAT BarWidth = MyScrollBar ? MyScrollBar->ActualWidth() : 0.f;
	MyList->SetDims(Max(Place.W - (MyScrollBar && MyScrollBar->bVisible ? BarWidth : 0.f), 2.f), Place.H, Place.X, Place.Y);
	if (MyScrollBar)
		MyScrollBar->SetDims(BarWidth, Place.H, Place.X + MyList->ActualWidth(), Place.Y);
	Super::LayoutControls(Canvas);
	unguardobj;
}

void UGUIMultiColumnListBox::LayoutControls(UCanvas* Canvas)
{
	guard(UGUIMultiColumnListBox::LayoutControls);
	if (!MyScrollBar || !Header || !MyList)
		return;
	const INT Count = MyList->eventItemCount();
	ShowParts(Count);
	for (INT Index = 0; Index < Controls.Num(); ++Index)
	{
		UGUIComponent* Control = Controls(Index);
		if (Control != MyList && Control != MyScrollBar && Control != Header)
			PrepareControl(Canvas, Control);
	}

	FArea Place = Area();
	FLOAT HeaderHeight = Header->ActualHeight();
	Show(Header, Place.H > HeaderHeight);
	Header->SetDims(Place.W, HeaderHeight, Place.X, Place.Y);
	PrepareControl(Canvas, Header);
	if (!Header->bVisible)
		HeaderHeight = 0.f;

	if (MyList->bShowAllItems)
	{
		Place.H = Max(Place.H, HeightOfAll(Count) + HeaderHeight);
		WinHeight = RelativeHeight(Place.H);
	}
	const FLOAT BarWidth = MyScrollBar->bVisible ? HeaderHeight * 0.75f : 0.f;
	MyList->SetDims(Place.W - BarWidth, Place.H - HeaderHeight, Place.X, Place.Y + HeaderHeight);
	PrepareControl(Canvas, MyList);
	MyScrollBar->SetDims(BarWidth, Place.H - HeaderHeight, Place.Right() - BarWidth, Place.Y + HeaderHeight);
	PrepareControl(Canvas, MyScrollBar);
	if (List && !List->bInitialised)
		List->eventInitializeColumns(Canvas);
	unguardobj;
}

/*-----------------------------------------------------------------------------
	Sorting.
-----------------------------------------------------------------------------*/

// The list that sorts at present, if its script compares the rows itself.
static UGUIListBase* SortingList = NULL;
static INT SortDirection = 1;

static INT Compare(FGUIListElem& A, FGUIListElem& B)
{
	return SortingList ? SortingList->delegateCompareItem(A, B) : appStricmp(*A.item, *B.item);
}
static INT Compare(FMultiColumnSortData& A, FMultiColumnSortData& B)
{
	return SortDirection * appStricmp(*A.SortString, *B.SortString);
}

void UGUIListBase::SortList()
{
	const INT Count = Min(eventItemCount(), Elements.Num());
	if (Count < 2)
		return;
	SortingList = DELEGATE_IS_SET(CompareItem) ? this : NULL;
	Sort(&Elements(0), Count);
	SortingList = NULL;
}
SCRIPT_BODY(UGUIListBase, SortList)

/*-----------------------------------------------------------------------------
	Drawing.
-----------------------------------------------------------------------------*/

// The row under the mouse in the list that is drawn at present.
static INT HoveredItem = INDEX_NONE;

INT UGUIVertList::MeasureItem(UCanvas* Canvas)
{
	FLOAT Width, Height;
	Canvas->ClippedStrLen(Canvas->Font, 1, 1, Width, Height, TALL_TEXT);
	return appTrunc(Height) + (ItemStyle ? ItemStyle->BorderOffsets[1] + ItemStyle->BorderOffsets[3] : 0) + ItemPadding;
}

// As wide as the longest text.
INT UGUIHorzList::MeasureItem(UCanvas* Canvas)
{
	INT Longest = 0;
	const INT Count = Min(eventItemCount(), Elements.Num());
	for (INT Item = 0; Item < Count; ++Item)
	{
		FLOAT Width, Height;
		Canvas->ClippedStrLen(Canvas->Font, 1, 1, Width, Height, *Elements(Item).item);
		Longest = Max(Longest, appTrunc(Width));
	}
	return Longest + (ItemStyle ? ItemStyle->BorderOffsets[0] + ItemStyle->BorderOffsets[2] : 0) + ItemPadding;
}

void UGUIListBase::Layout(UCanvas* Canvas)
{
	guard(UGUIListBase::Layout);
	if (!IsUsable())
		return;
	if (UFont* ItemFont = ItemStyle ? ItemStyle->FontOf(MenuState, Canvas->SizeX) : NULL)
		Canvas->Font = ItemFont;
	if (!Canvas->Font && Style)
		Canvas->Font = Style->FontOf(MenuState, Canvas->SizeX);
	if (!Canvas->Font)
		return;
	Super::Layout(Canvas);

	const UBOOL bVertical = IsVertical();
	INT& Size = bVertical ? ItemHeight : ItemWidth;
	Size = MeasureItem(Canvas);

	// As many as fit in completely.
	const INT MostItems = 1000;
	const FLOAT End = ClientBounds[bVertical ? 3 : 2];
	FLOAT ItemEnd = ClientBounds[bVertical ? 1 : 0] + Size;
	for (ItemsPerPage = 0; ItemEnd <= End && ItemsPerPage < MostItems; ++ItemsPerPage)
		ItemEnd += Size + interItemGutter;

	if (!bVertical && ((UGUIHorzList*)this)->bExpandToFill && ItemsPerPage > 0)
		Size = (Interior().W - interItemGutter * ItemsPerPage) / ItemsPerPage;
	if (MyScrollBar && bVertical)
	{
		MyScrollBar->WinTop = ClientBounds[1] + interItemGutter * 0.5f;
		MyScrollBar->WinHeight = ItemsPerPage * (Size + interItemGutter);
	}
	else if (MyScrollBar)
		MyScrollBar->WinWidth = ItemsPerPage * Size + Max(ItemsPerPage - 1, 0) * interItemGutter;

	if (ItemsPerPage > 0 && Index >= Top + ItemsPerPage)
		eventSetTopItem(Index, 0);
	unguardobj;
}

// Which row is at a place on the screen, if the rows begin at Start. There need not be such a row.
INT UGUIListBase::ItemAt(FLOAT Pointer, FLOAT Start) const
{
	const INT Step = (IsVertical() ? ItemHeight : ItemWidth) + interItemGutter;
	return Step > 0 ? Top + appFloor((Pointer - Start) / Step) : INDEX_NONE;
}

void UGUIListBase::Paint(UCanvas* Canvas)
{
	guard(UGUIListBase::Paint);
	const INT Count = eventItemCount();
	if (!bVisible || !Style || (Count == 0 && !bVisibleWhenEmpty) || !IsUsable())
		return;
	Super::Paint(Canvas);
	Style->PaintBox(Canvas, MenuState, Frame());

	const UGUIController* Menus = Controller;
	const UBOOL bVertical = IsVertical();
	const INT Size = bVertical ? ItemHeight : ItemWidth;
	const INT Step = Size + interItemGutter;

	// Rows stand on whole units.
	INT X = appTrunc(ClientBounds[0]), Y = appTrunc(ClientBounds[1]);
	const INT Width = appTrunc(Interior().W), Height = appTrunc(Interior().H);
	if (bVertical)
		Y = appTrunc(ClientBounds[1] + interItemGutter / 2);
	else if (((UGUIHorzList*)this)->bCenterVisibleElements)
		X = appTrunc(ClientBounds[0] + Width / 2 - Step * ItemsPerPage / 2);
	else
		X = appTrunc(ClientBounds[0] + interItemGutter / 2);

	const FLOAT Pointer = bVertical ? Menus->MouseY : Menus->MouseX;
	const FLOAT Start = ClientBounds[bVertical ? 1 : 0];
	const UBOOL bUnderPointer = Menus->ActiveControl == this && Menus->ActivePage == PageOwner;

	// Such a list selects what the mouse moves over.
	INT Selected = Index;
	if (bHotTrack && Menus->PointerHasMoved() && bUnderPointer)
		Selected = HitTest(Menus->MouseX, Menus->MouseY) ? Min(ItemAt(Pointer, Start), Count - 1) : INDEX_NONE;

	const INT Last = Min(Top + ItemsPerPage, Count);
	const FLOAT FirstRow = bVertical ? Start : X;
	HoveredItem = INDEX_NONE;
	if (bUnderPointer && Menus->IsPointing() && ItemsPerPage > 1 && Step > 0 && Pointer >= FirstRow && ItemAt(Pointer, FirstRow) < Last)
		HoveredItem = ItemAt(Pointer, FirstRow);

	for (INT Item = Top; Item < Last; ++Item)
	{
		const FArea Place = bVertical ? FArea(X, Y, Width, Size) : FArea(X, Y, Size, Height);
		// Scripts change the state to draw a row differently.
		const BYTE State = MenuState;
		UBOOL bDrawn = 0;
		if (DELEGATE_IS_SET(OnDrawItem))
		{
			FScriptedRow Row(this, Item, Place);
			bDrawn = delegateOnDrawItem(Canvas, Item, Place.X, Place.Y, Place.W, Place.H, Item == Selected);
		}
		if (bDrawn)
			PaintHover(Canvas, Item, Place, Item == Selected);
		else
			PaintItem(Canvas, Item, Place);
		MenuState = State;
		(bVertical ? Y : X) += Step;
	}
	HoveredItem = INDEX_NONE;
	unguardobj;
}

void UGUIListBase::PaintHover(UCanvas* Canvas, INT Item, const FArea& Place, UBOOL bSelected)
{
	UGUIStyles* RowStyle = ItemStyle ? ItemStyle : Style;
	const FLOAT Share = Transition(this, TRANS_FirstRow + Item * 2 + 1, Item == HoveredItem && !bSelected, HighlightSeconds);
	if (!RowStyle || Share <= 0.f)
		return;
	FFade Fade(Canvas, 0.5f * Share);
	RowStyle->PaintBox(Canvas, MSAT_Focused, Place);
}

void UGUIListBase::PaintItem(UCanvas* Canvas, INT Item, const FArea& Place)
{
	guard(UGUIListBase::PaintItem);
	if (!Elements.IsValidIndex(Item))
		return;
	// It is the row that has the focus, not the list.
	BYTE State = MenuState == MSAT_Focused ? MSAT_Blurry : MenuState;
	const TCHAR* Text = *Elements(Item).item;
	if (!ItemStyle)
	{
		Style->PaintText(Canvas, State, Place, TextAlign, Text);
		return;
	}

	ItemStyle->PaintBox(Canvas, State, Place);
	const FLOAT Share = Transition(this, TRANS_FirstRow + Item * 2, Item == Index, HighlightSeconds);
	if (Share > 0.f)
	{
		FFade Fade(Canvas, 0.75f * Share);
		ItemStyle->PaintBox(Canvas, MSAT_Focused, Place);
	}
	PaintHover(Canvas, Item, Place, Item == Index);
	if (Item == Index)
		State = MSAT_Focused;
	ItemStyle->PaintText(Canvas, State, ItemStyle->WithoutBorder(Place), TextAlign, Text);
	unguardobj;
}

// A click selects the row under the mouse.
UBOOL UGUIVertList::MousePressed(UBOOL IsRepeat)
{
	guard(UGUIVertList::MousePressed);
	const INT Step = ItemHeight + interItemGutter;
	if (!IsRepeat && Controller && ItemsPerPage > 1 && Step > 0)
	{
		const FLOAT X = Controller->MouseX, Y = Controller->MouseY;
		if (X >= ClientBounds[0] && X <= ClientBounds[2] && Y >= ClientBounds[1] && Y < ClientBounds[3])
		{
			const INT Item = Top + appFloor((Y - ClientBounds[1]) / Step);
			if (Item != Index && Item < Top + ItemsPerPage && Item < eventItemCount())
				eventSetIndex(Item, 0);
		}
	}
	return Super::MousePressed(IsRepeat);
	unguardobj;
}

/*-----------------------------------------------------------------------------
	Lists with columns. The rows are kept by the scripts, which know them by a
	number. SortData has these numbers in the order that is shown.
-----------------------------------------------------------------------------*/

INT UGUIMultiColumnList::GetListIndex(INT YourArrayIndex) const
{
	for (INT Row = 0; Row < SortData.Num(); ++Row)
		if (SortData(Row).SortItem == YourArrayIndex)
			return Row;
	return INDEX_NONE;
}

// The scripts pad numbers with zeros. Behind other texts, the number of the row makes the order definite.
FString UGUIMultiColumnList::SortKey(INT Item)
{
	const FString Key = delegateGetSortString(Item);
	UBOOL bNumber = Key.Len() > 0;
	for (const TCHAR* Character = *Key; *Character; ++Character)
		bNumber = bNumber && appIsDigit(*Character);
	return bNumber ? Key : Key + FString(appItoa(Item));
}

void UGUIMultiColumnList::AddedItem(Script::Optional<INT> YourArrayIndex)
{
	INT Item = YourArrayIndex.Or(INDEX_NONE);
	if (Item == INDEX_NONE)
		Item = SortData.Num();
	const FString Key = SortKey(Item);
	FMultiColumnSortData& Row = SortData(SortData.AddZeroed());
	Row.SortItem = Item;
	Row.SortString = Key;
	InvSortData.AddItem(InvSortData.Num());
}

void UGUIMultiColumnList::UpdatedItem(INT YourArrayIndex)
{
	const INT Row = GetListIndex(YourArrayIndex);
	if (Row != INDEX_NONE)
		SortData(Row).SortString = SortKey(YourArrayIndex);
}

void UGUIMultiColumnList::RemovedItem(INT YourArrayIndex)
{
	const INT Removed = GetListIndex(YourArrayIndex);
	if (Removed == INDEX_NONE)
		return;
	SortData.Remove(Removed);
	InvSortData.Remove(Removed);
	for (INT Row = 0; Row < SortData.Num(); ++Row)
		if (SortData(Row).SortItem >= YourArrayIndex)
			--SortData(Row).SortItem;
}

void UGUIMultiColumnList::ChangeSortOrder()
{
	for (INT Row = 0; Row < SortData.Num(); ++Row)
		SortData(Row).SortString = SortKey(SortData(Row).SortItem);
}

// InvSortData tells where the row has gone that was at a place before.
void UGUIMultiColumnList::SortList()
{
	guard(UGUIMultiColumnList::SortList);
	if (SortColumn == -1)
		return;
	check(SortData.Num() == InvSortData.Num());
	bNeedsSorting = 0;
	if (SortData.Num() == 0)
		return;

	TMap<INT, INT> PlaceBefore;
	for (INT Row = 0; Row < SortData.Num(); ++Row)
		PlaceBefore.Set(SortData(Row).SortItem, Row);
	SortDirection = bSortDescending ? -1 : 1;
	Sort(&SortData(0), SortData.Num());
	for (INT Row = 0; Row < SortData.Num(); ++Row)
		InvSortData(PlaceBefore.FindRef(SortData(Row).SortItem)) = Row;
	unguardobj;
}
SCRIPT_BODY(UGUIMultiColumnList, GetListIndex)
SCRIPT_BODY(UGUIMultiColumnList, AddedItem)
SCRIPT_BODY(UGUIMultiColumnList, UpdatedItem)
SCRIPT_BODY(UGUIMultiColumnList, RemovedItem)
SCRIPT_BODY(UGUIMultiColumnList, ChangeSortOrder)
SCRIPT_BODY(UGUIMultiColumnList, SortList)

void UGUIMultiColumnListHeader::Layout(UCanvas* Canvas)
{
	if (Style)
	{
		FLOAT Width = 0.f, Height = 0.f;
		Style->Measure(Canvas, MenuState, TALL_TEXT, Width, Height);
		WinHeight = Height * 1.2f;
	}
	Super::Layout(Canvas);
}

void UGUIMultiColumnListHeader::Paint(UCanvas* Canvas)
{
	guard(UGUIMultiColumnListHeader::Paint);
	if (!bVisible || !Style || !MyList)
		return;
	Super::Paint(Canvas);

	const FArea Place = Area();
	FLOAT X = Place.X;
	for (INT Column = 0; Column < MyList->ColumnWidths.Num(); ++Column)
	{
		const FMultiColumnHeaderData* Title = Column < MyList->Columns.Num() ? &MyList->Columns(Column) : NULL;
		FLOAT Width = Min(MyList->ColumnWidths(Column), Place.Right() - X);
		if (Title)
		{
			// The title widens its column if there is room.
			FLOAT TitleWidth = 0.f, TitleHeight = 0.f;
			Style->Measure(Canvas, MenuState, *Title->Text, TitleWidth, TitleHeight);
			if (TitleWidth > Width && X + TitleWidth < Place.Right())
				MyList->ColumnWidths(Column) = Width = TitleWidth;
		}
		if (Width <= 0.f)
			continue;

		const BYTE State = Column == MyList->SortColumn ? MSAT_Focused : Column == ClickingCol ? MSAT_Pressed : MSAT_Blurry;
		const FArea Cell(X, Place.Y, Width, Place.H);
		Style->PaintBox(Canvas, State, Cell);
		if (Title)
			Style->PaintText(Canvas, State, Style->WithoutBorder(Cell), Title->Alignment, *Title->Text);
		X += Width;
	}
	if (X < Place.Right())
		Style->PaintBox(Canvas, MSAT_Blurry, FArea(X, Place.Y, Place.Right() - X, Place.H));
	unguardobj;
}

// A click on a title sorts by its column, another one turns the order round.
UBOOL UGUIMultiColumnListHeader::MousePressed(UBOOL IsRepeat)
{
	guard(UGUIMultiColumnListHeader::MousePressed);
	if (!Super::MousePressed(IsRepeat))
		return 0;
	if (IsRepeat || !MyList)
		return 1;

	const FLOAT Margin = 5.f, Pointer = Controller->MouseX;
	ClickingCol = SizingCol = -1;
	FLOAT Left = ActualLeft();
	for (INT Column = 0; Column < MyList->ColumnWidths.Num(); ++Column)
	{
		const FLOAT Right = Left + MyList->ColumnWidths(Column);
		if (Right - Left > 2 * Margin && Pointer >= Left + Margin && Pointer <= Right - Margin)
		{
			ClickingCol = Column;
			if (MyList->SortColumn == Column)
				MyList->bSortDescending = !MyList->bSortDescending;
			else if (MyList->SortColumn != -1)
			{
				MyList->SortColumn = Column;
				MyList->bSortDescending = 0;
			}
			MyList->eventOnSortChanged();
			break;
		}
		Left = Right;
	}
	return 1;
	unguardobj;
}

UBOOL UGUIMultiColumnListHeader::MouseReleased()
{
	Super::MouseReleased();
	ClickingCol = SizingCol = -1;
	return 1;
}

/*-----------------------------------------------------------------------------
	Texts that can be scrolled. The script types them letter by letter.
-----------------------------------------------------------------------------*/

void UGUIScrollText::Append(const TArray<FString>& Lines)
{
	for (INT Line = 0; Line < Lines.Num(); ++Line)
		Elements(Elements.AddZeroed()).item = Lines(Line);
}

// Takes the lines beyond the allowed number from the start of the list and of the text.
void UGUIScrollText::ForgetOldLines()
{
	const INT Excess = Elements.Num() - MaxHistory;
	if (MaxHistory <= 0 || Excess <= 0)
		return;
	INT Characters = 0;
	for (INT Line = 0; Line < Excess; ++Line)
		Characters += Elements(Line).item.Len() + 1;
	Elements.Remove(0, Excess);
	// The control character that some texts separate the lines with belongs to the rest.
	if (**Content.Mid(Characters - 1) == 2)
		--Characters;
	Content = Content.Mid(Characters);
}

void UGUIScrollText::Layout(UCanvas* Canvas)
{
	guard(UGUIScrollText::Layout);
	if (!Style || !IsUsable())
		return;
	Super::Layout(Canvas);

	const INT Width = appTrunc(Bounds[2] - Bounds[0] - Style->BorderOffsets[0] - Style->BorderOffsets[2]);
	UFont* const Font = Style->Fonts[MSAT_Blurry] ? Style->FontOf(MSAT_Blurry, Canvas->SizeX) : Canvas->Font;
	if (bNewContent || Width != oldWidth)
	{
		TArray<FString> Lines;
		Canvas->WrapStringToArray(*Content, &Lines, Width, Font, 1.f, **Separator);
		Elements.Empty();
		Append(Lines);
		VisibleLines = Elements.Num() > 0 ? 0 : -1;
		VisibleChars = 0;
		oldWidth = Width;
		bNewContent = 0;
	}

	if (NewText.Len() == 0 || ItemsPerPage <= 0)
		return;
	const UBOOL bAtEnd = Elements.Num() <= Top + ItemsPerPage;
	Content += Separator + NewText;
	TArray<FString> Lines;
	Canvas->WrapStringToArray(*NewText, &Lines, Width, Font, 1.f, **Separator);
	NewText = TEXT("");
	Append(Lines);
	ForgetOldLines();
	if (bAtEnd)
	{
		Top = Max(Elements.Num() - ItemsPerPage, 0);
		if (MyScrollBar && Elements.Num() > 0)
			MyScrollBar->eventAlignThumb();
	}
	unguardobj;
}

void UGUIScrollText::Paint(UCanvas* Canvas)
{
	if (!bVisible || !Style || (Elements.Num() == 0 && !bVisibleWhenEmpty) || !IsUsable())
		return;

	// Follow the line that is being typed.
	const INT TypedTop = Max(VisibleLines - ItemsPerPage + 1, 0);
	if (!bStopped && Top != TypedTop)
	{
		Top = TypedTop;
		if (MyScrollBar && Elements.Num() > 0)
			MyScrollBar->eventAlignThumb();
	}
	Index = -1;
	Super::Paint(Canvas);
}

void UGUIScrollText::PaintItem(UCanvas* Canvas, INT Item, const FArea& Place)
{
	guard(UGUIScrollText::PaintItem);
	if (!Elements.IsValidIndex(Item) || (!bStopped && Item > VisibleLines))
		return;
	UGUIStyles* TextStyle = ItemStyle ? ItemStyle : Style;
	const BYTE State = MenuState != MSAT_Disabled && bAlwaysFocused ? MSAT_Focused : MenuState;
	const FString& Text = Elements(Item).item;
	if (bStopped || Item < VisibleLines)
	{
		TextStyle->PaintText(Canvas, State, Place, TextAlign, *Text);
		return;
	}

	// The line that is being typed, with a blinking block behind it.
	const FString Typed = Text.Left(VisibleChars);
	Canvas->Style = STY_Alpha;
	{
		FFade Fade(Canvas, 0.75f);
		TextStyle->PaintText(Canvas, State, Place, TextAlign, *Typed);
	}
	if (Canvas->ForcedAlpha <= 0.f)
		return;
	FLOAT Width = 0.f, Height = 0.f;
	TextStyle->Measure(Canvas, State, *Typed, Width, Height);
	const FLOAT Behind = TextAlign == TXTA_Left ? Width : TextAlign == TXTA_Center ? (Place.W + Width) / 2 : Place.W;
	Canvas->Color = FColor(255, 255, 255, Controller->FastCursorFade);
	Canvas->DrawTile(Controller->DefaultPens[0], Place.X + Behind, Place.Y, Height / 2, Height, 0, 0, 1, 1, 0, Canvas->Color.Plane());
	unguardobj;
}

FString UGUIScrollText::GetWordUnderCursor()
{
	guard(UGUIScrollText::GetWordUnderCursor);
	const TCHAR ColorCode = 0x1B;	// Followed by three bytes.
	if (!Controller || !Style || ItemsPerPage == 0 || ItemHeight <= 0)
		return FString();
	const FLOAT PointerX = Controller->MouseX, PointerY = Controller->MouseY;
	UFont* Font = Style->FontOf(MSAT_Blurry, Controller->ResX);
	const INT Row = Top + appTrunc(PointerY - ClientBounds[1]) / ItemHeight;
	if (!Font || PointerX < ClientBounds[0] || PointerX > ClientBounds[2] || PointerY < ClientBounds[1] || PointerY > ClientBounds[3]
	||	!Elements.IsValidIndex(Row))
		return FString();

	const FString& Line = Elements(Row).item;
	FLOAT X = ClientBounds[0];
	for (INT Index = 0; Index < Line.Len(); ++Index)
	{
		if (Line[Index] == ColorCode)
		{
			Index += 3;
			continue;
		}
		const TCHAR* Letter = *Line + Index;
		const FLetterPage Page(Letter);
		Index = (INT)(Letter - *Line);
		FLOAT Width, Height;
		Font->GetCharSize(*Letter, Width, Height);
		X += Width + Font->Kerning;
		if (X <= PointerX)
			continue;

		INT First = Index, End = Index;
		while (First > 0 && Line[First - 1] != ' ')
			--First;
		while (End < Line.Len() && Line[End] != ' ')
			++End;
		return Line[Index] == ' ' ? FString() : Line.Mid(First, End - First);
	}
	return FString();
	unguardobj;
}
SCRIPT_BODY(UGUIScrollText, GetWordUnderCursor)
