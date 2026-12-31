// What can be clicked on in a view of a level.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#pragma once

struct ENGINE_API HBspSurf : public HHitProxy
{
	DECLARE_HIT_PROXY(HBspSurf, HHitProxy)

	INT iSurf;

	HBspSurf(INT iInSurf) : iSurf(iInSurf) {}
};

struct ENGINE_API HActor : public HHitProxy
{
	DECLARE_HIT_PROXY(HActor, HHitProxy)

	AActor* Actor;

	HActor(AActor* InActor) : Actor(InActor) {}
	virtual AActor* GetActor()					{ return Actor; }
};

struct HBrushVertex : public HHitProxy
{
	DECLARE_HIT_PROXY(HBrushVertex, HHitProxy)

	ABrush*	Brush;
	FVector	Location;

	HBrushVertex(ABrush* InBrush, FVector InLocation) : Brush(InBrush), Location(InLocation) {}
};

struct ENGINE_API HTerrain : public HHitProxy
{
	DECLARE_HIT_PROXY(HTerrain, HHitProxy)

	ATerrainInfo* TerrainInfo;

	HTerrain(ATerrainInfo* InTerrainInfo) : TerrainInfo(InTerrainInfo) {}
	virtual AActor* GetActor()					{ return (AActor*)TerrainInfo; }
};

// Not a thing, but the line of sight through the point.
struct ENGINE_API HCoords : public HHitProxy
{
	DECLARE_HIT_PROXY(HCoords, HHitProxy)

	FVector	Origin, Direction;

	HCoords(FCameraSceneNode* View) : Origin(View->ViewOrigin)
	{
		const UViewport* const Viewport = View->Viewport;
		// From -1 to 1 over the window.
		const FLOAT X = (Viewport->HitX + Viewport->HitXL / 2 - Viewport->SizeX / 2) / (Viewport->SizeX * 0.5f);
		const FLOAT Y = (Viewport->HitY + Viewport->HitYL / 2 - Viewport->SizeY / 2) / (Viewport->SizeY * -0.5f);
		Direction = View->Deproject(FPlane(X, Y, 0.f, View->Viewport->IsOrtho() ? 1.f : NEAR_CLIPPING_PLANE)) - Origin;
	}
};

// In the tools of the editor.

struct ENGINE_API HTerrainToolLayer : public HHitProxy
{
	DECLARE_HIT_PROXY(HTerrainToolLayer, HHitProxy)

	ATerrainInfo*	TerrainInfo;
	UTexture*		AlphaMap;					// what is painted on
	INT				LayerNum;

	HTerrainToolLayer(ATerrainInfo* InTerrainInfo, INT InLayerNum, UTexture* InAlphaMap)
		: TerrainInfo(InTerrainInfo), AlphaMap(InAlphaMap), LayerNum(InLayerNum) {}
};

struct ENGINE_API HMatineeTimePath : public HHitProxy
{
	DECLARE_HIT_PROXY(HMatineeTimePath, HHitProxy)

	ASceneManager* SceneManager;

	HMatineeTimePath(ASceneManager* InSceneManager) : SceneManager(InSceneManager) {}
};

struct ENGINE_API HMatineeScene : public HHitProxy
{
	DECLARE_HIT_PROXY(HMatineeScene, HHitProxy)

	ASceneManager* SceneManager;

	HMatineeScene(ASceneManager* InSceneManager) : SceneManager(InSceneManager) {}
};

struct ENGINE_API HMatineeAction : public HHitProxy
{
	DECLARE_HIT_PROXY(HMatineeAction, HHitProxy)

	ASceneManager*	SM;
	UMatAction*		MatAction;

	HMatineeAction(ASceneManager* InSM, UMatAction* InMatAction) : SM(InSM), MatAction(InMatAction) {}
};

struct ENGINE_API HMatineeSubAction : public HHitProxy
{
	DECLARE_HIT_PROXY(HMatineeSubAction, HHitProxy)

	UMatAction*		MatAction;
	UMatSubAction*	MatSubAction;

	HMatineeSubAction(UMatSubAction* InMatSubAction, UMatAction* InMatAction) : MatAction(InMatAction), MatSubAction(InMatSubAction) {}
};

struct ENGINE_API HMaterialTree : public HHitProxy
{
	DECLARE_HIT_PROXY(HMaterialTree, HHitProxy)

	UMaterial*	Material;
	DWORD		hWnd;							// the window with the properties of the material

	HMaterialTree(UMaterial* InMaterial, DWORD InWindow) : Material(InMaterial), hWnd(InWindow) {}
};
