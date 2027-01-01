#include "D3D11Drv.h"
#include "RenderTrace.h"
#include "SDLVideoMode.h"
#include "ViewportPixels.h"

IMPLEMENT_PACKAGE(D3D11Drv);
IMPLEMENT_CLASS(UD3D11RenderDevice);

void UD3D11RenderDevice::StaticConstructor()
{
	new(GetClass(),TEXT("Context"),RF_Public)UIntProperty(CPP_PROPERTY(D3D11Context),TEXT("Native"),CPF_Native|CPF_Transient);
	new(GetClass(),TEXT("AntiAliasing"),RF_Public)UByteProperty(CPP_PROPERTY(AntiAliasing),TEXT("Display"),CPF_Config);
	new(GetClass(),TEXT("AmbientOcclusion"),RF_Public)UByteProperty(CPP_PROPERTY(AmbientOcclusion),TEXT("Display"),CPF_Config);
	new(GetClass(),TEXT("RenderScale"),RF_Public)UByteProperty(CPP_PROPERTY(RenderScale),TEXT("Display"),CPF_Config);
	new(GetClass(),TEXT("Upscaling"),RF_Public)UByteProperty(CPP_PROPERTY(Upscaling),TEXT("Display"),CPF_Config);
	new(GetClass(),TEXT("MaxUpscaling"),RF_Public)UByteProperty(CPP_PROPERTY(MaxUpscaling),TEXT("Display"),CPF_Transient);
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
	Upscaling = MaxUpscaling = 1;
	LevelOfAnisotropy = 1;
	DefaultTexMipBias = -0.5f;
	DetailTexMipBias = 0.8f;
}

// Changes made with SET show at once.
void UD3D11RenderDevice::PostEditChange()
{
	Super::PostEditChange();
	ApplyTextureSettings();
	if (D3D11Context && GetContext()->IsValid())
		ApplySceneSettings();
}

UBOOL UD3D11RenderDevice::ApplySceneSettings()
{
	AntiAliasing = Clamp<INT>(AntiAliasing, AA_Off, AA_Count - 1);
	RenderScale = Clamp<INT>(RenderScale, 50, 100);
	Upscaling = Clamp<INT>(Upscaling, 0, 2);
	FD3D11SceneSettings Settings;
	// The editor reads back what lights see, and nothing may change that.
	Settings.AntiAliasing = GIsEditor ? AA_Off : AntiAliasing;
	Settings.Scale = GIsEditor ? 1.f : RenderScale / 100.f;
	Settings.Upscaling = GIsEditor ? 0 : Upscaling;
	Settings.Occlusion = !GIsEditor && AmbientOcclusion;
	const UBOOL Changed = !(Settings == GetContext()->GetSceneSettings());
	if (GetContext()->SetSceneSettings(Settings))
	{
		if (Changed && Upscaling == 2 && GetContext()->IsValid() && !GetContext()->HasTemporalUpscaling())
			GLog->Logf(TEXT("FSR 3 does not run on this device, FSR 1 takes its place: %s"), appFromAnsi(GetContext()->GetTemporalError()));
		// The settings page reads the class defaults, as GET does.
		MaxUpscaling = GetContext()->HasTemporalUpscaling() ? 2 : 1;
		((UD3D11RenderDevice*)GetClass()->GetDefaultObject())->MaxUpscaling = MaxUpscaling;
		return 1;
	}
	GLog->Logf(TEXT("Direct3D 11 display settings failed: %s"), appFromAnsi(GetContext()->GetError()));
	return 0;
}

// A scene with fewer pixels than the window would otherwise show textures as if it was further away.
FLOAT UD3D11RenderDevice::GetSceneMipBias()
{
	const FLOAT Bias = log2f(Clamp<INT>(RenderScale, 50, 100) / 100.f);
	return Upscaling == 2 && GetContext()->HasTemporalUpscaling() ? Bias - 0.5f : Bias;
}

// Textures already uploaded keep their sampler and size, so a change of those needs new ones.
void UD3D11RenderDevice::ApplyTextureSettings()
{
	GetContext()->SetTextureFilter(Min<INT>(TextureFilter, 2), Min<INT>(InterfaceFilter, 2));
	GetContext()->SetAnisotropy(Clamp<INT>(LevelOfAnisotropy, 1, 16));
	GetContext()->SetDefaultTextureLodBias(DefaultTexMipBias + GetSceneMipBias());
	RenderInterface.TextureSettingsChanged();
}

FD3D11Context* UD3D11RenderDevice::GetContext()
{
	if (!D3D11Context)
		D3D11Context = appPointerIndex(NEW FD3D11Context);
	return (FD3D11Context*)appPointerFromIndex(D3D11Context);
}

UBOOL UD3D11RenderDevice::Init()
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

// The viewports of UnrealEd are plain windows, or none at all, and share this device. Otherwise SDL made the window.
static UBOOL IsPlainWindow(UViewport* Viewport)
{
	const HWND Window = (HWND)Viewport->GetWindow();
	return Window ? IsWindow(Window) : appStricmp(Viewport->GetClass()->GetName(), TEXT("SDLViewport")) != 0;
}

void UD3D11RenderDevice::SelectWindow(UViewport* Viewport)
{
	if (IsPlainWindow(Viewport) && !GetContext()->SelectWindow((HWND)Viewport->GetWindow(), Viewport->SizeX, Viewport->SizeY))
		GLog->Logf(TEXT("Direct3D 11 window failed: %s"), appFromAnsi(GetContext()->GetError()));
}

UBOOL UD3D11RenderDevice::SetRes(UViewport* Viewport, INT NewX, INT NewY, UBOOL Fullscreen, INT, UBOOL bSaveSize)
{
	guard(UD3D11RenderDevice::SetRes);
	if (!Viewport)
		return 0;
	const UBOOL Plain = IsPlainWindow(Viewport);
	if (!Plain && !SDLSetVideoMode(Viewport, NewX, NewY, Fullscreen, 0))
		return 0;

	FD3D11Context* Context = GetContext();
	const HWND Window = (HWND)Viewport->GetWindow();
	const UBOOL Ready = Context->IsValid() ? !Plain || Context->SelectWindow(Window, NewX, NewY) :
		Plain ? Context->Initialize(Window, Max(NewX, 1), Max(NewY, 1), false) : Context->Initialize((SDL_Window*)Window);
	if (!Ready)
	{
		GLog->Logf(TEXT("Direct3D 11 initialization failed: %s"), appFromAnsi(Context->GetError()));
		return 0;
	}
	if (!ApplySceneSettings())
		return 0;
	ApplyTextureSettings();
	if (!Context->Resize(Max(NewX, 1), Max(NewY, 1)))
	{
		GLog->Logf(TEXT("Direct3D 11 resize failed: %s"), appFromAnsi(Context->GetError()));
		return 0;
	}
	GLog->Logf(TEXT("Direct3D 11 renderer initialized: %s, %ix%i"), appFromAnsi(Context->GetDeviceName()), Context->GetWidth(), Context->GetHeight());
	return Viewport->ResizeViewport(BLIT_Direct3D | (Fullscreen ? BLIT_Fullscreen : 0), NewX, NewY, bSaveSize);
	unguard;
}

FRenderInterface* UD3D11RenderDevice::Lock(UViewport* Viewport, BYTE* HitData, INT* HitSize)
{
	if (!GetContext()->IsValid())
		return NULL;
	SelectWindow(Viewport);
	RenderInterface.Locked(Viewport, HitData, HitSize);
	return &RenderInterface;
}

void UD3D11RenderDevice::Unlock(FRenderInterface*)
{
	RenderInterface.Unlocked();
}

void UD3D11RenderDevice::Present(UViewport* Viewport)
{
	if (!Viewport || !D3D11Context)
		return;
	SelectWindow(Viewport);
	const FD3D11Frame& Frame = RenderInterface.GetFrame();
	FString CaptureFile;
	INT CaptureFrame = 60;
	Parse(appCmdLine(), TEXT("CAPTUREFRAME="), CaptureFrame);
	const bool Capture = Parse(appCmdLine(), TEXT("CAPTURE="), CaptureFile) && GetContext()->GetFrameCount() == CaptureFrame;
	if (!GetContext()->Render(Frame))
	{
		RenderTrace::EndFrame();
		GLog->Logf(TEXT("Direct3D 11 present failed: %s"), appFromAnsi(GetContext()->GetError()));
		return;
	}
	RenderTrace::EndFrame();
	if (Capture)
	{
		std::vector<uint8_t> Pixels;
		if (GetContext()->ReadPixels(Pixels))
		{
			if (!D3D11SaveBMP(*CaptureFile, GetContext()->GetWidth(), GetContext()->GetHeight(), Pixels.data()))
				GLog->Logf(TEXT("Direct3D 11 screenshot failed: %s"), appFromAnsi(SDL_GetError()));
			else
				GLog->Logf(TEXT("Direct3D 11 screenshot saved: %s"), *CaptureFile);
		}
		INT CaptureWait = 0;
		if (Parse(appCmdLine(), TEXT("CAPTUREWAIT="), CaptureWait) && CaptureWait > 0)
			SDL_Delay(CaptureWait);
	}
}

void UD3D11RenderDevice::ReadPixels(UViewport* Viewport, FColor* Pixels)
{
	guard(UD3D11RenderDevice::ReadPixels);
	if (!Viewport || !Pixels)
		return;
	SelectWindow(Viewport);
	if (RenderInterface.HasPendingFrame() && !GetContext()->Render(RenderInterface.GetFrame(), false))
		GLog->Logf(TEXT("Direct3D 11 frame for a readback failed: %s"), appFromAnsi(GetContext()->GetError()));
	std::vector<uint8_t> Data;
	if (!GetContext()->ReadPixels(Data))
	{
		GLog->Logf(TEXT("Direct3D 11 readback failed: %s"), appFromAnsi(GetContext()->GetError()));
		return;
	}
	CopyViewportPixels(Viewport, Data.data(), GetContext()->GetWidth(), GetContext()->GetHeight(), Pixels);
	unguard;
}

void UD3D11RenderDevice::Flush(UViewport*)
{
	++NumFlushes;
	RenderInterface.FlushResources();
	// Nothing else draws the shadows again while the game is paused.
	for (TObjectIterator<UShadowBitmapMaterial> It; It; ++It)
		It->Dirty = 1;
}

void UD3D11RenderDevice::Exit(UViewport*)
{
	GLog->Logf(TEXT("Direct3D 11 renderer shutdown: SDL video=%u"), (unsigned)SDL_WasInit(SDL_INIT_VIDEO));
	RenderInterface.DiscardFrame();
	RenderInterface.FlushResources();
	if (D3D11Context)
		GetContext()->Shutdown();
	RenderTrace::Shutdown();
}

void UD3D11RenderDevice::Destroy()
{
	Exit(NULL);
	if (D3D11Context)
	{
		delete GetContext();
		appPointerClear(D3D11Context);
		D3D11Context = 0;
	}
	Super::Destroy();
}
