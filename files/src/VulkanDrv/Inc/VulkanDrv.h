#pragma once

#include "Engine.h"
#include "UnNullRenderDevice.h"
#include "VulkanContext.h"
#include "VulkanRenderInterface.h"

#ifndef VULKANDRV_API
#define VULKANDRV_API DLL_IMPORT
#endif

class VULKANDRV_API UVulkanRenderDevice : public UNullRenderDevice
{
	DECLARE_CLASS(UVulkanRenderDevice,UNullRenderDevice,CLASS_Config,VulkanDrv)

	INT VulkanContext = 0;
	BYTE AntiAliasing = 1;
	FVulkanRenderInterface RenderInterface;
	FVulkanContext* GetContext();
	friend class FVulkanRenderInterface;

	FLOAT DefaultTexMipBias = -0.5f;
	FLOAT DetailTexMipBias = 0.8f;
public:
	UVulkanRenderDevice() : RenderInterface(this) {}
	void StaticConstructor();
	void Destroy();

	UBOOL Init();
	UBOOL SetAntiAliasing(INT NewMode);
	UBOOL SetRes(UViewport* Viewport, INT NewX, INT NewY, UBOOL Fullscreen, INT ColorBytes=0, UBOOL bSaveSize=true);
	void Exit(UViewport* Viewport);
	FRenderInterface* Lock(UViewport* Viewport, BYTE* HitData, INT* HitSize);
	void Flush(UViewport* Viewport) { RenderInterface.FlushResources(); }
	void FlushResource(_WORD CacheId, ECacheHint CacheHint) { if (CacheHint == CH_Texture) RenderInterface.FlushResource(CacheId); }
	UBOOL ResourceCached(_WORD CacheId, ECacheHint CacheHint) { return CacheHint == CH_Texture && RenderInterface.ResourceCached(CacheId); }
	void Present(UViewport* Viewport);
	void ReadPixels(UViewport* Viewport, FColor* Pixels);
};
