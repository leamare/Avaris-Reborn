// Bindings name keys by their place on a US keyboard, whatever layout is active.
static EInputKey MapSDLKey(SDL_Scancode Scancode)
{
	switch (Scancode)
	{
	case SDL_SCANCODE_BACKSPACE: return IK_Backspace;
	case SDL_SCANCODE_TAB: return IK_Tab;
	case SDL_SCANCODE_RETURN: return IK_Enter;
	case SDL_SCANCODE_PAUSE: return IK_Pause;
	case SDL_SCANCODE_GRAVE: return IK_Tilde;
	case SDL_SCANCODE_ESCAPE: return IK_Escape;
	case SDL_SCANCODE_DELETE: return IK_Delete;
	case SDL_SCANCODE_INSERT: return IK_Insert;
	case SDL_SCANCODE_HOME: return IK_Home;
	case SDL_SCANCODE_END: return IK_End;
	case SDL_SCANCODE_PAGEUP: return IK_PageUp;
	case SDL_SCANCODE_PAGEDOWN: return IK_PageDown;
	case SDL_SCANCODE_LEFT: return IK_Left;
	case SDL_SCANCODE_RIGHT: return IK_Right;
	case SDL_SCANCODE_UP: return IK_Up;
	case SDL_SCANCODE_DOWN: return IK_Down;
	case SDL_SCANCODE_LSHIFT: return IK_LShift;
	case SDL_SCANCODE_RSHIFT: return IK_RShift;
	case SDL_SCANCODE_LCTRL: return IK_LControl;
	case SDL_SCANCODE_RCTRL: return IK_RControl;
	case SDL_SCANCODE_LALT: return IK_Alt;
	case SDL_SCANCODE_RALT: return IK_Alt;
	case SDL_SCANCODE_KP_ENTER: return IK_Enter;
	case SDL_SCANCODE_KP_0: return IK_NumPad0;
	case SDL_SCANCODE_KP_1: return IK_NumPad1;
	case SDL_SCANCODE_KP_2: return IK_NumPad2;
	case SDL_SCANCODE_KP_3: return IK_NumPad3;
	case SDL_SCANCODE_KP_4: return IK_NumPad4;
	case SDL_SCANCODE_KP_5: return IK_NumPad5;
	case SDL_SCANCODE_KP_6: return IK_NumPad6;
	case SDL_SCANCODE_KP_7: return IK_NumPad7;
	case SDL_SCANCODE_KP_8: return IK_NumPad8;
	case SDL_SCANCODE_KP_9: return IK_NumPad9;
	case SDL_SCANCODE_KP_MULTIPLY: return IK_GreyStar;
	case SDL_SCANCODE_KP_PLUS: return IK_GreyPlus;
	case SDL_SCANCODE_KP_MINUS: return IK_GreyMinus;
	case SDL_SCANCODE_KP_PERIOD: return IK_NumPadPeriod;
	case SDL_SCANCODE_KP_DIVIDE: return IK_GreySlash;
	case SDL_SCANCODE_SPACE: return IK_Space;
	case SDL_SCANCODE_0: return IK_0;
	case SDL_SCANCODE_MINUS: return IK_Minus;
	case SDL_SCANCODE_EQUALS: return IK_Equals;
	case SDL_SCANCODE_LEFTBRACKET: return IK_LeftBracket;
	case SDL_SCANCODE_RIGHTBRACKET: return IK_RightBracket;
	case SDL_SCANCODE_BACKSLASH: return IK_Backslash;
	case SDL_SCANCODE_SEMICOLON: return IK_Semicolon;
	case SDL_SCANCODE_APOSTROPHE: return IK_SingleQuote;
	case SDL_SCANCODE_COMMA: return IK_Comma;
	case SDL_SCANCODE_PERIOD: return IK_Period;
	case SDL_SCANCODE_SLASH: return IK_Slash;
	case SDL_SCANCODE_CAPSLOCK: return IK_CapsLock;
	case SDL_SCANCODE_NUMLOCKCLEAR: return IK_NumLock;
	case SDL_SCANCODE_SCROLLLOCK: return IK_ScrollLock;
	case SDL_SCANCODE_PRINTSCREEN: return IK_PrintScrn;
	default: break;
	}
	if (Scancode >= SDL_SCANCODE_F1 && Scancode <= SDL_SCANCODE_F12)
		return (EInputKey)(IK_F1 + Scancode - SDL_SCANCODE_F1);
	if (Scancode >= SDL_SCANCODE_A && Scancode <= SDL_SCANCODE_Z)
		return (EInputKey)(IK_A + Scancode - SDL_SCANCODE_A);
	if (Scancode >= SDL_SCANCODE_1 && Scancode <= SDL_SCANCODE_9)
		return (EInputKey)(IK_1 + Scancode - SDL_SCANCODE_1);
	return IK_None;
}

static EInputKey MapSDLMouseButton(Uint8 Button)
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

void USDLViewport::UpdateInput(UBOOL Reset, FLOAT DeltaSeconds)
{
	guard(USDLViewport::UpdateInput);
	USDLClient* Client = GetOuterUSDLClient();
	UpdateMouseMode();
	if (Client->UseJoystick && USDLClient::Joystick)
	{
		SDL_UpdateJoysticks();
		for (INT Index = 0; Index < USDLClient::JoystickButtons; ++Index)
		{
			INT Button = IK_Joy1 + Index;
			UBOOL Down = SDL_GetJoystickButton(USDLClient::Joystick, Index) != 0;
			if (!Input->KeyDown(Button) && Down)
				CauseInputEvent(Button, IST_Press);
			else if (Input->KeyDown(Button) && !Down)
				CauseInputEvent(Button, IST_Release);
		}
		static const EInputKey Axes[] = {IK_JoyX, IK_JoyY, IK_JoyZ, IK_JoyR, IK_JoyU, IK_JoyV, IK_JoySlider1, IK_JoySlider2};
		for (INT Index = 0; Index < USDLClient::JoystickAxes; ++Index)
			Input->DirectAxis(Axes[Index], SDL_GetJoystickAxis(USDLClient::Joystick, Index) / 32767.f, DeltaSeconds);
	}

	UBOOL MouseMoved = false;
	UBOOL JoyHatMoved = false;
	// Wayland reports fractional motion; keep it until the whole batch is summed.
	FLOAT DX = 0.f;
	FLOAT DY = 0.f;
	FLOAT MenuDX = 0.f;
	FLOAT MenuDY = 0.f;
	EInputKey ThisJoyHat = IK_None;
	UpdateTextInput();
	SDL_Event Event;
	while (SDL_PollEvent(&Event))
	{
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
			if (Event.key.scancode == SDL_SCANCODE_G && (Event.key.mod & SDL_KMOD_CTRL))
			{
				SetMouseCapture(MouseCaptureState != 1, 1, 0);
				break;
			}
			if (Event.key.scancode == SDL_SCANCODE_RETURN && (Event.key.mod & SDL_KMOD_ALT))
			{
				ToggleFullscreen();
				break;
			}
			{
				EInputKey Key = MapSDLKey(Event.key.scancode);
				RepeatTimer = appSeconds();
				LastKey = true;
				const bool EditsText = Key == IK_Backspace || Key == IK_Delete || Key == IK_Left || Key == IK_Right ||
					Key == IK_Up || Key == IK_Down || Key == IK_PageUp || Key == IK_PageDown;
				if (Key != IK_None && (!Event.key.repeat || (EditsText && IsTyping())))
					CauseInputEvent(Key, IST_Press);
				if (UpdateTextInput())
				{
					// The characters arrive as SDL_EVENT_TEXT_INPUT.
					KeyRepeatKey = IK_None;
					KeyRepeatUnicode = Event.key.key < 128 ? (TCHAR)Event.key.key : 0;
					break;
				}
				KeyRepeatKey = Key;
				KeyRepeatUnicode = (TCHAR)Event.key.key;
				if (Event.key.scancode != SDL_SCANCODE_DELETE && Event.key.scancode != SDL_SCANCODE_INSERT &&
					Event.key.key >= 32 && Event.key.key < 272)
					Client->Engine->Key(this, Key, (TCHAR)Event.key.key);
				else
				{
					KeyRepeatKey = IK_None;
					KeyRepeatUnicode = 0;
				}
			}
			break;
		case SDL_EVENT_TEXT_INPUT:
			for (const char* Text = Event.text.text; Uint32 Character = SDL_StepUTF8(&Text, NULL); )
			{
				// Neither the strings nor the fonts of the game have other letters. The Latin one on the
				// same key shows at least that the layout is the wrong one.
				if (Character >= 256)
					Character = SDL_GetModState() & SDL_KMOD_SHIFT ? appToUpper(KeyRepeatUnicode) : KeyRepeatUnicode;
				if (Character >= 32 && Character != 127 && Character < 256)
					Client->Engine->Key(this, (EInputKey)Character, (TCHAR)Character);
			}
			break;
		case SDL_EVENT_KEY_UP:
			CauseInputEvent(MapSDLKey(Event.key.scancode), IST_Release);
			KeyRepeatKey = IK_None;
			KeyRepeatUnicode = 0;
			break;
		case SDL_EVENT_MOUSE_MOTION:
			if (SDL_GetWindowRelativeMouseMode(Window))
			{
				DX += Event.motion.xrel;
				DY += Event.motion.yrel;
			}
			else
			{
				WindowsMouseX = Event.motion.x * SDLPixelDensity(Window);
				WindowsMouseY = Event.motion.y * SDLPixelDensity(Window);
				if (MouseCaptureState == 1)
				{
					MenuDX += Event.motion.xrel;
					MenuDY += Event.motion.yrel;
				}
			}
			MouseMoved = true;
			break;
		case SDL_EVENT_MOUSE_BUTTON_DOWN:
		case SDL_EVENT_MOUSE_BUTTON_UP:
			{
				EInputKey Button = MapSDLMouseButton(Event.button.button);
				if (Button != IK_None)
					CauseInputEvent(Button, Event.type == SDL_EVENT_MOUSE_BUTTON_DOWN ? IST_Press : IST_Release);
			}
			break;
		case SDL_EVENT_MOUSE_WHEEL:
			// Whole notches only: high resolution wheels send fractions, tilting sends none.
			// Press then release, like WinDrv: GUI lists scroll on the release.
			for (INT Notch = Abs(Event.wheel.integer_y); Notch > 0; --Notch)
			{
				const EInputKey Wheel = Event.wheel.integer_y > 0 ? IK_MouseWheelUp : IK_MouseWheelDown;
				CauseInputEvent(Wheel, IST_Press);
				CauseInputEvent(Wheel, IST_Release);
			}
			Client->Engine->MouseWheel(this, 0, Event.wheel.y);
			break;
		case SDL_EVENT_GAMEPAD_ADDED:
			Client->AddGamepad(Event.gdevice.which);
			break;
		case SDL_EVENT_GAMEPAD_REMOVED:
			Client->RemoveGamepad(Event.gdevice.which);
			break;
		case SDL_EVENT_JOYSTICK_HAT_MOTION:
			JoyHatMoved = true;
			switch (Event.jhat.value)
			{
			case SDL_HAT_UP: ThisJoyHat = IK_Joy13; break;
			case SDL_HAT_DOWN: ThisJoyHat = IK_Joy14; break;
			case SDL_HAT_LEFT: ThisJoyHat = IK_Joy15; break;
			case SDL_HAT_RIGHT: ThisJoyHat = IK_Joy16; break;
			default: ThisJoyHat = IK_None; break;
			}
			break;
		default:
			break;
		}
	}

	// A device that is read as a plain joystick is not a gamepad as well.
	if (!Reset && !Client->UseJoystick)
		UpdateGamepad(DeltaSeconds);

	if (MouseMoved)
	{
		WindowsMouseX += DX;
		WindowsMouseY += DY;
		WindowsMouseX = Clamp(WindowsMouseX, 0.f, (FLOAT)SizeX);
		WindowsMouseY = Clamp(WindowsMouseY, 0.f, (FLOAT)SizeY);
		DX += MenuDX;
		DY += MenuDY;
		if (DX)
			CauseInputEvent(IK_MouseX, IST_Axis, DX);
		if (DY)
			CauseInputEvent(IK_MouseY, IST_Axis, -DY);
		if (!Client->InMenuLoop)
			Client->Engine->MouseDelta(this, 0, DX, DY);
		if (!IsRealtime())
			Repaint(1);
	}
	if (LastJoyHat != ThisJoyHat && JoyHatMoved)
	{
		if (LastJoyHat)
			CauseInputEvent(LastJoyHat, IST_Release);
		if (ThisJoyHat)
			CauseInputEvent(ThisJoyHat, IST_Press);
		LastJoyHat = ThisJoyHat;
	}
	if (LastKey && appSeconds() - RepeatTimer < 0.5)
		return;
	LastKey = false;
	if (appSeconds() - RepeatTimer < 0.1)
		return;
	RepeatTimer = appSeconds();
	if (KeyRepeatKey)
	{
		if (KeyRepeatKey == IK_Backspace)
		{
			CauseInputEvent(IK_Backspace, IST_Press);
			CauseInputEvent(IK_Backspace, IST_Release);
		}
		else
			Client->Engine->Key(this, (EInputKey)KeyRepeatKey, KeyRepeatUnicode);
	}
	unguard;
}
