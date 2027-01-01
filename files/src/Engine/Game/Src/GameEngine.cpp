// The engine of the game: its start, and everything that happens in a frame.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"
#include "UnNet.h"
#include "UnMovieScreen.h"
#include "GameParts.h"
#include "FConfigCacheIni.h"

IMPLEMENT_CLASS(UGameEngine);

void UGameEngine::Serialize(FArchive& Ar)
{
	guard(UGameEngine::Serialize);
	Super::Serialize(Ar);
	Ar << GLevel << GEntry << GPendingLevel;
	unguardobj;
}

UViewport* UGameEngine::GetMainViewport() const
{
	return Client && Client->Viewports.Num() ? Client->Viewports(0) : NULL;
}

/*-----------------------------------------------------------------------------
	Start and end.
-----------------------------------------------------------------------------*/

template<class T> static T* Create(const TCHAR* ClassName)
{
	return ConstructObject<T>(UObject::StaticLoadClass(T::StaticClass(), NULL, ClassName, NULL, LOAD_NoFail, NULL));
}

// The player's window with menus, console and keys.
static UViewport* CreateViewport(UClient* Client)
{
	guard(CreateViewport);
	UInput::StaticInitInput();
	UInteractionMaster* const Menus = Client->InteractionMaster = Create<UInteractionMaster>(TEXT("Engine.InteractionMaster"));
	Menus->Client = Client;
	UViewport* const Viewport = Client->NewViewport(NAME_None);

	if (UBaseGUIController* const Controller = Cast<UBaseGUIController>(Menus->eventAddInteraction(TEXT("ini:Engine.Engine.GUIController"), NULL, 0)))
	{
		Controller->ViewportOwner = Viewport;
		Controller->InitializeController();
		Viewport->GUIController = Controller;
	}
	else
		debugf(TEXT("Could not spawn a GUI Controller!"));

	if (UInteraction* const Console = Menus->eventAddInteraction(TEXT("ini:Engine.Engine.Console"), NULL, 0))
		Menus->Console = Viewport->Console = Console;
	Viewport->Input->Init(Viewport);
	return Viewport;
	unguard;
}

// The first word of the command line, or nothing if that is an option.
static FString GetStartURL()
{
	const TCHAR* CmdLine = appCmdLine();
	FString Word = ParseToken(CmdLine, 0);
	if (Word == TEXT("SERVER") || Word == TEXT("-SERVER"))
		Word = ParseToken(CmdLine, 0);
	if (Word.Len() && Word[0] != '-')
		return Word;
	// Nobody could leave the menu of a server.
	FString ServerMap;
	if (!GIsClient)
		GConfig->GetString(TEXT("Engine.ServerConsole"), TEXT("Map"), ServerMap);
	return ServerMap.Len() ? ServerMap : FURL::DefaultLocalMap;
}

void UGameEngine::Init()
{
	guard(UGameEngine::Init);
	check(sizeof(*this) == GetClass()->GetPropertiesSize());
	AddFoundMaps();
	FMovieScreen::ChooseSubtitles();
	UEngine::Init();
	GLevel = NULL;
	GEntry = NULL;
	appCleanFileCache();

	FURL DefaultURL;
	DefaultURL.LoadURLConfig(TEXT("DefaultPlayer"), TEXT("User"));
	FString Error;
	UViewport* Viewport = NULL;
	UBOOL bOpened = 0;
	if (GIsClient)
	{
		Client = Create<UClient>(TEXT("ini:Engine.Engine.ViewportManager"));
		Client->Init(this);
		GRenDev = Create<URenderDevice>(TEXT("ini:Engine.Engine.RenderDevice"));
		GRenDev->Init();

		if (!LoadMap(FURL(TEXT("Entry")), NULL, NULL, Error))
			appErrorf(LocalizeError(TEXT("FailedBrowse"), TEXT("Engine")), TEXT("Entry"), *Error);
		GEntry = GLevel;

		Viewport = CreateViewport(Client);
		if ((!Viewport->Actor || Viewport->Actor->bDeleteMe) && !GLevel->SpawnPlayActor(Viewport, ROLE_SimulatedProxy, DefaultURL, Error))
			appErrorf(TEXT("%s"), *Error);
		// Nobody should wait for the first level, or for a renderer that is still getting ready, without a window.
		if (!Client->ShowsStartupScreens())
		{
			Viewport->OpenWindow(0, 0, INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE);
			if (!GIsBenchmarking)
				FMovieScreen::BeginLoading(Viewport);
			bOpened = 1;
		}
		InitAudio();
	}
	debugf(NAME_Init, TEXT("Game engine initialized"));

	// All that is there now stays between the levels.
	for (FObjectIterator It; It; ++It)
		It->SetFlags(RF_TagPersist);

	const FString Start = GetStartURL();
	const FURL URL(&DefaultURL, *Start, TRAVEL_Partial);
	if (!URL.Valid)
		appErrorf(LocalizeError(TEXT("InvalidUrl"), TEXT("Engine")), *Start);
	UBOOL bStarted = Browse(URL, NULL, Error);
	if (!bStarted && !Error.Len() && Start != FURL::DefaultLocalMap)
		bStarted = Browse(FURL(&DefaultURL, *FURL::DefaultLocalMap, TRAVEL_Partial), NULL, Error);		// While it connects.
	if (!bStarted)
		appErrorf(LocalizeError(TEXT("FailedBrowse"), TEXT("Engine")), *Start, *Error);

	if (Viewport && !bOpened)
		Viewport->OpenWindow(0, 0, INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE);
	unguard;
}

void UGameEngine::Destroy()
{
	guard(UGameEngine::Destroy);
	CancelPending();
	GLevel = NULL;
	debugf(NAME_Exit, TEXT("Game engine shut down"));
	Super::Destroy();
	unguard;
}

/*-----------------------------------------------------------------------------
	Frames.
-----------------------------------------------------------------------------*/

FLOAT UGameEngine::GetMaxTickRate()
{
	guard(UGameEngine::GetMaxTickRate);
	const UNetDriver* const Net = GLevel ? GLevel->NetDriver : NULL;
	if (Net && !GIsClient)
	{
		// A dedicated server. A demo of it shall look smoother.
		static const UBOOL bLan = ParseParam(appCmdLine(), TEXT("lanplay"));
		const UNetDriver* const Demo = GLevel->DemoRecDriver;
		if (Demo && !Demo->ServerConnection)
			return Clamp(bLan ? Demo->LanServerMaxTickRate : Demo->NetServerMaxTickRate, 20, 60);
		return Clamp(bLan ? Net->LanServerMaxTickRate : Net->NetServerMaxTickRate, 10, 120);
	}

	// With a very low limit nobody could reach the setting again.
	const FLOAT Limit = Client && Client->FrameRateLimit > 0 ? ::Max(Client->FrameRateLimit, 20) : 0;
	if (Net && Net->ServerConnection && GLevel->GetLevelInfo()->bCapFramerate)
	{
		// Every frame sends a move.
		const FLOAT NetLimit = ::Min(90.f, Net->ServerConnection->CurrentNetSpeed / GLevel->GetLevelInfo()->MoveRepSize);
		return Limit > 0 ? ::Min(Limit, NetLimit) : NetLimit;
	}
	return Limit;
	unguard;
}

// A pause and the menus let the mouse out of the window.
void UGameEngine::UpdateMouseCapture()
{
	static UBOOL bWasFree = 1;
	UViewport* const Viewport = GetMainViewport();
	if (!Viewport || Client->Viewports.Num() != 1 || !GLevel || Viewport->IsFullscreen())
	{
		bWasFree = 0;
		return;
	}
	const UBOOL bFree = GLevel->IsPaused() || Viewport->bShowWindowsMouse;
	if (bFree && !bWasFree)
		Viewport->SetMouseCapture(0, 0, 0);
	else if (!bFree && bWasFree && Client->CaptureMouse)
		Viewport->SetMouseCapture(1, 1, 1);
	bWasFree = bFree;
}

// A slow computer shows less, and fewer particles step by step.
void UGameEngine::UpdateDetail(FLOAT DeltaSeconds)
{
	if (!Client || GIsBenchmarking)
		return;
	const FLOAT Desired = Client->MinDesiredFrameRate;
	const UBOOL bVerySlow = DeltaSeconds > 1.f / Clamp(Desired - 5.f, 1.f, 100.f);
	ALevelInfo* const Info = GLevel->GetLevelInfo();
	Info->bDropDetail = DeltaSeconds > 1.f / Clamp(Desired, 1.f, 100.f);
	Info->bAggressiveLOD = bVerySlow;
	Info->SpawnParticleAtten = Clamp<FLOAT>(Info->SpawnParticleAtten + (bVerySlow ? -0.03f : 0.03f), Info->ParticleAttenRange.Min, Info->ParticleAttenRange.Max);
	Info->DynamicParticleAtten = Info->SpawnParticleAtten;
}

void UGameEngine::TickLevels(FLOAT DeltaSeconds)
{
	guard(UGameEngine::TickLevels);
	GameCycles = 0;
	FUNC_CLOCK(GameCyc, GameCycles);
	if (GLevel)
	{
		UpdateDetail(DeltaSeconds);
		GLevel->Tick(LEVELTICK_All, DeltaSeconds);
	}
	if (GEntry && GEntry != GLevel)
		GEntry->Tick(LEVELTICK_TimeOnly, DeltaSeconds);

	// While it connects, the player still is in the entry level.
	if (const UViewport* const Viewport = GetMainViewport())
		if (Viewport->Actor && Viewport->Actor->GetLevel() != GLevel)
			Viewport->Actor->GetLevel()->Tick(LEVELTICK_All, DeltaSeconds);
	if (Client && Client->InteractionMaster)
		Client->InteractionMaster->MasterProcessTick(DeltaSeconds);
	unguard;
}

void UGameEngine::Tick(FLOAT DeltaSeconds)
{
	guard(UGameEngine::Tick);
	FUNC_CLOCK(TiCyc, TickCycles);
	if (DeltaSeconds < 0.f)
		appErrorf(TEXT("Negative delta time!"));
	if (Client && !Client->Viewports.Num())
	{
		debugf(TEXT("All Windows Closed"));
		appRequestExit(0);
		return;
	}
	if (Client)
		FMovieScreen::PlayRequested(GetMainViewport(), Audio);
	UpdateMouseCapture();
	UObject::StaticTick();
	TickLevels(DeltaSeconds);

	// A new level starts with a new frame.
	if (TravelServer(DeltaSeconds) || TravelClient())
		return;
	TickPending(DeltaSeconds);

	if (Client)
	{
		ClientCycles = 0;
		Client->Tick(DeltaSeconds);
	}
	++GTicks;
	unguard;
}

/*-----------------------------------------------------------------------------
	Mouse and messages.
-----------------------------------------------------------------------------*/

void UGameEngine::MouseDelta(UViewport* Viewport, DWORD Buttons, FLOAT DX, FLOAT DY)
{
	guard(UGameEngine::MouseDelta);
	// A click into the window gives the mouse back to the game.
	if ((Buttons & MOUSE_FirstHit) && Client && Client->Viewports.Num() == 1 && GLevel && !GetMainViewport()->IsFullscreen()
		&& !GLevel->IsPaused() && !Viewport->bShowWindowsMouse)
		Viewport->SetMouseCapture(1, 1, 1);
	else if ((Buttons & MOUSE_LastRelease) && !Client->CaptureMouse)
		Viewport->SetMouseCapture(0, 0, 0);
	unguard;
}

void UGameEngine::MousePosition(UViewport* Viewport, DWORD Buttons, FLOAT X, FLOAT Y)
{
	if (!Viewport)
		return;
	Viewport->WindowsMouseX = X;
	Viewport->WindowsMouseY = Y;
}

// -1 seconds: the game is too old for the server.
void UGameEngine::SetProgress(const TCHAR* Str1, const TCHAR* Str2, FLOAT Seconds)
{
	guard(UGameEngine::SetProgress);
	APlayerController* const Player = GetMainViewport() ? GetMainViewport()->Actor : NULL;
	if (!Player)
		return;
	if (Seconds == -1.f && Player->myHUD)
		Player->myHUD->eventShowUpgradeMenu();
	Player->eventSetProgressMessage(0, Str1, FColor(255, 255, 255));
	Player->eventSetProgressMessage(1, Str2, FColor(255, 255, 255));
	Player->eventSetProgressTime(Seconds);
	unguard;
}

void UGameEngine::UpdateConnectingMessage()
{
	guard(UGameEngine::UpdateConnectingMessage);
	const APlayerController* const Player = GPendingLevel && GetMainViewport() ? GetMainViewport()->Actor : NULL;
	if (!Player || Player->ProgressTimeOut >= Player->Level->TimeSeconds)
		return;
	const FURL& URL = GPendingLevel->URL;
	if (GPendingLevel->DemoRecDriver)
		SetProgress(TEXT(""), *URL.Map, 60.f);
	else
		SetProgress(LocalizeProgress(TEXT("ConnectingText"), TEXT("Engine")),
			*FString::Printf(LocalizeProgress(TEXT("ConnectingURL"), TEXT("Engine")), *URL.Host, *URL.Map), 60.f);
	unguard;
}
