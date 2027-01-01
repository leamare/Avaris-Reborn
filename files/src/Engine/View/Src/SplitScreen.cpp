// Up to four players at one computer.

#include "Engine.h"
#include "UnNet.h"

IMPLEMENT_CLASS(USplitScreenMgr);

static ULevel* GetGameLevel()
{
	ULevel* const Level = CastChecked<UGameEngine>(UEngine::GEngine)->GLevel;
	check(Level);
	return Level;
}

UBOOL USplitScreenMgr::IsMenuLevel()
{
	const UGameEngine* const Engine = Cast<UGameEngine>(UEngine::GEngine);
	return Engine && Engine->GLevel && !appStricmp(Engine->GLevel->GetOuter()->GetName(), TEXT("MENU"));
}

UBOOL USplitScreenMgr::IsSplitScreenViewport(UViewport* Viewport)
{
	return Viewport && ActiveSplitViews.FindItemIndex(Viewport) != INDEX_NONE;
}

// =====================================================================================================================
//  Views
// =====================================================================================================================

UViewport* USplitScreenMgr::OpenView()
{
	UViewport* const Viewport = Client->NewViewport(NAME_None);
	Viewport->Console = Client->Viewports(0)->Console;
	debugf(NAME_DevSplitScreen, TEXT("New view %s"), Viewport->GetName());
	return Viewport;
}

// The window of the game becomes the view of the first player.
void USplitScreenMgr::SetupFirstView()
{
	guard(USplitScreenMgr::SetupFirstView);
	if (ActiveSplitViews.Num())
		return;
	UViewport* const First = Client->Viewports(0);
	ActiveSplitViews.AddItem(First);
	if (First->GUIController)
		First->GUIController->eventAddChildViewport(First);
	unguard;
}

// The overlay, and a camera for it in every new level.
void USplitScreenMgr::SetupOverlay()
{
	guard(USplitScreenMgr::SetupOverlay);
	ULevel* const Level = GetGameLevel();
	if (!OverlayView)
	{
		OverlayView = OpenView();
		OverlayView->GUIController = Client->Viewports(0)->GUIController;
		if (OverlayView->GUIController)
			OverlayView->GUIController->ViewportOwner = OverlayView;
		OverlayView->OffsetZ = -100;
	}
	if (OverlayView->Actor)
		return;
	APlayerController* const Camera = Level->SpawnOverlayCameraActor(OverlayView, ROLE_None);
	check(Camera);
	OverlayView->SetGamepadID(UViewport::INVALID_GAMEPAD_ID - 1);		// None, but not one that waits for a gamepad.
	OverlayView->Input->Init(OverlayView);
	OverlayView->OpenWindow(1, 0, 0, 0, 0, 0);
	UpdateSplitViewports();

	// The scene behind the menus goes on for the new camera.
	if (!IsMenuLevel())
		return;
	for (INT Index = 0; Index < Level->Actors.Num(); ++Index)
		if (ASceneManager* const Scene = Cast<ASceneManager>(Level->Actors(Index)))
		{
			Scene->TriggerActor = Camera;
			Scene->SceneStarted();
			break;
		}
	unguard;
}

// Takes the player and everything that belongs to the first view from this one and closes it.
void USplitScreenMgr::ReleaseView(UViewport* Viewport)
{
	guard(USplitScreenMgr::ReleaseView);
	const UViewport* const First = Client->Viewports(0);
	if (Viewport == First)
		return;
	if (Viewport->Actor && Viewport->Actor != First->Actor)
		GetGameLevel()->DestroyActor(Viewport->Actor);
	Viewport->Actor = NULL;
	Viewport->GUIController = NULL;
	Viewport->Console = NULL;
	delete Viewport;
	unguard;
}

void USplitScreenMgr::RemoveOverlay()
{
	guard(USplitScreenMgr::RemoveOverlay);
	UViewport* const First = Client->Viewports(0);
	if (First->GUIController)
		First->GUIController->ViewportOwner = First;
	if (OverlayView)
		ReleaseView(OverlayView);
	OverlayView = NULL;
	unguard;
}

UViewport* USplitScreenMgr::CreateSplitViewport()
{
	guard(USplitScreenMgr::CreateSplitViewport);
	if (ActiveSplitViews.Num() >= MaxSplitScreens)
	{
		debugf(NAME_DevSplitScreen, TEXT("There is no room for another player"));
		return NULL;
	}
	SetupFirstView();
	SetupOverlay();
	UViewport* const Viewport = OpenView();
	ActiveSplitViews.AddItem(Viewport);
	Viewport->CurrentNetSpeed = Client->Viewports(0)->CurrentNetSpeed;
	Viewport->Input->Init(Viewport);
	Viewport->OpenWindow(1, 0, 0, 0, 0, 0);
	UpdateSplitViewports();
	Client->ZSortViewports();
	return Viewport;
	unguard;
}

UBOOL USplitScreenMgr::RemoveSplitViewport(UViewport* Viewport)
{
	guard(USplitScreenMgr::RemoveSplitViewport);
	if (!Viewport)
		return 0;
	ActiveSplitViews.RemoveItem(Viewport);
	if (Viewport->GUIController)
		Viewport->GUIController->eventRemoveChildViewport(Viewport);
	ReleaseView(Viewport);

	// One player alone has the whole window again.
	if (ActiveSplitViews.Num() == 1)
		return RemoveSplitViewport(ActiveSplitViews(0));
	if (!ActiveSplitViews.Num())
		RemoveOverlay();
	UpdateSplitViewports();
	UpdateHuds();
	return 1;
	unguard;
}

void USplitScreenMgr::ResetState()
{
	guard(USplitScreenMgr::ResetState);
	// What is still being counted for them belongs to their place in the list, which changes.
	for (INT Index = 0; Index < ActiveSplitViews.Num(); ++Index)
		GOcclusionTests.Forget(ActiveSplitViews(Index));
	if (OverlayView)
		GOcclusionTests.Forget(OverlayView);
	while (ActiveSplitViews.Num())
		RemoveSplitViewport(ActiveSplitViews(0));
	unguard;
}

// =====================================================================================================================
//  Players
// =====================================================================================================================

void USplitScreenMgr::ShareMenus(UViewport* Viewport)
{
	guard(USplitScreenMgr::ShareMenus);
	Viewport->GUIController = Client->InteractionMaster->GetGUIController(NULL);
	if (Viewport->GUIController)
		Viewport->GUIController->eventAddChildViewport(Viewport);
	else
		Viewport->GUIController = Client->Viewports(0)->GUIController;
	unguard;
}

APlayerController* USplitScreenMgr::CreateSplitPlayer(UViewport* Viewport, INT GamepadID)
{
	guard(USplitScreenMgr::CreateSplitPlayer);
	ULevel* const Level = GetGameLevel();

	// The engine looks after the player of the first view.
	if (Viewport && ActiveSplitViews.Num() && Viewport == ActiveSplitViews(0))
		return Viewport->Actor;
	if (OverlayView)
	{
		SetupOverlay();
		if (Viewport == OverlayView)
			return OverlayView->Actor;
	}

	FURL URL;
	URL.LoadURLConfig(TEXT("DefaultPlayer"), TEXT("DefUser"));
	if (Viewport && Viewport->Profile)
	{
		UGameStartInfoBase* const Start = UGameStartInfoBase::GetGameStart();
		check(Start);
		URL = FURL(&Viewport->PlayerURL, *Start->eventGetSpawnURL(Max(ActiveSplitViews.FindItemIndex(Viewport), 0), Viewport->Profile), TRAVEL_Partial);
	}
	debugf(NAME_DevSplitScreen, TEXT("Another player: %s"), *URL.String());

	const BYTE NetMode = Level->GetLevelInfo()->NetMode;
	if (NetMode == NM_Client)
	{
		if (bClientPlayerActive)
		{
			// The server makes the player, UChildConnection::HandleClientPlayer gives them a view.
			UNetConnection* const Server = Level->NetDriver->ServerConnection;
			Server->Logf(TEXT("JOINSPLIT GAMEPAD=%d URL=%s"), GamepadID, *URL.String());
			Server->FlushNet();
		}
		else if (Viewport)
		{
			// The first player comes first. Until then a camera stands in.
			ACamera* const Camera = CastChecked<ACamera>(Level->SpawnActor(ACamera::StaticClass(), NAME_None, FVector(0, 0, 0), FRotator(0, 0, 0), NULL, IGNORE_SPAWN_Collision));
			Camera->SetFlags(RF_NotForClient | RF_NotForServer);
			Camera->ShowFlags = SHOW_GameDefault;
			Camera->RendMap = REN_DynLight;
			Camera->SetPlayer(Viewport);
			Viewport->SetGamepadID(GamepadID);
		}
		return NULL;
	}
	if (NetMode != NM_Standalone && NetMode != NM_ListenServer)
		return NULL;

	const UBOOL bNewView = !Viewport;
	if (bNewView)
		Viewport = CreateSplitViewport();
	if (!Viewport)
		return NULL;
	FString Error;
	APlayerController* const Player = Level->SpawnPlayActor(Viewport, ROLE_SimulatedProxy, URL, Error);
	if (!Player)
		debugf(NAME_DevSplitScreen, TEXT("The player cannot join: %s"), *Error);
	if (!Player)
	{
		if (bNewView)
			RemoveSplitViewport(Viewport);
		return NULL;
	}
	Viewport->SetGamepadID(GamepadID);		// The new controller of a view that was there before has the first one.
	if (bNewView)
		ShareMenus(Viewport);
	return Player;
	unguard;
}

void USplitScreenMgr::MatchSplitViewportsToActors()
{
	guard(USplitScreenMgr::MatchSplitViewportsToActors);
	if (IsMenuLevel())
	{
		ResetState();
		return;
	}
	for (INT Index = 0; Index < ActiveSplitViews.Num(); ++Index)
		CreateSplitPlayer(ActiveSplitViews(Index), ActiveSplitViews(Index)->GamepadID);
	UpdateSplitViewports();
	UpdateHuds();
	unguard;
}

void USplitScreenMgr::NotifyReceivedClientPlayer()
{
	guard(USplitScreenMgr::NotifyReceivedClientPlayer);
	bClientPlayerActive = 1;
	MatchSplitViewportsToActors();
	unguard;
}

void USplitScreenMgr::NotifyLevelChange()
{
	guard(USplitScreenMgr::NotifyLevelChange);
	bClientPlayerActive = 0;
	eventNotifyLevelChange();
	unguard;
}

// =====================================================================================================================
//  What the views show
// =====================================================================================================================

void USplitScreenMgr::UpdateSplitViewports()
{
	guard(USplitScreenMgr::UpdateSplitViewports);
	UpdateDisplayFlags();
	UpdateDetailLevels();
	UpdateSizes();
	unguard;
}

void USplitScreenMgr::UpdateDisplayFlags()
{
	guard(USplitScreenMgr::UpdateDisplayFlags);
	if (!Client->Viewports.Num() || !Client->Viewports(0))
		return;
	const UBOOL bMenuLevel = IsMenuLevel();
	for (INT Index = 0; Index < ActiveSplitViews.Num(); ++Index)
	{
		ActiveSplitViews(Index)->bShowMenu = 0;
		ActiveSplitViews(Index)->bShowScene = 1;
		ActiveSplitViews(Index)->bDisableDraw = bMenuLevel;
	}
	if (!ActiveSplitViews.Num())
	{
		Client->Viewports(0)->bShowMenu = Client->Viewports(0)->bShowScene = 1;
		Client->Viewports(0)->bDisableDraw = 0;
	}
	if (OverlayView)
	{
		OverlayView->bShowMenu = 1;
		OverlayView->bShowScene = bMenuLevel;
	}
	unguard;
}

static void PlaceView(UViewport* Viewport, INT X, INT Y, INT SizeX, INT SizeY, INT WholeX, INT WholeY)
{
	Viewport->OffsetX = X;
	Viewport->OffsetY = Y;
	Viewport->SizeX = SizeX;
	Viewport->SizeY = SizeY;
	Viewport->ScaleX = (FLOAT)SizeX / WholeX;
	Viewport->ScaleY = (FLOAT)SizeY / WholeY;
}

void USplitScreenMgr::UpdateSizes()
{
	guard(USplitScreenMgr::UpdateSizes);
	// Column, row, width and height of each view, counted in halves of the window.
	static const BYTE Places[][4][4] =
	{
		{ { 0, 0, 2, 1 }, { 0, 1, 2, 1 } },
		{ { 0, 0, 2, 1 }, { 0, 1, 1, 1 }, { 1, 1, 1, 1 } },
		{ { 0, 0, 1, 1 }, { 1, 0, 1, 1 }, { 0, 1, 1, 1 }, { 1, 1, 1, 1 } },
	};
	if (!Client->Viewports.Num() || !Client->Viewports(0))
		return;
	INT WholeX, WholeY;
	Client->GetInitScreenSize(WholeX, WholeY);
	if (OverlayView)
		PlaceView(OverlayView, 0, 0, WholeX, WholeY, WholeX, WholeY);

	const INT Count = Min(ActiveSplitViews.Num(), 4);
	if (Count < 2)
	{
		PlaceView(Client->Viewports(0), 0, 0, WholeX, WholeY, WholeX, WholeY);
		return;
	}
	for (INT Index = 0; Index < Count; ++Index)
	{
		const BYTE* const Place = Places[Count - 2][Index];
		const INT Border = BorderThickness;
		PlaceView(ActiveSplitViews(Index), Place[0] * (WholeX / 2) + Border, Place[1] * (WholeY / 2) + Border,
			Place[2] * WholeX / 2 - 2 * Border, Place[3] * WholeY / 2 - 2 * Border, WholeX, WholeY);
	}
	unguard;
}

// There is a HUD for half a window and one for everything else. Who gets the other shape needs the other one.
void USplitScreenMgr::UpdateHuds()
{
	guard(USplitScreenMgr::UpdateHuds);
	static const TCHAR Ending[] = TEXT("_Split");
	if (IsMenuLevel())
		return;
	for (INT Index = 0; Index < Client->Viewports.Num(); ++Index)
	{
		UViewport* const Viewport = Client->Viewports(Index);
		AHUD* const HUD = Viewport != OverlayView && Viewport->Actor ? Viewport->Actor->myHUD : NULL;
		if (!HUD || HUD->bDeleteMe)
			continue;
		const UBOOL bForHalf = FString(HUD->GetClass()->GetName()).Right(ARRAY_COUNT(Ending) - 1) == Ending;
		if (bForHalf == (ActiveSplitViews.Num() > 1 && !Viewport->IsSmallScreen()))
			continue;
		const UObject* const Board = (UObject*)HUD->Scoreboard;
		struct { UClass *HUD, *Scoreboard; } Parms = { bForHalf ? HUD->GetClass()->GetSuperClass() : HUD->GetClass(), Board ? Board->GetClass() : NULL };
		UFunction* const Function = Viewport->Actor->FindFunctionChecked(TEXT("ClientSetHUD"));
		check(Function->ParmsSize == sizeof(Parms));
		Viewport->Actor->ProcessEvent(Function, &Parms);
	}
	unguard;
}

// The more views, the less there is in each.
void USplitScreenMgr::UpdateDetailLevels()
{
	guard(USplitScreenMgr::UpdateDetailLevels);
	if (!Client->Viewports.Num() || !Client->Viewports(0))
		return;
	const INT Count = ActiveSplitViews.Num();
	GetGameLevel()->GetLevelInfo()->bUseDynamicDrawScale = !Count;
	if (Count)
		Client->Exec(TEXT("DYNAMICGAMMA 0"));
	else if (!IsMenuLevel())
		Client->Exec(TEXT("DYNAMICGAMMA 1"));

	if (!SSDetailLevels.Num())
	{
		debugf(NAME_DevSplitScreen, TEXT("There are no levels of detail"));
		return;
	}
	// Those for three and four players were made for the Xbox, halve the angle of view and leave most of the scene out.
	const FSplitScreenDetailLevel& Detail = SSDetailLevels(Clamp(Count - 1, 0, Min(SSDetailLevels.Num() - 1, 1)));
	if (!Count)
		SetDetail(Client->Viewports(0), Detail);
	for (INT Index = 0; Index < Count; ++Index)
		SetDetail(ActiveSplitViews(Index), Detail);

	// What the player turned off stays off.
	const UClient* const Configured = Client->GetClass()->GetDefaultObject<UClient>();
	Client->Coronas = Detail.bCoronas && Configured->Coronas;
	Client->NoDynamicLights = !Detail.bDynamicLights || Configured->NoDynamicLights;
	Client->Decals = Detail.bDecals && Configured->Decals;
	Client->DecoLayers = Detail.bTerrainDecoLayers && Configured->DecoLayers;
	Client->Projectors = Detail.bProjectors && Configured->Projectors;

	ULevel* const Level = GetGameLevel();
	const URenderDevice* const RenDev = Client->Viewports(0)->RenDev;
	Level->DetailChange((EDetailMode)(RenDev ? Min<INT>(Detail.DetailMode, RenDev->GetDetailMode()) : Detail.DetailMode));
	Level->Exec(*FString::Printf(TEXT("PARTICLEATTEN %f"), Detail.ReduceParticles));
	unguard;
}

void USplitScreenMgr::SetDetail(UViewport* Viewport, const FSplitScreenDetailLevel& Detail)
{
	Viewport->bForceBlobShadows = Detail.bBlobShadows;
	Viewport->bShowCameraEffects = Detail.bCameraEffects;
	Viewport->ScaleFOVX = Viewport->ScaleFOVY = Detail.ReduceFOV;
}
