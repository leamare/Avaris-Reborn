// UScriptGUI.cpp of OpenUT2k4 by GloriousEggroll and contributors (https://github.com/GloriousEggroll/OpenUT2k4, MIT
// License) was used as closest reference implementation.

// What all components of the menus can do: finding their place, moving, answering to keys and the mouse. And components
// that consist of others.
#include "Drawing.h"

IMPLEMENT_CLASS(UGUIComponent);
IMPLEMENT_CLASS(UGUIMultiComponent);

UBOOL UGUIComponent::IsUsable() const
{
	return Controller && (bAllowStandalone || !Controller->bActive || MenuOwner || IsA(UGUIPage::StaticClass()));
}

UBOOL UGUIComponent::IsKindOf(const TCHAR* ClassName) const
{
	for (const UClass* Class = GetClass(); Class; Class = Class->GetSuperClass())
		if (appStricmp(Class->GetName(), ClassName) == 0)
			return 1;
	return 0;
}

/*-----------------------------------------------------------------------------
	Places and sizes.
-----------------------------------------------------------------------------*/

static UBOOL IsRelativeTo(const UGUIComponent* Owner, BYTE Scale, UBOOL bVertical)
{
	return Owner && (Scale == SCALE_All || Scale == (bVertical ? SCALE_Y : SCALE_X));
}

static FLOAT ScreenExtent(const UGUIController* Controller, UBOOL bVertical)
{
	if (!Controller)
		return bVertical ? 480.f : 640.f;
	return bVertical ? Controller->ResY : Controller->ResX;
}

UGUIComponent::FAxis UGUIComponent::PlaceAxis(UBOOL bVertical) const
{
	const UBOOL bShares = bVertical ? bConvertBoundY : bConvertBoundX;
	if (!IsRelativeTo(MenuOwner, BoundingType, bVertical))
		return FAxis{ 0.f, ScreenExtent(Controller, bVertical), bShares };
	return bVertical
		? FAxis{ MenuOwner->ActualTop(), MenuOwner->ActualHeight(), bShares }
		: FAxis{ MenuOwner->ActualLeft(), MenuOwner->ActualWidth(), bShares };
}

UGUIComponent::FAxis UGUIComponent::SizeAxis(UBOOL bVertical) const
{
	const UBOOL bShares = bVertical ? bConvertScaleY : bConvertScaleX;
	if (!IsRelativeTo(MenuOwner, ScalingType, bVertical))
		return FAxis{ 0.f, ScreenExtent(Controller, bVertical), bShares };
	return FAxis{ 0.f, bVertical ? MenuOwner->ActualHeight() : MenuOwner->ActualWidth(), bShares };
}

FLOAT UGUIComponent::ActualLeft(Script::Optional<FLOAT> Value) const	{ return PlaceAxis(0).Actual(Value.Or(WinLeft)); }
FLOAT UGUIComponent::ActualTop(Script::Optional<FLOAT> Value) const		{ return PlaceAxis(1).Actual(Value.Or(WinTop)); }
FLOAT UGUIComponent::ActualWidth(Script::Optional<FLOAT> Value) const	{ return SizeAxis(0).Actual(Value.Or(WinWidth)); }
FLOAT UGUIComponent::ActualHeight(Script::Optional<FLOAT> Value) const	{ return SizeAxis(1).Actual(Value.Or(WinHeight)); }
SCRIPT_BODY(UGUIComponent, ActualLeft)
SCRIPT_BODY(UGUIComponent, ActualTop)
SCRIPT_BODY(UGUIComponent, ActualWidth)
SCRIPT_BODY(UGUIComponent, ActualHeight)

// Numbers that are shares already are left alone.
static UBOOL IsShare(FLOAT Value, UBOOL bShares)
{
	return bShares && Abs(Value) <= 2.f;
}

FLOAT UGUIComponent::RelativeLeft(Script::Optional<FLOAT> Value) const
{
	const FLOAT Left = Value.Or(WinLeft);
	return IsShare(Left, bConvertBoundX) ? Left : PlaceAxis(0).Relative(Left);
}
FLOAT UGUIComponent::RelativeTop(Script::Optional<FLOAT> Value) const
{
	const FLOAT Top = Value.Or(WinTop);
	return IsShare(Top, bConvertBoundY) ? Top : PlaceAxis(1).Relative(Top);
}
FLOAT UGUIComponent::RelativeWidth(Script::Optional<FLOAT> Value) const
{
	const FLOAT Width = Value.Or(WinWidth);
	return IsShare(Width, bConvertScaleX) ? Width : SizeAxis(0).Relative(Width);
}
FLOAT UGUIComponent::RelativeHeight(Script::Optional<FLOAT> Value) const
{
	// The menus are arranged for this: it is the switch of the width that decides.
	const FLOAT Height = Value.Or(WinHeight);
	return IsShare(Height, bConvertScaleX) ? Height : SizeAxis(1).Relative(Height);
}
SCRIPT_BODY(UGUIComponent, RelativeLeft)
SCRIPT_BODY(UGUIComponent, RelativeTop)
SCRIPT_BODY(UGUIComponent, RelativeWidth)
SCRIPT_BODY(UGUIComponent, RelativeHeight)

FArea UGUIComponent::Area() const
{
	return FArea(ActualLeft(), ActualTop(), ActualWidth(), ActualHeight());
}

void UGUIComponent::SetDims(FLOAT Width, FLOAT Height, FLOAT Left, FLOAT Top)
{
	WinWidth = Width;
	WinHeight = Height;
	WinLeft = Left;
	WinTop = Top;
}

UBOOL UGUIComponent::WithinBounds(FLOAT X, FLOAT Y) const
{
	return X >= Bounds[0] && X <= Bounds[2] && Y >= Bounds[1] && Y <= Bounds[3];
}

void UGUIComponent::UpdateBounds(UBOOL bPropagate)
{
	const FArea Now = Area();
	const FLOAT Edges[4] = { Now.X, Now.Y, Now.Right(), Now.Bottom() };
	for (INT Edge = 0; Edge < 4; ++Edge)
	{
		const FLOAT Border = Style ? Style->BorderOffsets[Edge] : 0.f;
		Bounds[Edge] = Edges[Edge];
		ClientBounds[Edge] = Edges[Edge] + (Edge < 2 ? Border : -Border);
	}
	bPositioned = 1;
}

// Whether the component is not where it was laid out any more.
UBOOL UGUIComponent::NeedsRender(UBOOL bPropagate) const
{
	const FLOAT Tolerance = 0.001f;
	const FArea Now = Area(), Then = Frame();
	return Abs(Now.X - Then.X) > Tolerance || Abs(Now.Y - Then.Y) > Tolerance
		|| Abs(Now.W - Then.W) > Tolerance || Abs(Now.H - Then.H) > Tolerance;
}
SCRIPT_BODY(UGUIComponent, NeedsRender)

/*-----------------------------------------------------------------------------
	Animation: the scripts line up places, sizes and colors with the time that
	each takes. The Z of a place or size is that time.
-----------------------------------------------------------------------------*/

template<class T, class TMove, class TArrive> void UGUIComponent::AdvanceQueue(EAnimationType Type, TArray<T>& Queue,
	TArray<T>& Echo, FLOAT T::*Rest, FLOAT DeltaSeconds, TMove Move, TArrive Arrive)
{
	if (Queue.Num() == 0)
		return;

	T& Next = Queue(0);
	Next.*Rest -= DeltaSeconds;
	if (Next.*Rest >= DeltaSeconds * 0.5f)
	{
		Move(Next);
		return;
	}

	Arrive(Next);
	if (DELEGATE_IS_SET(OnArrival))
		delegateOnArrival(this, Type);
	if (Queue.Num() > 0)
		Queue.Remove(0);
	if (Queue.Num() > 0)
		return;

	switch (LoopAnimation[Type])
	{
	case ANIMATIONLOOP_None:
		eventEndAnimation(this, Type);
		break;
	case ANIMATIONLOOP_Continuous:
		Queue = Echo;
		break;
	case ANIMATIONLOOP_Bounce:
		// The way back starts from where the component is now.
		for (INT Low = 0, High = Echo.Num() - 1; Low < High; ++Low, --High)
			Echo.SwapElements(Low, High);
		Queue = Echo;
		if (Queue.Num() > 0)
			Queue.Remove(0);
		break;
	}
}

// How far to go this time so that the rest of the way takes the rest of the time.
static FLOAT Approach(FLOAT From, FLOAT To, FLOAT DeltaSeconds, FLOAT Rest)
{
	return DeltaSeconds >= Rest ? To : From + (To - From) * (DeltaSeconds / Rest);
}

void UGUIComponent::Animate(FLOAT DeltaSeconds)
{
	const FArea Now = Area();

	AdvanceQueue(ANIMATION_Position, MotionFrame, echoMotionFrame, &FVector::Z, DeltaSeconds,
		[&](const FVector& Target)
		{
			const FLOAT Left = ActualLeft(Target.X), Top = ActualTop(Target.Y);
			if (Now.X != Left)
				WinLeft = RelativeLeft(Approach(Now.X, Left, DeltaSeconds, Target.Z));
			if (Now.Y != Top)
				WinTop = RelativeTop(Approach(Now.Y, Top, DeltaSeconds, Target.Z));
		},
		[&](const FVector& Target)
		{
			WinLeft = Target.X;
			WinTop = Target.Y;
		});

	AdvanceQueue(ANIMATION_Dimension, SizeFrame, echoSizeFrame, &FVector::Z, DeltaSeconds,
		[&](const FVector& Target)
		{
			const FLOAT Width = ActualWidth(Target.X), Height = ActualHeight(Target.Y);
			if (Now.W != Width)
				WinWidth = RelativeWidth(Approach(Now.W, Width, DeltaSeconds, Target.Z));
			if (Now.H != Height)
				WinHeight = RelativeHeight(Approach(Now.H, Height, DeltaSeconds, Target.Z));
		},
		[&](const FVector& Target)
		{
			WinWidth = Target.X;
			WinHeight = Target.Y;
		});

	AdvanceQueue(ANIMATION_Color, ColorFrame, echoColorFrame, &FColorRecord::Time, DeltaSeconds,
		[&](const FColorRecord& Target)
		{
			ComponentColor.Lerp(Target.targetColor, DeltaSeconds / Max(0.0001f, Target.Time * Target.Multiplier));
		},
		[&](const FColorRecord& Target)
		{
			ComponentColor = Target.targetColor;
		});
}

/*-----------------------------------------------------------------------------
	Drawing.
-----------------------------------------------------------------------------*/

void UGUIComponent::Prepare(UCanvas* Canvas, UBOOL bIsPage)
{
	guard(UGUIComponent::Prepare);
	FKeepCanvas Keep(this, Canvas);
	if (DELEGATE_IS_SET(OnPreRender) && delegateOnPreRender(Canvas, this))
		return;

	Layout(Canvas);
	if (bIsPage)
		UpdateBounds();
	if (DELEGATE_IS_SET(OnPreDraw) && delegateOnPreDraw(Canvas))
		UpdateBounds(1);
	unguardobj;
}

// Menus slide things just past the edges of the 4:3 canvas, which a wider window still shows. What is on its way there
// is drawn further out, so that it leaves the window. Its place and its timing stay as they are.
class FSlideOffWindow
{
public:
	FSlideOffWindow(const UGUIComponent* Component, UCanvas* Canvas, UBOOL bMoving)
		: Util(NULL), Shifted(0.f)
	{
		if (bActive || !Canvas || !Component->Controller)
			return;
		const FLOAT Width = Component->ActualWidth(), Left = Component->ActualLeft();
		const FLOAT Before = -Left, After = Left + Width - Component->Controller->ResX;
		const FLOAT Outside = Max(Before, After);
		if (Width <= 0.f || Outside <= 0.f || (!bMoving && Outside < Width))
			return;
		Util = Canvas->GetCanvasUtil();
		if (!Util)
			return;
		Shifted = (Before > After ? -1.f : 1.f) * Util->GetSideBar() * Min(Outside / Width, 1.f);
		Util->Shift(Shifted);
		bActive = 1;
	}
	~FSlideOffWindow()
	{
		if (Shifted != 0.f)
		{
			Util->Shift(-Shifted);
			bActive = 0;
		}
		else if (Util)
			bActive = 0;
	}

private:
	FCanvasUtil*	Util;
	FLOAT			Shifted;
	// Only the outermost one moves, the parts of it go along.
	static UBOOL	bActive;
};
UBOOL FSlideOffWindow::bActive = 0;

void UGUIComponent::Render(UCanvas* Canvas)
{
	guard(UGUIComponent::Render);
	FKeepCanvas Keep(this, Canvas);
	const FSlideOffWindow Slide(this, Canvas, MotionFrame.Num() > 0);
	if (!DELEGATE_IS_SET(OnDraw) || !delegateOnDraw(Canvas))
		Paint(Canvas);
	if (DELEGATE_IS_SET(OnRender))
		delegateOnRender(Canvas);
	bRendered = 1;
	unguardobj;
}

void UGUIComponent::Layout(UCanvas* Canvas)
{
	if (!IsUsable())
		return;
	Animate(Controller->RenderDelta);
	UpdateBounds();
}

UFont* UGUIComponent::StyleFont() const
{
	return Style ? Style->FontOf(MenuState, Controller->ResX) : NULL;
}

// Sets up the canvas for the scripts that draw afterwards.
void UGUIComponent::Paint(UCanvas* Canvas)
{
	if (!bVisible || !IsUsable())
		return;

	Canvas->CurX = ActualLeft();
	Canvas->CurY = ActualTop();
	if (!Style)
		return;
	Canvas->Color = OwnColor() ? ComponentColor : Style->FontColors[MenuState];
	Canvas->Style = Style->RStyles[MenuState];
	if (UFont* Font = StyleFont())
		Canvas->Font = Font;
}

/*-----------------------------------------------------------------------------
	The mouse.
-----------------------------------------------------------------------------*/

// Takes whole numbers, as the areas at the edges depend on it.
UBOOL UGUIComponent::HitTest(INT X, INT Y)
{
	if (MenuState == MSAT_Disabled || !bVisible || bNeverFocus)
		return 0;
	if (DELEGATE_IS_SET(OnHitTest))
		delegateOnHitTest(X, Y);
	if (WithinBounds(X, Y))
		return 1;

	// The labels of these panels can be clicked over the whole width of the panel.
	return bAcceptsInput && MenuOwner && IsA(UGUILabel::StaticClass()) && MenuOwner->IsKindOf(TEXT("ItemSelectionPanel"))
		&& Y >= Bounds[1] && Y <= Bounds[3] && X >= MenuOwner->Bounds[0] && X <= MenuOwner->Bounds[2];
}

UGUIComponent* UGUIComponent::UnderCursor(FLOAT X, FLOAT Y)
{
	return HitTest(X, Y) ? this : NULL;
}

UBOOL UGUIComponent::MousePressed(UBOOL IsRepeat)
{
	guard(UGUIComponent::MousePressed);
	const UBOOL bHit = IsUsable() && MenuState != MSAT_Disabled && HitTest(Controller->MouseX, Controller->MouseY);
	if (bHit)
	{
		eventSetFocus(NULL);
		eventMenuStateChange(MSAT_Pressed);
		if (DELEGATE_IS_SET(OnMousePressed))
			delegateOnMousePressed(this, IsRepeat);
	}
	if (!bHit || !bRepeatClick)
		return bHit;

	// Held down, such a component clicks again and again, so it does not wait for the release.
	eventPlayAction(OnClickSound);
	if (DELEGATE_IS_SET(OnClick))
		delegateOnClick(this);
	return 1;
	unguardobj;
}

UBOOL UGUIComponent::MouseReleased()
{
	guard(UGUIComponent::MouseReleased);
	if (!IsUsable())
		return 0;

	UGUIController* Menus = Controller;
	if (MenuState == MSAT_Pressed && bVisible)
	{
		const UBOOL bFocused = Cast<UGUIMultiComponent>(MenuOwner) && MenuOwner->eventGetFocusedControl() == this;
		eventMenuStateChange(bFocused ? MSAT_Focused : MSAT_Blurry);
	}
	if (!HitTest(Menus->MouseX, Menus->MouseY))
		return 0;
	if (bRepeatClick)
		return 1;

	eventPlayAction(OnClickSound);
	const UBOOL bSamePlace = Menus->LastClickX == Menus->MouseX && Menus->LastClickY == Menus->MouseY;
	if (bSamePlace && DELEGATE_IS_SET(OnDblClick) && appSeconds() < Menus->LastClickTime + Menus->DblClickWindow)
	{
		delegateOnDblClick(this);
		Menus->LastClickX = Menus->LastClickY = -1;
		Menus->LastClickTime = 0.f;
	}
	else
	{
		delegateOnClick(this);
		Menus->LastClickX = Menus->MouseX;
		Menus->LastClickY = Menus->MouseY;
		Menus->LastClickTime = appSeconds();
	}
	return 1;
	unguardobj;
}

// Lets the tool for arranging menus select the next component under the pointer, or simply the next one.
UBOOL UGUIComponent::SpecialHit(UBOOL bForce)
{
	if (!IsUsable())
		return 0;

	const FLOAT X = Controller->MouseX, Y = Controller->MouseY;
	const UGUIComponent* Current = Controller->MoveControl;
	if (!bForce && !WithinBounds(X, Y))
		return 0;
	if (Current == this)
		Controller->MoveControl = NULL;
	else if (!Current || (!bForce && !Current->WithinBounds(X, Y)))
	{
		Controller->SetMoveControl(this);
		return 1;
	}
	return 0;
}
SCRIPT_BODY(UGUIComponent, SpecialHit)

void UGUIComponent::Invalidate(UGUIComponent* Sender)
{
	delegateOnInvalidate(Sender);
}

/*-----------------------------------------------------------------------------
	Keys and the controller.
-----------------------------------------------------------------------------*/

UBOOL UGUIComponent::NativeKeyEvent(BYTE& Key, BYTE& State, FLOAT Delta)
{
	if (!IsUsable())
		return 0;

	if (Key == IK_Tab && !bCaptureTabs && (State == IST_Press || State == IST_Hold))
	{
		if (Controller->CtrlPressed)
			return Controller->ShiftPressed ? eventPrevPage() : eventNextPage();
		return Controller->ShiftPressed ? eventPrevControl(NULL) : eventNextControl(NULL);
	}
	return DELEGATE_IS_SET(OnKeyEvent) && delegateOnKeyEvent(Key, State, Delta);
}

UBOOL UGUIComponent::NativeKeyType(BYTE& Key, TCHAR Character)
{
	return IsUsable() && eventCanAcceptInput() && DELEGATE_IS_SET(OnKeyType)
		&& delegateOnKeyType(Key, FString::Printf(TEXT("%c"), Character));
}

UBOOL UGUIComponent::ClientXControllerEvent(BYTE Id, BYTE Code)
{
	return IsUsable() && MenuState == MSAT_Focused && (ControllerMask & (1 << Id))
		&& DELEGATE_IS_SET(OnXControllerEvent) && delegateOnXControllerEvent(this, Id, Code);
}
SCRIPT_BODY(UGUIComponent, ClientXControllerEvent)

// The page gets what the component does not care for.
UBOOL UGUIComponent::RawXController(BYTE Id, BYTE& Key, BYTE& State, FLOAT Axis)
{
	if (DELEGATE_IS_SET(OnRawXController))
		return delegateOnRawXController(this, Id, Key, State, Axis);
	return PageOwner && PageOwner != this && PageOwner->RawXController(Id, Key, State, Axis);
}

/*-----------------------------------------------------------------------------
	Timers. The page counts them down.
-----------------------------------------------------------------------------*/

void UGUIComponent::SetTimer(FLOAT Interval, UBOOL bRepeat)
{
	if (!PageOwner)
		PageOwner = eventGetOwnerPage();
	if (!PageOwner)
		return;

	if (TimerIndex < 0 && Interval > 0.f)
		TimerIndex = PageOwner->Timers.AddItem(this);
	TimerInterval = TimerCountdown = Interval;
	bTimerRepeat = bRepeat && Interval > 0.f;
}
SCRIPT_BODY(UGUIComponent, SetTimer)

void UGUIComponent::KillTimer()
{
	TimerInterval = TimerCountdown = 0.f;
	bTimerRepeat = 0;
}
SCRIPT_BODY(UGUIComponent, KillTimer)

FString UGUIComponent::GetMenuPath() const
{
	return MenuOwner ? MenuOwner->GetMenuPath() + TEXT("->") + GetName() : FString(GetName());
}
SCRIPT_BODY(UGUIComponent, GetMenuPath)

/*-----------------------------------------------------------------------------
	Components made of others.
-----------------------------------------------------------------------------*/

// Asks the focused control first, then the others from the last one, which lies on top, to the first. Returns the one
// that has answered. The scripts may change the list meanwhile.
template<class F> UGUIComponent* UGUIMultiComponent::Ask(F Question)
{
	UGUIComponent* Focused = eventGetFocusedControl();
	if (Focused && Question(Focused))
		return Focused;
	for (INT Index = Controls.Num() - 1; Index >= 0; --Index)
	{
		UGUIComponent* Control = Controls.IsValidIndex(Index) ? Controls(Index) : NULL;
		if (Control && Control != Focused && Question(Control))
			return Control;
	}
	return NULL;
}

// Puts a control behind those that are to be drawn before it.
static void AddByWeight(TArray<UGUIComponent*>& Controls, UGUIComponent* Control)
{
	if (!Control)
		return;
	INT Place = 0;
	while (Place < Controls.Num() && Control->RenderWeight > Controls(Place)->RenderWeight)
		++Place;
	Controls.Insert(Place);
	Controls(Place) = Control;
}

static UBOOL HoldsComponents(UProperty* Property)
{
	const UObjectProperty* Reference = Cast<UObjectProperty>(Property);
	return Reference && Reference->PropertyClass->IsChildOf(UGUIComponent::StaticClass());
}

// Collects the controls from the members that the scripts declare as "automated".
void UGUIMultiComponent::InitializeControls()
{
	if (Controls.Num() > 0)
		return;

	for (UProperty* Property = GetClass()->PropertyLink; Property; Property = Property->PropertyLinkNext)
	{
		if (!(Property->PropertyFlags & CPF_Automated))
			continue;
		const UArrayProperty* List = Cast<UArrayProperty>(Property);
		if (!HoldsComponents(List ? List->Inner : Property))
			continue;

		for (INT Element = 0; Element < Property->ArrayDim; ++Element)
		{
			BYTE* Data = (BYTE*)this + Property->Offset + Element * Property->ElementSize;
			if (!List)
			{
				AddByWeight(Controls, *(UGUIComponent**)Data);
				continue;
			}
			const TArray<UGUIComponent*>& Members = *(TArray<UGUIComponent*>*)Data;
			for (INT Index = 0; Index < Members.Num(); ++Index)
				AddByWeight(Controls, Members(Index));
		}
	}
}
SCRIPT_BODY(UGUIMultiComponent, InitializeControls)

void UGUIMultiComponent::Layout(UCanvas* Canvas)
{
	if (!IsUsable())
		return;
	Super::Layout(Canvas);
	LayoutControls(Canvas);
}

void UGUIMultiComponent::LayoutControls(UCanvas* Canvas)
{
	for (INT Index = 0; Index < Controls.Num(); ++Index)
		PrepareControl(Canvas, Controls(Index));
}

void UGUIMultiComponent::PrepareControl(UCanvas* Canvas, UGUIComponent* Control)
{
	if (Control)
		Control->Prepare(Canvas);
}

void UGUIMultiComponent::Paint(UCanvas* Canvas)
{
	if (!bVisible || !IsUsable())
		return;
	Super::Paint(Canvas);
	PaintControls(Canvas);
}

void UGUIMultiComponent::PaintControls(UCanvas* Canvas)
{
	FFade Fade(Canvas, ComponentColor.A / 255.f);

	// Focused controls may have to lie on top of the others.
	TArray<UGUIComponent*> OnTop;
	for (INT Index = 0; Index < Controls.Num(); ++Index)
	{
		UGUIComponent* Control = Controls(Index);
		const INT Side = Control ? OutOfView(Control) : -1;
		if (Side > 0)
			break;
		if (Side < 0)
			continue;
		if (bPopFocusedControl && eventIsFocused(Control))
			OnTop.AddItem(Control);
		else
			Control->Render(Canvas);
	}
	for (INT Index = 0; Index < OnTop.Num(); ++Index)
		if (Controls.FindItemIndex(OnTop(Index)) != INDEX_NONE)
			OnTop(Index)->Render(Canvas);
}

void UGUIMultiComponent::UpdateBounds(UBOOL bPropagate)
{
	Super::UpdateBounds(bPropagate);
	for (INT Index = 0; bPropagate && Index < Controls.Num(); ++Index)
		if (Controls(Index))
			Controls(Index)->UpdateBounds(1);
}

UBOOL UGUIMultiComponent::NeedsRender(UBOOL bPropagate) const
{
	UBOOL bNeeded = Super::NeedsRender(bPropagate);
	for (INT Index = 0; bPropagate && !bNeeded && Index < Controls.Num(); ++Index)
		bNeeded = Controls(Index) && Controls(Index)->NeedsRender(1);
	return bNeeded;
}

UBOOL UGUIMultiComponent::HitTest(INT X, INT Y)
{
	if (!bVisible)
		return 0;
	for (INT Index = 0; Index < Controls.Num(); ++Index)
		if (Controls(Index) && Controls(Index)->HitTest(X, Y))
			return 1;
	return Super::HitTest(X, Y);
}

UGUIComponent* UGUIMultiComponent::UnderCursor(FLOAT X, FLOAT Y)
{
	UGUIComponent* Found = NULL;
	Ask([&](UGUIComponent* Control) { return (Found = Control->UnderCursor(X, Y)) != NULL; });
	return Found ? Found : Super::UnderCursor(X, Y);
}

UBOOL UGUIMultiComponent::MousePressed(UBOOL IsRepeat)
{
	return Ask([&](UGUIComponent* Control) { return Control->MousePressed(IsRepeat); })
		|| (bAcceptsInput && Super::MousePressed(IsRepeat));
}

UBOOL UGUIMultiComponent::MouseReleased()
{
	if (bCaptureMouse)
		return Super::MouseReleased();
	return Ask([](UGUIComponent* Control) { return Control->MouseReleased(); })
		|| (bAcceptsInput && Super::MouseReleased());
}

UBOOL UGUIMultiComponent::SpecialHit(UBOOL bForce)
{
	if (Super::SpecialHit(bForce))
		return 1;
	for (INT Index = Controls.Num() - 1; Index >= 0; --Index)
		if (Controls(Index) && Controls(Index)->SpecialHit(bForce))
			return 1;
	return 0;
}

void UGUIMultiComponent::Invalidate(UGUIComponent* Sender)
{
	Super::Invalidate(Sender);
	if (UGUIComponent* Focused = eventGetFocusedControl())
		Focused->Invalidate(Sender);
}

UBOOL UGUIMultiComponent::NativeKeyEvent(BYTE& Key, BYTE& State, FLOAT Delta)
{
	UGUIComponent* Focused = eventGetFocusedControl();
	return (Focused && Focused->NativeKeyEvent(Key, State, Delta))
		|| (MenuState == MSAT_Focused && Super::NativeKeyEvent(Key, State, Delta));
}

UBOOL UGUIMultiComponent::NativeKeyType(BYTE& Key, TCHAR Character)
{
	UGUIComponent* Focused = eventGetFocusedControl();
	return (Focused && Focused->NativeKeyType(Key, Character))
		|| (MenuState == MSAT_Focused && Super::NativeKeyType(Key, Character));
}

UBOOL UGUIMultiComponent::ClientXControllerEvent(BYTE Id, BYTE Code)
{
	if (!(ControllerMask & (1 << Id)))
		return 0;
	if (Super::ClientXControllerEvent(Id, Code))
		return 1;

	UGUIComponent* Focused = eventGetFocusedControl();
	if (Focused && Focused->ClientXControllerEvent(Id, Code))
		return 1;
	for (INT Index = 0; Index < Controls.Num(); ++Index)
		if (Controls(Index) && Controls(Index) != Focused && Controls(Index)->ClientXControllerEvent(Id, Code))
			return 1;

	// The pad moves the focus along the links to the next control that can have it.
	if (!Focused || Code < XC_PadUp || Code > XC_PadRight)
		return 0;
	const INT Direction = Code - XC_PadUp;
	for (UGUIComponent* Next = Focused->Links[Direction]; Next && Next != Focused; Next = Next->Links[Direction])
	{
		if (Next->eventCanAcceptFocus(0))
		{
			Next->eventSetFocus(NULL);
			return 1;
		}
	}
	return 0;
}
