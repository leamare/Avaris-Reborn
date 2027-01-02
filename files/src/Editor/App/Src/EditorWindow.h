// The window of the editor with its views, panels and menus.
#pragma once

#include <functional>
#include <memory>
#include <vector>

#include "AssetWindow.h"
#include "DebugPanel.h"
#include "EditorTools.h"
#include "FileDialog.h"
#include "MapWindows.h"
#include "MatineeWindow.h"
#include "MaterialWindow.h"
#include "ParticleWindow.h"
#include "PropertyPanel.h"
#include "SDLDrv.h"
#include "ScriptWindow.h"
#include "ShapeWindow.h"
#include "TerrainWindow.h"
#include "imgui.h"

// A view of the map in a panel of its own.
struct FMapView
{
	USDLViewport*	View = NULL;
	UBOOL			bOpen = 1;
	UBOOL			bVisible = 0;			// In this frame.
	DWORD			Buttons = 0;			// That went down in this view and are still held.
	DWORD			DoubleClick = 0;
	FLOAT			WaitingX = 0.f, WaitingY = 0.f;	// Motion that is still too short to tell a drag from a click.
	UBOOL			bDragging = 0;
	// The view is drawn into this, and again only when it may have changed: a large level takes long.
	std::unique_ptr<FAuxRenderTarget>	Picture;
};

// A window with the variables of something else than actors.
struct FObjectWindow
{
	FString			Title;
	FEditedObjects	Edited;
	FPropertyPanel	Panel;
};

class FEditorWindow : public FEditorShell
{
public:
	enum { NUM_VIEWS = 8, NUM_FIRST_VIEWS = 4 };		// The further ones are there when they are asked for.

	void Open();
	void Close();
	void Frame(FLOAT DeltaSeconds);
	UBOOL IsIdle();							// Nothing moves, and nobody did anything.
	void LoadMap(const TCHAR* Path);
	void Later(std::function<void()> Task)	{ Tasks.push_back(Task); }
	INT GetWaitTime() const					{ return Debugger.IsRunning() ? 20 : 250; }	// Between two looks at what is new, in milliseconds.

	// FEditorShell.
	virtual void EditorEvent(DWORD Code, DWORD Number);
	virtual void ShowActorProperties();

private:
	// What the file dialog is open for.
	enum EFileTask { FILE_None, FILE_OpenMap, FILE_SaveMap, FILE_ImportMap, FILE_ExportMap, FILE_OpenBrush, FILE_SaveBrush, FILE_ImportBrush, FILE_ExportBrush, FILE_Background, NUM_FILE_TASKS };
	// What waits until the changes are saved or given up.
	enum EAfterSaving { AFTER_Nothing, AFTER_New, AFTER_Open, AFTER_Load, AFTER_Import, AFTER_Exit };

	USDLViewport*	Host = NULL;			// Owns the window of the system. The views are parts of it.
	FMapView		Views[NUM_VIEWS];
	INT				LastView = 2;			// The one that the keys are for.
	USDLViewport*	Captured = NULL;		// The pointer is hidden while this one moves its camera.
	FString			MapPath, WaitingPath;
	TArray<FString>	RecentMaps;
	UBOOL			bShowLog = 1;
	INT				WantedLayout = INDEX_NONE;		// One of GLayoutNames.
	ImGuiID			MainPlace = 0;					// Where the panels are that do not float.
	FFileDialog		FileDialog;
	EFileTask		FileTask = FILE_None;
	FString			FilePaths[NUM_FILE_TASKS];		// The last one of each kind.
	EAfterSaving	AfterSaving = AFTER_Nothing;
	UBOOL			bAskSaving = 0;
	const struct FMenuTable*	WantedMenu = NULL;	// Of the right mouse button.
	const struct FMenuTable*	ContextMenu = NULL;
	FLOAT			MotionX = 0.f, MotionY = 0.f;	// Of the mouse since the last frame, in pixels.
	INT				FramesToDraw = 0;				// The interface needs some to come to rest.
	INT				FramesSinceClick = 100;
	INT				ViewFrames = 4;					// In which all views are drawn again.
	INT				ViewLines = 0, ViewFlushes = 0;	// Of the log and of the renderer when that was last looked at.
	INT				TypingFrames = 0;				// The field for commands gets the focus back then. Until that, keys are text as well.
	DOUBLE			LastEvent = 0.0;
	INT				SeenLines = 0;
	// What the interface has asked for. It waits until the frame is drawn, as it can take long and show its progress.
	std::vector<std::function<void()>> Tasks;
	DOUBLE			TaskStart = 0.0, LastProgress = 0.0;

	// Windows with variables.
	UBOOL			bShowActorProperties = 0, bShowLevelProperties = 0, bShowPreferences = 0;
	UBOOL			bShowHelp = 0;
	FEditedObjects	SelectedActors, LevelObjects, Settings;
	FPropertyPanel	ActorPanel, LevelPanel, SettingsPanel;
	FPreferencesInfo	SettingsEntry;
	std::vector<std::unique_ptr<FObjectWindow>>	ObjectWindows;
	FString			WantedFocus;					// A part of the title of the window to put in front.
	ImGuiID			PropertiesPlace = 0;

	void ReadEvents();
	void ShowLayout();
	void Draw();
	void RunTasks();
	void ShowProgress(const TCHAR* Task, FLOAT Done);
	void LoadSettings();
	void SaveSettings();
	void UpdateTitle();

	// MainMenu.cpp.
	void ShowMenuBar();
	void ShowFileWindows();
	void ShowHelp();
	void HandleShortcut(ImGuiKeyChord Keys);
	SDL_Process* PlayMap(const TArray<FString>& Options = TArray<FString>());	// Gives the running game.
	void Run(const TCHAR* Command)			{ Later([this, Text = FString(Command)] { Execute(*Text); }); }
	void Execute(const TCHAR* Command);
	void RunOwn(const TCHAR* Command);
	void Begin(EAfterSaving Task);
	void Continue();
	void SaveMap(UBOOL bAskName);
	void SaveMapTo(const TCHAR* Path);
	void SetMapPath(const TCHAR* Path);
	void AskFile(EFileTask Task);
	void UseFile(EFileTask Task, const FString& Path);
	void ImportMap(const FString& Path, UBOOL bAdd);

	// ToolBars.cpp.
	DWORD			SpecialFlags = 0;				// For the next special brush.
	INT				PolygonDepth = 256;
	char			NewButton[32] = "", NewButtonCommand[256] = "";
	void ShowToolbar();
	void ShowToolPanel();
	void ShowSpecialBrush();
	void LoadToolSettings();
	void SaveToolSettings();

	// MapViews.cpp.
	enum EBackground { BACK_Center, BACK_Tile, BACK_Stretch };
	UBOOL			bMaximizedView = 0;				// Only the last one is there.
	UBOOL			bViewHasKeys = 0;				// The last one has the keyboard, and no other panel.
	FString			BackgroundPath;					// A picture behind the panels, seen where no view is.
	UTexture*		Background = NULL;
	EBackground		BackgroundFitting = BACK_Center;
	void OpenViews();
	void OpenView();								// One more, like the last one.
	void ArrangeViews(INT Layout, ImGuiID Place);
	void DrawPicture(FMapView& MapView);
	void SetBackground(const FString& Path);
	void DrawBackground();
	void ShowViews();
	void ShowView(FMapView& MapView);
	void ShowViewBar(FMapView& MapView);
	void HandleMouse(FMapView& MapView, const ImVec2& Corner, UBOOL bHovered);
	UBOOL			bModernControls = 0;			// WASD flies while the right button is held.
	UBOOL IsFlying(const FMapView& MapView) const;
	UBOOL IsFlying() const;
	void Fly(FMapView& MapView);
	void HandleViewKey(ImGuiKeyChord Keys);
	void Capture(USDLViewport* View);
	void ShowContextMenu();

	// PropertyWindows.cpp.
	UBOOL HasProperties() const		{ return bShowActorProperties || bShowLevelProperties || !ObjectWindows.empty(); }
	ImGuiID MakePropertiesPlace(ImGuiID Root);
	void ShowProperties();
	void FocusNext(const TCHAR* Title);
	void ShowPreferences();
	void ShowSettingsTree(const TCHAR* Parent, INT Depth);
	void ShowClassDefaults(UClass* Class);
	void ShowObject(UObject* Object, const TCHAR* Title);
	UBOOL BeginProperties(const TCHAR* Title, UBOOL& bOpen);

	// ScriptWindow.cpp.
	FScriptWindow	Scripts;
	UBOOL			bAskScripts = 0;				// Before the program ends.
	FDebugPanel		Debugger{ Scripts };
	UBOOL RunWithoutMap(const std::function<UBOOL()>& Task);

	FAssetWindow	Assets;
	FMapWindows		MapWindows;
	FShapeWindow	Shapes;
	FTerrainWindow	Terrains;
	FMatineeWindow	Scenes;
	FParticleWindow	Particles;
	FMaterialWindow	Materials;

	// LogPanel.cpp.
	void ShowLog();
	void ShowStatusBar();
};

// Theme.cpp.
extern ImFont* GTitleFont;
extern ImFont* GCodeFont;
void SetupTheme(FLOAT Scale);

// ToolBars.cpp.
TArray<UBrushBuilder*> GetShapes();

// MapViews.cpp.
extern const TCHAR* const GViewNames[FEditorWindow::NUM_VIEWS];
extern const TCHAR* const GLayoutNames[4];
