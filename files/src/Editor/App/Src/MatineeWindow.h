// Filmed scenes: what the camera sees, and a line of time with the actions of a scene and the steps in them.
#pragma once

#include <functional>
#include <memory>

#include "MatineeWork.h"
#include "PropertyPanel.h"
#include "SDLDrv.h"
#include "imgui.h"

class FMatineeWindow
{
public:
	// Set by the window of the editor. Later waits until the frame is drawn.
	std::function<void(std::function<void()>)>	Later;
	std::function<void(const TCHAR*)>			Run;

	void Open()				{ bOpen = bFocus = 1; }
	void Show();
	void Draw();			// Before the other views.
	UBOOL IsPlaying() const	{ return bOpen && bPlay; }

private:
	UBOOL			bOpen = 0, bFocus = 0, bPlay = 0, bLoop = 0, bVisible = 0;
	USDLViewport*	View = NULL;
	std::unique_ptr<FAuxRenderTarget>	Picture;
	INT				PictureWidth = 0;

	FScenePlayer	Player;
	ASceneManager*	Scene = NULL;			// That the player has.
	FLOAT			Time = 0.f;				// In seconds from the beginning.
	INT				Revision = 0;			// Of the ways.
	AActor*			LastSelected = NULL;
	FLOAT			Zoom = 1.f;

	// What the mouse is changing in the line of time. That is one step for Undo.
	FLOAT*			Dragged = NULL;
	UObject*		DraggedPart = NULL;
	FLOAT			DragStart = 0.f, DragSeconds = 0.f;		// The line keeps its scale meanwhile.

	FPropertyPanel	ScenePanel, ActionPanel, StepPanel;
	INT				WantedTab = INDEX_NONE;

	void Close();
	void Update(ASceneManager* Chosen);
	void ShowScenes(ASceneManager* Chosen);
	void ShowPicture(ASceneManager* Chosen, const ImVec2& Size);
	void ShowProperties(ASceneManager* Chosen);
	void ShowControls(ASceneManager* Chosen);
	void ShowTimeline(ASceneManager* Chosen);
	void DragNumber(UObject* Part, FLOAT& Number, FLOAT SecondsPerPixel);
	FLOAT GetStart(const ASceneManager* Chosen, const UMatAction* Action) const;
};
