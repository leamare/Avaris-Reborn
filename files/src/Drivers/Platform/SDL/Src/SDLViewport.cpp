// The window of a viewport, its modes and the renderer in it.
#include "SDLDrv.h"
#include "RendererList.h"
#include "SDLStartupScreens.h"
#include "SDLVideoMode.h"

struct FRendererChoice
{
	const TCHAR*	Module;
	const TCHAR*	Class;
	const char*		Library;	// Of the system, without which the module does not load.
};

static const FRendererChoice Renderers[] =
{
#define RENDERER( Module, Class, Library, Title ) { TEXT(Module), TEXT(Class), Library },
	FOR_EACH_RENDERER( RENDERER )
#undef RENDERER
};

static bool IsRendererInstalled(const FRendererChoice& Renderer)
{
	guard(IsRendererInstalled);
	if (GFileManager->FileSize(*(FString(appBaseDir()) + Renderer.Module + DLLEXT)) <= 0)
		return false;
	SDL_SharedObject* Library = SDL_LoadObject(Renderer.Library);
	if (Library)
		SDL_UnloadObject(Library);
	return Library != nullptr;
	unguard;
}

// The configuration may already name another renderer for the next start.
static FString ActiveRenderer(UEngine* Engine)
{
	return Engine->GRenDev->GetClass()->GetPathName();
}

static void ChooseRenderer(const TCHAR* Class)
{
	GConfig->SetString(TEXT("Engine.Engine"), TEXT("RenderDevice"), Class);
	GConfig->Flush(0);
}

static void AddWord(FString& List, const FString& Word)
{
	List = List.Len() ? List + TEXT(" ") + Word : Word;
}

USDLViewport::USDLViewport()
{
	guard(USDLViewport::USDLViewport);
	ColorBytes = 4;
	FullscreenOnly = 0;
	unguard;
}

void USDLViewport::Destroy()
{
	guard(USDLViewport::Destroy);
	CloseWindow();
	Super::Destroy();
	unguard;
}

void USDLViewport::ShutdownAfterError()
{
	CloseWindow();
	Super::ShutdownAfterError();
}

/*-----------------------------------------------------------------------------
	Window.
-----------------------------------------------------------------------------*/

void USDLViewport::OpenWindow(DWORD, UBOOL, INT NewX, INT NewY, INT, INT)
{
	guard(USDLViewport::OpenWindow);
	USDLClient* Client = GetOuterUSDLClient();
	ColorBytes = 4;
	if (Client->Viewports(0) != this)
	{
		// The player, or the view of the editor, gets a part of the window that is there.
		Host = static_cast<USDLViewport*>(Client->Viewports(0));
		Window = Host->Window;
		RenDev = Host->RenDev;
		return;
	}
	check(Actor);
	if (NewX != INDEX_NONE)
		NewX = Align(NewX, 2);

	if (Client->StartupScreens)
		Client->StartupScreens->Finish();
	const FString Renderer = ActiveRenderer(Client->Engine);
	const UBOOL Windowed = GIsEditor || ParseParam(appCmdLine(), TEXT("windowed"));
	if (!RenDev && Windowed)
		TryRenderDevice(*Renderer, NewX, NewY, 0);
	if (!RenDev)
		TryRenderDevice(*Renderer, NewX, NewY, !GIsEditor && Client->StartupFullscreen);
	if (!RenDev && !GIsEditor)
	{
		// The menu that chose this renderer is out of reach without it, so the next start takes another.
		// The one after it in the list, so that each gets its turn when several fail.
		INT First = 0;
		for (INT Index = 0; Index < ARRAY_COUNT(Renderers); ++Index)
			if (Renderer == Renderers[Index].Class)
				First = Index + 1;
		for (INT Offset = 0; Offset < ARRAY_COUNT(Renderers); ++Offset)
		{
			const FRendererChoice& Other = Renderers[(First + Offset) % ARRAY_COUNT(Renderers)];
			if (Renderer == Other.Class || !IsRendererInstalled(Other))
				continue;
			ChooseRenderer(Other.Class);
			appErrorf(TEXT("%s does not work on this system. Start the game again to use %s."), *Renderer, Other.Class);
		}
	}
	check(RenDev);
	RenDev->UpdateGamma(this);
	UpdateWindowFrame();

	delete Client->StartupScreens;
	Client->StartupScreens = nullptr;
	unguard;
}

void USDLViewport::CloseWindow()
{
	guard(USDLViewport::CloseWindow);
	if (Host)
	{
		Host = nullptr;
		Window = nullptr;
		RenDev = nullptr;
		return;
	}
	if (RenDev)
		RenDev->Exit(this);
	if (Window)
		SDL_DestroyWindow(Window);
	Window = nullptr;
	MouseStateKnown = false;
	unguard;
}

void USDLViewport::UpdateWindowFrame()
{
	guard(USDLViewport::UpdateWindowFrame);
	if (!Window || !Actor || Host)
		return;
	if (!GIsEditor)
		SetMouseCapture(!bShowWindowsMouse, 0, 1);
	SDL_ShowWindow(Window);
	unguard;
}

void* USDLViewport::GetNativeWindow()
{
	guard(USDLViewport::GetNativeWindow);
#ifdef _WIN32
	return Window ? SDL_GetPointerProperty(SDL_GetWindowProperties(Window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr) : nullptr;
#else
	return Window;
#endif
	unguard;
}

// For renderers that do not create the window themselves, that is Direct3D.
UBOOL USDLViewport::EnsurePlatformWindow(INT NewX, INT NewY)
{
	guard(USDLViewport::EnsurePlatformWindow);
	if (!Window)
		Window = SDLCreateGameWindow(Max(NewX, 1), Max(NewY, 1), 0);
	if (!Window)
		return 0;
	if (!(SDL_GetWindowFlags(Window) & SDL_WINDOW_FULLSCREEN) && !SDLSetWindowPixels(Window, NewX, NewY))
	{
		debugf(NAME_Warning, TEXT("SDL window resize failed: %s"), appFromAnsi(SDL_GetError()));
		return 0;
	}
	SDL_SyncWindow(Window);
	return 1;
	unguard;
}

void USDLViewport::Repaint(UBOOL Blit, FLOAT DeltaSeconds)
{
	guard(USDLViewport::Repaint);
	GetOuterUSDLClient()->Engine->Draw(this, DeltaSeconds, Blit);
	unguard;
}

/*-----------------------------------------------------------------------------
	Modes.
-----------------------------------------------------------------------------*/

// Starts a renderer in this viewport. RenDev is null afterwards if that failed.
void USDLViewport::TryRenderDevice(const TCHAR* ClassName, INT NewX, INT NewY, UBOOL Fullscreen)
{
	guard(USDLViewport::TryRenderDevice);
	USDLClient* Client = GetOuterUSDLClient();
	URenderDevice* Shared = Client->Engine->GRenDev;

	// Fullscreen has no use for an empty size, a window of the split screen may ask for one.
	const auto Missing = [Fullscreen](INT Size) { return Size == INDEX_NONE || (Fullscreen && Size <= 0); };
	if (Missing(NewX) || Missing(NewY))
	{
		if (Fullscreen || NewX == INDEX_NONE)
			NewX = Fullscreen ? Client->FullscreenViewportX : Client->WindowedViewportX;
		if (Fullscreen || NewY == INDEX_NONE)
			NewY = Fullscreen ? Client->FullscreenViewportY : Client->WindowedViewportY;
		if (Fullscreen && (NewX <= 0 || NewY <= 0))
			SDLGetDesktopPixels(NewX, NewY);
	}

	// The engine's own renderer outlives the viewports.
	const auto Discard = [&]
	{
		if (RenDev && RenDev != Shared)
			delete RenDev;
		RenDev = nullptr;
	};
	if (RenDev && RenDev != Shared)
	{
		RenDev->Exit(this);
		Discard();
	}
	UClass* RenderClass = UObject::StaticLoadClass(URenderDevice::StaticClass(), NULL, ClassName, NULL, 0, NULL);
	if (!RenderClass)
		return;
	if (RenderClass == Shared->GetClass())
		RenDev = Shared;
	else
	{
		RenDev = ConstructObject<URenderDevice>(RenderClass, this);
		RenDev->Init();
	}
	if (!RenDev->SetRes(this, NewX, NewY, Fullscreen, ColorBytes))
	{
		debugf(NAME_Warning, TEXT("%s cannot show %ix%i"), ClassName, NewX, NewY);
		Discard();
		return;
	}
	if (GIsRunning)
		Actor->GetLevel()->DetailChange((EDetailMode)RenDev->GetDetailMode());
	unguard;
}

void USDLViewport::EndFullscreen()
{
	guard(USDLViewport::EndFullscreen);
	const USDLClient* Client = GetOuterUSDLClient();
	if (RenDev)
		RenDev->SetRes(this, Client->WindowedViewportX, Client->WindowedViewportY, 0);
	UpdateWindowFrame();
	unguard;
}

void USDLViewport::ToggleFullscreen()
{
	guard(USDLViewport::ToggleFullscreen);
	if (IsFullscreen())
	{
		EndFullscreen();
		SetMouseCapture(1, 1, 0);
	}
	else
	{
		const FString Renderer = ActiveRenderer(GetOuterUSDLClient()->Engine);
		TryRenderDevice(*Renderer, INDEX_NONE, INDEX_NONE, 1);
		if (!RenDev)
			TryRenderDevice(*Renderer, INDEX_NONE, INDEX_NONE, 0);
	}
	unguard;
}

// The renderer tells the viewport the size it has got.
UBOOL USDLViewport::ResizeViewport(DWORD NewBlitFlags, INT NewX, INT NewY, UBOOL SaveSize)
{
	guard(USDLViewport::ResizeViewport);
	USDLClient* Client = GetOuterUSDLClient();
	const bool Fullscreen = (NewBlitFlags & BLIT_Fullscreen) != 0;
	INT& SavedX = Fullscreen ? Client->FullscreenViewportX : Client->WindowedViewportX;
	INT& SavedY = Fullscreen ? Client->FullscreenViewportY : Client->WindowedViewportY;

	SizeX = Align(NewX == INDEX_NONE ? SavedX : NewX, 2);
	SizeY = NewY == INDEX_NONE ? SavedY : NewY;
	check(SizeX >= 0 && SizeY >= 0);
	BlitFlags = NewBlitFlags & ~BLIT_ParameterFlags;
	bWindowsMouseAvailable = !Fullscreen;
	ScreenPointer = NULL;
	ColorBytes = 4;
	if (!Window)
	{
		debugf(NAME_Warning, TEXT("No SDL window is available for the viewport"));
		return 0;
	}
	if (!GIsEditor)
		SDL_HideCursor();	// The game draws its own.

	// The sound stays with the viewport that had it.
	UAudioSubsystem* Audio = GIsEditor || (GetFlags() & RF_Destroyed) ? NULL : Client->Engine->Audio;
	UViewport* Listener = Audio ? Audio->GetViewport() : NULL;
	Client->MakeCurrent(this);
	if (Listener && Listener != Audio->GetViewport())
		Audio->SetViewport(Listener);

	if (RenDev && !GIsEditor && SaveSize)
	{
		if (SizeX && SizeY)
		{
			SavedX = SizeX;
			SavedY = SizeY;
		}
		Client->SaveConfig();
	}
	if (Client->GetSplitScreenMgr() && Client->GetSplitScreenMgr()->NumActiveSplitViews())
		Client->GetSplitScreenMgr()->UpdateSizes();
	return 1;
	unguard;
}

/*-----------------------------------------------------------------------------
	Commands. The settings pages and the console use them.
-----------------------------------------------------------------------------*/

UBOOL USDLViewport::Exec(const TCHAR* Command, FOutputDevice& Ar)
{
	guard(USDLViewport::Exec);
	// Pages that are a movie send this when they open and when they close.
	const TCHAR* Rest = Command;
	if (ParseCommand(&Rest, TEXT("TOGGLERENDERLEVEL")))
	{
		extern ENGINE_API UBOOL GRenderLevel;
		GRenderLevel = !GRenderLevel;
		return 1;
	}
	return UViewport::Exec(Command, Ar) || (Host ? Host : this)->ExecWindow(Command, Ar);
	unguard;
}

bool USDLViewport::ExecWindow(const TCHAR* Command, FOutputDevice& Ar)
{
	guard(USDLViewport::ExecWindow);
	if (ExecDisplay(Command, Ar) || ExecRenderer(Command, Ar))
		return true;
	if (ParseCommand(&Command, TEXT("SAVEDISPLAY")))
	{
		// Keeps what changed in the client, the render device, the sound and the console and applies the level of detail.
		USDLClient* Client = GetOuterUSDLClient();
		Client->StartupFullscreen = IsFullscreen();
		Client->SaveConfig();
		RenDev->SaveConfig();
		if (Client->Engine->Audio)
			Client->Engine->Audio->SaveConfig();
		if (Console)
			Console->SaveConfig();
		if (Client->GetSplitScreenMgr())
			Client->GetSplitScreenMgr()->UpdateDetailLevels();
		return true;
	}
	if (ParseCommand(&Command, TEXT("OPENLINK")))
	{
		// Only pages, as the system would also start programs.
		if (appStrnicmp(Command, TEXT("http://"), 7) && appStrnicmp(Command, TEXT("https://"), 8))
			return true;
		if (SDL_OpenURL(appToAnsi(Command)))
			Ar.Log(TEXT("1"));
		else
			debugf(TEXT("Cannot open %s: %s"), Command, appFromAnsi(SDL_GetError()));
		return true;
	}
	if (ParseCommand(&Command, TEXT("SETMOUSE")))
	{
		TCHAR* Rest = nullptr;
		const INT X = appStrtoi(Command, &Rest, 10);
		SDLWarpMousePixels(Window, X, appAtoi(Rest));
		return true;
	}
	return false;
	unguard;
}

bool USDLViewport::ExecDisplay(const TCHAR* Command, FOutputDevice& Ar)
{
	guard(USDLViewport::ExecDisplay);
	if (ParseCommand(&Command, TEXT("SETRES")))
		SetResolution(Command);
	else if (ParseCommand(&Command, TEXT("TOGGLEFULLSCREEN")))
		ToggleFullscreen();
	else if (ParseCommand(&Command, TEXT("ENDFULLSCREEN")))
	{
		if (IsFullscreen())
			EndFullscreen();
	}
	else if (ParseCommand(&Command, TEXT("GETCURRENTRES")))
	{
		INT Width, Height;
		GetOuterUSDLClient()->GetInitScreenSize(Width, Height);
		Ar.Logf(TEXT("%ix%i"), Width, Height);
	}
	else if (ParseCommand(&Command, TEXT("GETCURRENTCOLORDEPTH")) || ParseCommand(&Command, TEXT("GETCOLORDEPTHS")))
		Ar.Log(TEXT("32"));
	else if (ParseCommand(&Command, TEXT("SUPPORTEDRESOLUTION")))
	{
		INT Width = 0, Height = 0, Bits = 0;
		Parse(Command, TEXT("WIDTH="), Width);
		Parse(Command, TEXT("HEIGHT="), Height);
		Parse(Command, TEXT("BITDEPTH="), Bits);
		Ar.Log(Width > 0 && Height > 0 && Bits == 32 ? TEXT("1") : TEXT("0"));
	}
	else if (ParseCommand(&Command, TEXT("GETRESOLUTIONS")))
	{
		// What the display offers for fullscreen, largest first.
		INT Count = 0;
		SDL_DisplayMode** Modes = SDL_GetFullscreenDisplayModes(SDL_GetDisplayForWindow(Window), &Count);
		TArray<FString> Sizes;
		FString List;
		for (INT Index = 0; Index < Count; ++Index)
		{
			const INT Width = SDLModePixels(Modes[Index], Modes[Index]->w), Height = SDLModePixels(Modes[Index], Modes[Index]->h);
			const FString Size = FString::Printf(TEXT("%ix%i"), Width, Height);
			if (Width < 640 || Height < 480 || Sizes.FindItemIndex(Size) != INDEX_NONE)
				continue;
			new(Sizes) FString(Size);
			AddWord(List, Size);
		}
		SDL_free(Modes);
		Ar.Log(*List);
	}
	else if (ParseCommand(&Command, TEXT("GETREFRESHRATE")))
	{
		const SDL_DisplayMode* Mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(Window));
		Ar.Logf(TEXT("%i"), Mode ? appRound(Mode->refresh_rate) : 0);
	}
	else
		return false;
	return true;
	unguard;
}

bool USDLViewport::ExecRenderer(const TCHAR* Command, FOutputDevice& Ar)
{
	guard(USDLViewport::ExecRenderer);
	if (ParseCommand(&Command, TEXT("GETRENDERERS")))
	{
		// Those that can be chosen here.
		FString List;
		for (const FRendererChoice& Renderer : Renderers)
			if (IsRendererInstalled(Renderer))
				AddWord(List, Renderer.Class);
		Ar.Log(*List);
	}
	else if (ParseCommand(&Command, TEXT("GETRENDERER")))
	{
		// The running one, or with NEXT that of the next start.
		FString Renderer = ActiveRenderer(GetOuterUSDLClient()->Engine);
		if (ParseCommand(&Command, TEXT("NEXT")))
			GConfig->GetString(TEXT("Engine.Engine"), TEXT("RenderDevice"), Renderer);
		Ar.Log(*Renderer);
	}
	else if (ParseCommand(&Command, TEXT("SETRENDERER")))
	{
		// Takes effect at the next start.
		FString Class;
		ParseToken(Command, Class, 0);
		for (const FRendererChoice& Renderer : Renderers)
			if (Class == Renderer.Class && IsRendererInstalled(Renderer))
				ChooseRenderer(Renderer.Class);
	}
	else if (ParseCommand(&Command, TEXT("GETCURRENTRENDERDEVICE")))
		Ar.Log(RenDev->GetClass()->GetPathName());
	else
		return false;
	return true;
	unguard;
}

// WIDTHxHEIGHT[xBITS][f|w]: f for fullscreen, w for a window, else as it is now.
void USDLViewport::SetResolution(const TCHAR* Size)
{
	guard(USDLViewport::SetResolution);
	INT Numbers[3] = {};
	for (INT& Number : Numbers)
	{
		TCHAR* End = nullptr;
		Number = appStrtoi(Size, &End, 10);
		Size = End;
		while (*Size == ' ')
			++Size;
		if (appToUpper(*Size) != 'X')
			break;
		++Size;
	}
	if (Numbers[0] <= 0 || Numbers[1] <= 0)
		return;
	const UBOOL Windowed = appStrchr(Size, 'w') || appStrchr(Size, 'W');
	const UBOOL Fullscreen = !Windowed && (appStrchr(Size, 'f') || appStrchr(Size, 'F') || IsFullscreen());
	const INT NewColorBytes = Numbers[2] > 16 ? 4 : Numbers[2] / 8;
	if (!RenDev->SetRes(this, Numbers[0], Numbers[1], Fullscreen, NewColorBytes))
		EndFullscreen();
	unguard;
}
