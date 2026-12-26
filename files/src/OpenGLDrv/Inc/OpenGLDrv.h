// OpenGL ES 3 render device.
//
// Started from OpenGLDrv of the UT2004 source port, https://github.com/K-Adam/UT2004 (commit
// 0f3cb76, Mozilla Public License 2.0). Modified for Avaris, see OpenGLContext.h.
#pragma once

#include "Engine.h"
#include "UnNullRenderDevice.h"
#include "OpenGLContext.h"
#include "OpenGLRenderInterface.h"

#ifndef OPENGLDRV_API
#define OPENGLDRV_API DLL_IMPORT
#endif

class OPENGLDRV_API UOpenGLRenderDevice : public UNullRenderDevice
{
	DECLARE_CLASS(UOpenGLRenderDevice,UNullRenderDevice,CLASS_Config,OpenGLDrv)

	INT OpenGLContext = 0;
	BYTE AntiAliasing = 1;
	FLOAT DefaultTexMipBias = -0.5f;
	FLOAT DetailTexMipBias = 0.8f;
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
	void Flush(UViewport* Viewport) { RenderInterface.FlushResources(); }
	void FlushResource(_WORD CacheId, ECacheHint CacheHint) { RenderInterface.FlushResource(CacheId, CacheHint); }
	UBOOL ResourceCached(_WORD CacheId, ECacheHint CacheHint) { return RenderInterface.ResourceCached(CacheId, CacheHint); }
	void Present(UViewport* Viewport);
	void ReadPixels(UViewport* Viewport, FColor* Pixels);
};
