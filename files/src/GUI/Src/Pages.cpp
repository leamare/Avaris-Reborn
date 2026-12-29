// Starting point: UScriptGUI.cpp of OpenUT2k4 by GloriousEggroll (https://github.com/GloriousEggroll/OpenUT2k4, MIT License).
// The systems of Unreal Championship 2 were written anew for Avaris Reborn, no code was copied.

// Pages, and the panels that they consist of.
#include "Drawing.h"

IMPLEMENT_CLASS(UGUIPanel);
IMPLEMENT_CLASS(UGUIPage);
IMPLEMENT_CLASS(UGUIScrollingPanel);
IMPLEMENT_CLASS(UGUIScrollFrame);

/*-----------------------------------------------------------------------------
	Panels.
-----------------------------------------------------------------------------*/

void UGUIPanel::Paint(UCanvas* Canvas)
{
	guard(UGUIPanel::Paint);
	if (!bVisible || !IsUsable())
		return;

	const FArea Place = Frame();
	if (Background)
	{
		Canvas->Color = BackgroundColor;
		Canvas->Style = BackgroundRStyle;
		if (BackgroundStyle == ISTY_Normal)
			DrawWhole(Canvas, Background, Place.X, Place.Y);
		else if (BackgroundStyle == ISTY_Stretched)
			Canvas->DrawTileStretched(Background, Place.X, Place.Y, Place.W, Place.H);
		else
		{
			// What covers the whole television picture covers a wider window too.
			FLOAT Left = Place.X, Top = Place.Y, Right = Place.X + Place.W, Bottom = Place.Y + Place.H;
			if (Left <= 0.f && Top <= 0.f && Right >= Canvas->SizeX && Bottom >= Canvas->SizeY && Canvas->GetCanvasUtil())
				Canvas->GetCanvasUtil()->GetLogicalViewBounds(Left, Top, Right, Bottom);
			Canvas->DrawTileScaleBound(Background, Left, Top, Right - Left, Bottom - Top);
		}
	}
	UGUIComponent::Paint(Canvas);
	if (Style)
	{
		FFade Fade(Canvas, ComponentColor.A / 255.f);
		Style->PaintBox(Canvas, MenuState, Place);
	}
	PaintControls(Canvas);
	unguardobj;
}

// For scripts that show a panel outside of the menus.
void UGUIPanel::execRender(FFrame& Stack, RESULT_DECL)
{
	guard(UGUIPanel::execRender);
	P_GET_OBJECT(UCanvas, Canvas);
	P_FINISH;
	Prepare(Canvas, 1);
	FKeepCanvas Keep(this, Canvas);
	Paint(Canvas);
	bRendered = 1;
	unguardexec;
}

// Shows nothing outside of its bounds.
void UGUIScrollingPanel::Paint(UCanvas* Canvas)
{
	guard(UGUIScrollingPanel::Paint);
	if (!Controller)
		return;
	FDrawWithin Within(Canvas, Bounds);

	// Both delegates have been called for the page already, but only here can they draw inside the panel.
	const UBOOL bDrawnByScript = DELEGATE_IS_SET(OnDraw) && delegateOnDraw(Canvas);
	if (!bDrawnByScript)
		Super::Paint(Canvas);
	if (DELEGATE_IS_SET(OnRender))
		delegateOnRender(Canvas);
	unguardobj;
}

// The controls lie one below the other.
INT UGUIScrollFrame::OutOfView(const UGUIComponent* Control) const
{
	if (!MenuOwner)
		return 0;
	if (Control->Bounds[1] > MenuOwner->Bounds[3])
		return 1;
	return Control->Bounds[3] < MenuOwner->Bounds[1] ? -1 : 0;
}

/*-----------------------------------------------------------------------------
	Pages.
-----------------------------------------------------------------------------*/

void UGUIPage::UpdateTimers(FLOAT DeltaSeconds)
{
	guard(UGUIPage::UpdateTimers);
	// Timers that are set by the scripts meanwhile start with the next frame.
	INT Count = Timers.Num();
	for (INT Index = 0; Index < Count && Index < Timers.Num(); )
	{
		UGUIComponent* Component = Timers(Index);
		if (!Component)
		{
			Timers.Remove(Index);
			--Count;
			continue;
		}

		Component->TimerIndex = Index;
		Component->TimerCountdown -= DeltaSeconds;
		if (Component->TimerCountdown <= 0.f && Component->TimerInterval > 0.f)
		{
			Component->eventTimer();
			if (Component->bTimerRepeat)
			{
				Component->TimerCountdown += Component->TimerInterval;
				if (Component->TimerCountdown <= 0.f)
					Component->TimerCountdown = Component->TimerInterval;
			}
			else
				Component->TimerCountdown = Component->TimerInterval = 0.f;
		}
		if (Component->TimerInterval > 0.f)
		{
			++Index;
			continue;
		}
		Component->TimerIndex = -1;
		if (Timers.IsValidIndex(Index))
			Timers.Remove(Index);
		--Count;
	}
	unguardobj;
}

UBOOL UGUIPage::MousePressed(UBOOL IsRepeat)
{
	if (!IsUsable())
		return 0;
	// A click beside all controls.
	if (!IsRepeat && Controller->ActiveControl == this && HitTest(Controller->MouseX, Controller->MouseY))
		if (UGUIComponent* Focused = Controller->eventGetFocusedControl())
			Focused->Invalidate(this);
	return Super::MousePressed(IsRepeat);
}

UBOOL UGUIPage::MouseReleased()
{
	if (!IsUsable())
		return 0;
	const FLOAT X = Controller->MouseX, Y = Controller->MouseY;
	return Super::MouseReleased() || HitTest(X, Y);
}

UBOOL UGUIPage::NativeKeyEvent(BYTE& Key, BYTE& State, FLOAT Delta)
{
	guard(UGUIPage::NativeKeyEvent);
	if (!IsUsable())
		return 0;
	UGUIController* Menus = Controller;
	if (Super::NativeKeyEvent(Key, State, Delta))
		return 1;
	if (State != IST_Release)
	{
		// Lists turn their pages with these keys. Texts next to a list scroll with the right stick.
		const UBOOL bUp = Key == IK_PageUp || Key == IK_MouseWheelUp;
		if (bUp || Key == IK_PageDown || Key == IK_MouseWheelDown)
			Menus->Distribute(bUp ? XC_AltUp : XC_AltDown);
		return 1;
	}

	if (Key == IK_Escape && delegateOnCanClose(this, 1))
		Menus->eventCloseMenu(1, 0);
	// The console opens when its key is pressed, but here it was held back until now.
	const UConsole* Console = Menus->ViewportOwner ? Cast<UConsole>(Menus->ViewportOwner->Console) : NULL;
	if (Console && Key == Console->ConsoleKey)
	{
		State = IST_Press;
		return 0;
	}
	return 1;
	unguardobj;
}

UBOOL UGUIPage::ClientXControllerEvent(BYTE Id, BYTE Code)
{
	guard(UGUIPage::ClientXControllerEvent);
	if (!IsUsable())
		return 0;
	UGUIController* Menus = Controller;
	if (Super::ClientXControllerEvent(Id, Code))
		return 1;
	// Where the arrow keys have nothing to choose they scroll the text, as the right stick does.
	const UBOOL bUp = Code == XC_Up || Code == XC_PadUp;
	if ((bUp || Code == XC_Down || Code == XC_PadDown) && Super::ClientXControllerEvent(Id, bUp ? XC_AltUp : XC_AltDown))
		return 1;

	const BYTE Mode = delegateGetMenuInputMode();
	const UBOOL bBlocks = Mode != MIM_NonBlocking;
	if (Code != XC_Back && Code != XC_B)
		return bBlocks;

	// A menu that belongs to one player can only be closed by this one.
	if (Mode == MIM_Bound || Mode == MIM_NonBlocking)
	{
		const UViewport* Viewport = Cast<UViewport>(Menus->eventGetViewport(ActiveViewportIndex));
		if (Viewport && Viewport->GamepadID != Id)
			return bBlocks;
	}
	Menus->eventRemoveMenu(this, 1, 0);
	return 1;
	unguardobj;
}
