// The window of the editor: its frames, its settings and how it is divided.
#include "EditorLog.h"
#include "EditorMenus.h"
#include "EditorWindow.h"
#include "GuiDrawing.h"
#include "SDLVideoMode.h"
#include "imgui_impl_sdl3.h"
#include "imgui_internal.h"

// The backend has it, but does not declare it.
ImGuiKey ImGui_ImplSDL3_KeyEventToImGuiKey(SDL_Keycode Key, SDL_Scancode Place);

static const TCHAR* const Section = TEXT("AvarisEditor");
static const TCHAR* const LayoutFile = TEXT("EditorLayout.ini");

void FEditorWindow::Open()
{
	guard(FEditorWindow::Open);
	GTools.Shell = this;
	UClient* const Client = GUnrealEd->Client;
	Host = CastChecked<USDLViewport>(Client->NewViewport(TEXT("EditorWindow")));
	GUnrealEd->Level->SpawnViewActor(Host);
	Host->Actor->ShowFlags = 0;
	Host->Actor->RendMap = REN_None;
	Host->Input->Init(Host);
	INT Width = 1600, Height = 900;
	UBOOL bMaximized = 1;
	GConfig->GetInt(Section, TEXT("WindowX"), Width);
	GConfig->GetInt(Section, TEXT("WindowY"), Height);
	GConfig->GetBool(Section, TEXT("Maximized"), bMaximized);
	Host->OpenWindow(0, 0, Width, Height, INDEX_NONE, INDEX_NONE);
	SDL_SetWindowMinimumSize(Host->Window, 800, 600);		// The lights need 512 lines to draw in.
	if (bMaximized)
		SDL_MaximizeWindow(Host->Window);
	SDL_StartTextInput(Host->Window);

	ImGui::CreateContext();
	ImGuiIO& IO = ImGui::GetIO();
	IO.ConfigFlags |= ImGuiConfigFlags_DockingEnable | ImGuiConfigFlags_NavEnableKeyboard;
	IO.ConfigWindowsMoveFromTitleBarOnly = true;
	IO.BackendFlags |= ImGuiBackendFlags_RendererHasTextures | ImGuiBackendFlags_RendererHasVtxOffset;
	IO.BackendRendererName = "Avaris";
	IO.IniFilename = NULL;
	ImGui_ImplSDL3_InitForOther(Host->Window);
	ImGui_ImplSDL3_SetGamepadMode(ImGui_ImplSDL3_GamepadMode_Manual);
	SetupTheme(Max(SDL_GetWindowDisplayScale(Host->Window) / SDLPixelDensity(Host->Window), 1.f));
	Scripts.Later = [this](std::function<void()> Task) { Later(Task); };
	Scripts.ShowDefaults = [this](UClass* Class) { ShowClassDefaults(Class); };
	Scripts.WithoutMap = [this](std::function<UBOOL()> Task) { return RunWithoutMap(Task); };
	Debugger.Later = Scripts.Later;
	Debugger.StartGame = [this](const TArray<FString>& Options) { return PlayMap(Options); };
	Debugger.ComeForward = [this] { SDL_RaiseWindow(Host->Window); };
	Assets.Later = Scripts.Later;
	Assets.ShowDefaults = Scripts.ShowDefaults;
	Assets.GetMapPath = [this] { return MapPath; };
	Assets.EditScript = [this](UClass* Class)
	{
		Later([this, Class] { Scripts.Open(Class); });
	};
	Assets.NewClass = [this](UClass* Parent)
	{
		Scripts.bOpen = 1;
		WantedFocus = TEXT("Scripts");
		Scripts.NewClass(Parent);
	};
	MapWindows.Later = Scripts.Later;
	Shapes.Later = Scripts.Later;
	Terrains.Later = Scripts.Later;
	Terrains.ShowProperties = [this] { ShowActorProperties(); };
	Scenes.Later = Scripts.Later;
	Scenes.Run = [this](const TCHAR* Command) { Run(Command); };
	Materials.Later = Scripts.Later;
	Materials.NewMaterial = [this] { Assets.Open(TEXT("NEWMATERIAL")); };
	Materials.ShowAsset = [this](UMaterial* Material)
	{
		GUnrealEd->CurrentMaterial = Material;
		WantedFocus = TEXT("Assets");
		Assets.Open(TEXT("TEXTURES"));
	};
	Assets.OpenMaterial = [this](UMaterial* Material) { Materials.Open(Material); };
	Particles.Later = Scripts.Later;
	Scenes.OpenScript = Particles.OpenScript = [this](const FString& Path)
	{
		Scripts.bOpen = 1;
		WantedFocus = TEXT("Scripts");
		Scripts.OpenFile(Path);
	};
	MapWindows.Run = [this](const TCHAR* Command) { Run(Command); };
	MapWindows.Init();
	LoadSettings();
	OpenViews();
	UpdateTitle();
	FramesToDraw = 4;
	unguard;
}

void FEditorWindow::Close()
{
	guard(FEditorWindow::Close);
	MapWindows.Close();
	SaveSettings();
	GTools.Shell = NULL;
	ImGui_ImplSDL3_Shutdown();
	ImGui::DestroyContext();
	unguard;
}

void FEditorWindow::LoadSettings()
{
	guard(FEditorWindow::LoadSettings);
	FString Layout;
	if (GFileManager->Exists(LayoutFile) && appLoadFileToString(Layout, LayoutFile))
		ImGui::LoadIniSettingsFromMemory(*Layout, Layout.Len());
	else
		WantedLayout = 0;
	GConfig->GetArray(Section, TEXT("RecentMaps"), RecentMaps);
	GConfig->GetBool(Section, TEXT("ShowLog"), bShowLog);
	GConfig->GetBool(Section, TEXT("ModernControls"), bModernControls);
	INT Fitting = BACK_Center;
	GConfig->GetInt(Section, TEXT("BackgroundFitting"), Fitting);
	BackgroundFitting = (EBackground)Clamp(Fitting, 0, (INT)BACK_Stretch);
	FString Picture;
	if (GConfig->GetString(Section, TEXT("Background"), Picture) && Picture.Len())
		SetBackground(Picture);
	LoadToolSettings();
	Scripts.LoadSettings();
	Debugger.LoadSettings();
	Assets.LoadSettings();
	unguard;
}

void FEditorWindow::SaveSettings()
{
	guard(FEditorWindow::SaveSettings);
	appSaveStringToFile(ImGui::SaveIniSettingsToMemory(), LayoutFile);
	GConfig->SetArray(Section, TEXT("RecentMaps"), RecentMaps);
	GConfig->SetBool(Section, TEXT("ShowLog"), bShowLog);
	GConfig->SetBool(Section, TEXT("ModernControls"), bModernControls);
	GConfig->SetInt(Section, TEXT("BackgroundFitting"), BackgroundFitting);
	GConfig->SetString(Section, TEXT("Background"), *BackgroundPath);
	SaveToolSettings();
	Scripts.SaveSettings();
	Debugger.SaveSettings();
	Assets.SaveSettings();
	const UBOOL bMaximized = (SDL_GetWindowFlags(Host->Window) & SDL_WINDOW_MAXIMIZED) != 0;
	GConfig->SetBool(Section, TEXT("Maximized"), bMaximized);
	if (!bMaximized)
	{
		GConfig->SetInt(Section, TEXT("WindowX"), Host->SizeX);
		GConfig->SetInt(Section, TEXT("WindowY"), Host->SizeY);
	}
	for (INT Index = 0; Index < NUM_VIEWS; ++Index)
	{
		const FMapView& MapView = Views[Index];
		if (!MapView.View || !MapView.View->Actor)
			continue;
		GConfig->SetInt(Section, *FString::Printf(TEXT("View%iMode"), Index), MapView.View->Actor->RendMap);
		GConfig->SetInt(Section, *FString::Printf(TEXT("View%iShow"), Index), MapView.View->Actor->ShowFlags);
		GConfig->SetBool(Section, *FString::Printf(TEXT("View%iOpen"), Index), MapView.bOpen);
	}
	GConfig->Flush(0);
	unguard;
}

void FEditorWindow::UpdateTitle()
{
	static FString Shown;
	FString Title = MapPath.Len() ? MapPath : TEXT("New map");
	if (GUnrealEd->IsChanged())
		Title += TEXT("*");
	Title += TEXT(" - Avaris Editor");
	if (Title != Shown)
		SDL_SetWindowTitle(Host->Window, appToAnsi(*Title));
	Shown = Title;
}

/*-----------------------------------------------------------------------------
	What the tools say.
-----------------------------------------------------------------------------*/

void FEditorWindow::EditorEvent(DWORD Code, DWORD Number)
{
	FramesToDraw = Max(FramesToDraw, 2);
	switch (Code)
	{
		case EDC_RtClickActor: case EDC_RtClickActorStaticMesh:
			WantedMenu = &GActorMenu;
			break;
		case EDC_RtClickPoly:
			WantedMenu = &GSurfaceMenu;
			break;
		case EDC_RtClickWindow: case EDC_RtClickWindowCanAdd:
			WantedMenu = &GBackdropMenu;
			break;
		case EDC_RtClickMatScene:
			WantedMenu = &GWayMenu;
			break;
		case EDC_LoadMap:
			Begin(AFTER_Open);
			break;
		case EDC_SaveMap:
			SaveMap(0);
			break;
		case EDC_SaveMapAs:
			SaveMap(1);
			break;
	}
}

/*-----------------------------------------------------------------------------
	Frames.
-----------------------------------------------------------------------------*/

void FEditorWindow::ReadEvents()
{
	guard(FEditorWindow::ReadEvents);
	MotionX = MotionY = 0.f;
	INT Width = 0, Height = 0;
	// Two frames after a click it is known whether a text field took it. Until then the keys wait: in a slow frame
	// what is typed would be taken for shortcuts otherwise.
	FramesSinceClick = Min(FramesSinceClick + 1, 100);
	for (SDL_Event Event; ; )
	{
		SDL_PumpEvents();
		if (SDL_PeepEvents(&Event, 1, SDL_PEEKEVENT, SDL_EVENT_FIRST, SDL_EVENT_LAST) != 1)
			break;
		if (FramesSinceClick < 2 && (Event.type == SDL_EVENT_KEY_DOWN || Event.type == SDL_EVENT_KEY_UP || Event.type == SDL_EVENT_TEXT_INPUT))
			break;
		if (!SDL_PollEvent(&Event))
			break;
		if (Event.type == SDL_EVENT_MOUSE_BUTTON_DOWN)
			FramesSinceClick = 0;
		FramesToDraw = 4;
		LastEvent = appSeconds();
		// The pointer and its wheel alone change nothing, over a view they are seen to by the view itself.
		if (!(Event.type == SDL_EVENT_MOUSE_WHEEL || (Event.type == SDL_EVENT_MOUSE_MOTION && !Event.motion.state && !Captured)))
			ViewFrames = 4;
		switch (Event.type)
		{
			case SDL_EVENT_QUIT:
			case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
				if (!bAskSaving && !ImGui::GetTopMostPopupModal())
					Later([this] { Begin(AFTER_Exit); });
				break;
			case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
				Width = Event.window.data1;
				Height = Event.window.data2;
				break;
			case SDL_EVENT_MOUSE_MOTION:
				// The way to the place of a click does not count. On Windows a captured mouse is another device than
				// the one that was pressed, and has no buttons.
				if (Event.motion.state || Captured)
				{
					MotionX += Event.motion.xrel * SDLPixelDensity(Host->Window);
					MotionY += Event.motion.yrel * SDLPixelDensity(Host->Window);
				}
				if (Captured)
					continue;			// For the interface the pointer stays where it was.
				break;
			case SDL_EVENT_KEY_DOWN:
			{
				const SDL_Keymod Held = Event.key.mod;
				const ImGuiKey Key = ImGui_ImplSDL3_KeyEventToImGuiKey(Event.key.key, Event.key.scancode);
				if (Key != ImGuiKey_None)
					HandleShortcut(Key | (Held & SDL_KMOD_CTRL ? ImGuiMod_Ctrl : 0) | (Held & SDL_KMOD_SHIFT ? ImGuiMod_Shift : 0) | (Held & SDL_KMOD_ALT ? ImGuiMod_Alt : 0));
				break;
			}
			case SDL_EVENT_TEXT_INPUT:
				if (!ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopup) && Scripts.Type(Event.text.text))
					continue;
				break;
			case SDL_EVENT_DROP_FILE:
				WaitingPath = appFromAnsi(Event.drop.data);
				if (!appStricmp(*WaitingPath.Right(4), TEXT(".unr")))
					Later([this] { Begin(AFTER_Load); });
				break;
		}
		ImGui_ImplSDL3_ProcessEvent(&Event);
	}
	if (Width > 0 && Height > 0 && (Width != Host->SizeX || Height != Host->SizeY))
		Host->RenDev->SetRes(Host, Width, Height, 0);
	unguard;
}

UBOOL FEditorWindow::IsIdle()
{
	if (Debugger.Update())
		FramesToDraw = Max(FramesToDraw, 3);
	SDL_FlushEvent(SDL_EVENT_POLL_SENTINEL);		// A mark that SDL leaves for itself. It would count as news.
	// Hints appear a while after the pointer has stopped.
	if (FramesToDraw > 0 || IsFlying() || Assets.IsBusy() || TypingFrames > 0 || Scenes.IsPlaying() || Particles.IsPlaying() || Materials.IsPlaying() || appSeconds() - LastEvent < 0.8 || GEditorLog.Count != SeenLines || ImGui::GetIO().WantTextInput || SDL_HasEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST))
		return 0;
	for (const FMapView& MapView : Views)
		if (MapView.bVisible && (MapView.View->IsRealtime() || MapView.View->DirtyViewport))
			return 0;
	return 1;
}

// Panels can be anywhere, this is how they are at first.
void FEditorWindow::ShowLayout()
{
	guard(FEditorWindow::ShowLayout);
	const ImGuiViewport* const Area = ImGui::GetMainViewport();
	ImGui::SetNextWindowPos(Area->WorkPos);
	ImGui::SetNextWindowSize(Area->WorkSize);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.f);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
	ImGui::Begin("Panels", NULL, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoBackground
		| ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus | ImGuiWindowFlags_NoSavedSettings
		| (bMaximizedView ? ImGuiWindowFlags_NoInputs : 0));			// It lies over that view.
	ImGui::PopStyleVar(3);
	const ImGuiID Root = MainPlace = ImGui::GetID("panels");
	if (WantedLayout != INDEX_NONE)
	{
		const INT Layout = WantedLayout;
		WantedLayout = INDEX_NONE;
		bMaximizedView = 0;
		bShowLog = 1;
		ImGui::DockBuilderRemoveNode(Root);
		ImGui::DockBuilderAddNode(Root, ImGuiDockNodeFlags_DockSpace);
		ImGui::DockBuilderSetNodeSize(Root, Area->WorkSize);
		ImGuiID Rest = Root;
		const ImGuiID Bottom = ImGui::DockBuilderSplitNode(Rest, ImGuiDir_Down, 0.2f, NULL, &Rest);
		ArrangeViews(Layout, Rest);
		ImGui::DockBuilderDockWindow("Log", Bottom);
		ImGui::DockBuilderFinish(Root);
		PropertiesPlace = 0;
	}
	if (HasProperties() && (!PropertiesPlace || !ImGui::DockBuilderGetNode(PropertiesPlace)))
		PropertiesPlace = MakePropertiesPlace(Root);
	ImGui::DockSpace(Root, ImVec2(0, 0), ImGuiDockNodeFlags_NoCloseButton | ImGuiDockNodeFlags_NoWindowMenuButton
		| (bMaximizedView ? ImGuiDockNodeFlags_KeepAliveOnly : 0));
	ImGui::End();
	unguard;
}

// The window that is made next comes to the front if it was asked for.
void FEditorWindow::FocusNext(const TCHAR* Title)
{
	if (WantedFocus != Title)
		return;
	ImGui::SetNextWindowFocus();
	WantedFocus = TEXT("");
}

void FEditorWindow::Draw()
{
	guard(FEditorWindow::Draw);
	Scenes.Draw();
	Particles.Draw();
	if (Host->Lock())
	{
		Assets.Pictures.Draw(Host);
		Materials.Draw(Host);
		Host->RI->Clear(1, FColor(9, 14, 14), 1, 1.f, 1, 0);
		DrawBackground();
		Host->Unlock();
	}
	const UBOOL bChanged = ViewFrames > 0 || Scenes.IsPlaying() || Particles.IsPlaying()
		|| ViewLines != GEditorLog.Count || ViewFlushes != URenderDevice::NumFlushes;
	ViewFrames = Max(ViewFrames - 1, 0);
	ViewLines = GEditorLog.Count;
	ViewFlushes = URenderDevice::NumFlushes;
	for (FMapView& MapView : Views)
		if (MapView.bVisible && MapView.Picture && (bChanged || MapView.View->IsRealtime() || MapView.View->DirtyViewport))
			DrawPicture(MapView);
	DrawGui(Host, ImGui::GetDrawData());
	if (Host->PendingFrame)
		Host->Present();
	unguard;
}

void FEditorWindow::RunTasks()
{
	guard(FEditorWindow::RunTasks);
	if (Tasks.empty())
		return;
	TaskStart = appSeconds();
	LastProgress = 0.0;
	GEditorMessages.Progress = [this](const TCHAR* Task, FLOAT Done) { ShowProgress(Task, Done); };
	std::vector<std::function<void()>> Waiting;
	Waiting.swap(Tasks);
	ViewFrames = 4;
	for (const auto& Task : Waiting)
		Task();
	GEditorMessages.Progress = nullptr;
	Assets.Refresh();
	FramesToDraw = Max(FramesToDraw, 2);
	if (!LastProgress)
		return;
	// What was clicked and typed meanwhile was not meant for the map as it is now.
	SDL_PumpEvents();
	SDL_FlushEvent(SDL_EVENT_KEY_DOWN);
	SDL_FlushEvent(SDL_EVENT_TEXT_INPUT);
	SDL_FlushEvent(SDL_EVENT_MOUSE_BUTTON_DOWN);
	SDL_FlushEvent(SDL_EVENT_MOUSE_WHEEL);
	unguard;
}

// A picture between two frames: the panels as they were, without the views, and a bar in the middle.
void FEditorWindow::ShowProgress(const TCHAR* Task, FLOAT Done)
{
	guard(FEditorWindow::ShowProgress);
	const DOUBLE Time = appSeconds();
	if (Time - TaskStart < 0.3 || Time - LastProgress < 0.1)
		return;
	LastProgress = Time;
	SDL_PumpEvents();

	ImDrawData* const Panels = ImGui::GetDrawData();
	if (!Panels || !Host->Lock())
		return;
	Host->RI->Clear(1, FColor(9, 14, 14), 1, 1.f, 1, 0);
	Host->Unlock();
	DrawGui(Host, Panels);

	const ImGuiStyle& Style = ImGui::GetStyle();
	ImFont* const Font = ImGui::GetIO().Fonts->Fonts[0];
	const FLOAT Size = Style.FontSizeBase * Style.FontScaleMain * Style.FontScaleDpi;
	const ImVec2 Center(Panels->DisplaySize.x / 2.f, Panels->DisplaySize.y / 2.f), Half(Size * 14.f, Size * 2.6f);
	const ImVec2 From(Center.x - Half.x, Center.y - Half.y), To(Center.x + Half.x, Center.y + Half.y);
	const ImVec2 BarFrom(From.x + Size, To.y - Size * 1.6f), BarTo(To.x - Size, To.y - Size);
	ImDrawList List(ImGui::GetDrawListSharedData());
	List._ResetForNewFrame();
	List.PushTexture(ImGui::GetIO().Fonts->TexRef);
	List.PushClipRectFullScreen();
	List.AddRectFilled(ImVec2(0, 0), Panels->DisplaySize, IM_COL32(0, 0, 0, 110));
	List.AddRectFilled(From, To, ImGui::GetColorU32(ImGuiCol_PopupBg, 1.f), Style.PopupRounding);
	List.AddRect(From, To, ImGui::GetColorU32(ImGuiCol_Border), Style.PopupRounding);
	List.PushClipRect(From, ImVec2(To.x - Size, To.y), true);
	List.AddText(Font, Size, ImVec2(From.x + Size, From.y + Size), ImGui::GetColorU32(ImGuiCol_Text), Task);
	List.PopClipRect();
	List.AddRectFilled(BarFrom, BarTo, ImGui::GetColorU32(ImGuiCol_FrameBg), Size * 0.3f);
	if (Done >= 0.f)
		List.AddRectFilled(BarFrom, ImVec2(BarFrom.x + (BarTo.x - BarFrom.x) * Done, BarTo.y), ImGui::GetColorU32(ImGuiCol_PlotHistogram), Size * 0.3f);
	ImDrawData Data;
	Data.Valid = true;
	Data.DisplaySize = Panels->DisplaySize;
	Data.FramebufferScale = Panels->FramebufferScale;
	Data.Textures = &ImGui::GetPlatformIO().Textures;
	Data.AddDrawList(&List);
	DrawGui(Host, &Data);
	if (Host->PendingFrame)
		Host->Present();
	unguard;
}

void FEditorWindow::Frame(FLOAT DeltaSeconds)
{
	guard(FEditorWindow::Frame);
	ReadEvents();
	GUnrealEd->Tick(DeltaSeconds);
	if (FramesToDraw > 0)
		--FramesToDraw;
	SeenLines = GEditorLog.Count;

	ImGui_ImplSDL3_NewFrame();
	ImGui::NewFrame();
	ShowMenuBar();
	ShowToolbar();
	ShowStatusBar();
	ShowToolPanel();
	ShowLayout();
	ShowViews();
	ShowLog();
	ShowProperties();
	FocusNext(TEXT("Scripts"));
	Scripts.Show();
	FocusNext(TEXT("Debugger"));
	Debugger.Show();
	FocusNext(TEXT("Assets"));
	Assets.Show();
	MapWindows.Show();
	Shapes.Show();
	Terrains.Show();
	Scenes.Show();
	Particles.Show();
	Materials.Show();
	ShowFileWindows();
	ShowHelp();
	UpdateTitle();
	ImGui::Render();
	TypingFrames = Max(TypingFrames - 1, 0);
	Draw();
	RunTasks();
	unguard;
}
