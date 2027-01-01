// Draws the interface of the editor with the renderer of the engine.
#pragma once

#include "Engine.h"
#include "imgui.h"

// For ImGui::Image. Drawn as it is, without light.
ImTextureID GuiPicture(UMaterial* Material);
ImTextureID GuiPicture(FRenderTarget* Target);

// After the views of the map, into the whole window.
void DrawGui(UViewport* Window, ImDrawData* Data);
