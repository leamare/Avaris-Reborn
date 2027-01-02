// The brushes of the editor for terrain and their settings.
#pragma once

// What the mouse does to the terrain.
enum ETerrainBrush
{
	TB_None = -1,
	TB_VertexEdit,		// drags vertices
	TB_Paint,			// paints on the layer
	TB_Smooth,
	TB_Noise,
	TB_Flatten,			// to the height of the first vertex
	TB_TexturePan,
	TB_TextureRotate,
	TB_TextureScale,
	TB_Select,			// a part to copy, or to make a new terrain of
	TB_Visibility,		// holes
	TB_Color,			// paints into the colours of the layer
	TB_EdgeTurn,		// the other diagonal of a square
};

// The axes can be joined.
enum ETerrainMirrorAxis
{
	MIRRORAXIS_NONE	= 0,
	MIRRORAXIS_X	= 1,
	MIRRORAXIS_Y	= 2,
	MIRRORAXIS_XY	= MIRRORAXIS_X | MIRRORAXIS_Y,
};

struct FTerrainBrushSettings
{
	INT InnerRadius	= 256;		// up to here with the full strength
	INT OuterRadius	= 1024;		// nothing any more from here on
	INT Strength	= 100;		// percent
	INT Adjust		= 32;		// how much one click changes
	INT MirrorAxis	= MIRRORAXIS_NONE;
};

class ENGINE_API FTerrainBrush
{
public:
	FString	Desc;				// the name for the user
	FString	Exec;				// the name in commands
	INT		ID;					// ETerrainBrush
	UBOOL	bForceSoftSel;		// selects the vertices around with each click
	UBOOL	bAllowSoftSel;
	UBOOL	bShowVertices;		// the selected ones
	UBOOL	bUseInnerRadius;
	UBOOL	bShowCircles;
	UBOOL	bShowRectangle;
	UBOOL	bShowPointedVertex;
	FTerrainBrushSettings Settings;		// if each brush has its own

	FTerrainBrush(INT InID, const TCHAR* InDesc, const TCHAR* InExec, DWORD Options);

	void Execute(UBOOL bAdd);			// on the selected vertices
	void MouseMove(FLOAT MouseX, FLOAT MouseY);
	void StartSelection();				// at the vertex under the mouse, until MouseMove
	void MouseButtonDown(UViewport* Viewport);
	void MouseButtonUp(UViewport* Viewport)		{}
	FBox GetRect() const;

private:
	FVector	SelectionStart, SelectionEnd;
};

class ENGINE_API FTerrainTools
{
public:
	UBOOL					bPerTool = 0;				// Each brush has its own settings.
	UBOOL					bAutoSoftSel = 1;
	UBOOL					bLockSliders = 0;			// The two radii change together.
	UBOOL					bFirstClick = 0;			// The next vertex selected gives RefHeight.
	UBOOL					bMoveActors = 1;			// Actors follow the vertices.
	UBOOL					bShowDecoAlpha = 0;
	UBOOL					bIgnoreInvisibleQuads = 0;
	DWORD					RefHeight = 0;
	FVector					PointingAt = FVector(0, 0, 0);	// the vertex under the mouse
	UTexture*				WhiteCircle = NULL;
	UTexture*				EyeBall = NULL;
	INT						EditorMode = 0;
	INT						TerrainEditBrush = 0;		// ETerrainBrush
	FColor					Color = FColor(255, 255, 255);
	TArray<FTerrainBrush>	Brushes;
	FTerrainBrush*			CurrentBrush = NULL;
	INT						LayerScrollPos = 0, LayerScrollMax = 0;
	INT						DecoLayerScrollPos = 0, DecoLayerScrollMax = 0;
	INT						CurrentLayer = -1;			// 0 for the heights
	UTexture*				CurrentAlphaMap = NULL;

	void Init();
	void SetCurrentBrush(INT ID);
	void SetCurrentTerrainInfo(ATerrainInfo* Terrain);
	ATerrainInfo* GetCurrentTerrainInfo() const		{ return CurrentTerrain; }
	FString GetExecFromBrushName(const FString& Name) const;

	INT GetInnerRadius() const			{ return GetSettings().InnerRadius; }
	INT GetOuterRadius() const			{ return GetSettings().OuterRadius; }
	INT GetStrength() const				{ return GetSettings().Strength; }
	INT GetAdjust() const				{ return GetSettings().Adjust; }
	INT GetMirrorAxis() const			{ return GetSettings().MirrorAxis; }
	void SetInnerRadius(INT Value)		{ GetSettings().InnerRadius = Value; }
	void SetOuterRadius(INT Value)		{ GetSettings().OuterRadius = Value; }
	void SetStrength(INT Value)			{ GetSettings().Strength = Value; }
	void SetAdjust(INT Value)			{ GetSettings().Adjust = Value; }
	void SetMirrorAxis(INT Value)		{ GetSettings().MirrorAxis = Value; }

	// Actors that stand on the terrain keep their height above it.
	void FindActorsToAlign();			// before the change
	void AdjustAlignedActors();			// after it

private:
	struct FStandingActor
	{
		AActor*	Actor;
		FLOAT	Height;
	};

	FTerrainBrushSettings& GetSettings()				{ return bPerTool ? CurrentBrush->Settings : Shared; }
	const FTerrainBrushSettings& GetSettings() const	{ return bPerTool ? CurrentBrush->Settings : Shared; }

	ATerrainInfo*			CurrentTerrain = NULL;
	FTerrainBrushSettings	Shared;
	TArray<FStandingActor>	StandingActors;
};

extern ENGINE_API FTerrainTools GTerrainTools;
