// The native half of UnrealEd.u: what is selected, what the mouse does in a view of the map, and how such a view is
// drawn. It has no windows of its own. The program of the editor shows the pictures and passes the mouse on.
#pragma once

#include "Engine.h"
#include "EditorPrivate.h"

#ifndef UNREALED_API
#define UNREALED_API DLL_IMPORT
#endif

// The program around the tools.
class FEditorShell
{
public:
	virtual ~FEditorShell() {}
	// One of EDC_... with a number that depends on it.
	virtual void EditorEvent(DWORD Code, DWORD Number) = 0;
	virtual void ShowActorProperties() = 0;
};

// The point that selected actors turn around and that snaps to the grid for them.
struct FPivot
{
	FVector		Location = FVector(0, 0, 0), Snapped = FVector(0, 0, 0);
	FRotator	Rotation = FRotator(0, 0, 0), SnappedRotation = FRotator(0, 0, 0);
	FVector		GridBase = FVector(0, 0, 0);
	UBOOL		bShown = 0;
	UBOOL		bSnaps = 0;			// One of the selected actors wants to be on the grid.
};

// What the mouse is doing while its button is down.
enum EDragKind
{
	DRAG_None,
	DRAG_View,						// The camera, or the selected actors with Ctrl or Shift.
	DRAG_Box,						// Selects what is inside. Not tied to the grid.
	DRAG_Measure,					// Shows a distance.
	DRAG_Paint						// On a terrain, under the pointer.
};

struct FDrag
{
	EDragKind	Kind = DRAG_None;
	UBOOL		bMoved = 0;			// Otherwise it is a click.
	UBOOL		bTakesActor = 0;	// The camera is locked to one.
	FVector		Start = FVector(0, 0, 0), End = FVector(0, 0, 0);
	FLOAT		ScreenStartX = 0.f, ScreenStartY = 0.f, ScreenEndX = 0.f, ScreenEndY = 0.f;
	UViewport*	View = NULL;
};

// Which axes of the level a flat view shows, and which way they go. Numbers of the components of a vector.
struct UNREALED_API FFlatAxes
{
	INT			Across, Down, Depth;
	FLOAT		DownSign;			// -1 if the axis goes up on the screen.

	explicit FFlatAxes(const UViewport* View);
	FVector Move(FLOAT X, FLOAT Y) const;		// X to the right, Y down.
	static FLOAT UnitsPerPixel(const UViewport* View)	{ return View->Actor->OrthoZoom / (Max(View->SizeX, 1) * 15.f); }
};

// Selecting something is a step that can be undone, but it does not change the level.
class UNREALED_API FKeepChanged
{
public:
	FKeepChanged();
	~FKeepChanged();
private:
	UBOOL bChanged;
};

#pragma pack(push, 4)		// As in the scripts.
class UNREALED_API UUnrealEdEngine : public UEditorEngine
{
	DECLARE_CLASS(UUnrealEdEngine, UEditorEngine, CLASS_Transient | CLASS_Config, UnrealEd)

	// The script class names these two.
	INT				NotifyVtbl;
	INT				hWndMain;

	enum { MinOrthoZoom = 250, MaxOrthoZoom = 16000000 };
	enum { WorldEdge = (INT)HALF_WORLD_MAX - 1 };		// Nothing goes farther.

	// UEngine.
	void Init();
	void Serialize(FArchive& Ar);
	UBOOL Exec(const TCHAR* Command, FOutputDevice& Ar = *GLog);
	void Draw(UViewport* View, FLOAT DeltaSeconds, UBOOL Blit = 1, BYTE* HitData = NULL, INT* HitSize = NULL);
	void EdCallback(DWORD Code, UBOOL Send, DWORD Number);
	void Tick(FLOAT DeltaSeconds);

	// The mouse in a view. Places are in pixels of the view.
	void Click(UViewport* View, DWORD Buttons, FLOAT X, FLOAT Y);					// A button goes down.
	void MouseDelta(UViewport* View, DWORD Buttons, FLOAT DX, FLOAT DY);
	void Fly(UViewport* View, const FVector& Move);		// The camera, while a button is held in the view.
	void DragLockedActor(UViewport* View);
	void UnClick(UViewport* View, DWORD Buttons, INT X, INT Y);					// The last one goes up.
	void MousePosition(UViewport* View, DWORD Buttons, FLOAT X, FLOAT Y);			// Without a drag.
	void MouseWheel(UViewport* View, DWORD Buttons, INT Delta);					// 120 for one step.

	// Selection.
	void SelectActor(ULevel* InLevel, AActor* Actor, UBOOL bSelect = 1, UBOOL bNotify = 1);
	void SelectBSPSurf(ULevel* InLevel, INT Surface, UBOOL bSelect = 1, UBOOL bNotify = 1);
	void SelectNone(ULevel* InLevel, UBOOL bNotify, UBOOL bSurfaces = 1);
	void NoteSelectionChange(ULevel* InLevel);
	void LockViews();
	INT CountSelected() const;
	AActor* GetFirstSelected() const;

	// Movement.
	FVector GetPivotLocation();
	void SetPivot(FVector Place, UBOOL bSnapToGrid, UBOOL bMoveActors, UBOOL bIgnoreAxis);
	void ResetPivot();
	void NoteActorMovement(ULevel* InLevel);
	void FinishAllSnaps(ULevel* InLevel);
	// Camera: an actor that goes along, or NULL.
	void MoveSelected(const FVector& Delta, const FRotator& Turn, UBOOL bPivot, AActor* Camera = NULL);

	AActor* AddActor(ULevel* InLevel, UClass* Class, FVector Place, UBOOL bSilent = 0);

	void SetMode(INT NewMode);

	// The level has something that no file has yet.
	UBOOL IsChanged() const;
	void SetChanged(UBOOL bChanged);

	// Draws a view into its part of the window, or finds out what is at View->HitX, HitY. Draw() without hits only
	// notes that the view is old. A picture has the size of the view and takes the place of the window.
	void DrawView(UViewport* View, BYTE* HitData = NULL, INT* HitSize = NULL, FRenderTarget* Picture = NULL);
	// One step of the grid in a flat view, as its arrow keys do it. The mode for scaling grows and shrinks what is selected.
	void Bump(UViewport* View, INT Right, INT Up);

	// Commands: ActorCommands.cpp.
	UBOOL ExecActor(const TCHAR* Command, FOutputDevice& Ar);
	UBOOL ExecSelect(const TCHAR* Command, FOutputDevice& Ar);
	UBOOL ExecEdit(const TCHAR* Command, FOutputDevice& Ar);
	UBOOL ExecPivot(const TCHAR* Command, FOutputDevice& Ar);
	UBOOL ExecMode(const TCHAR* Command, FOutputDevice& Ar);
	UBOOL ExecCamera(const TCHAR* Command, FOutputDevice& Ar);
	UBOOL ExecTerrain(const TCHAR* Command, FOutputDevice& Ar);
	UBOOL ExecMatinee(const TCHAR* Command, FOutputDevice& Ar);

	void CopySelected();
	// The new actors lie that far beside the old ones and are selected instead of them.
	void Paste(const TCHAR* StepName, const FVector& Aside);
	void DuplicateSelected(const TCHAR* StepName, const FVector& Aside);
	void DeleteSelected();
};
#pragma pack(pop)

// Everything that lives only as long as the program runs. It is not in the class, because its layout is that of the
// script.
struct UNREALED_API FEditorTools
{
	FEditorShell*			Shell = NULL;
	FPivot					Pivot;
	FDrag					Drag;
	UBOOL					bMoving = 0;			// Actors are being moved and wait for FinishAllSnaps.
	UBOOL					bSelectionLocked = 0;
	// Keys that are held while a button goes up: A adds an actor of the current class there, L a light.
	UBOOL					bAddActor = 0, bAddLight = 0;
	// Until this moment a sound of a window is heard, wherever the views look.
	DOUBLE					ListenUntil = 0.0;
	// What the windows show, so that it stays loaded.
	TArray<UObject*>		Kept;

	// What a variable for an object can take with one click: the material, mesh or class that is chosen, or an actor
	// that is selected. NULL if nothing fits.
	UObject* FindCurrent(const UObjectProperty* Property) const;
};

UNREALED_API extern FEditorTools GTools;
UNREALED_API extern UUnrealEdEngine* GUnrealEd;
