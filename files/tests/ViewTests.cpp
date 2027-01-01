// Viewports and the client without a window: commands, the parts of a split screen and clicks.
#include "Engine.h"
#include "SDLDrv.h"
#include "FConfigCacheIni.h"
#include "Messages.h"
#include "SystemFiles.h"
#include "HitStack.h"

#include <stdio.h>
#include <string>
#include <unistd.h>

extern "C" { TCHAR GPackage[] = TEXT("ViewTests"); }

static INT Failures = 0;
static void Expect(bool Condition, const char* What)
{
	if (Condition)
		return;
	++Failures;
	fprintf(stderr, "FAIL: %s\n", What);
}

template<class T> static T* Make()
{
	return (T*)UObject::StaticConstructObject(T::StaticClass(), UObject::GetTransientPackage());
}

static USDLClient* Client;
static ULevel* Level;

static USDLViewport* MakeView()
{
	GIsEditor = 1;			// Without a profile, which needs the scripts.
	USDLViewport* const View = new(Client) USDLViewport;
	GIsEditor = 0;
	return View;
}

static void MakeWorld()
{
	new(UInteractions::StaticClass(), TEXT("EInputKey"), RF_Public) UEnum(NULL);	// The input asks for the names of the keys.
	Client = new USDLClient;
	UGameEngine* const Engine = Make<UGameEngine>();
	Engine->Client = Client;
	Client->Engine = Engine;
	Client->WindowedViewportX = 1280;
	Client->WindowedViewportY = 720;

	Level = Make<ULevel>();
	Level->Engine = Engine;
	Level->Model = new(Level) UModel(NULL, 1);
	Engine->GLevel = Level;
	ALevelInfo* const Info = Make<ALevelInfo>();
	Info->Level = Info;
	Info->XLevel = Level;
	Info->TimeSeconds = 100.f;
	Level->Actors.AddItem(Info);

	APlayerController* const Player = Make<APlayerController>();
	Player->Level = Info;
	Player->XLevel = Level;
	Player->ShowFlags = SHOW_GameDefault;
	Player->RendMap = REN_DynLight;
	Level->Actors.AddItem(Player);
	USDLViewport* const View = MakeView();
	View->Actor = Player;
	View->SizeX = 1280;
	View->SizeY = 720;
	Player->Player = View;
}

static FString Ask(const TCHAR* Command)
{
	FStringOutputDevice Answer;
	Expect(Client->Viewports(0)->UViewport::Exec(Command, Answer), appToAnsi(Command));
	return *Answer;
}

static void TestViewCommands()
{
	UViewport* const View = Client->Viewports(0);
	APlayerController* const Player = View->Actor;
	Expect(Ask(TEXT("GETPING")) == TEXT("0"), "GETPING answers 0");
	Expect(Ask(TEXT("ISFULLSCREEN")) == TEXT("false"), "a window is not the full screen");

	Ask(TEXT("SHOW FOG"));
	Expect(!(Player->ShowFlags & SHOW_DistanceFog), "SHOW FOG turns the fog off");
	Ask(TEXT("SHOW FOG"));
	Expect(Player->ShowFlags == SHOW_GameDefault, "and on again");
	Ask(TEXT("SHOW ACTORINFO"));
	Expect(Player->ShowFlags == (SHOW_GameDefault | SHOW_ActorInfo), "SHOW ACTORINFO is not SHOW ACTORS");
	Ask(TEXT("SHOW ACTORINFO"));
	Ask(TEXT("HIDEACTORS"));
	Expect(!(Player->ShowFlags & SHOW_Actors), "HIDEACTORS");
	Ask(TEXT("SHOWACTORS"));
	Expect((Player->ShowFlags & SHOW_Actors) != 0, "SHOWACTORS");

	Ask(TEXT("REND BONE"));
	Expect(View->bShowBones == 1, "REND BONE");
	Ask(TEXT("REND RESET"));
	Expect(View->bShowBones == 0, "REND RESET");
	Ask(TEXT("CINEMATICS"));
	Expect(View->bRenderCinematics == 1, "CINEMATICS alone changes it");
	Ask(TEXT("CINEMATICS 0"));
	Expect(View->bRenderCinematics == 0, "CINEMATICS 0");
	Ask(TEXT("CINEMATICSRATIO 2.5"));
	Expect(View->CinematicsRatio == 2.5f, "CINEMATICSRATIO is not CINEMATICS");

	Ask(TEXT("RMODE 1"));
	Expect(View->IsWire() && View->IsPerspective() && !View->IsLit() && !View->IsOrtho(), "RMODE 1 is a wireframe");
	Ask(TEXT("RMODE 14"));
	Expect(View->IsWire() && !View->IsPerspective() && View->IsOrtho(), "RMODE 14 is a view from the side");
	Player->RendMap = REN_TexView;
	Expect(!View->IsWire() && !View->IsPerspective(), "a flat texture");
	Player->Misc1 = MVT_CUBE;
	Expect(View->IsPerspective() && View->IsLit(), "a texture on a cube");
	Player->Misc1 = 0;
	Player->RendMap = REN_DynLight;

	Player->NextSpeedChange = 0.f;
	UPlayer* const Defaults = GetDefault<UPlayer>();
	const INT Lan = Defaults->ConfiguredLanSpeed;
	Ask(TEXT("NETSPEED 1000"));
	Expect(Defaults->ConfiguredInternetSpeed != 1000, "too slow");
	Ask(TEXT("NETSPEED 9000"));
	Expect(Defaults->ConfiguredInternetSpeed == 9000 && Defaults->ConfiguredLanSpeed == Lan, "NETSPEED");
	Ask(TEXT("LANSPEED 30000"));
	Expect(Defaults->ConfiguredInternetSpeed == 9000 && Defaults->ConfiguredLanSpeed == 30000, "LANSPEED");

	// In a network game nobody hides the others.
	Level->GetLevelInfo()->NetMode = NM_Client;
	FStringOutputDevice Answer;
	Expect(!View->UViewport::Exec(TEXT("HIDEACTORS"), Answer) && (Player->ShowFlags & SHOW_Actors), "HIDEACTORS in a network game");
	Expect(!View->UViewport::Exec(TEXT("RMODE 1"), Answer) && Player->RendMap == REN_DynLight, "RMODE in a network game");
	Level->GetLevelInfo()->NetMode = NM_Standalone;

	const TCHAR* const File = TEXT("ViewTests.txt");
	appSaveStringToFile(TEXT("CINEMATICSRATIO 3\r\nREND SKIN\n"), File);
	Ask(TEXT("EXEC ViewTests.txt"));
	Expect(View->CinematicsRatio == 3.f && View->bHideSkin, "EXEC runs every line");
	GFileManager->Delete(File);
}

static void TestClientCommands()
{
	Client->Exec(TEXT("BRIGHTNESS 0.7"));
	Expect(Client->Brightness == 0.7f, "BRIGHTNESS 0.7");
	Client->Exec(TEXT("BRIGHTNESS +"));
	Expect(Abs(Client->Brightness - 0.75f) < 0.001f, "BRIGHTNESS +");
	Client->Exec(TEXT("BRIGHTNESS 7"));
	Expect(Client->Brightness == 1.f, "not too bright");
	Client->Exec(TEXT("BRIGHTNESS +"));
	Expect(Client->Brightness == 0.f, "begins again");
	Client->Exec(TEXT("CONTRAST"));
	Expect(Client->Contrast == 0.5f, "CONTRAST alone");
	Client->Exec(TEXT("GAMMA 0.1"));
	Expect(Client->Gamma == 0.5f, "GAMMA has a lowest value");

	Expect(Client->DynamicGamma == 1, "it is on in the beginning");
	Client->Exec(TEXT("DYNAMICGAMMA 0"));
	Expect(Client->DynamicGamma == 0, "DYNAMICGAMMA 0");
	Client->Exec(TEXT("DYNAMICGAMMA"));
	Expect(Client->DynamicGamma == 1, "DYNAMICGAMMA");

	UViewport* const View = Client->Viewports(0);
	Client->Exec(TEXT("SPLIT ADD"));
	Expect(View->SizeY == 360, "SPLIT ADD");
	Client->Exec(TEXT("SPLIT REMOVE"));
	Expect(View->SizeY == 720, "SPLIT REMOVE");
	Client->Exec(TEXT("VIEWPORTS CINEMATICSRATIO 4"));
	Expect(View->CinematicsRatio == 4.f, "VIEWPORTS sends it to all");
	Expect(Client->GetTextureLODBias(LODSET_World) == Client->TextureLODSet[LODSET_World] - 4, "the usual detail is in the middle");
}

static bool Lies(const UViewport* View, INT X, INT Y, INT SizeX, INT SizeY)
{
	return View->OffsetX == X && View->OffsetY == Y && View->SizeX == SizeX && View->SizeY == SizeY
		&& Abs(View->ScaleX - SizeX / 1280.f) < 0.001f && Abs(View->ScaleY - SizeY / 720.f) < 0.001f;
}

static void TestSplitScreen()
{
	USplitScreenMgr* const Split = Make<USplitScreenMgr>();
	Split->Init(Client);
	Client->SplitScreenMgr = Split;
	UViewport* const First = Client->Viewports(0);
	Split->UpdateSizes();
	Expect(Lies(First, 0, 0, 1280, 720), "one player has everything");

	Split->ActiveSplitViews.AddItem(First);
	for (INT Index = 1; Index < 4; ++Index)
		Split->ActiveSplitViews.AddItem(MakeView());
	Split->UpdateSizes();
	Expect(Lies(First, 0, 0, 640, 360) && Lies(Split->GetSplitView(1), 640, 0, 640, 360) && Lies(Split->GetSplitView(2), 0, 360, 640, 360)
		&& Lies(Split->GetSplitView(3), 640, 360, 640, 360), "four players");
	Expect(!Split->GetSplitView(4) && !Split->GetSplitView(-1), "there is no fifth one");
	UViewport* const Last = Split->ActiveSplitViews.Pop();
	Split->UpdateSizes();
	Expect(Lies(First, 0, 0, 1280, 360) && Lies(Split->GetSplitView(1), 0, 360, 640, 360) && Lies(Split->GetSplitView(2), 640, 360, 640, 360), "three players");
	Split->ActiveSplitViews.Pop();
	Split->BorderThickness = 2;
	Split->UpdateSizes();
	Expect(Lies(First, 2, 2, 1276, 356) && Lies(Split->GetSplitView(1), 2, 362, 1276, 356), "two players with a border");
	Expect(Split->IsSplitScreenViewport(First) && !Split->IsSplitScreenViewport(Last) && !Split->IsSplitScreenViewport(NULL), "who has a view");

	// The overlay lies over everything.
	Split->OverlayView = Last;
	Last->OffsetZ = -100;
	Client->Viewports.RemoveItem(Last);
	Client->Viewports.InsertZeroed(1);
	Client->Viewports(1) = Last;
	Client->ZSortViewports();
	Expect(Client->Viewports(0) == First && Client->Viewports.Last() == Last, "the overlay is drawn last");
	Split->UpdateDisplayFlags();
	Expect(!First->bShowMenu && First->bShowScene && Last->bShowMenu && !Last->bShowScene, "only the overlay has the menus");

	// Several pictures cannot share one brightness.
	Client->Exec(TEXT("DYNAMICGAMMA 1"));
	Expect(Client->DynamicGamma == 0, "DYNAMICGAMMA 1 in split screen");

	// What split screen turned off is not written to the configuration.
	Client->GetClass()->GetDefaultObject<UClient>()->Coronas = 1;
	Client->Coronas = 0;
	Client->SaveConfig();
	FString Saved;
	GConfig->GetString(TEXT("SDLDrv.SDLClient"), TEXT("Coronas"), Saved);
	Expect(Saved == TEXT("True") && Client->Coronas == 0, "Coronas of the player");
	Split->ActiveSplitViews.Empty();
	Split->OverlayView = NULL;
}

struct HOuter : public HHitProxy
{
	DECLARE_HIT_PROXY(HOuter, HHitProxy)
};
struct HInner : public HHitProxy
{
	DECLARE_HIT_PROXY(HInner, HHitProxy)
};

class FWitness : public FHitObserver
{
public:
	FString Name;
	void Click(const FHitCause&, const HHitProxy& Hit)	{ Name = Hit.GetName(); }
};

static void TestHits()
{
	UViewport* const View = Client->Viewports(0);
	struct { HOuter Outer; HInner Inner; } Stack;
	const auto Prepare = [&Stack]
	{
		Stack.Outer.Size = sizeof(HOuter);
		Stack.Inner.Size = sizeof(HInner);
		Stack.Outer.HitColor = FColor(1, 2, 3);
		return (BYTE*)&Stack;
	};
	FWitness Witness;
	const FHitCause Cause(&Witness, View, 0, 0.f, 0.f);
	View->ExecuteHits(Cause, Prepare(), sizeof(Stack));
	Expect(Witness.Name == TEXT("HInner") && Stack.Inner.Parent == &Stack.Outer, "the last one gets the click");
	TCHAR Wanted[] = TEXT("HOuter");
	View->ExecuteHits(Cause, Prepare(), sizeof(Stack), Wanted);
	Expect(Witness.Name == TEXT("HOuter"), "one of a certain class gets the click");
	FColor Color(0, 0, 0);
	Witness.Name = TEXT("");
	View->ExecuteHits(Cause, Prepare(), sizeof(Stack), Wanted, &Color);
	Expect(Color == FColor(1, 2, 3) && !Witness.Name.Len(), "only the color");
	View->ExecuteHits(Cause, Prepare(), sizeof(Stack) - 4);
	Expect(!Witness.Name.Len(), "half a stack is none");
}

// What a renderer answers: 0 is around 1 and 2, 2 is around 3, and 4 stands alone.
static void TestHitStack()
{
	const auto Answer = [](std::vector<uint8_t> Visible, UBOOL ForceAlone = 0, INT Room = 16)
	{
		FHitStack Stack;
		BYTE Data[16] = {};
		INT Size = Room;
		Stack.Begin(Data, &Size);
		const auto Push = [&Stack](BYTE Name) { Stack.Push(&Name, 1); };
		Push('a');
		Push('b');
		Stack.Pop(1, 0);
		Push('c');
		Push('d');
		Expect(Stack.GetCurrent() == 3, "the innermost is drawn");
		Stack.Pop(1, 0);
		Stack.Pop(1, 0);
		Stack.Pop(1, 0);
		Push('e');
		Stack.Pop(1, ForceAlone);
		Expect(Stack.GetCurrent() == -1, "nothing is left");
		Stack.Finish(Visible);
		Expect(!Stack.IsActive(), "the answer ends the search");
		return std::string((char*)Data, Size);
	};
	Expect(Answer({}) == "", "nothing seen");
	Expect(Answer({1}) == "a", "only what is around the others");
	Expect(Answer({1, 1}) == "ab", "what is inside goes before what is around it");
	Expect(Answer({1, 1, 1}) == "ac", "the later one goes before the earlier one");
	Expect(Answer({1, 1, 0, 1}) == "acd", "with all it is in");
	Expect(Answer({1, 1, 1, 1, 1}) == "e", "the last one");
	Expect(Answer({1}, 1) == "e", "seen or not");
	Expect(Answer({1, 1, 0, 1}, 0, 2) == "", "no room");
}

int main()
{
	static FSystemFileManager Files;
	static FConsoleErrors Errors;
	static FConsoleMessages Messages;
	GIsStarted = 1;
	appInit(TEXT("Avaris"), TEXT("Test -NOHOMEDIR"), GNull, &Errors, &Messages, &Files, FConfigCacheIni::Factory, 0);
	GIsScriptable = 0;
	GConfig->SetString(TEXT("Engine.Engine"), TEXT("Canvas"), TEXT("Engine.Canvas"));
	GConfig->SetString(TEXT("Engine.Engine"), TEXT("Input"), TEXT("Engine.Input"));
	ConstructObject<UFont>(UFont::StaticClass(), UObject::CreatePackage(NULL, TEXT("WarfareFonts")), TEXT("DefaultFont"), RF_Public | RF_Standalone);
	MakeWorld();
	TestViewCommands();
	TestClientCommands();
	TestSplitScreen();
	TestHits();
	TestHitStack();
	printf("ViewTests: %i failures\n", Failures);
	fflush(NULL);
	_exit(Failures ? 1 : 0);
}
