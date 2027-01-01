#pragma once

#include "D3D11Library.h"
#include "Engine.h"
#include "NullRenderDevice.h"
#include "D3D11Context.h"
#include "D3D11RenderInterface.h"

#ifndef D3D11DRV_API
#define D3D11DRV_API DLL_IMPORT
#endif

class D3D11DRV_API UD3D11RenderDevice : public UNullRenderDevice
{
	DECLARE_CLASS(UD3D11RenderDevice,UNullRenderDevice,CLASS_Config,D3D11Drv)

	INT D3D11Context = 0;
	// The configured properties have their defaults in StaticConstructor. An initializer here would run after the
	// configuration is read and replace it.
	BYTE AntiAliasing;
	BYTE AmbientOcclusion;
	// Percent of the width and height of the window, 50 to 100.
	BYTE RenderScale;
	// To the size of the window: 0 bilinear, 1 FSR 1, 2 FSR 3 instead of the anti-aliasing.
	BYTE Upscaling;
	// The highest value of Upscaling that runs on this device.
	BYTE MaxUpscaling;
	// 0 original, 1 bicubic, 2 edge-adaptive. InterfaceFilter is for HUD and menus.
	BYTE TextureFilter;
	BYTE InterfaceFilter;
	BYTE UpscaleTextures;
	BYTE SurfaceDetail;
	// Effects over the whole view: light around what is bright, and the brightness fitted to the screen.
	BYTE Glow;
	BYTE SceneContrast;
	BYTE DepthOfField;
	INT LevelOfAnisotropy;
	void ApplyTextureSettings();
	UBOOL ApplySceneSettings();
	FLOAT GetSceneMipBias();
	FD3D11RenderInterface RenderInterface;
	FD3D11Context* GetContext();
	void SelectWindow(UViewport* Viewport);
	friend class FD3D11RenderInterface;

	FLOAT DefaultTexMipBias;
	FLOAT DetailTexMipBias;
public:
	UD3D11RenderDevice() : RenderInterface(this) {}
	void StaticConstructor();
	void PostEditChange();
	void Destroy();

	UBOOL Init();
	UBOOL SetRes(UViewport* Viewport, INT NewX, INT NewY, UBOOL Fullscreen, INT ColorBytes=0, UBOOL bSaveSize=true);
	void Exit(UViewport* Viewport);
	FRenderInterface* Lock(UViewport* Viewport, BYTE* HitData, INT* HitSize);
	void Unlock(FRenderInterface* RI);
	void Flush(UViewport* Viewport);
	void FlushResource(_WORD CacheId, ECacheHint CacheHint) { RenderInterface.FlushResource(CacheId, CacheHint); }
	UBOOL ResourceCached(_WORD CacheId, ECacheHint CacheHint) { return RenderInterface.ResourceCached(CacheId, CacheHint); }
	void Present(UViewport* Viewport);
	void ReadPixels(UViewport* Viewport, FColor* Pixels);
};
