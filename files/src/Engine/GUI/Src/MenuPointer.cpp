// UScriptGUI.cpp of OpenUT2k4 by GloriousEggroll and contributors (https://github.com/GloriousEggroll/OpenUT2k4, MIT
// License) was used as closest reference implementation.

// The mouse in the menus. The menus know nothing of a mouse in most places: here clicks on the prompts for buttons and
// on the controls that hold a value become the buttons of the controller that these wait for.
#include "Menus.h"

UBOOL UGUIController::IsPointing() const
{
	return FMenuDevice::bPointing;
}

/*-----------------------------------------------------------------------------
	Looking for things under the pointer.
-----------------------------------------------------------------------------*/

enum ESearch { SEARCH_Deeper, SEARCH_Found, SEARCH_Nothing };

// The first component that Judge accepts, among those that can be seen and used.
template<class F> static UGUIComponent* Search(UGUIComponent* Root, F Judge)
{
	if (!Root || !Root->bVisible || Root->MenuState == MSAT_Disabled)
		return NULL;
	const ESearch Verdict = Judge(Root);
	if (Verdict != SEARCH_Deeper)
		return Verdict == SEARCH_Found ? Root : NULL;

	UGUIMultiComponent* Parent = Cast<UGUIMultiComponent>(Root);
	for (INT Index = 0; Parent && Index < Parent->Controls.Num(); ++Index)
		if (UGUIComponent* Found = Search(Parent->Controls(Index), Judge))
			return Found;
	return NULL;
}

static ESearch FoundIf(UBOOL bCondition)
{
	return bCondition ? SEARCH_Found : SEARCH_Nothing;
}

// A member of a class that only the scripts know.
template<class T, class TProperty> static T* FindMember(UObject* Object, const TCHAR* Name)
{
	const TProperty* Property = FindField<TProperty>(Object->GetClass(), Name);
	return Property ? (T*)((BYTE*)Object + Property->Offset) : NULL;
}
template<class T> static T* ObjectMember(UObject* Object, const TCHAR* Name)
{
	UObject** Member = FindMember<UObject*, UObjectProperty>(Object, Name);
	return Member ? Cast<T>(*Member) : NULL;
}
static FLOAT FloatMember(UObject* Object, const TCHAR* Name)
{
	const FLOAT* Member = FindMember<FLOAT, UFloatProperty>(Object, Name);
	return Member ? *Member : 0.f;
}

static UBOOL IsPrompt(const UGUIComponent* Component)
{
	return Component->IsKindOf(TEXT("ControllerButton"));
}

static UGUIComponent* FindPrompt(UGUIComponent* Root, FLOAT X, FLOAT Y)
{
	return Search(Root, [=](UGUIComponent* Component)
	{
		return IsPrompt(Component) ? FoundIf(Component->WithinBounds(X, Y)) : SEARCH_Deeper;
	});
}

static UBOOL IsDropdown(const UGUIComponent* Component)
{
	return Component->IsKindOf(TEXT("RevivedDropdown"));
}

// A control whose value the pad changes to the left and right: sliders and options with several texts. The caption of
// an option only counts with bWithCaption.
static UGUIComponent* FindValueControl(UGUIComponent* Root, FLOAT X, FLOAT Y, UBOOL bWithCaption = 0)
{
	return Search(Root, [=](UGUIComponent* Component)
	{
		if (Component->IsKindOf(TEXT("GUISlider")))
			return FoundIf(!Component->bNeverFocus && Component->WithinBounds(X, Y));
		if (!Component->IsKindOf(TEXT("moTextOption")))
			return SEARCH_Deeper;

		const UGUIMenuOption* Option = Cast<UGUIMenuOption>(Component);
		if (!Option || Option->bNeverFocus || !Option->WithinBounds(X, Y))
			return SEARCH_Nothing;
		const FArray* Items = FindMember<FArray, UArrayProperty>(Component, TEXT("Items"));
		if (!Items || (Items->Num() < 2 && !IsDropdown(Component)))
			return SEARCH_Nothing;
		const UGUILabel* Caption = bWithCaption || Option->bVerticalLayout ? NULL : Option->MyLabel;
		return FoundIf(!Caption || (Option->bFlipped ? X < Caption->Bounds[0] : X > Caption->Bounds[2]));
	});
}

static UGUIVertList* FindListWithRow(UGUIComponent* Root, FLOAT X, FLOAT Y)
{
	return Cast<UGUIVertList>(Search(Root, [=](UGUIComponent* Component)
	{
		if (!Component->IsA(UGUIVertList::StaticClass()))
			return SEARCH_Deeper;
		const FArea Rows = Component->Interior();
		return FoundIf(X >= Rows.X && X <= Rows.Right() && Y >= Rows.Y && Y < Rows.Bottom());
	}));
}

// Options can lie on the rows of a list. A click on the caption of one is meant for the row.
static UGUIVertList* FindListBehindOption(UGUIPage* Page, FLOAT X, FLOAT Y)
{
	const UGUIComponent* Option = FindValueControl(Page, X, Y, 1);
	UGUIVertList* List = Option ? FindListWithRow(Option->MenuOwner, X, Y) : NULL;
	if (!List)
		return NULL;
	for (const UGUIComponent* Under = Page->UnderCursor(X, Y); Under; Under = Under->MenuOwner)
		if (Under == Option)
			return List;
	return NULL;
}

UGUIVertList* FindScrollableList(UGUIComponent* Root, FLOAT X, FLOAT Y)
{
	if (!Root || !Root->bVisible)
		return NULL;
	if (const UGUIListBoxBase* Box = Cast<UGUIListBoxBase>(Root))
	{
		UGUIVertList* List = Cast<UGUIVertList>(Box->MyList);
		const UBOOL bScrolls = List && Box->WithinBounds(X, Y) && List->ItemsPerPage > 0
			&& List->eventItemCount() > List->ItemsPerPage;
		return bScrolls ? List : NULL;
	}
	UGUIMultiComponent* Parent = Cast<UGUIMultiComponent>(Root);
	for (INT Index = Parent ? Parent->Controls.Num() - 1 : -1; Index >= 0; --Index)
		if (UGUIVertList* List = FindScrollableList(Parent->Controls(Index), X, Y))
			return List;
	return NULL;
}

/*-----------------------------------------------------------------------------
	Prompts.
-----------------------------------------------------------------------------*/

static void FitPrompt(UGUIComponent* Prompt)
{
	UGUILabel* Button = ObjectMember<UGUILabel>(Prompt, TEXT("lbl_Button"));
	const UBoolProperty* Layout = FindField<UBoolProperty>(Prompt->GetClass(), TEXT("bDoLayout"));
	if (!Button || Button->Caption.Len() == 0 || !Layout || !FButtonGlyph::ButtonFont)
		return;

	// The width that the scripts give to a button, unless it is the name of a key.
	FLOAT Width = 23.f;
	const FButtonGlyph* Glyph = FButtonGlyph::Find(FButtonGlyph::ButtonFont, (*Button->Caption)[0]);
	if (Glyph && Glyph->Label.Len() > 0)
		Width = appCeil(Glyph->Width * Button->ScaleX) + 1;
	if (Button->WinWidth != Width)
	{
		Button->WinWidth = Width;
		*(BITFIELD*)((BYTE*)Prompt + Layout->Offset) |= Layout->BitMask;
	}
}

// Prompts that are disabled are drawn too, so they need their room as well.
void FitPrompts(UGUIComponent* Root)
{
	UGUIMultiComponent* Parent = Cast<UGUIMultiComponent>(Root);
	if (!Parent || !Parent->bVisible)
		return;
	if (IsPrompt(Parent))
		FitPrompt(Parent);
	else
		for (INT Index = 0; Index < Parent->Controls.Num(); ++Index)
			FitPrompts(Parent->Controls(Index));
}

// Shows that a prompt can be clicked. The box around the prompt that the pointer has left stays until it has faded: only
// its place is known then, the prompt itself may be gone.
void UGUIController::DrawPromptUnderPointer(UCanvas* Canvas)
{
	struct FPromptBox
	{
		const UObject*	Prompt = NULL;
		const UObject*	Page = NULL;
		FArea			Place = FArea(0.f, 0.f, 0.f, 0.f);
		FLOAT			Share = 0.f;
	};
	static FPromptBox Current, Left;

	const UGUIComponent* Prompt = IsPointing() ? FindPrompt(ActivePage, MouseX, MouseY) : NULL;
	if (Prompt != Current.Prompt)
	{
		if (Current.Prompt)
			Left = Current;
		if (Left.Prompt == Prompt)
			Left = FPromptBox();
		Current = FPromptBox();
	}
	if (Prompt)
	{
		const FLOAT Margin = 4.f;
		const FArea Place = Prompt->Frame();
		Current.Prompt = Prompt;
		Current.Page = ActivePage;
		Current.Place = FArea(Place.X - Margin, Place.Y - Margin, Place.W + 2.f * Margin, Place.H + 2.f * Margin);
		Current.Share = 0.5f;
		for (const UGUIComponent* Owner = Prompt; Owner; Owner = Owner->MenuOwner)
			Current.Share *= Owner->ComponentColor.A / 255.f;
	}

	UGUIStyles* const Frame = Current.Prompt || Left.Prompt ? GetStyle(TEXT("ListBoxItem")) : NULL;
	if (!Frame)
		return;
	FKeepCanvas Keep(ActivePage, Canvas);
	for (const FPromptBox* Box : { &Left, &Current })
	{
		if (!Box->Prompt || Box->Page != ActivePage)
			continue;
		const FLOAT Lit = Transition(Box->Prompt, TRANS_Prompt, Box == &Current, HighlightSeconds, 0.f);
		if (Lit <= 0.f)
			continue;
		FFade Fade(Canvas, Box->Share * Lit);
		Frame->PaintBox(Canvas, MSAT_Focused, Box->Place);
	}
}

// A click on a prompt is the button that it names.
UBOOL UGUIController::PressPrompt()
{
	UGUIComponent* Prompt = FindPrompt(ActivePage, MouseX, MouseY);
	const BYTE* Code = Prompt ? FindMember<BYTE, UByteProperty>(Prompt, TEXT("buttonCode")) : NULL;
	if (!Code)
		return 0;

	BYTE Button = *Code;
	if (const UGUILabel* Label = ObjectMember<UGUILabel>(Prompt, TEXT("lbl_Button")))
	{
		// Some name both directions of the pad.
		const UBOOL bLeft = Label->Caption.InStr(*eventGetXBoxCharacter(XC_PadLeft)) != INDEX_NONE;
		const UBOOL bRight = Label->Caption.InStr(*eventGetXBoxCharacter(XC_PadRight)) != INDEX_NONE;
		if (bLeft && bRight)
			Button = MouseX < (Label->Bounds[0] + Label->Bounds[2]) * 0.5f ? XC_PadLeft : XC_PadRight;
		else if (bLeft || bRight)
			Button = bLeft ? XC_PadLeft : XC_PadRight;
	}
	Distribute(Button);
	return 1;
}

/*-----------------------------------------------------------------------------
	Controls with a value.
-----------------------------------------------------------------------------*/

// Sets a slider to the value under the pointer. Returns the button to press instead at its ends.
static INT ClickSlider(UGUIComponent* Slider, FLOAT X)
{
	UMaterial* Minus = ObjectMember<UMaterial>(Slider, TEXT("tex_Minus"));
	UFunction* SetValue = Slider->FindFunction(FName(TEXT("SetValue"), FNAME_Find));
	const FArea Place = Slider->Frame();
	const FLOAT Icon = Minus ? Minus->MaterialUSize() : 0.f;
	const FLOAT Track = Place.W - 2.f * Icon;
	if (X < Place.X + Icon)
		return XC_PadLeft;
	if (X > Place.Right() - Icon || !SetValue || Track <= 0.f)
		return XC_PadRight;

	const FLOAT Lowest = FloatMember(Slider, TEXT("minValue")), Highest = FloatMember(Slider, TEXT("maxValue"));
	const FLOAT Step = FloatMember(Slider, TEXT("Step")), Before = FloatMember(Slider, TEXT("Value"));
	FLOAT Above = (Highest - Lowest) * (X - Place.X - Icon) / Track;
	if (Step > 0.f)
		Above = appRound(Above / Step) * Step;

	struct { FLOAT NewValue, ReturnValue; } Parameters = { Lowest + Above, 0.f };
	Slider->ProcessEvent(SetValue, &Parameters);
	if (FloatMember(Slider, TEXT("Value")) != Before)
		Slider->eventPlayAction(CS_Modify);
	return INDEX_NONE;
}

static INT ClickValue(UGUIComponent* Control, FLOAT X)
{
	if (Control->IsKindOf(TEXT("GUISlider")))
		return ClickSlider(Control, X);
	if (IsDropdown(Control))
		return XC_A;

	// The left half goes back, the right half goes on. The halves are those of the text between its arrows.
	FLOAT Left = Control->Bounds[0], Right = Control->Bounds[2];
	const UGUIMenuOption* Option = Cast<UGUIMenuOption>(Control);
	if (Option && Option->MyLabel && !Option->bVerticalLayout)
	{
		if (Option->bFlipped)
			Right = Option->MyLabel->Bounds[0];
		else
			Left = Option->MyLabel->Bounds[2];
	}
	const UGUIComponent* Back = ObjectMember<UGUIComponent>(Control, TEXT("img_Prev"));
	const UGUIComponent* Next = ObjectMember<UGUIComponent>(Control, TEXT("img_Next"));
	if (Back && Back->Bounds[0] >= Left && Back->Bounds[2] <= Right)
		Left = Back->Bounds[0];
	if (Next && Next->Bounds[0] >= Left && Next->Bounds[2] <= Right)
		Right = Next->Bounds[2];
	return X < (Left + Right) * 0.5f ? XC_PadLeft : XC_PadRight;
}

// Only compared, as it may have been deleted since.
static const UGUIComponent* PressedValue = NULL;

UBOOL UGUIController::ReleaseValue(UGUIComponent* Control)
{
	const UBOOL bPressed = Control && Control == PressedValue;
	PressedValue = NULL;
	if (!bPressed)
		return 0;

	// The mouse button is over for whatever has been pressed, but does not count as a click.
	UGUIPage* Page = ActivePage;
	if (UGUIVertList* List = FindListWithRow(Control->MenuOwner, MouseX, MouseY))
	{
		List->eventMenuStateChange(MSAT_Focused);
		Control->eventMenuStateChange(MSAT_Focused);
	}
	else
	{
		UGUIComponent* Under = ActiveControl;
		if (!Under || Under->MenuState != MSAT_Pressed || Under->PageOwner != Page || !Under->MouseReleased())
			Page->MouseReleased();
	}

	// That may have opened or closed a page.
	const INT Button = ActivePage == Page ? ClickValue(Control, MouseX) : INDEX_NONE;
	if (Button != INDEX_NONE)
		Distribute(Button);
	return 1;
}

/*-----------------------------------------------------------------------------
	The button of the mouse.
-----------------------------------------------------------------------------*/

UBOOL UGUIController::MousePressed(UBOOL IsRepeat)
{
	guard(UGUIController::MousePressed);
	bIgnoreUntilPress = 0;

	const UGUIComponent* Value = FindValueControl(ActivePage, MouseX, MouseY);
	PressedValue = Value;
	UGUIVertList* List = Value ? FindListWithRow(Value->MenuOwner, MouseX, MouseY) : NULL;
	if (!List)
		List = FindListBehindOption(ActivePage, MouseX, MouseY);
	if (List)
		return List->MousePressed(IsRepeat);
	if (FindPrompt(ActivePage, MouseX, MouseY))
		return 1;

	if (ActiveControl && ActiveControl->bCaptureMouse && ActiveControl->PageOwner == ActivePage)
	{
		ActiveControl->MousePressed(IsRepeat);
		return 1;
	}
	return AskPages([=](UGUIPage* Page) { return Page->MousePressed(IsRepeat); });
	unguard;
}

UBOOL UGUIController::MouseReleased()
{
	guard(UGUIController::MouseReleased);
	if (bIgnoreUntilPress)
		return 0;
	if (ViewportOwner && ViewportOwner->bShowWindowsMouse && !IsPointerInside())
		return 1;
	if (PressPrompt() || ReleaseValue(FindValueControl(ActivePage, MouseX, MouseY)))
		return 1;

	UGUIVertList* List = FindListBehindOption(ActivePage, MouseX, MouseY);
	if (List && List->MenuState == MSAT_Pressed)
	{
		List->eventMenuStateChange(MSAT_Focused);
		return 1;
	}
	if (ActiveControl && ActiveControl->MenuState == MSAT_Pressed && ActiveControl->PageOwner == ActivePage)
	{
		const UBOOL bCaptures = ActiveControl->bCaptureMouse;
		if (ActiveControl->MouseReleased() || bCaptures)
			return 1;
	}
	return AskPages([](UGUIPage* Page) { return Page->MouseReleased(); });
	unguard;
}

/*-----------------------------------------------------------------------------
	The pointer.
-----------------------------------------------------------------------------*/

// What can be seen of the logical screen, which may be more than the menus use.
static FArea VisibleArea(const FCanvasUtil* Util, FLOAT Width, FLOAT Height)
{
	FLOAT Edges[4] = { 0.f, 0.f, Width, Height };
	if (Util && Util->VirtualScale > 0.f)
		Util->GetLogicalViewBounds(Edges[0], Edges[1], Edges[2], Edges[3]);
	return FArea(Edges);
}

UBOOL UGUIController::IsPointerInside()
{
	UViewport* Viewport = Window();
	if (!Viewport)
		return 1;

	FLOAT X = MouseX, Y = MouseY;
	const FCanvasUtil* Util = CanvasUtilOf(Viewport);
	if (!Viewport->IsMouseRelative())
	{
		Viewport->UpdateMousePosition();
		X = appTrunc(Viewport->WindowsMouseX);
		Y = appTrunc(Viewport->WindowsMouseY);
		if (Util)
			Util->MapToLogical(X, Y);
	}
	const INT WholeX = appTrunc(X), WholeY = appTrunc(Y);
	const FArea Area = VisibleArea(Util, ResX, ResY);
	return WholeX >= Area.X && WholeX <= Area.Right() && WholeY >= Area.Y && WholeY <= Area.Bottom();
}

void UGUIController::TakePointerOfWindow(UViewport* Viewport)
{
	Viewport->UpdateMousePosition();
	MouseX = Viewport->WindowsMouseX;
	MouseY = Viewport->WindowsMouseY;
	if (const FCanvasUtil* Util = CanvasUtilOf(Viewport))
		Util->MapToLogical(MouseX, MouseY);
}

void UGUIController::MovePointer(UViewport* Viewport, BYTE Key, FLOAT Delta)
{
	FLOAT WayX = Key == IK_MouseX ? Delta : 0.f, WayY = Key == IK_MouseY ? Delta : 0.f;
	if (const FCanvasUtil* Util = CanvasUtilOf(Viewport))
		Util->ScaleLogicalDelta(WayX, WayY);
	MouseX += WayX * MenuMouseSens;
	MouseY -= WayY * MenuMouseSens;
	ActiveControl = ActivePage ? ActivePage->UnderCursor(MouseX, MouseY) : NULL;
}

// Once per frame: takes the pointer from the window, draws it and finds out what is under it.
void UGUIController::FollowPointer(UCanvas* Canvas)
{
	static FLOAT WindowX = -1.f, WindowY = -1.f;

	UViewport* Viewport = Window();
	TakePointerOfWindow(Viewport);
	const UBOOL bMoved = WindowX >= 0.f && (Viewport->WindowsMouseX != WindowX || Viewport->WindowsMouseY != WindowY);
	WindowX = Viewport->WindowsMouseX;
	WindowY = Viewport->WindowsMouseY;
	if (bMoved)
	{
		FMenuDevice::bMouseOrKeyboard = FMenuDevice::bPointing = 1;
		Viewport->UsingGamepad = 0;
	}

	if (FMenuDevice::bMouseOrKeyboard || (!bHideMouseCursor && !Viewport->bShowWindowsMouse))
		DrawPointer(Canvas);
	else
	{
		LastMouseX = MouseX;
		if (ActiveControl)
			Viewport->SelectedCursor = ActiveControl->MouseCursorIndex;
	}

	ActiveControl = ActivePage ? ActivePage->UnderCursor(MouseX, MouseY) : NULL;
	if (bMoved)
		FocusUnderPointer();
}

void UGUIController::DrawPointer(UCanvas* Canvas)
{
	const INT Kind = ActiveControl ? ActiveControl->MouseCursorIndex : 0;
	UMaterial* Picture = MouseCursors.IsValidIndex(Kind) ? MouseCursors(Kind) : NULL;
	if (!Picture)
		return;

	const FArea Area = VisibleArea(Canvas->GetCanvasUtil(), Canvas->SizeX, Canvas->SizeY);
	LastMouseX = MouseX;
	LastMouseY = MouseY;
	MouseX = Clamp(MouseX, Area.X, Area.Right());
	MouseY = Clamp(MouseY, Area.Y, Area.Bottom());

	// The offset is the place of the tip in the picture.
	const FVector Tip = MouseCursorOffset.IsValidIndex(Kind) ? MouseCursorOffset(Kind) : FVector(0, 0, 0);
	const FLOAT Scale = Max(Canvas->SizeX / 640, 1);
	const FLOAT Width = Picture->MaterialUSize(), Height = Picture->MaterialVSize();

	const FColor Color = Canvas->Color;
	const BYTE Style = Canvas->Style;
	Canvas->Color = FColor(255, 255, 255, 255);
	Canvas->Style = STY_Alpha;
	Canvas->DrawTile(Picture, appTrunc(MouseX - Tip.X * Width * Scale), appTrunc(MouseY - Tip.Y * Height * Scale),
		Width * Scale, Height * Scale, 0.5f, 0.5f, Width - 1.f, Height - 1.f, Canvas->CurZ, Canvas->Color.Plane());
	Canvas->Color = Color;
	Canvas->Style = Style;
}

// Whether a list lies behind the middle of a component. The list has the focus then, not its rows.
static UBOOL LiesOnList(const UGUIComponent* Component)
{
	const FArea Place = Component->Frame();
	const UGUIMultiComponent* Parent = Cast<UGUIMultiComponent>(Component->MenuOwner);
	for (INT Index = 0; Parent && Index < Parent->Controls.Num(); ++Index)
	{
		const UGUIListBoxBase* Box = Cast<UGUIListBoxBase>(Parent->Controls(Index));
		if (Box && Box->WithinBounds(Place.X + Place.W * 0.5f, Place.Y + Place.H * 0.5f))
			return 1;
	}
	return 0;
}

// The pointer gives the focus to what it touches, as the pad does.
void UGUIController::FocusUnderPointer()
{
	UGUIComponent* Under = ActiveControl;
	if (!Under || Under->MenuState != MSAT_Blurry || Under->PageOwner != ActivePage)
		return;
	if (!Under->bAcceptsInput || !Under->bTabStop || Under->bNeverFocus || Under->IsA(UGUIListBase::StaticClass())
		|| LiesOnList(Under))
		return;

	// Not away from a text that the player writes, nor from something that is being pressed.
	UGUIComponent* Focused = ActivePage->eventGetFocusedControl();
	while (Cast<UGUIMultiComponent>(Focused))
	{
		UGUIComponent* Inner = Focused->eventGetFocusedControl();
		if (!Inner || Inner == Focused)
			break;
		Focused = Inner;
	}
	if (!Focused || (Focused->MenuState != MSAT_Pressed && !Focused->IsA(UGUIEditBox::StaticClass())))
		Under->eventSetFocus(NULL);
}

// The scripts use the pad as a mouse on the console.
void UGUIController::MouseEmulation(UBOOL bOn)
{
	if (!bIsConsole)
		return;
	bJoyMouse = bOn;
	bHideMouseCursor = !bOn;
	const UViewport* Viewport = bOn && Master->Client->Viewports.Num() > 0 ? Master->Client->Viewports(0) : NULL;
	if (Viewport)
	{
		MouseX = Viewport->SizeX / 2;
		MouseY = Viewport->SizeY / 2;
	}
}
SCRIPT_BODY(UGUIController, MouseEmulation)
