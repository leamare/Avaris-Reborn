// A renderer: its settings, the window it draws to, and what it keeps on the video card.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#ifndef AVARIS_RENDERDEVICE_H
#define AVARIS_RENDERDEVICE_H

#include "RenderInterface.h"

// What the engine has to know about the video card.
struct FRenderCaps
{
	INT		MaxSimultaneousTerrainLayers = 1;
	INT		PixelShaderVersion = 0;
	UBOOL	HardwareTL = 0;
};

class ENGINE_API URenderDevice : public USubsystem
{
	DECLARE_ABSTRACT_CLASS(URenderDevice,USubsystem,CLASS_Config,Engine)

	// Settings.
	DWORD		TerrainLOD;
	BITFIELD	HighDetailActors;
	BITFIELD	SuperHighDetailActors;
	BITFIELD	DetailTextures;
	BITFIELD	UseCompressedLightmaps;
	BITFIELD	UseStencil;
	BITFIELD	Use16bit;
	BITFIELD	Use16bitTextures;
	BITFIELD	LowQualityTerrain;
	BITFIELD	SkyboxHack;

	void StaticConstructor();

	// The level of detail set by the player, an EDetailMode.
	INT GetDetailMode() const									{ return SuperHighDetailActors ? 2 : HighDetailActors ? 1 : 0; }

	virtual UBOOL Init() = 0;
	virtual UBOOL SetRes(class UViewport* Viewport, INT NewX, INT NewY, UBOOL Fullscreen, INT ColorBytes = 0, UBOOL bSaveSize = true) = 0;
	virtual void Exit(UViewport* Viewport) = 0;
	virtual UBOOL Exec(const TCHAR* Cmd, FOutputDevice& Ar) = 0;
	virtual FRenderCaps* GetRenderCaps() = 0;

	// A picture is drawn between Lock and Unlock and seen after Present.
	virtual FRenderInterface* Lock(UViewport* Viewport, BYTE* HitData, INT* HitSize) = 0;
	virtual void Unlock(FRenderInterface* RI) = 0;
	virtual void Present(UViewport* Viewport) = 0;
	virtual void ReadPixels(UViewport* Viewport, FColor* Pixels) = 0;

	virtual void UpdateGamma(UViewport* Viewport) = 0;
	virtual void RestoreGamma() = 0;

	// What is on the video card: all of it, or a single resource.
	virtual void Flush(UViewport* Viewport) = 0;
	virtual void FlushResource(_WORD CacheId, ECacheHint Kind) = 0;
	virtual UBOOL ResourceCached(_WORD CacheId, ECacheHint Kind)	{ return 0; }
	// How often all of it was thrown away. Pictures that were drawn into a render target are gone then.
	static INT NumFlushes;
};

#endif
