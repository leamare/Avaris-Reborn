#include "SDLDrv.h"
#include "NativeBinding.h"
#include "SDLStartupScreens.h"
#include "SDLVideoMode.h"

// The engine keeps one byte for a character, the clipboard of the system holds UTF-8.
static void WriteClipboard(const TCHAR* Text)
{
	TArray<char> Encoded;
	for (; *Text; ++Text)
	{
		const FLetterPage Page(Text);
		char Bytes[4];
		const char* const End = SDL_UCS4ToUTF8(appLetterToUnicode(*Text), Bytes);
		for (const char* Byte = Bytes; Byte < End; ++Byte)
			Encoded.AddItem(*Byte);
	}
	Encoded.AddItem(0);
	if (!SDL_SetClipboardText(&Encoded(0)))
		debugf(NAME_Warning, TEXT("The clipboard cannot be written: %s"), appFromAnsi(SDL_GetError()));
}

static FString ReadClipboard()
{
	FString Text;
	if (char* Encoded = SDL_GetClipboardText())
	{
		const char* Position = Encoded;
		while (const Uint32 Letter = SDL_StepUTF8(&Position, nullptr))
		{
			const TCHAR Character[] = { appLetterFromUnicode(Letter), 0 };
			Text += *Character ? Character : TEXT("?");
		}
		SDL_free(Encoded);
	}
	return Text;
}

static void ShareClipboard(bool bShared)
{
	GWriteClipboard = bShared ? WriteClipboard : NULL;
	GReadClipboard = bShared ? ReadClipboard : NULL;
}

void USDLClient::StaticConstructor()
{
	guard(USDLClient::StaticConstructor);
	Script::Setting<UBoolProperty>(this, TEXT("StartupFullscreen"), StartupFullscreen, TEXT("Display"));
	Script::Setting<UBoolProperty>(this, TEXT("ShowStartupScreens"), ShowStartupScreens, TEXT("Display"));
	Script::Setting<UBoolProperty>(this, TEXT("UseJoystick"), UseJoystick, TEXT("Joystick"));
	Script::Setting<UBoolProperty>(this, TEXT("IgnoreHat"), IgnoreHat, TEXT("Joystick"));
	Script::Setting<UIntProperty>(this, TEXT("JoystickNumber"), JoystickNumber, TEXT("Joystick"));
	Script::Setting<UIntProperty>(this, TEXT("JoystickHatNumber"), JoystickHatNumber, TEXT("Joystick"));

	// Configurations written before the setting existed do not mention it.
	GetClass()->GetDefaultObject<USDLClient>()->ShowStartupScreens = 1;
	unguard;
}

void USDLClient::Init(UEngine* InEngine)
{
	guard(USDLClient::Init);
	UClient::Init(InEngine);

	// The identifier links the windows to avaris.desktop.
	SDL_SetAppMetadata(AVARIS_WINDOW_TITLE, nullptr, "avaris");
	if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_JOYSTICK | SDL_INIT_GAMEPAD))
		appErrorf(TEXT("SDL does not start: %s"), appFromAnsi(SDL_GetError()));
	// Gives the display its own mode back however the program ends.
	atexit([] { SDL_QuitSubSystem(SDL_INIT_VIDEO); });
	ShareClipboard(true);

	PostEditChange();
	const TCHAR* CommandLine = appCmdLine();
	if (ParseParam(CommandLine, TEXT("defaultres")))
	{
		WindowedViewportX = FullscreenViewportX = 640;
		WindowedViewportY = FullscreenViewportY = 480;
	}
	if (UseJoystick)
		OpenJoystick();

	if (ShowStartupScreens && FSDLStartupScreens::Wanted())
	{
		StartupScreens = new FSDLStartupScreens(this);
		StartupScreens->Begin(WindowedViewportX, WindowedViewportY, StartupFullscreen && !ParseParam(CommandLine, TEXT("windowed")));
	}
	debugf(NAME_Init, TEXT("Client initialized"));
	unguard;
}

void USDLClient::Destroy()
{
	guard(USDLClient::Destroy);
	ShareClipboard(false);
	delete StartupScreens;
	StartupScreens = nullptr;
	for (INT Index = Viewports.Num() - 1; Index >= 0; --Index)
		if (Viewports(Index))
			Viewports(Index)->CloseWindow();
	if (Joystick)
		SDL_CloseJoystick(Joystick);
	Joystick = nullptr;
	for (SDL_Gamepad*& Gamepad : Gamepads)
	{
		if (Gamepad)
			SDL_CloseGamepad(Gamepad);
		Gamepad = nullptr;
	}
	Super::Destroy();
	SDL_QuitSubSystem(SDL_INIT_VIDEO | SDL_INIT_JOYSTICK | SDL_INIT_GAMEPAD);
	debugf(NAME_Exit, TEXT("Client shut down"));
	unguard;
}

// Not guarded: an error is already being handled.
void USDLClient::ShutdownAfterError()
{
	ShareClipboard(false);
	debugf(NAME_Exit, TEXT("Executing USDLClient::ShutdownAfterError"));
	if (Engine && Engine->Audio)
		Engine->Audio->ConditionalShutdownAfterError();
	for (INT Index = Viewports.Num() - 1; Index >= 0; --Index)
		Viewports(Index)->ConditionalShutdownAfterError();
	Super::ShutdownAfterError();
	if (SDL_WasInit(SDL_INIT_VIDEO))
		SDL_Quit();
}

UViewport* USDLClient::NewViewport(const FName Name)
{
	guard(USDLClient::NewViewport);
	return new(this, Name) USDLViewport;
	unguard;
}

// Draws the viewports that run in real time and those that something has changed.
void USDLClient::Tick(FLOAT)
{
	guard(USDLClient::Tick);
	if (GIsEditor)
		return;				// It draws its window itself.
	LetPlayersJoin();
	if (Viewports.Num() > 1 && static_cast<USDLViewport*>(Viewports(1))->Host)
	{
		DrawSharedWindow();
		return;
	}
	for (INT Index = 0; Index < Viewports.Num(); ++Index)
	{
		UViewport* Viewport = Viewports(Index);
		if (Viewport->SizeX && Viewport->SizeY && (Viewport->IsRealtime() || Viewport->DirtyViewport))
			Viewport->Repaint(Viewport->DirtyViewport != -1);
	}
	unguard;
}

// All views together are one picture. The menus lie over the players.
void USDLClient::DrawSharedWindow()
{
	guard(USDLClient::DrawSharedWindow);
	UBOOL Pending = 0;
	for (INT Index = 0; Index < Viewports.Num(); ++Index)
	{
		Pending |= Viewports(Index)->PendingFrame;
		Viewports(Index)->PendingFrame = 0;
	}
	if (Pending)
	{
		Viewports(0)->PendingFrame = 1;
		Viewports(0)->Present();
	}
	for (const bool Overlay : { false, true })
		for (INT Index = 0; Index < Viewports.Num(); ++Index)
		{
			UViewport* Viewport = Viewports(Index);
			if (Overlay)
				Viewport->UsingGamepad = Viewports(0)->UsingGamepad;	// The prompts of the menus are for all.
			if (SplitScreenMgr->IsOverlayViewport(Viewport) == Overlay && Viewport->Actor && !Viewport->bDisableDraw && Viewport->SizeX > 0 && Viewport->SizeY > 0)
				Viewport->Repaint(1);
		}
	unguard;
}

// Start on a gamepad that nobody plays with brings another player, where the menu allows it.
void USDLClient::LetPlayersJoin()
{
	guard(USDLClient::LetPlayersJoin);
	const DWORD Pressed = PressedStart;
	PressedStart = 0;
	for (INT Pad = 0; Pad < ARRAY_COUNT(Gamepads); ++Pad)
	{
		bool Free = (Pressed & (1 << Pad)) != 0;
		for (INT Index = 0; Index < Viewports.Num(); ++Index)
			Free = Free && Viewports(Index)->GamepadID != Pad;
		if (Free)
			BeginSplitScreen(Pad);
	}
	unguard;
}

// At most one viewport is the current one; none is with null.
void USDLClient::MakeCurrent(UViewport* Viewport)
{
	guard(USDLClient::MakeCurrent);
	for (INT Index = 0; Index < Viewports.Num(); ++Index)
	{
		UViewport* Other = Viewports(Index);
		if (Other == Viewport || !Other->Current)
			continue;
		Other->Current = 0;
		Other->UpdateWindowFrame();
	}
	if (Viewport)
	{
		LastCurrent = Viewport;
		Viewport->Current = 1;
		Viewport->UpdateWindowFrame();
	}
	unguard;
}

void USDLClient::GetInitScreenSize(INT& SizeX, INT& SizeY)
{
	guard(USDLClient::GetInitScreenSize);
	USDLViewport* First = Viewports.Num() ? static_cast<USDLViewport*>(Viewports(0)) : nullptr;
	if (First && First->Window && SDL_GetWindowSizeInPixels(First->Window, &SizeX, &SizeY) && SizeX > 0 && SizeY > 0)
	{
		SizeX = Align(SizeX, 2);
		return;
	}
	const bool Fullscreen = First && First->IsFullscreen();
	SizeX = Fullscreen ? FullscreenViewportX : WindowedViewportX;
	SizeY = Fullscreen ? FullscreenViewportY : WindowedViewportY;
	if (SizeX <= 0 || SizeY <= 0)
	{
		SizeX = 1280;
		SizeY = 720;
		SDLGetDesktopPixels(SizeX, SizeY);
	}
	unguard;
}

// The one device that JoystickNumber names. Its buttons are Joy1 to Joy16 by their number.
void USDLClient::OpenJoystick()
{
	guard(USDLClient::OpenJoystick);
	INT Count = 0;
	SDL_JoystickID* Ids = SDL_GetJoysticks(&Count);
	if (Count > 0)
	{
		if (JoystickNumber < 0 || JoystickNumber >= Count)
		{
			debugf(NAME_Init, TEXT("There is no joystick %i, taking the first"), JoystickNumber);
			JoystickNumber = 0;
		}
		Joystick = SDL_OpenJoystick(Ids[JoystickNumber]);
	}
	SDL_free(Ids);
	if (!Joystick)
	{
		debugf(NAME_Init, TEXT("No joystick to use: %s"), Count > 0 ? appFromAnsi(SDL_GetError()) : TEXT("none is connected"));
		return;
	}
	const INT Hats = SDL_GetNumJoystickHats(Joystick);
	if (JoystickHatNumber < 0 || JoystickHatNumber >= Hats)
		JoystickHatNumber = 0;
	const char* Name = SDL_GetJoystickName(Joystick);
	debugf(NAME_Init, TEXT("Joystick %i: %s, %i buttons, %i axes, %i hats"), JoystickNumber, appFromAnsi(Name ? Name : "unknown"),
		SDL_GetNumJoystickButtons(Joystick), SDL_GetNumJoystickAxes(Joystick), Hats);
	unguard;
}

// SDL knows the buttons of gamepads, so they need no setup. It announces those that are there at the start as well.
void USDLClient::AddGamepad(SDL_JoystickID Id)
{
	guard(USDLClient::AddGamepad);
	for (INT Index = 0; Index < ARRAY_COUNT(Gamepads); ++Index)
	{
		if (Gamepads[Index])
			continue;
		Gamepads[Index] = SDL_OpenGamepad(Id);
		Gyros[Index] = {};
		if (Gamepads[Index])
			debugf(NAME_Init, TEXT("Gamepad %i: %s"), Index, appFromAnsi(SDL_GetGamepadName(Gamepads[Index])));
		else
			debugf(NAME_Warning, TEXT("Couldn't open gamepad: %s"), appFromAnsi(SDL_GetError()));
		return;
	}
	unguard;
}

void USDLClient::RemoveGamepad(SDL_JoystickID Id)
{
	guard(USDLClient::RemoveGamepad);
	for (INT Index = 0; Index < ARRAY_COUNT(Gamepads); ++Index)
	{
		if (!Gamepads[Index] || SDL_GetGamepadID(Gamepads[Index]) != Id)
			continue;
		debugf(NAME_Init, TEXT("Gamepad %i removed"), Index);
		SDL_CloseGamepad(Gamepads[Index]);
		Gamepads[Index] = nullptr;
	}
	unguard;
}

INT USDLClient::FindGamepad(SDL_JoystickID Id) const
{
	for (INT Index = 0; Index < ARRAY_COUNT(Gamepads); ++Index)
		if (Gamepads[Index] && SDL_GetGamepadID(Gamepads[Index]) == Id)
			return Index;
	return INDEX_NONE;
}

// Adds up what the gyroscope says, which is more often than there are frames.
void USDLClient::GamepadTurned(const SDL_GamepadSensorEvent& Event)
{
	guard(USDLClient::GamepadTurned);
	const INT Index = FindGamepad(Event.which);
	if (Index == INDEX_NONE || Event.sensor != SDL_SENSOR_GYRO)
		return;
	auto& Gyro = Gyros[Index];
	const Uint64 Time = Event.sensor_timestamp ? Event.sensor_timestamp : Event.timestamp;
	const Uint64 Passed = Gyro.Time && Time > Gyro.Time ? Time - Gyro.Time : 0;
	Gyro.Time = Time;
	const Uint64 Longest = 100000000;					// After a gap nobody knows how it was turned.
	if (Passed > Longest)
		return;

	// A gamepad that lies still is never quite silent. What is slower than a degree in a second counts less and less.
	const FLOAT Quiet = PI / 180.f;
	const FLOAT Speed = appSqrt(Square(Event.data[0]) + Square(Event.data[1]));
	const FLOAT Seconds = Passed * 1e-9f * Min(Speed / Quiet, 1.f);
	Gyro.X -= Event.data[1] * Seconds;					// SDL counts against the clock: to the left and up.
	Gyro.Y += Event.data[0] * Seconds;
	unguard;
}

UBOOL USDLClient::ReadGamepad(INT Index, FGamepadState& State)
{
	guard(USDLClient::ReadGamepad);
	SDL_Gamepad* Gamepad = Gamepads[Index];
	if (!Gamepad)
		return 0;

	// The shoulder buttons are where later controllers have the black and white button.
	static const SDL_GamepadButton Buttons[FGamepadState::NUM_BUTTONS] =
	{
		SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_EAST, SDL_GAMEPAD_BUTTON_WEST, SDL_GAMEPAD_BUTTON_NORTH,
		SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER,
		SDL_GAMEPAD_BUTTON_INVALID, SDL_GAMEPAD_BUTTON_INVALID,	// The triggers, which are axes.
		SDL_GAMEPAD_BUTTON_DPAD_UP, SDL_GAMEPAD_BUTTON_DPAD_DOWN, SDL_GAMEPAD_BUTTON_DPAD_LEFT, SDL_GAMEPAD_BUTTON_DPAD_RIGHT,
		SDL_GAMEPAD_BUTTON_START, SDL_GAMEPAD_BUTTON_BACK,
		SDL_GAMEPAD_BUTTON_LEFT_STICK, SDL_GAMEPAD_BUTTON_RIGHT_STICK,
	};
	for (INT Button = 0; Button < FGamepadState::NUM_BUTTONS; ++Button)
		State.Buttons[Button] = SDL_GetGamepadButton(Gamepad, Buttons[Button]) ? 255 : 0;
	const auto Trigger = [Gamepad](SDL_GamepadAxis Axis) { return (BYTE)(SDL_GetGamepadAxis(Gamepad, Axis) / 129); };
	State.Buttons[IK_Joy7 - IK_Joy1] = Trigger(SDL_GAMEPAD_AXIS_LEFT_TRIGGER);
	State.Buttons[IK_Joy8 - IK_Joy1] = Trigger(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER);

	const auto Stick = [Gamepad](SDL_GamepadAxis Axis) { return SDL_GetGamepadAxis(Gamepad, Axis) / 32768.f; };
	State.LeftX = Stick(SDL_GAMEPAD_AXIS_LEFTX);
	State.LeftY = -Stick(SDL_GAMEPAD_AXIS_LEFTY);
	State.RightX = Stick(SDL_GAMEPAD_AXIS_RIGHTX);
	State.RightY = -Stick(SDL_GAMEPAD_AXIS_RIGHTY);

	// It costs the battery of the gamepad something, so it is off as long as nobody wants it.
	const bool WantsGyro = GyroAim != GYROAIM_Off;
	if (SDL_GamepadSensorEnabled(Gamepad, SDL_SENSOR_GYRO) != WantsGyro && SDL_GamepadHasSensor(Gamepad, SDL_SENSOR_GYRO))
		SDL_SetGamepadSensorEnabled(Gamepad, SDL_SENSOR_GYRO, WantsGyro);
	State.TurnedX = Gyros[Index].X;
	State.TurnedY = Gyros[Index].Y;
	Gyros[Index].X = Gyros[Index].Y = 0.f;

	const SDL_GamepadType Type = SDL_GetGamepadType(Gamepad);
	State.IsPlayStation = Type == SDL_GAMEPAD_TYPE_PS3 || Type == SDL_GAMEPAD_TYPE_PS4 || Type == SDL_GAMEPAD_TYPE_PS5;
	return 1;
	unguard;
}

void USDLClient::RumbleGamepad(INT Index, _WORD LeftMotor, _WORD RightMotor)
{
	guard(USDLClient::RumbleGamepad);
	// Ends by itself if the game stops updating it, for example while it loads.
	if (Gamepads[Index])
		SDL_RumbleGamepad(Gamepads[Index], LeftMotor, RightMotor, 250);
	unguard;
}
