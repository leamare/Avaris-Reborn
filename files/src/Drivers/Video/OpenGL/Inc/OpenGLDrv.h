// Original source: OpenGLDrv of the UT2004 source port, https://github.com/K-Adam/UT2004 (commit 0f3cb76, Mozilla Public License 2.0).
// OpenGL ES 3 render device.
// Modified for Avaris, see OpenGLContext.h.
#pragma once

#include "Engine.h"
#include "NullRenderDevice.h"
#include "OpenGLContext.h"
#include "OpenGLRenderInterface.h"

#ifndef OPENGLDRV_API
#define OPENGLDRV_API DLL_IMPORT
#endif

class OPENGLDRV_API UOpenGLRenderDevice : public UNullRenderDevice
{
	DECLARE_CLASS(UOpenGLRenderDevice,UNullRenderDevice,CLASS_Config,OpenGLDrv)

	INT OpenGLContext = 0;
	// The configured properties have their defaults in StaticConstructor. An initializer here would run after the
	// configuration is read and replace it.
	BYTE AntiAliasing;
	BYTE AmbientOcclusion;
	// Percent of the width and height of the window, 50 to 100.
	BYTE RenderScale;
	// To the size of the window: 0 bilinear, 1 FSR 1.
	BYTE Upscaling;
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
	FLOAT DefaultTexMipBias;
	FLOAT DetailTexMipBias;
	FOpenGLRenderInterface RenderInterface;
	FOpenGLContext* GetContext();
	friend class FOpenGLRenderInterface;

public:
	UOpenGLRenderDevice() : RenderInterface(this) {}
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
