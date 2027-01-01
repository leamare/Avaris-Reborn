// What the window driver tells the engine about keys, the mouse and controllers, from events put into SDL's queue.
#include "Engine.h"
#include "SDLDrv.h"
#include "Messages.h"
#include "FConfigCacheIni.h"
#include <cerrno>
#include "SystemFiles.h"

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <string>

static FSystemFileManager FileManager;

static std::string Seen;

static void Note(const char* Format, ...)
{
	char Text[128];
	va_list Arguments;
	va_start(Arguments, Format);
	std::vsnprintf(Text, sizeof(Text), Format, Arguments);
	va_end(Arguments);
	Seen += Text;
}

// The engine itself is not started, it only writes down what it is told.
class FRecordingEngine : public UGameEngine
{
public:
	UBOOL Key(UViewport*, EInputKey Key, TCHAR Unicode) override { Note("key(%d) ", (INT)(BYTE)Unicode); return 1; }
	UBOOL InputEvent(UViewport* Viewport, EInputKey Key, EInputAction State, FLOAT Delta) override
	{
		Viewport->Input->PreProcess(Key, State, Delta);
		static const char* const Names[] = { "none", "press", "hold", "release", "axis" };
		if (State == IST_Axis)
			Note("axis(%d,%g) ", (INT)Key, Delta);
		else
			Note("%s(%d) ", Names[State], (INT)Key);
		return 1;
	}
	void MouseWheel(UViewport*, DWORD, INT Delta) override { Note("wheel(%d) ", Delta); }
	void MouseDelta(UViewport*, DWORD, FLOAT DX, FLOAT DY) override { Note("move(%g,%g) ", DX, DY); }
};

static USDLViewport* View;
static INT Failures;

static void Expect(const char* What, const char* Expected)
{
	Seen.clear();
	View->UpdateInput(0, 0.01f);
	while (!Seen.empty() && Seen.back() == ' ')
		Seen.pop_back();
	if (Seen == Expected)
		return;
	++Failures;
	std::fprintf(stderr, "FAIL: %s\n  expected: %s\n  told:     %s\n", What, Expected, Seen.c_str());
}

static void Push(SDL_Event Event)
{
	Event.window.windowID = SDL_GetWindowID(View->Window);
	SDL_PushEvent(&Event);
}

static void PushKey(SDL_Scancode Code, bool Down, SDL_Keymod Modifiers = SDL_KMOD_NONE, bool Repeat = false)
{
	SDL_Event Event = {};
	Event.type = Down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
	Event.key.scancode = Code;
	Event.key.key = SDL_GetKeyFromScancode(Code, SDL_KMOD_NONE, false);
	Event.key.mod = Modifiers;
	Event.key.down = Down;
	Event.key.repeat = Repeat;
	Push(Event);
}

static void PushText(const char* Text)
{
	SDL_Event Event = {};
	Event.type = SDL_EVENT_TEXT_INPUT;
	Event.text.text = Text;
	Push(Event);
}

static void PushMotion(FLOAT X, FLOAT Y, FLOAT DX, FLOAT DY)
{
	SDL_Event Event = {};
	Event.type = SDL_EVENT_MOUSE_MOTION;
	Event.motion.x = X;
	Event.motion.y = Y;
	Event.motion.xrel = DX;
	Event.motion.yrel = DY;
	Push(Event);
}

static void PushButton(Uint8 Button, bool Down)
{
	SDL_Event Event = {};
	Event.type = Down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
	Event.button.button = Button;
	Event.button.down = Down;
	Push(Event);
}

static void Check(const char* What, bool Passed)
{
	if (Passed)
		return;
	++Failures;
	std::fprintf(stderr, "FAIL: %s\n", What);
}

// A controller as SDL sees many of them on Linux: the directional pad is a hat, the triggers are axes.
static SDL_Joystick* AttachController()
{
	SDL_VirtualJoystickDesc Description;
	SDL_INIT_INTERFACE(&Description);
	Description.type = SDL_JOYSTICK_TYPE_UNKNOWN;	// no layout of SDL's own, the one below counts
	Description.vendor_id = 0x1234;
	Description.product_id = 0x5678;
	Description.naxes = 6;
	Description.nbuttons = 11;
	Description.nhats = 1;
	static const SDL_VirtualJoystickSensorDesc Gyroscope = { SDL_SENSOR_GYRO, 100.f };
	Description.nsensors = 1;
	Description.sensors = &Gyroscope;
	Description.name = "Test";
	const SDL_JoystickID Id = SDL_AttachVirtualJoystick(&Description);
	SDL_Joystick* Device = Id ? SDL_OpenJoystick(Id) : nullptr;
	if (!Device)
		return nullptr;
	char Guid[33];
	SDL_GUIDToString(SDL_GetJoystickGUIDForID(Id), Guid, sizeof(Guid));
	const std::string Mapping = std::string(Guid) + ",Test,a:b0,b:b1,x:b2,y:b3,leftshoulder:b4,rightshoulder:b5,back:b6,start:b7,guide:b8,"
		"leftstick:b9,rightstick:b10,leftx:a0,lefty:a1,lefttrigger:a2,rightx:a3,righty:a4,righttrigger:a5,dpup:h0.1,dpright:h0.2,dpdown:h0.4,dpleft:h0.8,";
	SDL_AddGamepadMapping(Mapping.c_str());
	// The triggers rest at the lower end.
	SDL_SetJoystickVirtualAxis(Device, 2, SDL_JOYSTICK_AXIS_MIN);
	SDL_SetJoystickVirtualAxis(Device, 5, SDL_JOYSTICK_AXIS_MIN);
	return Device;
}

static void ExpectCommand(const TCHAR* Command, const char* Expected)
{
	FStringOutputDevice Answer;
	const UBOOL Known = View->Exec(Command, Answer);
	const std::string Told = Known ? appToAnsi(*Answer) : "(unknown)";
	if (Told == Expected)
		return;
	++Failures;
	std::fprintf(stderr, "FAIL: command %s\n  expected: %s\n  told:     %s\n", appToAnsi(Command), Expected, Told.c_str());
}

IMPLEMENT_PACKAGE(InputTests)

// A player with some of the variables that keys can change.
class ATestPlayer : public APlayerController
{
	DECLARE_CLASS(ATestPlayer, APlayerController, 0, InputTests)
	BYTE bPress, bSteps;
	BYTE bSecret;		// Not for keys.
	FLOAT aWalk;
	ATestPlayer() {}
	void StaticConstructor()
	{
		UClass* const Class = GetClass();
		new(Class, TEXT("bPress"), RF_Public) UByteProperty(CPP_PROPERTY(bPress), TEXT("Input"), CPF_Input);
		new(Class, TEXT("bSteps"), RF_Public) UByteProperty(CPP_PROPERTY(bSteps), TEXT("Input"), CPF_Input);
		new(Class, TEXT("bSecret"), RF_Public) UByteProperty(CPP_PROPERTY(bSecret), TEXT("Input"), 0);
		new(Class, TEXT("aWalk"), RF_Public) UFloatProperty(CPP_PROPERTY(aWalk), TEXT("Input"), CPF_Input);
		new(Class, TEXT("aMouseX"), RF_Public) UFloatProperty(CPP_PROPERTY(aMouseX), TEXT("Input"), CPF_Input);
		new(Class, TEXT("aBaseY"), RF_Public) UFloatProperty(CPP_PROPERTY(aBaseY), TEXT("Input"), CPF_Input);
		new(Class, TEXT("aForward"), RF_Public) UFloatProperty(CPP_PROPERTY(aForward), TEXT("Input"), CPF_Input);
	}
};
IMPLEMENT_CLASS(ATestPlayer)

// There is no level to take the commands that are not for the input.
class UTestViewport : public USDLViewport
{
	DECLARE_CLASS(UTestViewport, USDLViewport, CLASS_Transient, InputTests)
	std::string Passed;
	UBOOL Exec(const TCHAR* Command, FOutputDevice& Ar) override
	{
		if (!Actor)
			return USDLViewport::Exec(Command, Ar);
		if (Input->Exec(Command, Ar))
			return 1;
		Passed += std::string(Command) + ";";
		return 0;
	}
};
IMPLEMENT_CLASS(UTestViewport)

static void Near(const char* What, FLOAT Value, FLOAT Expected)
{
	if (Abs(Value - Expected) <= 0.0001f * Max(1.f, Abs(Expected)))
		return;
	++Failures;
	std::fprintf(stderr, "FAIL: %s\n  expected: %g\n  is:       %g\n", What, Expected, Value);
}

// What keys do: the commands that they are bound to.
static void TestCommands()
{
	UInput* const Input = View->Input;
	ATestPlayer* const Player = new(UObject::CreatePackage(NULL, TEXT("InputTests"))) ATestPlayer;
	View->Actor = Player;
	Input->Viewport = View;
	for (INT i = 0; i < IK_MAX; ++i)
		Input->Bindings[i] = TEXT("");
	Input->ResetInput();

	FStringOutputDevice Out;
	const auto Do = [&](EInputKey Key, EInputAction Action, FLOAT Delta = 0.f)
	{
		return Input->PreProcess(Key, Action, Delta) && Input->Process(Out, Key, Action, Delta);
	};
	Check("a key without a command is left to others", !Do(IK_A, IST_Press) && Input->KeyDown(IK_A) && !Do(IK_A, IST_Release) && !Input->KeyDown(IK_A));

	Input->Bindings[IK_A] = TEXT("Button bPress");
	Check("a button is pressed", Do(IK_A, IST_Press) && Player->bPress == 1);
	Check("a second press is no news", !Do(IK_A, IST_Press));
	Do(IK_A, IST_Hold, 0.1f);
	Check("a button is held", Player->bPress == 1);
	Check("a button is let go", Do(IK_A, IST_Release) && Player->bPress == 0 && !Do(IK_A, IST_Release));

	Input->Bindings[IK_B] = TEXT("Pulse bPress");
	Do(IK_B, IST_Press);
	Do(IK_B, IST_Release);
	Check("a pulse stays until somebody has seen it", Player->bPress == 1);
	Player->bPress = 0;
	Input->Bindings[IK_C] = TEXT("Toggle bPress");
	Do(IK_C, IST_Press);
	Do(IK_C, IST_Release);
	Check("a switch is on", Player->bPress == 0x80);
	Do(IK_C, IST_Press);
	Do(IK_C, IST_Release);
	Check("a switch is off", Player->bPress == 0);
	Input->Bindings[IK_D] = TEXT("Count bSteps");
	Do(IK_D, IST_Press);
	Do(IK_D, IST_Hold, 0.1f);
	Do(IK_D, IST_Release);
	Check("everything is counted", Player->bSteps == 3);

	Input->Bindings[IK_E] = TEXT("Button bPress | OnRelease Pulse bSteps | Count bSteps");
	Player->bSteps = 0;
	Do(IK_E, IST_Press);
	Check("several commands", Player->bPress == 1 && Player->bSteps == 1);
	Check("the others are for somebody else", ((UTestViewport*)View)->Passed.find("OnRelease Pulse bSteps") != std::string::npos);
	Do(IK_E, IST_Release);
	Check("several commands let go", Player->bPress == 0 && Player->bSteps == 2);

	Input->Aliases[3].Alias = FName(TEXT("Hop"));
	Input->Aliases[3].Command = TEXT("Button bPress | Axis aWalk Speed=+30");
	Input->Aliases[4].Alias = FName(TEXT("HopTwice"));
	Input->Aliases[4].Command = TEXT("Hop");
	Input->Bindings[IK_F] = TEXT("Hop");
	Do(IK_F, IST_Press);
	Check("a command can be the name of others", Player->bPress == 1);
	Do(IK_F, IST_Hold, 0.5f);
	Near("a key that is held moves", Player->aWalk, 15.f);
	Do(IK_F, IST_Release);
	Check("and let go", Player->bPress == 0);
	Input->Bindings[IK_G] = TEXT("HopTwice");
	Do(IK_G, IST_Press);
	Do(IK_G, IST_Hold, 0.5f);
	Near("names do not lead to names", Player->aWalk, 15.f);
	Do(IK_G, IST_Release);

	Player->aWalk = 0.f;
	Input->Bindings[IK_H] = TEXT("Axis aWalk Speed=2 Invert=-1");
	Do(IK_H, IST_Axis, 50.f);
	Near("a movement", Player->aWalk, -1.f);
	Do(IK_H, IST_Press);
	Near("pressing does not move", Player->aWalk, -1.f);
	Do(IK_H, IST_Release);

	// The mouse does not go through the curve of the sticks.
	UInput::ConsumeLook(View);
	Input->Bindings[IK_MouseX] = TEXT("Count bSteps | Axis aMouseX Speed=6");
	Player->bSteps = 0;
	Do(IK_MouseX, IST_Axis, 10.f);
	Do(IK_MouseX, IST_Axis, 5.f);
	Check("looking around with the mouse", Player->bSteps == 2 && !Player->aMouseX);
	const FPlayerLook Look = UInput::ConsumeLook(View);
	Near("by how much", Look.MouseX, 0.9f);
	Check("and only that", !Look.MouseY && !Look.GamepadX && !Look.GamepadY);
	Check("it is given out once", !UInput::ConsumeLook(View).MouseX);
	Input->Bindings[IK_I] = TEXT("Axis aMouseX Speed=6");
	Do(IK_I, IST_Hold, 0.5f);
	Near("keys look around in the other way", Player->aMouseX, 3.f);

	// Sticks.
	Player->aWalk = 0.f;
	Input->Bindings[IK_JoyX] = TEXT("Count bSteps | Axis aWalk SpeedBase=100 DeadZone=0.5");
	Player->bSteps = 0;
	Input->DirectAxis(IK_JoyX, 0.75f, 0.1f);
	Near("a stick", Player->aWalk, 0.25f);
	Check("the other command of a stick", Player->bSteps == 1);
	Input->DirectAxis(IK_JoyX, -1.f, 0.1f);
	Near("a stick to the other side", Player->aWalk, -0.25f);
	Input->DirectAxis(IK_JoyX, 0.4f, 0.1f);
	Near("a stick near its middle", Player->aWalk, -0.25f);

	// The whole frame.
	Input->ResetInput();
	Check("nothing is pressed after a reset", !Player->aWalk && !Player->aMouseX && !Player->bSteps && !Player->bPress);
	Player->bSecret = 5;
	Player->aForward = 1.f;
	GIsRunning = 1;
	Do(IK_F, IST_Press);
	Input->ReadInput(0.02f, Out);
	Near("held keys, for each second", Player->aWalk, 600.f);
	Near("the sticks move as fast as the keys", Player->aBaseY, 240000.f);
	Input->ReadInput(-1.f, Out);
	Near("no time, no movement", Player->aWalk, 0.f);
	GIsRunning = 0;
	Input->ResetInput();
	Check("what is not for keys stays", Player->bSecret == 5 && !Input->KeyDown(IK_F) && !Player->bPress);
	const UBOOL Known = Input->Exec(TEXT("Button bSecret"), Out) && !Input->Exec(TEXT("Jump"), Out);
	Check("a variable that is not for keys", Known && Player->bSecret == 5);

	Input->Bindings[IK_J] = TEXT("Fly | OnRelease Land");
	Input->Bindings[IK_Joy2] = TEXT("Fly");
	Input->Bindings[IK_Up] = TEXT("Fly");
	Check("the main command", UInput::MainCommand(Input->Bindings[IK_J]) == TEXT("Fly"));
	Check("which key flies", Input->FindCommandKey(TEXT("Fly")) == IK_J && Input->FindCommandKey(TEXT("Swim")) == IK_None);
	Input->Bindings[IK_J] = TEXT("");
	Check("arrows are the second choice", Input->FindCommandKey(TEXT("Fly")) == IK_Up);
	Input->PreProcess(IK_Up, IST_Press, 0.f);
	Check("another key with the same command is down", Input->IsCommandDown(IK_Joy2) && !Input->IsCommandDown(IK_J));
	Input->ResetInput();
	Check("keys of a gamepad", UInput::IsGamepadKey(IK_Joy1) && UInput::IsGamepadKey(IK_JoyX) && UInput::IsGamepadKey(IK_JoyV) && !UInput::IsGamepadKey(IK_A));

	// Names of keys.
	ExpectCommand(TEXT("KEYNAME 13"), "Enter");
	ExpectCommand(TEXT("KEYNAME 999"), "");
	ExpectCommand(TEXT("LOCALIZEDKEYNAME 103"), "Keypad 7");
	ExpectCommand(TEXT("LOCALIZEDKEYNAME 1"), "LeftMouse");
	ExpectCommand(TEXT("KEYLABEL 65"), "A");
	ExpectCommand(TEXT("BINDKEY K Wave | OnRelease Stop waving"), "");
	ExpectCommand(TEXT("KEYBINDING K"), "Wave | OnRelease Stop waving");
	ExpectCommand(TEXT("KEYBINDING NoSuchKey"), "");
	FString Saved;
	Check("the choice is kept", GConfig->GetString(TEXT("Engine.Input"), TEXT("K"), Saved, *Input->GetClass()->ClassConfigName)
		&& Saved == TEXT("Wave | OnRelease Stop waving"));

	// What the game's own files bind to keys does not fit in some places.
	for (INT i = 0; i < IK_MAX; ++i)
		Input->Bindings[i] = TEXT("");
	Input->Bindings[IK_MouseWheelUp] = TEXT("NextSkill");
	Input->Bindings[IK_MiddleMouse] = TEXT("Zoom");
	Input->Bindings[IK_L] = TEXT("Lock 1 | onrelease Lock 0");
	Input->Bindings[IK_Q] = TEXT("AllAmmo");
	Input->Bindings[IK_O] = TEXT("ShowDebug");
	Input->Bindings[IK_P] = TEXT("Mine");
	Input->Bindings[IK_NumPad3] = TEXT("set playercontroller x 1");
	Input->Aliases[7].Alias = FName(TEXT("MoveForward"));
	Input->Aliases[7].Command = TEXT("Axis aBaseY  Speed=+1200.0");
	Input->Init(View);
	Check("the wheel changes weapons", Input->Bindings[IK_MouseWheelUp] == TEXT("CycleWeaponBack") && !Input->Bindings[IK_MouseWheelDown].Len());
	Check("the middle button locks", Input->Bindings[IK_MiddleMouse] == TEXT("Lock 1 | onrelease Lock 0") && !Input->Bindings[IK_L].Len());
	Check("keys for testing get another use", Input->Bindings[IK_Q] == TEXT("MeleeFinishAttack | NextWeapon") && !Input->Bindings[IK_O].Len()
		&& Input->Bindings[IK_P] == TEXT("Mine") && Input->Bindings[IK_E].Len() && !Input->Bindings[IK_NumPad3].Len());
	Check("moving also gives a direction", Input->Aliases[7].Command == TEXT("Axis aBaseY  Speed=+1200.0 | Button bDpad_Up"));
	Check("sticks have a use", Input->Bindings[IK_JoyU] == TEXT("Axis aMouseX SpeedBase=100.0 DeadZone=0.3 | Count bXAxis"));
	View->Actor = NULL;
}

// The motors of a gamepad.
static void TestVibration()
{
	UForceFeedbackWaveform* const Wave = ConstructObject<UForceFeedbackWaveform>(UForceFeedbackWaveform::StaticClass());
	const FWaveformSample Samples[] = { { 50, 100, WF_Constant, WF_LinearIncreasing, 1.f }, { 100, 100, WF_LinearDecreasing, WF_Sin0to180, 2.f } };
	for (const FWaveformSample& Sample : Samples)
		Wave->Samples.AddItem(Sample);
	UWaveformManager* const Manager = ConstructObject<UWaveformManager>(UWaveformManager::StaticClass());
	Manager->ScaleAllWaveformsBy = 1.f;
	const auto Expect = [&](const char* What, FLOAT Seconds, INT Left, INT Right)
	{
		_WORD L = 1, R = 1;
		Manager->GetRumbleState(Seconds, L, R);
		if (Abs(L - Left) <= 1 && Abs(R - Right) <= 1)
			return;
		++Failures;
		std::fprintf(stderr, "FAIL: %s\n  expected: %i %i\n  is:       %i %i\n", What, Left, Right, L, R);
	};
	Expect("no vibration", 0.5f, 0, 0);
	Manager->FFWaveform = Wave;
	Expect("even and rising", 0.5f, 32750, 32750);
	Manager->bIsPaused = 1;
	Expect("a pause", 0.5f, 0, 0);
	Manager->bIsPaused = 0;
	Manager->ScaleAllWaveformsBy = 0.5f;
	Expect("half as strong", 0.25f, 16375, 24562);
	Manager->ScaleAllWaveformsBy = 1.f;
	Expect("the next part, falling and like a hill", 0.75f, 49125, (INT)(65500 * appSin(PI * 0.375f)));
	Expect("the rest of the time counts", 1.f, 16375, 65500);
	Expect("the end", 0.5f, 0, 0);
	Check("it is over", !Manager->FFWaveform);
	Wave->bIsLooping = 1;
	Manager->FFWaveform = Wave;
	Manager->CurrentSample = 1;
	Manager->ElapsedTime = 1.9f;
	Expect("from the start again", 0.2f, 32750, 0);
	Check("and again", Manager->FFWaveform == Wave && Manager->CurrentSample == 0);
}

// Turning the gamepad itself turns the view.
static void TestGyroscope(USDLClient* Client, SDL_Joystick* Device)
{
	Uint64 Time = 1000000000;
	const auto Turn = [&](FLOAT Up, FLOAT Left, INT Times, Uint64 Step = 10000000)
	{
		const float Speeds[3] = { Up, Left, 5.f };
		for (INT i = 0; i < Times; ++i)
			SDL_SendJoystickVirtualSensorData(Device, SDL_SENSOR_GYRO, Time += Step, Speeds, 3);
		View->UpdateInput(0, 0.01f);
		return UInput::ConsumeLook(View);
	};
	const auto IsOn = [&]() { return SDL_GamepadSensorEnabled(Client->Gamepads[0], SDL_SENSOR_GYRO); };

	UInput::ConsumeLook(View);
	View->UpdateInput(0, 0.01f);
	Check("the gyroscope is off at first", !IsOn() && !Turn(1.f, 1.f, 5).GamepadX);
	Client->GyroAim = GYROAIM_Always;
	View->UpdateInput(0, 0.01f);
	Check("the gyroscope is switched on", IsOn());
	Turn(0.f, 0.f, 1);
	FPlayerLook Look = Turn(0.5f, -2.f, 10);
	Near("turned to the right", Look.GamepadX, 0.2f);
	Near("turned up", Look.GamepadY, 0.05f);
	Look = Turn(0.f, 0.f, 1);
	Check("it is given out once", !Look.GamepadX && !Look.GamepadY && !Look.MouseX);
	Look = Turn(0.f, 1.f, 3, 200000000);
	Check("gaps do not count", !Look.GamepadX);
	const FLOAT Slow = PI / 1800.f;
	Look = Turn(0.f, -Slow, 100);
	Near("trembling counts little", Look.GamepadX, Slow * 0.1f);

	// What the player sees of it.
	APlayerController* const Player = new(UObject::CreatePackage(NULL, TEXT("InputTests"))) ATestPlayer;
	Player->DesiredFOV = Player->DefaultFOV = 90.f;
	FPlayerLook Quarter = {};
	Quarter.GamepadX = PI / 2;
	Quarter.GamepadY = -PI / 4;
	Client->GyroSensitivity = 1.f;
	Client->InvertMouse = 1;
	Player->ApplyLook(Client, Quarter);
	Check("the view turns as far as the gamepad", Player->Rotation.Yaw == 16384 && Player->Rotation.Pitch == -8192 && Player->bKeyboardLook);
	Client->GyroAim = GYROAIM_Zoomed;
	Player->ApplyLook(Client, Quarter);
	Check("not without a scope", Player->Rotation.Yaw == 16384);
	Player->DesiredFOV = 45.f;
	Player->ApplyLook(Client, Quarter);
	Check("half as far with a scope that halves the view", Player->Rotation.Yaw == 16384 + 8192);
	Client->InvertMouse = 0;
	Client->GyroAim = GYROAIM_Off;
	View->UpdateInput(0, 0.01f);
	Check("the gyroscope is switched off", !IsOn());
}

int main()
{
	GFileManager = &FileManager;
	FName::StaticInit();
	GConfig = new FConfigCacheIni;
	std::remove("InputTests.ini");	// The client saves its settings.
	GConfig->Init(TEXT("InputTests.ini"), TEXT("InputTestsUser.ini"), 0);
	GConfig->SetString(TEXT("Engine.Engine"), TEXT("Canvas"), TEXT("Engine.Canvas"));
	GConfig->SetString(TEXT("Engine.Engine"), TEXT("Input"), TEXT("Engine.Input"));
	GLog = GNull;
	UObject::StaticInit();
	GSys = new USystem;
	GSys->AddToRoot();

	SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
	SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
	if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_JOYSTICK | SDL_INIT_GAMEPAD))
	{
		std::fprintf(stderr, "SKIP: SDL does not start: %s\n", SDL_GetError());
		return 77;
	}
	UPackage* FontPackage = UObject::CreatePackage(NULL, TEXT("WarfareFonts"));
	ConstructObject<UFont>(UFont::StaticClass(), FontPackage, TEXT("DefaultFont"), RF_Public | RF_Standalone);
	// The names of the keys are in the scripts of the game.
	UEnum* const Keys = new(UInteractions::StaticClass(), TEXT("EInputKey"), RF_Public) UEnum(NULL);
	for (INT i = 0; i < IK_MAX; ++i)
		Keys->Names.AddItem(FName(*FString::Printf(i >= 'A' && i <= 'Z' ? TEXT("IK_%c") : TEXT("IK_Unknown%02X"), i)));
	Keys->Names(IK_Enter) = FName(TEXT("IK_Enter"));
	Keys->Names(IK_LeftMouse) = FName(TEXT("IK_LeftMouse"));
	Keys->Names(IK_NumPad7) = FName(TEXT("IK_NumPad7"));
	USDLClient* Client = new USDLClient;
	Client->Engine = new FRecordingEngine;
	GIsEditor = 1;
	View = new(Client) UTestViewport;
	GIsEditor = 0;
	View->SizeX = 640;
	View->SizeY = 480;
	View->GamepadID = 0;
	if (!View->EnsurePlatformWindow(640, 480))
	{
		std::fprintf(stderr, "FAIL: no window\n");
		return 1;
	}
	View->SetMouseCapture(1, 1, 0);
	View->UpdateInput(0, 0.f);

	PushKey(SDL_SCANCODE_W, true);
	Expect("a letter", "press(87) key(119)");
	PushKey(SDL_SCANCODE_W, true, SDL_KMOD_NONE, true);
	Expect("a letter that repeats is pressed once", "key(119)");
	PushKey(SDL_SCANCODE_W, false);
	Expect("a letter let go", "release(87)");
	PushKey(SDL_SCANCODE_F3, true);
	PushKey(SDL_SCANCODE_F3, false);
	Expect("a function key", "press(114) release(114)");
	PushKey(SDL_SCANCODE_LSHIFT, true);
	PushKey(SDL_SCANCODE_LCTRL, true);
	PushKey(SDL_SCANCODE_SPACE, true);
	PushKey(SDL_SCANCODE_DELETE, true);
	PushKey(SDL_SCANCODE_KP_7, true);
	Expect("special keys", "press(160) press(162) press(32) key(32) press(46) press(103)");
	PushKey(SDL_SCANCODE_LSHIFT, false);
	PushKey(SDL_SCANCODE_LCTRL, false);
	PushKey(SDL_SCANCODE_SPACE, false);
	PushKey(SDL_SCANCODE_DELETE, false);
	PushKey(SDL_SCANCODE_KP_7, false);
	Expect("special keys let go", "release(160) release(162) release(32) release(46) release(103)");

	PushButton(SDL_BUTTON_LEFT, true);
	PushButton(SDL_BUTTON_LEFT, false);
	PushButton(SDL_BUTTON_RIGHT, true);
	PushButton(SDL_BUTTON_RIGHT, false);
	PushButton(SDL_BUTTON_X1, true);
	PushButton(SDL_BUTTON_X1, false);
	Expect("mouse buttons", "press(1) release(1) press(2) release(2) press(193) release(193)");
	SDL_Event Wheel = {};
	Wheel.type = SDL_EVENT_MOUSE_WHEEL;
	Wheel.wheel.y = 2.f;
	Wheel.wheel.integer_y = 2;
	Push(Wheel);
	Expect("two notches of the wheel", "press(236) release(236) press(236) release(236) wheel(2)");
	Wheel.wheel.y = -0.4f;
	Wheel.wheel.integer_y = 0;
	Push(Wheel);
	Expect("less than a notch", "wheel(0)");

	Check("a captured mouse steers with relative motion", View->IsMouseRelative());
	PushMotion(0.f, 0.f, 3.25f, -2.f);
	PushMotion(0.f, 0.f, 1.5f, 0.f);
	Expect("motion is summed, up is positive", "axis(228,4.75) axis(229,2) move(4.75,-2)");
	View->SetMouseCapture(0, 0, 0);
	Check("a free mouse is not relative", !View->IsMouseRelative());
	PushMotion(100.f, 50.f, 5.f, 5.f);
	Expect("a free mouse only has a position", "move(0,0)");
	Check("the position of the mouse", View->WindowsMouseX == 100.f && View->WindowsMouseY == 50.f);

	PushText("a\xc3\xa9\xd0\xb9\x7f");
	Expect("written text: Latin letters only", "key(97) key(233)");

	const struct { INT Key; const char* Name; } Names[] = {
		{ IK_None, "" }, { IK_W, "W" }, { IK_1, "1" }, { IK_Space, "Space" }, { IK_Alt, "Alt" }, { IK_LShift, "Left Shift" }, { IK_Enter, "Return" },
		{ IK_Tilde, "`" }, { IK_NumPad7, "Keypad 7" }, { IK_F10, "F10" }, { IK_PageUp, "PageUp" }, { IK_LeftMouse, "" }, { IK_Joy1, "" } };
	for (const auto& Name : Names)
		Check(Name.Name, !SDL_strcmp(appToAnsi(View->GetLocalizedKeyName((EInputKey)Name.Key)), Name.Name));

	SDL_Event Focus = {};
	Focus.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
	Push(Focus);
	View->UpdateInput(0, 0.01f);
	Check("the mouse is captured when the window gets the focus", View->IsMouseRelative());
	Focus.type = SDL_EVENT_WINDOW_FOCUS_LOST;
	Push(Focus);
	View->UpdateInput(0, 0.01f);
	Check("and free when it loses it", !View->IsMouseRelative());
	PushKey(SDL_SCANCODE_G, true, SDL_KMOD_LCTRL);
	Expect("Ctrl+G is not for the game", "");
	Check("Ctrl+G captures the mouse", View->IsMouseRelative());
	PushKey(SDL_SCANCODE_G, true, SDL_KMOD_LCTRL);
	View->UpdateInput(0, 0.01f);
	Check("Ctrl+G frees the mouse", !View->IsMouseRelative());

	ExpectCommand(TEXT("GETCURRENTRES"), "640x480");
	ExpectCommand(TEXT("GETCURRENTCOLORDEPTH"), "32");
	ExpectCommand(TEXT("GETCOLORDEPTHS"), "32");
	ExpectCommand(TEXT("SUPPORTEDRESOLUTION WIDTH=800 HEIGHT=600 BITDEPTH=32"), "1");
	ExpectCommand(TEXT("SUPPORTEDRESOLUTION WIDTH=800 HEIGHT=600 BITDEPTH=16"), "0");
	ExpectCommand(TEXT("GETRESOLUTIONS"), "");
	ExpectCommand(TEXT("OPENLINK file:///etc/passwd"), "");
	ExpectCommand(TEXT("NOSUCHCOMMAND"), "(unknown)");

	TestCommands();
	TestVibration();

	SDL_Joystick* Device = AttachController();
	if (!Device)
	{
		std::fprintf(stderr, "SKIP: no virtual controllers: %s\n", SDL_GetError());
		return Failures ? 1 : 77;
	}
	View->UpdateInput(0, 0.01f);
	View->UpdateInput(0, 0.01f);
	SDL_SetJoystickVirtualButton(Device, 0, true);
	SDL_SetJoystickVirtualButton(Device, 7, true);
	SDL_UpdateJoysticks();
	Expect("A and Start", "press(200) press(212)");
	SDL_SetJoystickVirtualButton(Device, 0, false);
	SDL_SetJoystickVirtualButton(Device, 7, false);
	SDL_UpdateJoysticks();
	Expect("A and Start let go", "release(200) release(212)");
	SDL_SetJoystickVirtualHat(Device, 0, SDL_HAT_UP);
	SDL_UpdateJoysticks();
	Expect("up on the directional pad and nothing else", "press(208)");
	SDL_SetJoystickVirtualHat(Device, 0, SDL_HAT_CENTERED);
	SDL_UpdateJoysticks();
	Expect("the directional pad let go", "release(208)");
	SDL_SetJoystickVirtualAxis(Device, 5, SDL_JOYSTICK_AXIS_MAX);
	SDL_UpdateJoysticks();
	Expect("the right trigger", "press(207)");
	TestGyroscope(Client, Device);

	// The same device read as a plain joystick: numbered buttons, the hat after the twelfth.
	SDL_SetJoystickVirtualAxis(Device, 5, SDL_JOYSTICK_AXIS_MIN);
	SDL_UpdateJoysticks();
	Expect("the trigger let go", "release(207)");
	Client->JoystickNumber = 7;
	Client->OpenJoystick();
	SDL_SetJoystickVirtualButton(Device, 7, true);
	SDL_SetJoystickVirtualHat(Device, 0, SDL_HAT_RIGHTUP);
	Expect("a joystick that does not exist becomes the first one, its hat has diagonals", "press(207) press(212) press(215)");
	SDL_SetJoystickVirtualButton(Device, 7, false);
	SDL_SetJoystickVirtualHat(Device, 0, SDL_HAT_RIGHT);
	Expect("only what was let go is released", "release(207) release(212)");
	Client->IgnoreHat = 1;
	Expect("without the hat", "release(215)");
	SDL_CloseJoystick(Client->Joystick);
	Client->Joystick = nullptr;
	SDL_SetJoystickVirtualHat(Device, 0, SDL_HAT_CENTERED);
	SDL_SetJoystickVirtualAxis(Device, 5, SDL_JOYSTICK_AXIS_MAX);
	SDL_UpdateJoysticks();
	Expect("a gamepad again", "press(207)");
	SDL_DetachVirtualJoystick(SDL_GetJoystickID(Device));
	SDL_UpdateJoysticks();
	Expect("a pressed trigger is let go when the controller is unplugged", "release(207)");
	Expect("nothing after that", "");

	// The clipboard of the system holds UTF-8, the engine has one byte for a character.
	Client->ShowStartupScreens = 0;
	Client->UseJoystick = 0;
	static FConsoleMessages Messages;
	GWarn = &Messages;
	GConfig->SetString(TEXT("Engine.Engine"), TEXT("LoadSaveManagerClass"), TEXT("Engine.LoadSaveManager"));
	Client->Init(Client->Engine);
	appClipboardCopy(TEXT("na\xEFve"));
	char* Copied = SDL_GetClipboardText();
	const FString Pasted = SDL_SetClipboardText("caf\xC3\xA9 \xD0\xB6") ? appClipboardPaste() : FString();
	if (std::string(Copied) != "na\xC3\xAFve" || appStrcmp(*Pasted, TEXT("caf\xE9 ?")))
	{
		++Failures;
		std::fprintf(stderr, "FAIL: the clipboard: \"%s\", \"%s\"\n", Copied, appToAnsi(*Pasted));
	}
	SDL_free(Copied);

	// Ctrl+C, X and V are only special while there is something to write.
	PushKey(SDL_SCANCODE_V, true, SDL_KMOD_LCTRL);
	PushKey(SDL_SCANCODE_V, false, SDL_KMOD_LCTRL);
	Expect("Ctrl+V in the game is a key", "press(86) key(118) release(86)");
	UConsole* const Typing = ConstructObject<UConsole>(UConsole::StaticClass());
	Typing->bTyping = 1;
	View->Console = Typing;
	SDL_SetClipboardText("a\xC3\xA9\n\xD0\xB6z");
	PushKey(SDL_SCANCODE_V, true, SDL_KMOD_LCTRL);
	Expect("a paste is written character by character", "key(97) key(233) key(122)");
	PushKey(SDL_SCANCODE_INSERT, true, SDL_KMOD_LSHIFT);
	Expect("Shift+Insert too", "key(97) key(233) key(122)");
	SDL_SetClipboardText(std::string(5000, 'x').c_str());
	PushKey(SDL_SCANCODE_V, true, SDL_KMOD_LCTRL);
	std::string Long;
	for (INT i = 0; i < 1024; ++i)
		Long += i ? " key(120)" : "key(120)";
	Expect("no more than 1024 characters of it", Long.c_str());
	PushKey(SDL_SCANCODE_C, true, SDL_KMOD_LCTRL);
	PushKey(SDL_SCANCODE_X, true, SDL_KMOD_RCTRL);
	Expect("copy and cut are up to the text", "key(3) key(24)");
	PushKey(SDL_SCANCODE_V, true, SDL_KMOD_LCTRL | SDL_KMOD_LALT);
	Expect("AltGr is not Ctrl", "press(86)");
	View->Console = NULL;

	// The help with the aim asks for it.
	FStringOutputDevice Answer;
	View->UsingGamepad = 1;
	View->Exec(TEXT("USINGGAMEPAD"), Answer);
	View->UsingGamepad = 0;
	View->Exec(TEXT("USINGGAMEPAD"), Answer);
	Check("whether a gamepad is in use", !appStrcmp(*Answer, TEXT("truefalse")));

	std::remove("InputTests.ini");
	std::remove("InputTestsUser.ini");
	if (!Failures)
		std::puts("InputTests: keys, mouse and controllers arrive as expected");
	// The classes of the packages have no orderly end without the engine.
	std::fflush(nullptr);
	std::_Exit(Failures ? 1 : 0);
}
