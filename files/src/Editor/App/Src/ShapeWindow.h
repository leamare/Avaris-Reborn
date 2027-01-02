// Draws shapes on a grid and makes the builder brush of them.
#pragma once

#include <functional>
#include <vector>

#include "FileDialog.h"
#include "ShapeTools.h"
#include "imgui.h"

class FShapeWindow
{
public:
	// Set by the window of the editor. It waits until the frame is drawn.
	std::function<void(std::function<void()>)>	Later;

	FShapeWindow();
	void Open()							{ bOpen = bFocus = 1; }
	void Show();
	UBOOL Key(ImGuiKeyChord Keys);		// Whether it was for this window.

private:
	enum EFileTask { FILE_None, FILE_Open, FILE_Save, FILE_Image };
	enum EDrag { DRAG_None, DRAG_Points, DRAG_Box, DRAG_View };
	// What is under the mouse. Without a corner it is the middle of the outline, without an outline the origin.
	struct FTarget
	{
		UBOOL	bHit = 0;
		INT		Outline = INDEX_NONE, Corner = INDEX_NONE;
		DWORD	Part = 0;
	};

	FShapeDrawing				Drawing;
	std::vector<FShapeDrawing>	Steps;			// For undo. The last one that is used is how it looks now.
	size_t						Step = 0;
	UBOOL						bOpen = 0, bFocus = 0, bActive = 0, bUnsaved = 0;
	FString						Path, Message;
	FShapeBrush					Brush;
	INT							NewDetail = 10;

	ImVec2						Corner, Size;	// Of the canvas.
	FVector						Middle = FVector(0, 0, 0);
	FLOAT						Zoom = 1.f;
	EDrag						Drag = DRAG_None;
	UBOOL						bMoved = 0;
	FShapeDrawing				Before;			// When the mouse went down.
	FTarget						Target;
	FVector						DragStart, MenuPlace;

	UMaterial*					Image = NULL;
	FLOAT						ImageScale = 1.f, ImageStrength = 0.5f;

	FFileDialog					Dialog;
	EFileTask					FileTask = FILE_None;

	void New();
	void Changed();								// Keeps a step for undo.
	void GoToStep(size_t NewStep);
	void AskFile(EFileTask Task);
	void UseFile(const FString& File);
	void Save(const FString& File);
	void LoadImage(const FString& File);
	void Make();

	void AddOutline();
	void DeleteChosen();
	void SplitChosen();
	void SetChosenSides(INT bCurved, INT Detail);	// INDEX_NONE leaves it.
	void Turn(FLOAT Degrees);
	void Scale(FLOAT X, FLOAT Y);
	void Choose(DWORD Parts);					// Of everything.
	UBOOL IsSideChosen(const FShapeCorner& Corner) const	{ return Corner.Chosen != 0; }
	INT CountChosenSides() const;

	ImVec2 ToScreen(const FVector& Place) const;
	FVector ToDrawing(const ImVec2& Place) const;
	FVector Snap(const FVector& Place) const;
	FTarget FindTarget(const ImVec2& Mouse) const;
	void ZoomTo(FLOAT NewZoom, const ImVec2& Place);

	void ShowTools();
	void ShowImageMenu();
	void ShowCanvas();
	void ShowSide();
	void ShowMenu();
	void HandleMouse(UBOOL bHovered);
	void MoveChosen(const FVector& Delta);
	void DrawCanvas() const;
};
