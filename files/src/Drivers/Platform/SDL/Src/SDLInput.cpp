// Keyboard, mouse and controllers of a viewport.
#include "SDLDrv.h"
#include "SDLVideoMode.h"

#include <string>

struct FKeyName
{
	SDL_Scancode	Code;
	EInputKey		Key;
};

// Letters, digits and function keys follow each other in both, see KeyOf.
static const FKeyName KeyNames[] =
{
	{ SDL_SCANCODE_ESCAPE, IK_Escape }, { SDL_SCANCODE_PRINTSCREEN, IK_PrintScrn }, { SDL_SCANCODE_SCROLLLOCK, IK_ScrollLock }, { SDL_SCANCODE_PAUSE, IK_Pause },
	{ SDL_SCANCODE_GRAVE, IK_Tilde }, { SDL_SCANCODE_0, IK_0 }, { SDL_SCANCODE_MINUS, IK_Minus }, { SDL_SCANCODE_EQUALS, IK_Equals }, { SDL_SCANCODE_BACKSPACE, IK_Backspace },
	{ SDL_SCANCODE_TAB, IK_Tab }, { SDL_SCANCODE_LEFTBRACKET, IK_LeftBracket }, { SDL_SCANCODE_RIGHTBRACKET, IK_RightBracket }, { SDL_SCANCODE_BACKSLASH, IK_Backslash },
	{ SDL_SCANCODE_CAPSLOCK, IK_CapsLock }, { SDL_SCANCODE_SEMICOLON, IK_Semicolon }, { SDL_SCANCODE_APOSTROPHE, IK_SingleQuote }, { SDL_SCANCODE_RETURN, IK_Enter },
	{ SDL_SCANCODE_LSHIFT, IK_LShift }, { SDL_SCANCODE_COMMA, IK_Comma }, { SDL_SCANCODE_PERIOD, IK_Period }, { SDL_SCANCODE_SLASH, IK_Slash }, { SDL_SCANCODE_RSHIFT, IK_RShift },
	{ SDL_SCANCODE_LCTRL, IK_LControl }, { SDL_SCANCODE_LALT, IK_Alt }, { SDL_SCANCODE_SPACE, IK_Space }, { SDL_SCANCODE_RALT, IK_Alt }, { SDL_SCANCODE_RCTRL, IK_RControl },
	{ SDL_SCANCODE_INSERT, IK_Insert }, { SDL_SCANCODE_DELETE, IK_Delete }, { SDL_SCANCODE_HOME, IK_Home }, { SDL_SCANCODE_END, IK_End },
	{ SDL_SCANCODE_PAGEUP, IK_PageUp }, { SDL_SCANCODE_PAGEDOWN, IK_PageDown },
	{ SDL_SCANCODE_UP, IK_Up }, { SDL_SCANCODE_LEFT, IK_Left }, { SDL_SCANCODE_DOWN, IK_Down }, { SDL_SCANCODE_RIGHT, IK_Right },
	{ SDL_SCANCODE_NUMLOCKCLEAR, IK_NumLock }, { SDL_SCANCODE_KP_DIVIDE, IK_GreySlash }, { SDL_SCANCODE_KP_MULTIPLY, IK_GreyStar }, { SDL_SCANCODE_KP_MINUS, IK_GreyMinus },
	{ SDL_SCANCODE_KP_PLUS, IK_GreyPlus }, { SDL_SCANCODE_KP_ENTER, IK_Enter }, { SDL_SCANCODE_KP_PERIOD, IK_NumPadPeriod }, { SDL_SCANCODE_KP_0, IK_NumPad0 },
};

struct FKeyRange
{
	SDL_Scancode	First, Last;
	EInputKey		Key;
};

static const FKeyRange KeyRanges[] =
{
	{ SDL_SCANCODE_A, SDL_SCANCODE_Z, IK_A }, { SDL_SCANCODE_1, SDL_SCANCODE_9, IK_1 },
	{ SDL_SCANCODE_F1, SDL_SCANCODE_F12, IK_F1 }, { SDL_SCANCODE_KP_1, SDL_SCANCODE_KP_9, IK_NumPad1 },
};

// Bindings name keys by their place on a US keyboard, whatever layout is active.
static EInputKey KeyOf(SDL_Scancode Code)
{
	for (const FKeyRange& Range : KeyRanges)
		if (Code >= Range.First && Code <= Range.Last)
			return (EInputKey)(Range.Key + Code - Range.First);
	for (const FKeyName& Name : KeyNames)
		if (Code == Name.Code)
			return Name.Key;
	return IK_None;
}

static EInputKey KeyOfMouseButton(Uint8 Button)
{
	switch (Button)
	{
	case SDL_BUTTON_LEFT: return IK_LeftMouse;
	case SDL_BUTTON_RIGHT: return IK_RightMouse;
	case SDL_BUTTON_MIDDLE: return IK_MiddleMouse;
	case SDL_BUTTON_X1: return IK_Mouse4;
	case SDL_BUTTON_X2: return IK_Mouse5;
	default: return IK_None;
	}
}

// Name of a keyboard key in the active layout, empty for anything else.
TCHAR* USDLViewport::GetLocalizedKeyName(EInputKey Key)
{
	guard(USDLViewport::GetLocalizedKeyName);
	TCHAR* Name = appStaticString1024();
	*Name = 0;
	if (Key == IK_None)
		return Name;
	if (Key == IK_Alt)
		return appStrcpy(Name, TEXT("Alt"));	// Either of the two.
	for (INT Index = 0; Index < SDL_SCANCODE_COUNT; ++Index)
	{
		const SDL_Scancode Code = (SDL_Scancode)Index;
		if (KeyOf(Code) != Key)
			continue;
		// The menu fonts have Latin letters only, so other layouts show the US ones.
		const SDL_Keycode Symbol = SDL_GetKeyFromScancode(Code, SDL_KMOD_NONE, false);
		const bool Latin = Symbol > ' ' && Symbol < 127;
		appStrncpy(Name, appFromAnsi(Latin ? SDL_GetKeyName(Symbol) : SDL_GetScancodeName(Code)), 1024);
		break;
	}
	return Name;
	unguard;
}

UBOOL USDLViewport::Send(EInputKey Key, EInputAction Action, FLOAT Delta)
{
	return Key != IK_None && GetOuterUSDLClient()->Engine->InputEvent(this, Key, Action, Delta);
}

bool USDLViewport::IsMenuActive() const
{
	return GUIController && GUIController->bActive;
}

bool USDLViewport::IsTyping() const
{
	const UConsole* TextConsole = Cast<UConsole>(Console);
	return (TextConsole && TextConsole->bTyping) || (TypingInMenu && IsMenuActive());
}

// Input methods and the keyboard layout only take part in the input while there is something to
// write. Returns whether there is.
bool USDLViewport::UpdateTextInput()
{
	const bool Typing = Window && IsTyping();
	if (Window && Typing != SDL_TextInputActive(Window))
	{
		if (Typing)
			SDL_StartTextInput(Window);
		else
			SDL_StopTextInput(Window);
	}
	return Typing;
}

/*-----------------------------------------------------------------------------
	Mouse mode.
-----------------------------------------------------------------------------*/

void USDLViewport::UpdateMousePosition()
{
	if (Window)
		SDLGetMousePixels(Window, WindowsMouseX, WindowsMouseY);
}

UBOOL USDLViewport::IsMouseRelative()
{
	return Window && SDL_GetWindowRelativeMouseMode(Window);
}

// A captured mouse steers the camera with raw relative motion. Menus need the
// desktop pointer instead: relative motion bypasses its speed and acceleration.
void USDLViewport::UpdateMouseMode()
{
	if (!Window || !MouseStateKnown)
		return;
	const bool Relative = MouseCaptured && !IsMenuActive();
	if (SDL_GetWindowRelativeMouseMode(Window) != Relative)
		SDL_SetWindowRelativeMouseMode(Window, Relative);
}

void USDLViewport::SetMouseCapture(UBOOL Capture, UBOOL Clip, UBOOL)
{
	guard(USDLViewport::SetMouseCapture);
	if (Host)
	{
		Host->SetMouseCapture(Capture, Clip, 0);
		return;
	}
	if (Window && MouseStateKnown && MouseCaptured == (Capture != 0) && MouseClipped == (Clip != 0))
		return;
	MouseCaptured = Capture != 0;
	MouseClipped = Clip != 0;
	MouseStateKnown = true;
	if (!MouseCaptured)
		MouseCentered = false;
	if (!Window)
		return;

	// Menus use the desktop pointer; leave it where the user put it.
	if (MouseCaptured && !MouseCentered && !IsMenuActive())
	{
		WindowsMouseX = SizeX * 0.5f;
		WindowsMouseY = SizeY * 0.5f;
		SDLWarpMousePixels(Window, WindowsMouseX, WindowsMouseY);
		MouseCentered = true;
	}
	UpdateMouseMode();
	SDL_SetWindowMouseGrab(Window, MouseCaptured && MouseClipped);
	unguard;
}

/*-----------------------------------------------------------------------------
	Events.
-----------------------------------------------------------------------------*/

void USDLViewport::UpdateInput(UBOOL Reset, FLOAT DeltaSeconds)
{
	guard(USDLViewport::UpdateInput);
	if (GIsEditor)
		return;				// The events are for its interface.
	if (Host)
	{
		// Keyboard and mouse belong to the first player.
		if (!Reset)
			UpdateGamepad(DeltaSeconds);
		return;
	}
	UpdateMouseMode();
	UpdateTextInput();
	const bool PlainJoystick = GetOuterUSDLClient()->Joystick != nullptr;
	if (PlainJoystick)
		ReadJoystick(DeltaSeconds);

	// The other views have read their gamepads since. Menus that belong to one player ask who it was.
	if (GamepadID < FGamepadState::MAX_GAMEPADS)
		GetOuterUSDLClient()->Engine->ActiveControllerId = GamepadID;
	FMotion Motion;
	for (SDL_Event Event; SDL_PollEvent(&Event); )
		HandleEvent(Event, Motion);

	// A device that is read as a plain joystick is not a gamepad as well.
	if (!Reset && !PlainJoystick)
		UpdateGamepad(DeltaSeconds);
	if (Motion.Moved)
		SendMotion(Motion);
	unguard;
}

// Keys and buttons only end the movie. Everything else, as the size of the window, is handled as in the game.
UBOOL USDLViewport::SkipsMovie()
{
	guard(USDLViewport::SkipsMovie);
	bool Pressed = false;
	FMotion Motion;
	for (SDL_Event Event; SDL_PollEvent(&Event); )
	{
		switch (Event.type)
		{
		case SDL_EVENT_KEY_DOWN:
			if (Event.key.scancode == SDL_SCANCODE_RETURN && (Event.key.mod & SDL_KMOD_ALT))
				ToggleFullscreen();
			else if (!Event.key.repeat && !(Event.key.mod & (SDL_KMOD_ALT | SDL_KMOD_GUI)))
				Pressed = true;
			break;
		case SDL_EVENT_MOUSE_BUTTON_DOWN:
		case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
			Pressed = true;
			break;
		case SDL_EVENT_TEXT_INPUT:
		case SDL_EVENT_MOUSE_MOTION:
		case SDL_EVENT_MOUSE_WHEEL:
			break;
		default:
			HandleEvent(Event, Motion);
		}
	}
	return Pressed;
	unguard;
}

void USDLViewport::HandleEvent(const SDL_Event& Event, FMotion& Motion)
{
	USDLClient* Client = GetOuterUSDLClient();
	switch (Event.type)
	{
	case SDL_EVENT_QUIT:
	case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
		GIsRequestingExit = 1;
		break;
	case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
		if (RenDev)
			RenDev->SetRes(this, Event.window.data1, Event.window.data2, IsFullscreen());
		break;
	case SDL_EVENT_WINDOW_FOCUS_LOST:
		SetMouseCapture(0, 0, 0);
		break;
	case SDL_EVENT_WINDOW_FOCUS_GAINED:
		SetMouseCapture(1, 1, 0);
		break;
	case SDL_EVENT_KEY_DOWN:
		KeyPressed(Event.key);
		break;
	case SDL_EVENT_KEY_UP:
		Send(KeyOf(Event.key.scancode), IST_Release);
		break;
	case SDL_EVENT_TEXT_INPUT:
		TextWritten(Event.text.text);
		break;
	case SDL_EVENT_MOUSE_MOTION:
		MouseMoved(Event.motion, Motion);
		break;
	case SDL_EVENT_MOUSE_BUTTON_DOWN:
		Send(KeyOfMouseButton(Event.button.button), IST_Press);
		break;
	case SDL_EVENT_MOUSE_BUTTON_UP:
		Send(KeyOfMouseButton(Event.button.button), IST_Release);
		break;
	case SDL_EVENT_MOUSE_WHEEL:
		WheelTurned(Event.wheel);
		break;
	case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
		if (Event.gbutton.button == SDL_GAMEPAD_BUTTON_START)
		{
			const INT Pad = Client->FindGamepad(Event.gbutton.which);
			if (Pad != INDEX_NONE)
				Client->PressedStart |= 1 << Pad;
		}
		break;
	case SDL_EVENT_GAMEPAD_SENSOR_UPDATE:
		Client->GamepadTurned(Event.gsensor);
		break;
	case SDL_EVENT_GAMEPAD_ADDED:
		Client->AddGamepad(Event.gdevice.which);
		break;
	case SDL_EVENT_GAMEPAD_REMOVED:
		Client->RemoveGamepad(Event.gdevice.which);
		break;
	default:
		break;
	}
}

void USDLViewport::KeyPressed(const SDL_KeyboardEvent& Event)
{
	if (Event.scancode == SDL_SCANCODE_G && (Event.mod & SDL_KMOD_CTRL))
	{
		SetMouseCapture(!(MouseStateKnown && MouseCaptured), 1, 0);
		return;
	}
	if (Event.scancode == SDL_SCANCODE_RETURN && (Event.mod & SDL_KMOD_ALT))
	{
		ToggleFullscreen();
		return;
	}

	if (IsTyping() && UseClipboard(Event))
		return;

	// A held key counts once, except those that move through a text or delete it.
	const EInputKey Key = KeyOf(Event.scancode);
	const bool EditsText = Key == IK_Backspace || Key == IK_Delete || Key == IK_Left || Key == IK_Right ||
		Key == IK_Up || Key == IK_Down || Key == IK_PageUp || Key == IK_PageDown;
	if (!Event.repeat || (EditsText && IsTyping()))
		Send(Key, IST_Press);

	LatinCharacter = Event.key < 128 ? (TCHAR)Event.key : 0;
	// The press may have opened a text. Its characters arrive as SDL_EVENT_TEXT_INPUT.
	if (UpdateTextInput())
		return;
	if (Event.key >= 32 && Event.key != 127 && Event.key < 256 && Key != IK_Insert && Key != IK_Delete)
		GetOuterUSDLClient()->Engine->Key(this, Key, (TCHAR)Event.key);
}

// Ctrl+C, X and V while there is something to write. A paste arrives like typed characters, so every text takes only what
// it allows. Copying and cutting is up to the text, which gets the old control characters for it. Returns whether the
// key was one of them.
bool USDLViewport::UseClipboard(const SDL_KeyboardEvent& Event)
{
	enum { Copy = 3, Cut = 24 };
	const bool Control = (Event.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)) && !(Event.mod & SDL_KMOD_ALT);
	if ((Control && Event.key == SDLK_V) || ((Event.mod & SDL_KMOD_SHIFT) && Event.key == SDLK_INSERT))
	{
		const size_t Longest = 1024;		// Of no use to any text of the game, but a clipboard can hold a whole book.
		if (char* const Clipboard = SDL_GetClipboardText())
		{
			std::string Text(Clipboard);
			SDL_free(Clipboard);
			if (Text.size() > Longest)
				Text.resize(Longest);
			LatinCharacter = 0;
			TextWritten(Text.c_str());
		}
		return true;
	}
	if (Control && (Event.key == SDLK_C || Event.key == SDLK_X))
	{
		const TCHAR Character = Event.key == SDLK_C ? Copy : Cut;
		GetOuterUSDLClient()->Engine->Key(this, (EInputKey)Character, Character);
		return true;
	}
	return false;
}

void USDLViewport::TextWritten(const char* Text)
{
	while (Uint32 Character = SDL_StepUTF8(&Text, NULL))
	{
		// Texts only have the letters of the language, apart from the chat. The Latin one on the same key shows at
		// least that the layout is the wrong one.
		UInteractionMaster* const Master = GetOuterUSDLClient()->InteractionMaster;
		const FString Foreign = appMarkedLetter(Character);
		if (const TCHAR Letter = appLetterFromUnicode(Character))
			Character = (BYTE)Letter;
		else if (Foreign.Len() && Master && Master->TypeForeignLetter(Foreign))
			continue;
		else
			Character = SDL_GetModState() & SDL_KMOD_SHIFT ? appToUpper(LatinCharacter) : LatinCharacter;
		if (Character >= 32 && Character != 127)
			GetOuterUSDLClient()->Engine->Key(this, (EInputKey)Character, (TCHAR)Character);
	}
}

void USDLViewport::MouseMoved(const SDL_MouseMotionEvent& Event, FMotion& Motion)
{
	Motion.Moved = true;
	if (IsMouseRelative())
	{
		// Wayland reports fractional motion; it is kept until the whole batch is summed.
		Motion.SteerX += Event.xrel;
		Motion.SteerY += Event.yrel;
		return;
	}
	WindowsMouseX = Event.x * SDLPixelDensity(Window);
	WindowsMouseY = Event.y * SDLPixelDensity(Window);
	if (MouseStateKnown && MouseCaptured)
	{
		Motion.PointX += Event.xrel;
		Motion.PointY += Event.yrel;
	}
}

void USDLViewport::WheelTurned(const SDL_MouseWheelEvent& Event)
{
	// Whole notches only: high resolution wheels send fractions, tilting sends none.
	// Press then release: the lists of the menus scroll on the release.
	const EInputKey Key = Event.integer_y > 0 ? IK_MouseWheelUp : IK_MouseWheelDown;
	for (INT Notch = Abs(Event.integer_y); Notch > 0; --Notch)
	{
		Send(Key, IST_Press);
		Send(Key, IST_Release);
	}
	GetOuterUSDLClient()->Engine->MouseWheel(this, 0, (INT)Event.y);
}

void USDLViewport::SendMotion(const FMotion& Motion)
{
	WindowsMouseX = Clamp(WindowsMouseX + Motion.SteerX, 0.f, (FLOAT)SizeX);
	WindowsMouseY = Clamp(WindowsMouseY + Motion.SteerY, 0.f, (FLOAT)SizeY);
	const FLOAT X = Motion.SteerX + Motion.PointX, Y = Motion.SteerY + Motion.PointY;
	if (X)
		Send(IK_MouseX, IST_Axis, X);
	if (Y)
		Send(IK_MouseY, IST_Axis, -Y);
	GetOuterUSDLClient()->Engine->MouseDelta(this, 0, X, Y);
	if (!IsRealtime())
		Repaint(1);
}

// Buttons are Joy1 to Joy16. A hat takes the last four, in the order up, down, left, right.
void USDLViewport::ReadJoystick(FLOAT DeltaSeconds)
{
	guard(USDLViewport::ReadJoystick);
	const USDLClient* Client = GetOuterUSDLClient();
	SDL_Joystick* Joystick = Client->Joystick;
	SDL_UpdateJoysticks();

	const INT AllButtons = 16, HatButtons = 4;
	const bool HasHat = !Client->IgnoreHat && Client->JoystickHatNumber < SDL_GetNumJoystickHats(Joystick);
	const INT Buttons = Min(SDL_GetNumJoystickButtons(Joystick), HasHat ? AllButtons - HatButtons : AllButtons);
	DWORD Down = 0;
	for (INT Button = 0; Button < Buttons; ++Button)
		if (SDL_GetJoystickButton(Joystick, Button))
			Down |= 1 << Button;
	if (HasHat)
	{
		static const Uint8 Directions[HatButtons] = { SDL_HAT_UP, SDL_HAT_DOWN, SDL_HAT_LEFT, SDL_HAT_RIGHT };
		const Uint8 Hat = SDL_GetJoystickHat(Joystick, Client->JoystickHatNumber);
		for (INT Direction = 0; Direction < HatButtons; ++Direction)
			if (Hat & Directions[Direction])
				Down |= 1 << (AllButtons - HatButtons + Direction);
	}
	for (INT Button = 0; Button < AllButtons; ++Button)
	{
		const EInputKey Key = (EInputKey)(IK_Joy1 + Button);
		const bool IsDown = (Down & (1 << Button)) != 0;
		if (IsDown != (Input->KeyDown(Key) != 0))
			Send(Key, IsDown ? IST_Press : IST_Release);
	}

	static const EInputKey Axes[] = { IK_JoyX, IK_JoyY, IK_JoyZ, IK_JoyR, IK_JoyU, IK_JoyV, IK_JoySlider1, IK_JoySlider2 };
	for (INT Axis = 0; Axis < Min<INT>(SDL_GetNumJoystickAxes(Joystick), ARRAY_COUNT(Axes)); ++Axis)
		Input->DirectAxis(Axes[Axis], SDL_GetJoystickAxis(Joystick, Axis) / 32767.f, DeltaSeconds);
	unguard;
}
