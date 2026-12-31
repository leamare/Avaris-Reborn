// What a player sees: the level, the HUD over it and the menus over that, with the effects of the camera.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "Engine.h"
#include "UnNet.h"
#include "CameraView.h"

// Off while a movie fills the window.
ENGINE_API UBOOL GRenderLevel = 1;

namespace
{

const FColor Black(0, 0, 0);

// The effects in use, from the last one that hides all before it. Each can look at the picture before and after.
class FEffects
{
public:
	FEffects(UViewport* InViewport, FRenderInterface* InRI) : Viewport(InViewport), RI(InRI), First(0) {}

	void Before()
	{
		const TArray<UCameraEffect*>& Effects = Viewport->Actor->CameraEffects;
		if (!Viewport->bShowCameraEffects)
			return;
		FUNC_CLOCK(Time, GStats.DWORDStats(GEngineStats.STATS_Stats_CameraEffectsCycles));
		for (INT Index = Effects.Num() - 1; Index >= 0; --Index)
			if (IsUsed(Effects(Index)))
			{
				Effects(Index)->PreRender(Viewport, RI);
				First = Index;
				if (Effects(Index)->FinalEffect)
					break;
			}
	}
	void After()
	{
		const TArray<UCameraEffect*>& Effects = Viewport->Actor->CameraEffects;
		if (!Viewport->bShowCameraEffects)
			return;
		FUNC_CLOCK(Time, GStats.DWORDStats(GEngineStats.STATS_Stats_CameraEffectsCycles));
		for (INT Index = First; Index < Effects.Num(); ++Index)
			if (IsUsed(Effects(Index)))
			{
				Effects(Index)->PostRender(Viewport, RI);
				if (Effects(Index)->FinalEffect)
					break;
			}
	}

private:
	UViewport* const		Viewport;
	FRenderInterface* const	RI;
	INT						First;

	// Some work only on a whole window.
	UBOOL IsUsed(const UCameraEffect* Effect) const
	{
		return Effect && Effect->Enabled && (!Effect->FullscreenOnly || Viewport->IsFullscreen());
	}
};

void BeginMenus(UViewport* Viewport)
{
	FUNC_CLOCK(Time, GStats.DWORDStats(GEngineStats.STATS_Game_InteractionPreRender));
	if (Viewport->InteractionMaster)
		Viewport->InteractionMaster->MasterProcessPreRender(Viewport);
}

void DrawMenus(UViewport* Viewport)
{
	FUNC_CLOCK(Time, GStats.DWORDStats(GEngineStats.STATS_Game_InteractionPostRender));
	if (Viewport->InteractionMaster)
		Viewport->InteractionMaster->MasterProcessPostRender(Viewport);
}

// Draw is an event of the HUD.
template <class TDraw> void DrawHud(UViewport* Viewport, TDraw Draw)
{
	if (GIsEditor || !(Viewport->Actor->ShowFlags & SHOW_Actors))
		return;
	FUNC_CLOCK(Time, GStats.DWORDStats(GEngineStats.STATS_Game_HUDPostRender));
	GUglyHackFlags |= 1;
	if (Viewport->Actor->myHUD)
		Draw(Viewport->Actor->myHUD);
	GUglyHackFlags &= ~1;
}

UBOOL IsDedicatedServer()
{
	const UGameEngine* const Engine = Cast<UGameEngine>(UEngine::GEngine);
	const AGameInfo* const Game = Engine && Engine->GLevel && Engine->GLevel->GetLevelInfo() ? Engine->GLevel->GetLevelInfo()->Game : NULL;
	return Game && Game->bDedicatedServer;
}

// The level clears the whole window with the colour of its fog.
void DrawBlackBars(UViewport* Viewport, FRenderInterface* RI, INT Top, INT Bottom)
{
	if (Bottom - Top >= Viewport->SizeY)
		return;
	static FSolidColorTexture Texture(Black);
	DECLARE_STATIC_UOBJECT(UProxyBitmapMaterial, Picture, { Picture->SetTextureInterface(&Texture); });
	DECLARE_STATIC_UOBJECT(UFinalBlend, Bar,
	{
		Bar->Material = Picture;
		Bar->ZTest = 0;
		Bar->ZWrite = 0;
	});
	FCanvasUtil Bars(&Viewport->RenderTarget, RI);
	Bars.DrawTile(0, 0, Viewport->SizeX, Top, 0, 0, 0, 0, 0, Bar, Black);
	Bars.DrawTile(0, Bottom, Viewport->SizeX, Viewport->SizeY, 0, 0, 0, 0, 0, Bar, Black);
}

}

/*-----------------------------------------------------------------------------
	FPlayerSceneNode.
-----------------------------------------------------------------------------*/

void FPlayerSceneNode::RenderScene(FRenderInterface* RI)
{
	guard(FPlayerSceneNode::RenderScene);
	const UBOOL bCutscene = Viewport->bRenderCinematics;
	const FLOAT Height = Viewport->SizeY * GetCinematicHeight(Viewport), Top = (Viewport->SizeY - Height) / 2.f;
	if (bCutscene)
	{
		RI->Clear(1, Black, 0, 0, 0, 0);
		Viewport->ScaleFOVY = 1.f / Viewport->CinematicsRatio;
		UpdateMatrices();
		RI->SetViewport(0, Top, Viewport->SizeX, Height);
	}
	FEffects Effects(Viewport, RI);
	Effects.Before();

	if (GRenderLevel)
		FLevelSceneNode::Render(RI);
	else
		RI->Clear(1, Black);
	FlushCanvas(Viewport);
	// The effects are to change these things too.
	DrawHud(Viewport, [this](AHUD* Hud) { Hud->eventPostRender3DItems(Viewport->Canvas); });

	if (bCutscene)
	{
		Viewport->ScaleFOVY = 1.f;
		RI->ResetViewport();
		UpdateMatrices();
		DrawBlackBars(Viewport, RI, appFloor(Top), appFloor(Top) + appFloor(Height));
	}
	Effects.After();
	unguard;
}

void FPlayerSceneNode::Render(FRenderInterface* RI)
{
	guard(FPlayerSceneNode::Render);
	// The window of a server has only what the HUD and the menus show.
	const UBOOL bHasScene = !IsDedicatedServer();
	RI->PushState();
	{
		FOverdrawView Overdraw(Viewport, RI);
		if (!bHasScene || (!GIsEditor && Viewport->IsWire()))
			RI->Clear();
		Viewport->Canvas->Update();
		FlushCanvas(Viewport);
		BeginMenus(Viewport);

		if (bHasScene)
			RenderScene(RI);
		// With the weapon in the hands of the player.
		DrawHud(Viewport, [this](AHUD* Hud)
		{
			Hud->eventPostRender(Viewport->Canvas);
			FlushCanvas(Viewport);
		});
		if (bHasScene && !GIsEditor)
			GSceneLevels.Draw(Viewport, RI);
		DrawMenus(Viewport);
		{
			FUNC_CLOCK(Statistics, GStats.DWORDStats(GEngineStats.STATS_Stats_RenderCycles));
			GStats.Render(Viewport, Level->Engine);
			if (bHasScene && Level->Engine->bShowSlowestStats)
				GStats.RenderSlowest(Viewport, Level->Engine->MinStatMSec);
		}

		Overdraw.Show();
		UpdateVertexPools();
		FlushCanvas(Viewport);
	}
	RI->PopState();
	unguard;
}

/*-----------------------------------------------------------------------------
	FInteractionRenderSceneNode.
-----------------------------------------------------------------------------*/

void FInteractionRenderSceneNode::Render(FRenderInterface* RI)
{
	guard(FInteractionRenderSceneNode::Render);
	RI->PushState();
	Viewport->Canvas->Update();
	FEffects Effects(Viewport, RI);
	Effects.Before();
	Effects.After();
	BeginMenus(Viewport);
	DrawMenus(Viewport);
	RI->PopState();
	unguard;
}
