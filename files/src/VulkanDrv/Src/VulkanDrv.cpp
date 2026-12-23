#include "VulkanDrv.h"
#include "RenderTrace.h"
#include "SDLDrv.h"

IMPLEMENT_PACKAGE(VulkanDrv);
IMPLEMENT_CLASS(UVulkanRenderDevice);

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
	FString Mode;
	if (Parse(appCmdLine(), TEXT("AA="), Mode))
	{
		Mode = Mode.Caps();
		if (Mode == TEXT("OFF") || Mode == TEXT("0"))
			return SetAntiAliasing(0);
		if (Mode == TEXT("FXAA") || Mode == TEXT("1"))
			return SetAntiAliasing(1);
		if (Mode == TEXT("SSAA2X") || Mode == TEXT("SSAA") || Mode == TEXT("2"))
			return SetAntiAliasing(2);
		GLog->Logf(TEXT("Unknown anti-aliasing mode: %s"), *Mode);
		return 0;
	}
	return 1;
}

UBOOL UVulkanRenderDevice::SetRes(UViewport* Viewport, INT NewX, INT NewY, UBOOL Fullscreen, INT, UBOOL bSaveSize)
{
	guard(UVulkanRenderDevice::SetRes);
	if (!Viewport)
		return 0;
	USDLViewport* SDLViewport = (USDLViewport*)Viewport;
	if (Fullscreen && (NewX <= 0 || NewY <= 0))
	{
		const SDL_DisplayMode* Mode = SDL_GetCurrentDisplayMode(SDL_GetPrimaryDisplay());
		if (Mode)
		{
			NewX = Mode->w;
			NewY = Mode->h;
		}
	}
	if (NewX <= 0 || NewY <= 0)
	{
		NewX = 1280;
		NewY = 720;
	}
	SDL_Window* Window = (SDL_Window*)Viewport->GetWindow();
	if (!Window)
	{
		Window = SDL_CreateWindow("Avaris", NewX, NewY, SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE);
		if (!Window)
		{
			GLog->Logf(TEXT("SDL_CreateWindow failed: %s"), appFromAnsi(SDL_GetError()));
			return 0;
		}
		SDLViewport->Window = Window;
	}
	const bool Wayland = SDL_strcmp(SDL_GetCurrentVideoDriver(), "wayland") == 0;
	if (Fullscreen && Wayland)
	{
		if (!SDL_SetWindowFullscreenMode(Window, nullptr) || !SDL_SetWindowFullscreen(Window, true) ||
			!SDL_SyncWindow(Window) || !(SDL_GetWindowFlags(Window) & SDL_WINDOW_FULLSCREEN))
		{
			GLog->Logf(TEXT("SDL Wayland desktop fullscreen failed: %s"), appFromAnsi(SDL_GetError()));
			return 0;
		}
		SDL_GetWindowSizeInPixels(Window, &NewX, &NewY);
	}
	else if (Fullscreen)
	{
		SDL_DisplayID Display = SDL_GetDisplayForWindow(Window);
		if (!Display)
			Display = SDL_GetPrimaryDisplay();
		const SDL_DisplayMode* Desktop = SDL_GetDesktopDisplayMode(Display);
		SDL_Rect Bounds = {0, 0, NewX, NewY};
		SDL_GetDisplayBounds(Display, &Bounds);
		bool ModeSelected = true;
		if (Desktop)
		{
			SDL_DisplayMode Mode = *Desktop;
			Mode.w = NewX;
			Mode.h = NewY;
			Mode.refresh_rate = 0.f;
			Mode.refresh_rate_numerator = 0;
			Mode.refresh_rate_denominator = 0;
			Mode.internal = nullptr;
			ModeSelected = SDL_SetWindowFullscreenMode(Window, &Mode);
		}
		const bool Requested = ModeSelected && SDL_SetWindowFullscreen(Window, true);
		SDL_SyncWindow(Window);
		SDL_PumpEvents();
		INT WindowX = 0, WindowY = 0;
		SDL_GetWindowPosition(Window, &WindowX, &WindowY);
		if (!Requested || !(SDL_GetWindowFlags(Window) & SDL_WINDOW_FULLSCREEN) || WindowX != Bounds.x || WindowY != Bounds.y)
		{
			GLog->Logf(TEXT("SDL fullscreen was not honored; using a borderless desktop window"));
			if (!SDL_SetWindowFullscreen(Window, false) || !SDL_SetWindowBordered(Window, false) ||
				!SDL_SetWindowSize(Window, Bounds.w, Bounds.h) || !SDL_SetWindowPosition(Window, Bounds.x, Bounds.y))
			{
				GLog->Logf(TEXT("SDL borderless fullscreen failed: %s"), appFromAnsi(SDL_GetError()));
				return 0;
			}
			SDL_SyncWindow(Window);
		}
		SDL_GetWindowSizeInPixels(Window, &NewX, &NewY);
	}
	else
	{
		SDL_SetWindowFullscreen(Window, false);
		SDL_SetWindowBordered(Window, true);
		if (!SDL_SetWindowSize(Window, NewX, NewY) ||
			(!Wayland && !SDL_SetWindowPosition(Window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED)))
		{
			GLog->Logf(TEXT("SDL window resize failed: %s"), appFromAnsi(SDL_GetError()));
			return 0;
		}
		SDL_SyncWindow(Window);
		SDL_GetWindowSizeInPixels(Window, &NewX, &NewY);
	}
	if (NewX <= 0 || NewY <= 0)
		return 0;

	FVulkanContext* Context = GetContext();
	if (!Context->IsValid() && !Context->Initialize(Window))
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
