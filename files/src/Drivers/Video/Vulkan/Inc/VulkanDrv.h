#pragma once

#include "Engine.h"
#include "NullRenderDevice.h"
#include "VulkanContext.h"
#include "VulkanRenderInterface.h"

#ifndef VULKANDRV_API
#define VULKANDRV_API DLL_IMPORT
#endif

class VULKANDRV_API UVulkanRenderDevice : public UNullRenderDevice
{
	DECLARE_CLASS(UVulkanRenderDevice,UNullRenderDevice,CLASS_Config,VulkanDrv)

	INT VulkanContext = 0;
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
	FVulkanRenderInterface RenderInterface;
	FVulkanContext* GetContext();
	friend class FVulkanRenderInterface;

	FLOAT DefaultTexMipBias;
	FLOAT DetailTexMipBias;
public:
	UVulkanRenderDevice() : RenderInterface(this) {}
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
