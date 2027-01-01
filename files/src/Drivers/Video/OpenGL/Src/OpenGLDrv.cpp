// Original source: OpenGLDrv of the UT2004 source port, https://github.com/K-Adam/UT2004 (commit 0f3cb76, Mozilla Public License 2.0).
// OpenGL ES 3 render device.
// Modified for Avaris, see OpenGLContext.h.

#include "OpenGLDrv.h"
#include "RenderTrace.h"
#include "SDLVideoMode.h"
#include "ViewportPixels.h"

IMPLEMENT_PACKAGE(OpenGLDrv);
IMPLEMENT_CLASS(UOpenGLRenderDevice);

void UOpenGLRenderDevice::StaticConstructor()
{
	new(GetClass(),TEXT("Context"),RF_Public)UIntProperty(CPP_PROPERTY(OpenGLContext),TEXT("Native"),CPF_Native|CPF_Transient);
	new(GetClass(),TEXT("AntiAliasing"),RF_Public)UByteProperty(CPP_PROPERTY(AntiAliasing),TEXT("Display"),CPF_Config);
	new(GetClass(),TEXT("AmbientOcclusion"),RF_Public)UByteProperty(CPP_PROPERTY(AmbientOcclusion),TEXT("Display"),CPF_Config);
	new(GetClass(),TEXT("RenderScale"),RF_Public)UByteProperty(CPP_PROPERTY(RenderScale),TEXT("Display"),CPF_Config);
	new(GetClass(),TEXT("Upscaling"),RF_Public)UByteProperty(CPP_PROPERTY(Upscaling),TEXT("Display"),CPF_Config);
	new(GetClass(),TEXT("TextureFilter"),RF_Public)UByteProperty(CPP_PROPERTY(TextureFilter),TEXT("Options"),CPF_Config);
	new(GetClass(),TEXT("InterfaceFilter"),RF_Public)UByteProperty(CPP_PROPERTY(InterfaceFilter),TEXT("Options"),CPF_Config);
	new(GetClass(),TEXT("UpscaleTextures"),RF_Public)UByteProperty(CPP_PROPERTY(UpscaleTextures),TEXT("Options"),CPF_Config);
	new(GetClass(),TEXT("SurfaceDetail"),RF_Public)UByteProperty(CPP_PROPERTY(SurfaceDetail),TEXT("Options"),CPF_Config);
	new(GetClass(),TEXT("Glow"),RF_Public)UByteProperty(CPP_PROPERTY(Glow),TEXT("Options"),CPF_Config);
	new(GetClass(),TEXT("SceneContrast"),RF_Public)UByteProperty(CPP_PROPERTY(SceneContrast),TEXT("Options"),CPF_Config);
	new(GetClass(),TEXT("DepthOfField"),RF_Public)UByteProperty(CPP_PROPERTY(DepthOfField),TEXT("Options"),CPF_Config);
	new(GetClass(),TEXT("LevelOfAnisotropy"),RF_Public)UIntProperty(CPP_PROPERTY(LevelOfAnisotropy),TEXT("Options"),CPF_Config);
	new(GetClass(),TEXT("DefaultTexMipBias"),RF_Public)UFloatProperty(CPP_PROPERTY(DefaultTexMipBias),TEXT("Options"),CPF_Config);
	new(GetClass(),TEXT("DetailTexMipBias"),RF_Public)UFloatProperty(CPP_PROPERTY(DetailTexMipBias),TEXT("Options"),CPF_Config);
	HighDetailActors = SuperHighDetailActors = DetailTextures = 1;
	AntiAliasing = AA_FXAA;
	AmbientOcclusion = 1;
	Glow = SceneContrast = DepthOfField = 1;
	RenderScale = 100;
	Upscaling = 1;
	LevelOfAnisotropy = 1;
	DefaultTexMipBias = -0.5f;
	DetailTexMipBias = 0.8f;
}

// Changes made with SET show at once.
void UOpenGLRenderDevice::PostEditChange()
{
	Super::PostEditChange();
	ApplyTextureSettings();
	if (OpenGLContext && GetContext()->IsValid())
		ApplySceneSettings();
}

UBOOL UOpenGLRenderDevice::ApplySceneSettings()
{
	AntiAliasing = Clamp<INT>(AntiAliasing, AA_Off, AA_Count - 1);
	RenderScale = Clamp<INT>(RenderScale, 50, 100);
	Upscaling = Clamp<INT>(Upscaling, 0, 1);
	FOpenGLSceneSettings Settings;
	// The editor reads back what lights see, and nothing may change that.
	Settings.AntiAliasing = GIsEditor ? AA_Off : AntiAliasing;
	Settings.Scale = GIsEditor ? 1.f : RenderScale / 100.f;
	Settings.Upscaling = GIsEditor ? 0 : Upscaling;
	Settings.Occlusion = !GIsEditor && AmbientOcclusion;
	if (GetContext()->SetSceneSettings(Settings))
		return 1;
	GLog->Logf(TEXT("OpenGL ES display settings failed: %s"), appFromAnsi(GetContext()->GetError()));
	return 0;
}

// Textures already uploaded keep their sampler and size, so a change of those needs new ones.
void UOpenGLRenderDevice::ApplyTextureSettings()
{
	GetContext()->SetTextureFilter(Min<INT>(TextureFilter, 2), Min<INT>(InterfaceFilter, 2));
	GetContext()->SetAnisotropy(Clamp<INT>(LevelOfAnisotropy, 1, 16));
	GetContext()->SetDefaultTextureLodBias(DefaultTexMipBias);
	RenderInterface.TextureSettingsChanged();
}

FOpenGLContext* UOpenGLRenderDevice::GetContext()
{
	if (!OpenGLContext)
		OpenGLContext = appPointerIndex(NEW FOpenGLContext);
	return (FOpenGLContext*)appPointerFromIndex(OpenGLContext);
}

UBOOL UOpenGLRenderDevice::Init()
{
	UseStencil = 1;
	RenderCaps.MaxSimultaneousTerrainLayers = 4;
	RenderCaps.PixelShaderVersion = 1;
	RenderCaps.HardwareTL = 1;
	if (!UNullRenderDevice::Init())
		return 0;
	ApplyTextureSettings();
	return 1;
}

UBOOL UOpenGLRenderDevice::SetRes(UViewport* Viewport, INT NewX, INT NewY, UBOOL Fullscreen, INT, UBOOL bSaveSize)
{
	guard(UOpenGLRenderDevice::SetRes);
	if (!Viewport)
		return 0;
	FOpenGLContext::SetWindowAttributes();
	if (!SDLSetVideoMode(Viewport, NewX, NewY, Fullscreen, SDL_WINDOW_OPENGL))
		return 0;
	FOpenGLContext* Context = GetContext();
	if ((!Context->IsValid() && !Context->Initialize((SDL_Window*)Viewport->GetWindow())) ||
		!ApplySceneSettings() || !Context->Resize(NewX, NewY))
	{
		GLog->Logf(TEXT("OpenGL ES initialization failed: %s"), appFromAnsi(Context->GetError()));
		return 0;
	}
	GLog->Logf(TEXT("OpenGL ES renderer initialized: %s, %ix%i"), appFromAnsi(Context->GetDeviceName()), Context->GetWidth(), Context->GetHeight());
	return Viewport->ResizeViewport(BLIT_OpenGL | (Fullscreen ? BLIT_Fullscreen : 0), NewX, NewY, bSaveSize);
	unguard;
}

FRenderInterface* UOpenGLRenderDevice::Lock(UViewport* Viewport, BYTE* HitData, INT* HitSize)
{
	RenderInterface.Locked(Viewport, HitData, HitSize);
	return &RenderInterface;
}

void UOpenGLRenderDevice::Unlock(FRenderInterface*)
{
	RenderInterface.Unlocked();
}

void UOpenGLRenderDevice::Present(UViewport* Viewport)
{
	if (!Viewport || !OpenGLContext)
		return;
	FString CaptureFile;
	INT CaptureFrame = 60;
	Parse(appCmdLine(), TEXT("CAPTUREFRAME="), CaptureFrame);
	const bool Capture = Parse(appCmdLine(), TEXT("CAPTURE="), CaptureFile) && GetContext()->GetFrameCount() == CaptureFrame;
	const bool Drawn = GetContext()->Render(RenderInterface.GetFrame());
	RenderTrace::EndFrame();
	if (!Drawn)
	{
		GLog->Logf(TEXT("OpenGL ES present failed: %s"), appFromAnsi(GetContext()->GetError()));
		return;
	}
	std::vector<uint8_t> Pixels;
	if (Capture && GetContext()->ReadPixels(Pixels))
	{
		if (OpenGLSaveBMP(*CaptureFile, GetContext()->GetWidth(), GetContext()->GetHeight(), Pixels.data()))
			GLog->Logf(TEXT("OpenGL ES screenshot saved: %s"), *CaptureFile);
		else
			GLog->Logf(TEXT("OpenGL ES screenshot failed: %s"), appFromAnsi(SDL_GetError()));
	}
}

void UOpenGLRenderDevice::ReadPixels(UViewport* Viewport, FColor* Pixels)
{
	guard(UOpenGLRenderDevice::ReadPixels);
	std::vector<uint8_t> Data;
	if (!Viewport || !Pixels)
		return;
	if (RenderInterface.HasPendingFrame() && !GetContext()->Render(RenderInterface.GetFrame(), false))
		GLog->Logf(TEXT("OpenGL ES frame for a readback failed: %s"), appFromAnsi(GetContext()->GetError()));
	if (!GetContext()->ReadPixels(Data))
		return;
	CopyViewportPixels(Viewport, Data.data(), GetContext()->GetWidth(), GetContext()->GetHeight(), Pixels);
	unguard;
}

void UOpenGLRenderDevice::Flush(UViewport*)
{
	++NumFlushes;
	RenderInterface.FlushResources();
	// Nothing else draws the shadows again while the game is paused.
	for (TObjectIterator<UShadowBitmapMaterial> It; It; ++It)
		It->Dirty = 1;
}

void UOpenGLRenderDevice::Exit(UViewport*)
{
	RenderInterface.DiscardFrame();
	RenderInterface.FlushResources();
	if (OpenGLContext)
		GetContext()->Shutdown();
	RenderTrace::Shutdown();
}

void UOpenGLRenderDevice::Destroy()
{
	Exit(NULL);
	if (OpenGLContext)
	{
		delete GetContext();
		appPointerClear(OpenGLContext);
		OpenGLContext = 0;
	}
	Super::Destroy();
}
