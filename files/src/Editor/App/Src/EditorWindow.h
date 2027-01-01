// The window of the editor with its views, panels and menus.
#pragma once

#include <functional>
#include <vector>

#include "EditorTools.h"
#include "FileDialog.h"
#include "SDLDrv.h"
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
};

class FEditorWindow : public FEditorShell
{
public:
	enum { NUM_VIEWS = 4 };

	void Open();
	void Close();
	void Frame(FLOAT DeltaSeconds);
	UBOOL IsIdle();							// Nothing moves, and nobody did anything.
	void LoadMap(const TCHAR* Path);
	void Later(std::function<void()> Task)	{ Tasks.push_back(Task); }

	// FEditorShell.
	virtual void EditorEvent(DWORD Code, DWORD Number);
	virtual void ShowActorProperties();

private:
	// What the file dialog is open for.
	enum EFileTask { FILE_None, FILE_OpenMap, FILE_SaveMap };
	// What waits until the changes are saved or given up.
	enum EAfterSaving { AFTER_Nothing, AFTER_New, AFTER_Open, AFTER_Load, AFTER_Exit };

	USDLViewport*	Host = NULL;			// Owns the window of the system. The views are parts of it.
	FMapView		Views[NUM_VIEWS];
	INT				LastView = 2;			// The one that the keys are for.
	USDLViewport*	Captured = NULL;		// The pointer is hidden while this one moves its camera.
	FString			MapPath, WaitingPath;
	TArray<FString>	RecentMaps;
	UBOOL			bShowLog = 1, bResetLayout = 0;
	FFileDialog		FileDialog;
	EFileTask		FileTask = FILE_None;
	EAfterSaving	AfterSaving = AFTER_Nothing;
	UBOOL			bAskSaving = 0;
	const struct FMenuTable*	WantedMenu = NULL;	// Of the right mouse button.
	const struct FMenuTable*	ContextMenu = NULL;
	FLOAT			MotionX = 0.f, MotionY = 0.f;	// Of the mouse since the last frame, in pixels.
	INT				FramesToDraw = 0;				// The interface needs some to come to rest.
	INT				TypingFrames = 0;				// The field for commands gets the focus back then. Until that, keys are text as well.
	DOUBLE			LastEvent = 0.0;
	INT				SeenLines = 0;
	// What the interface has asked for. It waits until the frame is drawn, as it can take long and show its progress.
	std::vector<std::function<void()>> Tasks;
	DOUBLE			TaskStart = 0.0, LastProgress = 0.0;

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
	void ShowToolbar();
	void ShowFileWindows();
	void HandleShortcut(ImGuiKeyChord Keys);
	void Run(const TCHAR* Command)			{ Later([this, Text = FString(Command)] { Execute(*Text); }); }
	void Execute(const TCHAR* Command);
	void RunOwn(const TCHAR* Command);
	void Begin(EAfterSaving Task);
	void Continue();
	void SaveMap(UBOOL bAskName);
	void SaveMapTo(const TCHAR* Path);
	void SetMapPath(const TCHAR* Path);

	// MapViews.cpp.
	void OpenViews();
	void ShowViews();
	void ShowView(FMapView& MapView);
	void ShowViewBar(FMapView& MapView);
	void HandleMouse(FMapView& MapView, const ImVec2& Corner, UBOOL bHovered);
	void HandleViewKey(ImGuiKeyChord Keys);
	void Capture(USDLViewport* View);
	void ShowContextMenu();

	// LogPanel.cpp.
	void ShowLog();
	void ShowStatusBar();
};

// Theme.cpp.
extern ImFont* GTitleFont;
void SetupTheme(FLOAT Scale);

// MapViews.cpp.
extern const TCHAR* const GViewNames[FEditorWindow::NUM_VIEWS];
