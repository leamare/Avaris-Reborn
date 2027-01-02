// Terrains, their layers and decorations, and the brushes that change them in the views.
#pragma once

#include <functional>
#include <memory>

#include "TerrainWork.h"
#include "imgui.h"

class FTerrainWindow
{
public:
	// Set by the window of the editor. Later waits until the frame is drawn.
	std::function<void(std::function<void()>)>	Later;
	std::function<void()>						ShowProperties;		// Of the selected actors.

	void Open()			{ bOpen = bFocus = 1; }
	void Show();

private:
	// What a new picture is for.
	enum EQuestion { ASK_Terrain, ASK_Layer, ASK_Density, ASK_Scale, ASK_Color };

	UBOOL			bOpen = 0, bFocus = 0, bAsk = 0;
	EQuestion		Question = ASK_Terrain;
	char			Package[64] = "", Group[64] = "", Name[64] = "";
	INT				Size[2] = { 256, 256 }, Height = 32768, Fill = 0;
	FLOAT			Color[3] = { 0.5f, 0.5f, 0.5f }, Tiles[2] = { 1.f, 1.f };
	FString			Problem;

	INT				HillSteps = 5;
	FLOAT			HillStrength = 250.f;
	bool			bAllHills = false;
	INT				TypedRange = INDEX_NONE;	// numbers of a decoration that are being typed
	FLOAT			Ranges[3][2] = {};

	std::unique_ptr<FTerrainStroke>	Edit;		// While a number of a layer is being changed.
	TArray<UTexture*>	Previews;				// Small ones that show what is in the alpha.
	DOUBLE			PreviewTime = 0.0;
	UBOOL			bRefreshPreviews = 0;

	void Change(const TCHAR* StepName, std::function<void(ATerrainInfo*)> Task);
	void Ask(EQuestion NewQuestion);
	void ShowQuestion();
	FString Answer();							// What is wrong, or nothing.
	void ShowPreview(INT Row, UTexture* Picture, FLOAT Size);

	void ShowTerrains(ATerrainInfo* Terrain);
	void ShowBrushes(ATerrainInfo* Terrain);
	void ShowLayers(ATerrainInfo* Terrain);
	void ShowLayer(ATerrainInfo* Terrain, INT Layer);
	void ShowDecorations(ATerrainInfo* Terrain);
	void ShowDecoration(ATerrainInfo* Terrain, INT Layer);
	void ShowHills(ATerrainInfo* Terrain);
	bool EditLayerNumber(ATerrainInfo* Terrain, const char* Label, FLOAT* Values, INT Count, FLOAT Speed, const char* Format);
};
