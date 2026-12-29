// Starting point: UScriptGUI.cpp of OpenUT2k4 by GloriousEggroll (https://github.com/GloriousEggroll/OpenUT2k4, MIT License).
// The systems of Unreal Championship 2 were written anew for Avaris Reborn, no code was copied.

// The way of a key through the menus. The menus were made for a controller, so most keys stand for one of its buttons.
#include "Menus.h"

UBOOL FMenuDevice::bMouseOrKeyboard = 0;
UBOOL FMenuDevice::bPointing = 0;

/*-----------------------------------------------------------------------------
	Which key stands for what.
-----------------------------------------------------------------------------*/

struct FKeyForButton
{
	BYTE Key, Button;

	template<INT Count> static BYTE Find(const FKeyForButton (&Table)[Count], BYTE Key)
	{
		for (const FKeyForButton& Entry : Table)
			if (Entry.Key == Key)
				return Entry.Button;
		return IK_None;
	}
};

static const FKeyForButton ButtonKeys[] =
{
	{ IK_Up, PAD_Up }, { IK_Down, PAD_Down }, { IK_Left, PAD_Left }, { IK_Right, PAD_Right },
	{ IK_Enter, PAD_Start }, { IK_Escape, PAD_Back },
	{ IK_A, PAD_A }, { IK_B, PAD_B }, { IK_X, PAD_X }, { IK_Y, PAD_Y }, { IK_K, PAD_Black }, { IK_W, PAD_White },
	{ IK_LeftBracket, PAD_LeftTrigger }, { IK_RightBracket, PAD_RightTrigger },
	{ IK_Semicolon, PAD_LeftThumb }, { IK_SingleQuote, PAD_RightThumb },
};

// While the player types a text, letters are letters.
static const FKeyForButton TypingKeys[] =
{
	{ IK_Up, PAD_Up }, { IK_Down, PAD_Down }, { IK_Left, PAD_Left }, { IK_Right, PAD_Right },
	{ IK_Enter, PAD_Start }, { IK_Escape, PAD_Back }, { IK_Mouse4, PAD_Back }, { IK_Backspace, PAD_X },
};

static UBOOL IsMouseKey(BYTE Key)
{
	return (Key >= IK_LeftMouse && Key <= IK_MiddleMouse && Key != IK_Cancel) || Key == IK_MouseX || Key == IK_MouseY
		|| Key == IK_MouseWheelUp || Key == IK_MouseWheelDown;
}

static UBOOL IsStick(BYTE Key, BYTE FirstAxis)
{
	return Key == FirstAxis || Key == FirstAxis + 1;
}

// The number block is the right stick. Only pressing a key moves it.
static UBOOL MoveStick(BYTE& Key, BYTE State, FLOAT& Delta, UBOOL& bMoved)
{
	switch (Key)
	{
	case IK_NumPad8:	Key = PAD_RightStickY; Delta = 1.f;		break;
	case IK_NumPad2:	Key = PAD_RightStickY; Delta = -1.f;	break;
	case IK_NumPad6:	Key = PAD_RightStickX; Delta = 1.f;		break;
	case IK_NumPad4:	Key = PAD_RightStickX; Delta = -1.f;	break;
	default:			return 0;
	}
	bMoved = State == IST_Press;
	return 1;
}

static UBOOL IsTypingOnConsole(const UPlayer* Player)
{
	const UConsole* Console = Player ? Cast<UConsole>(Player->Console) : NULL;
	return Console && Console->bTyping;
}

/*-----------------------------------------------------------------------------
	Keys.
-----------------------------------------------------------------------------*/

void UGUIController::ResetInput()
{
	ShiftPressed = AltPressed = CtrlPressed = 0;
	bIgnoreNextRelease = bIgnoreUntilPress = bForceMouseCheck = 0;
}
SCRIPT_BODY(UGUIController, ResetInput)

UBOOL UGUIController::KeyDown(UViewport* Viewport, BYTE Key)
{
	return Viewport && Viewport->Input && Viewport->Input->KeyDown(Key);
}
SCRIPT_BODY(UGUIController, KeyDown)

// Whether the player with this controller may use the menus at present.
UBOOL UGUIController::MayControl(BYTE Id)
{
	if (Id >= ARRAY_COUNT(RepeatKey) || !(ControllerMask & (1 << Id)))
		return 0;
	if (ControllerMask == 255 && ActiveChildViewport && ActiveChildViewport->Actor
		&& ActiveChildViewport->Actor->GamepadID != Id)
		return 0;
	return !ActivePage || (ActivePage->ControllerMask & (1 << Id))
		|| ActivePage->delegateGetMenuInputMode() != MIM_Bound;
}

static void NoteDevice(BYTE Key, BYTE State, FLOAT Delta, FLOAT DeadZone)
{
	if (UInput::IsGamepadKey(Key))
	{
		if (State == IST_Press || (State == IST_Axis && Abs(Delta) >= DeadZone))
			FMenuDevice::bMouseOrKeyboard = FMenuDevice::bPointing = 0;
	}
	else if (State == IST_Press)
	{
		FMenuDevice::bMouseOrKeyboard = 1;
		if (!IsMouseKey(Key) && Key != IK_Cancel && Key != IK_Mouse4)
			FMenuDevice::bPointing = 0;
	}
	else if (State == IST_Axis && (Key == IK_MouseX || Key == IK_MouseY) && Delta != 0.f)
		FMenuDevice::bMouseOrKeyboard = 1;
}

// Returns 0 for the keys that others may use as well.
UBOOL UGUIController::NativeKeyEvent(BYTE& Key, BYTE& State, FLOAT Delta)
{
	guard(UGUIController::NativeKeyEvent);
	UClient* Client = Master ? Master->Client : NULL;
	if (!Client || Client->Viewports.Num() == 0 || !Client->Viewports(0) || IsTypingOnConsole(ViewportOwner))
		return 0;
	if (Key == PAD_Inserted || Key == PAD_Removed)
	{
		if (State == IST_Release)
			ResetInput();
		return 0;
	}

	const BYTE Id = Client->Engine->ActiveControllerId;
	if (!MayControl(Id))
		return 1;
	NoteDevice(Key, State, Delta, JoyDeadZone);

	UViewport* Viewport = bDesignMode ? Client->Viewports(0) : NULL;
	for (INT Index = 0; !Viewport && Index < Client->Viewports.Num(); ++Index)
		if (Client->Viewports(Index) && Client->Viewports(Index)->GamepadID == Id)
			Viewport = Client->Viewports(Index);
	if (!Viewport)
		return 1;

	ControllerId = Id;
	if (Viewport->Input)
	{
		const BYTE Button = bEmulatedJoypad ? FKeyForButton::Find(ButtonKeys, Key) : IK_None;
		Viewport->Input->PreProcess((EInputKey)(Button ? Button : Key), (EInputAction)State, Delta);
	}
	const UBOOL bHandled = Dispatch(Viewport, Key, State, Delta);
	DeleteClosedMenus();
	return bHandled;
	unguard;
}

// Every modifier has three codes: one for either side of the keyboard and one for both.
void UGUIController::NoteModifiers(UViewport* Viewport)
{
	auto IsAnyDown = [this, Viewport](BYTE Either, BYTE Left, BYTE Right)
	{
		UBOOL bDown = 0;
		for (const BYTE Code : { Either, Left, Right })
			bDown |= KeyDown(Viewport, Code) != 0;
		return bDown;
	};
	CtrlPressed = IsAnyDown(IK_Ctrl, IK_LControl, IK_RControl);
	AltPressed = IsAnyDown(IK_Alt, IK_UnknownA4, IK_UnknownA5);
	ShiftPressed = IsAnyDown(IK_Shift, IK_LShift, IK_RShift);
}

UBOOL UGUIController::Dispatch(UViewport* Viewport, BYTE& Key, BYTE& State, FLOAT Delta)
{
	// The player assigns a key: any one will do, as soon as it is released.
	if (DELEGATE_IS_SET(OnNeedRawKeyPress))
	{
		static BYTE Pressed = IK_None;
		if (State == IST_Press)
			Pressed = Key;
		else if (State == IST_Release && Key == Pressed)
		{
			Pressed = IK_None;
			delegateOnNeedRawKeyPress(Key);
		}
		return 1;
	}

	// Alt from the last key on, together with Enter: the window driver switches to the full screen or back.
	if (AltPressed && Key == IK_Enter)
	{
		ResetInput();
		return 1;
	}
	NoteModifiers(Viewport);
	if (bModAuthor && DesignKey(Key, State, Delta))
		return 1;

	UBOOL bMoved = Abs(Delta) >= JoyDeadZone;
	const UBOOL bIsEnter = Key == IK_Enter;
	if (IsTextPage(ActivePage) && !UInput::IsGamepadKey(Key))
	{
		if (const BYTE Button = FKeyForButton::Find(TypingKeys, Key))
			Key = Button;
		else if (!IsMouseKey(Key))
			return 1;
	}
	else if (bEmulatedJoypad && !MoveStick(Key, State, Delta, bMoved))
	{
		if (const BYTE Button = Key == IK_Mouse4 ? (BYTE)PAD_Back : FKeyForButton::Find(ButtonKeys, Key))
			Key = Button;
	}

	UGUIComponent* Focused = eventGetFocusedControl();
	if (Focused && Focused->RawXController(ControllerId, Key, State, Delta))
		return 1;

	const UBOOL bMouseMoves = Key == IK_MouseX || Key == IK_MouseY;
	if (bMouseMoves || bForceMouseCheck)
	{
		if (!IsPointerInside())
			return 1;
		bForceMouseCheck = 0;
		MovePointer(Viewport, Key, Delta);
		if (bMouseMoves)
			return 1;
	}

	if (!TurnIntoPress(Key, State, bMoved))
		return 1;
	if (bMoved)
	{
		const UBOOL bPositive = Delta > 0.f;
		if (Key == PAD_LeftStickX)
			Distribute(bPositive ? XC_PadRight : XC_PadLeft);
		else if (Key == PAD_LeftStickY)
			Distribute(bPositive ? XC_PadUp : XC_PadDown);
		else if (Key == PAD_RightStickX)
			Distribute(bPositive ? XC_AltRight : XC_AltLeft);
		else if (Key == PAD_RightStickY)
			Distribute(bPositive ? XC_AltUp : XC_AltDown);
		return 1;
	}
	if (Key >= PAD_A && Key <= PAD_RightThumb && ControllerButton(Key, State, bIsEnter))
		return 1;

	if (Key == IK_LeftMouse)
	{
		TakePointerOfWindow(Viewport);
		if (State == IST_Press || State == IST_Repeat)
			MousePressed(0);
		else if (State == IST_Release)
		{
			if (!bIgnoreNextRelease)
				MouseReleased();
			bIgnoreNextRelease = 0;
		}
		return 1;
	}

	if (State == IST_Repeat)
		State = IST_Press;
	if (Key == IK_MouseWheelUp || Key == IK_MouseWheelDown)
	{
		// The wheel moves the list under the pointer, whatever has the focus.
		UGUIVertList* List = FindScrollableList(ActivePage, MouseX, MouseY);
		if (List && List->NativeKeyEvent(Key, State, Delta))
			return 1;
	}

	// The console opens when its key is pressed, but the menus let it through when it is released.
	const UConsole* Console = Cast<UConsole>(ViewportOwner->Console);
	if (State == IST_Release && Console && Key == Console->ConsoleKey)
	{
		State = IST_Press;
		return 0;
	}
	AskPages([&](UGUIPage* Page) { return Page->NativeKeyEvent(Key, State, Delta); });
	return 1;
}

// Makes a stick a button that is pressed and released, and lets what is held be pressed again and again. Returns 0 if
// there is nothing to do.
UBOOL UGUIController::TurnIntoPress(BYTE Key, BYTE& State, UBOOL bMoved)
{
	BYTE& Held = RepeatKey[ControllerId];
	FLOAT& NextTime = RepeatTime[ControllerId];

	if (State == IST_Axis && !bMoved)
	{
		if (Held != Key)
			return 0;
		Held = IK_None;
		State = IST_Release;
	}
	else if (State == IST_Axis && Held == Key)
		State = IST_Hold;
	else if (State == IST_Axis)
	{
		// As long as one stick is held, the other one does nothing.
		if ((IsStick(Held, PAD_RightStickX) && IsStick(Key, PAD_LeftStickX))
			|| (IsStick(Held, PAD_LeftStickX) && IsStick(Key, PAD_RightStickX)))
			return 0;
		Held = Key;
		State = IST_Press;
	}

	const DOUBLE Now = appSeconds();
	if (State == IST_Hold)
	{
		if (Now < NextTime || (ActivePage && ActivePage->IgnoredRepeatKey == Key))
			return 0;
		State = IST_Press;
		NextTime = Now + ButtonRepeatDelay * 0.5f;
	}
	else if (State == IST_Press)
		NextTime = Now + ButtonRepeatDelay * 1.5f;
	return 1;
}

UBOOL UGUIController::ControllerButton(BYTE Key, BYTE State, UBOOL bIsEnter)
{
	const BYTE Code = XC_A + (Key - PAD_A);

	// With several players the start button counts when it is released.
	if (Code == XC_Start && ControllerMask != 255)
	{
		if (State == IST_Release)
			Distribute(XC_Start);
		return 1;
	}
	if (State != IST_Press && State != IST_Repeat)
		return 0;

	// Enter chooses, and is the start button where there is nothing to choose.
	if (Code != XC_Start || !bIsEnter || !Distribute(XC_A))
		Distribute(Code);
	return 1;
}

// Gives a button to the active page, then to those below it for as long as the pages in between do not block.
UBOOL UGUIController::Distribute(BYTE Code)
{
	guard(UGUIController::Distribute);
	if (ActivePage && ActivePage->ClientXControllerEvent(ControllerId, Code))
		return 1;

	for (INT Index = MenuStack.Num() - 1; Index >= 0; --Index)
	{
		UGUIPage* Page = MenuStack.IsValidIndex(Index) ? MenuStack(Index) : NULL;
		if (!Page || Page == ActivePage)
			continue;
		// The page on top has been asked already.
		UGUIPage* Above = Index + 2 < MenuStack.Num() ? MenuStack(Index + 1) : NULL;
		if (Above && Above->delegateGetMenuInputMode() != MIM_NonBlocking)
			break;

		// Only focused components answer to buttons.
		const BYTE State = Page->MenuState;
		Page->MenuState = MSAT_Focused;
		const UBOOL bHandled = Page->ClientXControllerEvent(ControllerId, Code);
		Page->MenuState = State;
		if (bHandled)
			return 1;
	}
	return 0;
	unguard;
}

// The scripts pass on keys that they have held back.
void UGUIController::PassAlongKeystroke(BYTE Key, BYTE State, FLOAT Delta)
{
	if (State == IST_Release)
		State = IST_Press;
	AskPages([&](UGUIPage* Page) { return Page->NativeKeyEvent(Key, State, Delta); });
}
SCRIPT_BODY(UGUIController, PassAlongKeystroke)

UBOOL UGUIController::NativeKeyType(BYTE& Key, TCHAR Character)
{
	guard(UGUIController::NativeKeyType);
	if (IsTypingOnConsole(ViewportOwner))
		return 0;
	if (ActivePage && !(bModAuthor && bDesignMode && Key == IK_Cancel))
		AskPages([&](UGUIPage* Page) { return Page->NativeKeyType(Key, Character); });
	return 1;
	unguard;
}
