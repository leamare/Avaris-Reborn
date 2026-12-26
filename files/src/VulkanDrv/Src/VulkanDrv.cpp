#include "VulkanDrv.h"
#include "RenderTrace.h"
#include "SDLVideoMode.h"

IMPLEMENT_PACKAGE(VulkanDrv);
IMPLEMENT_CLASS(UVulkanRenderDevice);

FVulkanRenderInterface::FVulkanRenderInterface(UVulkanRenderDevice* InDevice)
	: FVulkanRenderInterface(InDevice ? FFrameDevice{InDevice, [](URenderDevice* Device) -> FFrameContext* { return ((UVulkanRenderDevice*)Device)->GetContext(); },
		&InDevice->DefaultTexMipBias, &InDevice->DetailTexMipBias} : FFrameDevice())
{
}

void UVulkanRenderDevice::StaticConstructor()
{
	new(GetClass(),TEXT("Context"),RF_Public)UIntProperty(CPP_PROPERTY(VulkanContext),TEXT("Native"),CPF_Native|CPF_Transient);
	new(GetClass(),TEXT("AntiAliasing"),RF_Public)UByteProperty(CPP_PROPERTY(AntiAliasing),TEXT("Display"),CPF_Config);
	new(GetClass(),TEXT("DefaultTexMipBias"),RF_Public)UFloatProperty(CPP_PROPERTY(DefaultTexMipBias),TEXT("Options"),CPF_Config);
	new(GetClass(),TEXT("DetailTexMipBias"),RF_Public)UFloatProperty(CPP_PROPERTY(DetailTexMipBias),TEXT("Options"),CPF_Config);
}

FVulkanContext* UVulkanRenderDevice::GetContext()
{
	if (!VulkanContext)
		VulkanContext = appPointerIndex(NEW FVulkanContext);
	return (FVulkanContext*)appPointerFromIndex(VulkanContext);
}

UBOOL UVulkanRenderDevice::SetAntiAliasing(INT NewMode)
{
	AntiAliasing = Clamp<INT>(NewMode, 0, 2);
	if (!GetContext()->SetAntiAliasingMode(AntiAliasing))
		return 0;
	SaveConfig();
	return 1;
}

UBOOL UVulkanRenderDevice::Init()
{
	UseStencil = 1;
	RenderCaps.MaxSimultaneousTerrainLayers = 4;
	RenderCaps.PixelShaderVersion = 1;
	RenderCaps.HardwareTL = 1;
	if (!UNullRenderDevice::Init())
		return 0;
	GetContext()->SetDefaultTextureLodBias(DefaultTexMipBias);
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
	if (Context->IsValid() && !Context->SetAntiAliasingMode(AntiAliasing))
	{
		GLog->Logf(TEXT("Vulkan anti-aliasing initialization failed: %s"), appFromAnsi(Context->GetError()));
		return 0;
	}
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
	std::vector<uint8_t> Data;
	if (!GetContext()->ReadPixels(Data))
	{
		GLog->Logf(TEXT("Vulkan readback failed: %s"), appFromAnsi(GetContext()->GetError()));
		return;
	}
	for (INT Index = 0; Index < GetContext()->GetWidth() * GetContext()->GetHeight(); ++Index)
		Pixels[Index] = *(FColor*)&Data[Index * 4];
	unguard;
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
