#include "VulkanDrv.h"
#include "RenderTrace.h"
#include "SDLVideoMode.h"
#include "ViewportPixels.h"

IMPLEMENT_PACKAGE(VulkanDrv);
IMPLEMENT_CLASS(UVulkanRenderDevice);

void UVulkanRenderDevice::StaticConstructor()
{
	new(GetClass(),TEXT("Context"),RF_Public)UIntProperty(CPP_PROPERTY(VulkanContext),TEXT("Native"),CPF_Native|CPF_Transient);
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
void UVulkanRenderDevice::PostEditChange()
{
	Super::PostEditChange();
	ApplyTextureSettings();
	if (VulkanContext && GetContext()->IsValid())
		ApplySceneSettings();
}

UBOOL UVulkanRenderDevice::ApplySceneSettings()
{
	AntiAliasing = Clamp<INT>(AntiAliasing, AA_Off, AA_Count - 1);
	RenderScale = Clamp<INT>(RenderScale, 50, 100);
	Upscaling = Clamp<INT>(Upscaling, 0, 2);
	FVulkanSceneSettings Settings;
	// The editor reads back what lights see, and nothing may change that.
	Settings.AntiAliasing = GIsEditor ? AA_Off : AntiAliasing;
	Settings.Scale = GIsEditor ? 1.f : RenderScale / 100.f;
	Settings.Upscaling = GIsEditor ? 0 : Upscaling;
	Settings.Occlusion = !GIsEditor && AmbientOcclusion;
	const UBOOL Changed = !(Settings == GetContext()->GetSceneSettings());
	if (GetContext()->SetSceneSettings(Settings))
	{
		if (Changed && Upscaling == 2 && GetContext()->IsValid() && !GetContext()->HasTemporalUpscaling())
			GLog->Logf(TEXT("FSR 3 does not run on this device, FSR 1 takes its place"));
		return 1;
	}
	GLog->Logf(TEXT("Vulkan display settings failed: %s"), appFromAnsi(GetContext()->GetError()));
	return 0;
}

// A scene with fewer pixels than the window would otherwise show textures as if it was further away.
FLOAT UVulkanRenderDevice::GetSceneMipBias()
{
	const FLOAT Bias = log2f(Clamp<INT>(RenderScale, 50, 100) / 100.f);
	return Upscaling == 2 && GetContext()->HasTemporalUpscaling() ? Bias - 0.5f : Bias;
}

// Textures already uploaded keep their sampler and size, so a change of those needs new ones.
void UVulkanRenderDevice::ApplyTextureSettings()
{
	GetContext()->SetTextureFilter(Min<INT>(TextureFilter, 2), Min<INT>(InterfaceFilter, 2));
	GetContext()->SetAnisotropy(Clamp<INT>(LevelOfAnisotropy, 1, 16));
	GetContext()->SetDefaultTextureLodBias(DefaultTexMipBias + GetSceneMipBias());
	RenderInterface.TextureSettingsChanged();
}

FVulkanContext* UVulkanRenderDevice::GetContext()
{
	if (!VulkanContext)
		VulkanContext = appPointerIndex(NEW FVulkanContext);
	return (FVulkanContext*)appPointerFromIndex(VulkanContext);
}

UBOOL UVulkanRenderDevice::Init()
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

UBOOL UVulkanRenderDevice::SetRes(UViewport* Viewport, INT NewX, INT NewY, UBOOL Fullscreen, INT, UBOOL bSaveSize)
{
	guard(UVulkanRenderDevice::SetRes);
	if (!Viewport)
		return 0;
	if (!SDLSetVideoMode(Viewport, NewX, NewY, Fullscreen, SDL_WINDOW_VULKAN))
		return 0;

	FVulkanContext* Context = GetContext();
	if (!Context->IsValid() && !Context->Initialize((SDL_Window*)Viewport->GetWindow()))
	{
		GLog->Logf(TEXT("Vulkan initialization failed: %s"), appFromAnsi(Context->GetError()));
		return 0;
	}
	// The settings page reads the class defaults, as GET does.
	MaxUpscaling = Context->HasTemporalUpscaling() ? 2 : 1;
	((UVulkanRenderDevice*)GetClass()->GetDefaultObject())->MaxUpscaling = MaxUpscaling;
	if (Context->IsValid() && !ApplySceneSettings())
		return 0;
	ApplyTextureSettings();
	if (Context->IsValid() && !Context->Resize(NewX, NewY))
	{
		GLog->Logf(TEXT("Vulkan resize failed: %s"), appFromAnsi(Context->GetError()));
		return 0;
	}
	GLog->Logf(TEXT("Vulkan renderer initialized: %s, %ix%i"), appFromAnsi(Context->GetDeviceName()), Context->GetWidth(), Context->GetHeight());
	return Viewport->ResizeViewport(BLIT_Direct3D | (Fullscreen ? BLIT_Fullscreen : 0), NewX, NewY, bSaveSize);
	unguard;
}

FRenderInterface* UVulkanRenderDevice::Lock(UViewport* Viewport, BYTE* HitData, INT* HitSize)
{
	RenderInterface.Locked(Viewport, HitData, HitSize);
	return &RenderInterface;
}

void UVulkanRenderDevice::Unlock(FRenderInterface*)
{
	RenderInterface.Unlocked();
}

void UVulkanRenderDevice::Present(UViewport* Viewport)
{
	if (!Viewport || !VulkanContext)
		return;
	const FVulkanFrame& Frame = RenderInterface.GetFrame();
	FString CaptureFile;
	INT CaptureFrame = 60;
	Parse(appCmdLine(), TEXT("CAPTUREFRAME="), CaptureFrame);
	const bool Capture = Parse(appCmdLine(), TEXT("CAPTURE="), CaptureFile) && GetContext()->GetFrameCount() == CaptureFrame;
	if (Capture)
		GetContext()->RequestReadback();
	if (!GetContext()->Render(Frame))
	{
		RenderTrace::EndFrame();
		GLog->Logf(TEXT("Vulkan present failed: %s"), appFromAnsi(GetContext()->GetError()));
		return;
	}
	RenderTrace::EndFrame();
	if (Capture)
	{
		std::vector<uint8_t> Pixels;
		if (GetContext()->ReadPixels(Pixels))
		{
			if (!VulkanSaveBMP(*CaptureFile, GetContext()->GetWidth(), GetContext()->GetHeight(), Pixels.data()))
				GLog->Logf(TEXT("Vulkan screenshot failed: %s"), appFromAnsi(SDL_GetError()));
			else
				GLog->Logf(TEXT("Vulkan screenshot saved: %s"), *CaptureFile);
		}
		INT CaptureWait = 0;
		if (Parse(appCmdLine(), TEXT("CAPTUREWAIT="), CaptureWait) && CaptureWait > 0)
			SDL_Delay(CaptureWait);
	}
}

void UVulkanRenderDevice::ReadPixels(UViewport* Viewport, FColor* Pixels)
{
	guard(UVulkanRenderDevice::ReadPixels);
	if (!Viewport || !Pixels)
		return;
	// The picture can only be read if it was asked for before, so it is drawn once more.
	std::vector<uint8_t> Data;
	GetContext()->RequestReadback();
	if (!GetContext()->Render(RenderInterface.GetFrame()) || !GetContext()->ReadPixels(Data))
	{
		GLog->Logf(TEXT("Vulkan readback failed: %s"), appFromAnsi(GetContext()->GetError()));
		return;
	}
	CopyViewportPixels(Viewport, Data.data(), GetContext()->GetWidth(), GetContext()->GetHeight(), Pixels);
	unguard;
}

void UVulkanRenderDevice::Flush(UViewport*)
{
	++NumFlushes;
	RenderInterface.FlushResources();
	// Nothing else draws the shadows again while the game is paused.
	for (TObjectIterator<UShadowBitmapMaterial> It; It; ++It)
		It->Dirty = 1;
}

void UVulkanRenderDevice::Exit(UViewport*)
{
	GLog->Logf(TEXT("Vulkan renderer shutdown: SDL video=%u"), (unsigned)SDL_WasInit(SDL_INIT_VIDEO));
	RenderInterface.DiscardFrame();
	RenderInterface.FlushResources();
	if (VulkanContext)
		GetContext()->Shutdown();
	RenderTrace::Shutdown();
}

void UVulkanRenderDevice::Destroy()
{
	Exit(NULL);
	if (VulkanContext)
	{
		delete GetContext();
		appPointerClear(VulkanContext);
		VulkanContext = 0;
	}
	Super::Destroy();
}
