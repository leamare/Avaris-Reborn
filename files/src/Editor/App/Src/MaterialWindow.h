// A material and the materials it is put together from, as a tree with a live picture.
#pragma once

#include <functional>

#include "AssetPictures.h"
#include "MaterialWork.h"
#include "PropertyPanel.h"
#include "imgui.h"

class FMaterialWindow
{
public:
	// Set by the window of the editor. Later waits until the frame is drawn.
	std::function<void(std::function<void()>)>	Later;
	std::function<void()>						NewMaterial;	// Asks for a name.
	std::function<void(UMaterial*)>				ShowAsset;

	void Open(UMaterial* Material);			// The one that is chosen in the assets if it is NULL.
	void Show();
	void Draw(USDLViewport* Window)			{ Pictures.Draw(Window); }	// Before the window.
	UBOOL IsPlaying() const					{ return bVisible; }

private:
	enum EShape { SHAPE_Flat, SHAPE_Cube, SHAPE_Sphere, SHAPE_Mesh };

	UBOOL			bOpen = 0, bFocus = 0, bVisible = 0;
	UMaterial*		Top = NULL;
	FMaterialSlot	Chosen;					// Without an owner it is the top one.
	EShape			Shape = SHAPE_Flat;
	UBOOL			bPart = 0, bBackdrop = 0, bEmpty = 1;
	UStaticMesh*	Mesh = NULL;
	FMeshLook		Look;
	FAssetPictures	Pictures;
	FPropertyPanel	Panel;
	FEditedObjects	Edited;
	std::vector<FString>	Before;			// Names of those that were open. They can be gone by now.
	FString			Refused;				// Why the last thing was not done.

	UMaterial* GetChosen() const			{ return Chosen.Owner ? Chosen.Material : Top; }
	void Choose(const FMaterialSlot& Slot);
	void CheckChosen();
	void Put(const FMaterialSlot& Slot, UMaterial* Part);
	void ShowBar();
	void ShowTree();
	void ShowPart(UMaterial* Material, const FMaterialSlot& Slot, std::vector<UMaterial*>& Way);
	void ShowPartMenu(const FMaterialSlot& Slot);
	void ShowPicture(const ImVec2& Room);
	void ShowClasses(const FMaterialSlot& Slot, UBOOL bWrap);
};
