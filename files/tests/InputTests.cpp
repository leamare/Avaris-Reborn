// What the window driver tells the engine about keys, the mouse and controllers, from events put into SDL's queue.
#include "Engine.h"
#include "SDLDrv.h"
#include "Messages.h"
#include "SystemMalloc.h"
#include "FConfigCacheIni.h"
#include <cerrno>
#include "SystemFiles.h"

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <string>

static FSystemMalloc Malloc;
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

int main()
{
	GMalloc = &Malloc;
	GMalloc->Init();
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
	GEngineStats.Init();

	SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
	SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
	if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_JOYSTICK | SDL_INIT_GAMEPAD))
	{
		std::fprintf(stderr, "SKIP: SDL does not start: %s\n", SDL_GetError());
		return 77;
	}
	UPackage* FontPackage = UObject::CreatePackage(NULL, TEXT("WarfareFonts"));
	ConstructObject<UFont>(UFont::StaticClass(), FontPackage, TEXT("DefaultFont"), RF_Public | RF_Standalone);
	USDLClient* Client = new USDLClient;
	Client->Engine = new FRecordingEngine;
	GIsEditor = 1;
	View = new(Client) USDLViewport;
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

	std::remove("InputTests.ini");
	if (!Failures)
		std::puts("InputTests: keys, mouse and controllers arrive as expected");
	// The classes of the packages have no orderly end without the engine.
	std::fflush(nullptr);
	std::_Exit(Failures ? 1 : 0);
}
