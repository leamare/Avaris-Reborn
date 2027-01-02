// A view that belongs to a window and not to the map: the window shows it as a picture.
#pragma once

#include <functional>
#include <memory>

#include "Engine.h"
#include "SDLDrv.h"
#include "imgui.h"

class FSideView
{
public:
	USDLViewport*	View = NULL;

	UBOOL Open(const TCHAR* Name);			// Gives 0 while there is no camera.
	// The picture as it was drawn last. It is drawn again before the next frame, unless it is hidden by then.
	void Show(const ImVec2& Size);
	void Hide()								{ bVisible = 0; }
	// Before the other views.
	void Draw(const std::function<void(FRenderInterface* RI, FAuxRenderTarget* Target, INT Width, INT Height)>& Render);

private:
	std::unique_ptr<FAuxRenderTarget>	Picture;
	INT				Width = 0, Height = 0;
	UBOOL			bVisible = 0;
};
