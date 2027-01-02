// Windows for what is selected in the map: its surfaces, all its actors, what is wrong with it, and how it is built.
#pragma once

#include <functional>
#include <vector>

#include "MapTools.h"
#include "imgui.h"

class FMapWindows
{
public:
	// Set by the window of the editor. Both wait until the frame is drawn.
	std::function<void(std::function<void()>)>	Later;
	std::function<void(const TCHAR*)>			Run;

	void Init();
	void Close();
	void Show();
	// Opens a window with one of these names. 0 if there is none.
	UBOOL Open(const TCHAR* Name);
	// Questions before a file is read.
	void AskBrushImport(const TCHAR* Path);
	void AskMapImport(const TCHAR* Path, std::function<void(UBOOL bAdd)> Import);
	// The steps that are chosen in the options.
	void BuildAll();
	void GoTo(FName Actor);

private:
	enum EWindow { WINDOW_Surfaces, WINDOW_Build, WINDOW_Search, WINDOW_Problems, NUM_WINDOWS };
	// Small windows with some numbers and a button. Only one of them is open.
	enum ETool { TOOL_None, TOOL_ScaleLights, TOOL_Array, TOOL_ScaleMap, TOOL_ScaleBrush, TOOL_RotateActors, TOOL_Extrude, TOOL_Bevel, TOOL_ImportBrush, TOOL_ImportMap };

	bool		bOpen[NUM_WINDOWS] = {};
	INT			WantedFocus = INDEX_NONE;
	ETool		Tool = TOOL_None;
	UBOOL		bToolOpened = 0;

	UBOOL Begin(EWindow Window, const char* Title, FLOAT Width, FLOAT Height);

	// SurfaceWindow.cpp.
	FLOAT		TextureScale[2] = { 1.f, 1.f }, Tiles[2] = { 1.f, 1.f }, LightMapScale = 32.f;
	bool		bSameScale = true, bRelative = false;
	void ShowSurfaces();
	void ShowFlags(const FSurfaceSummary& Surfaces);
	void ShowTextureTools();
	void ShowAlignment();
	void ShowLightMaps(const FSurfaceSummary& Surfaces);

	// BuildWindow.cpp.
	char		NewConfiguration[64] = "";
	struct FLevelNumbers
	{
		UBOOL	bKnown = 0;
		INT		Brushes = 0, Zones = 0, Polys = 0, Nodes = 0, MaxDepth = 0, AvgDepth = 0, Lights = 0;
	}			Numbers;
	void ShowBuild();
	void ShowBuildOptions();
	void ShowNumbers();
	void CountLevel();

	// MapWindows.cpp.
	char		NameFilter[64] = "", EventFilter[64] = "", TagFilter[64] = "", ClassFilter[64] = "";
	FName		Found = NAME_None;
	INT			Problem = INDEX_NONE;
	void ShowSearch();
	void ShowProblems();
	void DeleteActor(FName Actor);

	// The numbers of the small windows.
	FLOAT		LightValue = 10.f, MapFactor = 2.f, BrushScale[3] = { 1.f, 1.f, 1.f }, ArrayTurn[3] = {}, ArrayScale[3] = { 1.f, 1.f, 1.f };
	FLOAT		TurnFrom[3] = {}, TurnTo[3] = { 0.f, 360.f, 0.f }, ArrayMove[3] = { 256.f, 0.f, 0.f };
	bool		bPercent = true, bScaleLights = false, bScaleSprites = false, bScaleLocations = true, bScaleCollision = false, bMergeFaces = true, bSolid = true, bAddMap = true;
	INT			Copies = 1, Depth = 32, Bevel = 16;
	FString		ImportPath;
	std::function<void(UBOOL bAdd)>	ImportMap;
	void OpenTool(ETool NewTool);
	void ShowTool();
};
