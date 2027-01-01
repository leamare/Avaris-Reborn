#pragma once

#include "SDLDrv.h"

#include <SDL3/SDL.h>

// On a scaled Wayland desktop SDL counts window sizes, modes and mouse positions in desktop units.
// The engine counts pixels, so that it renders at the full resolution of the display.
inline FLOAT SDLPixelDensity(SDL_Window* Window)
{
	const FLOAT Density = Window ? SDL_GetWindowPixelDensity(Window) : 0.f;
	return Density > 0.f ? Density : 1.f;
}

inline INT SDLModePixels(const SDL_DisplayMode* Mode, INT Size)
{
	return appRound(Size * (Mode->pixel_density > 0.f ? Mode->pixel_density : 1.f));
}

// Size of the primary display. Leaves the values alone if it is not known.
inline void SDLGetDesktopPixels(INT& Width, INT& Height)
{
	if (const SDL_DisplayMode* Mode = SDL_GetCurrentDisplayMode(SDL_GetPrimaryDisplay()))
	{
		Width = SDLModePixels(Mode, Mode->w);
		Height = SDLModePixels(Mode, Mode->h);
	}
}

inline bool SDLSetWindowPixels(SDL_Window* Window, INT Width, INT Height)
{
	const FLOAT Density = SDLPixelDensity(Window);
	return SDL_SetWindowSize(Window, Max(appRound(Width / Density), 1), Max(appRound(Height / Density), 1));
}

// Position of the mouse in the window that has it, in pixels.
inline void SDLGetMousePixels(SDL_Window* Window, FLOAT& X, FLOAT& Y)
{
	SDL_GetMouseState(&X, &Y);
	X *= SDLPixelDensity(Window);
	Y *= SDLPixelDensity(Window);
}

inline void SDLWarpMousePixels(SDL_Window* Window, FLOAT X, FLOAT Y)
{
	SDL_WarpMouseInWindow(Window, X / SDLPixelDensity(Window), Y / SDLPixelDensity(Window));
}

// The mode of the display with this size in pixels whose refresh rate is closest to that of the desktop.
inline bool SDLFindDisplayMode(SDL_DisplayID Display, INT Width, INT Height, FLOAT RefreshRate, SDL_DisplayMode& Result)
{
	INT Count = 0;
	SDL_DisplayMode** Modes = SDL_GetFullscreenDisplayModes(Display, &Count);
	bool Found = false;
	for (INT Index = 0; Index < Count; Index++)
	{
		const SDL_DisplayMode* Mode = Modes[Index];
		if (SDLModePixels(Mode, Mode->w) != Width || SDLModePixels(Mode, Mode->h) != Height ||
			(Found && Abs(Mode->refresh_rate - RefreshRate) >= Abs(Result.refresh_rate - RefreshRate)))
			continue;
		Result = *Mode;
		Found = true;
	}
	SDL_free(Modes);
	return Found;
}

// Creates a window of the game with its name and icon.
inline SDL_Window* SDLCreateGameWindow(INT Width, INT Height, SDL_WindowFlags Flags)
{
	SDL_Window* Window = SDL_CreateWindow(AVARIS_WINDOW_TITLE, Width, Height, Flags | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
	if (Window && !(Flags & SDL_WINDOW_FULLSCREEN) && SDLPixelDensity(Window) != 1.f)
		SDLSetWindowPixels(Window, Width, Height);
	if (SDL_Surface* Icon = Window ? SDL_LoadPNG("../Help/Avaris.png") : nullptr)
	{
		SDL_SetWindowIcon(Window, Icon);
		SDL_DestroySurface(Icon);
	}
	return Window;
}

// Creates or adjusts the viewport's window for a renderer, whose API is given as an SDL window
// flag. NewX and NewY receive the size in pixels. Shared by the Vulkan and OpenGL ES devices.
inline UBOOL SDLSetVideoMode(UViewport* Viewport, INT& NewX, INT& NewY, UBOOL Fullscreen, SDL_WindowFlags ApiFlag)
{
	USDLViewport* SDLViewport = (USDLViewport*)Viewport;
	if (Fullscreen && (NewX <= 0 || NewY <= 0))
		SDLGetDesktopPixels(NewX, NewY);
	if (NewX <= 0 || NewY <= 0)
	{
		NewX = 1280;
		NewY = 720;
	}
	SDL_Window* Window = (SDL_Window*)Viewport->GetWindow();
	if (!Window)
	{
		Window = SDLCreateGameWindow(NewX, NewY, ApiFlag);
		if (!Window)
		{
			GLog->Logf(TEXT("SDL_CreateWindow failed: %s"), appFromAnsi(SDL_GetError()));
			return 0;
		}
		SDLViewport->Window = Window;
	}
	INT WindowX = 0, WindowY = 0;
	if (GIsEditor && SDL_GetWindowSizeInPixels(Window, &WindowX, &WindowY) && WindowX == NewX && WindowY == NewY)
		return 1;		// The user has made it so large, or has maximized it.
	const bool Wayland = SDL_strcmp(SDL_GetCurrentVideoDriver(), "wayland") == 0;
	SDL_DisplayID Display = SDL_GetDisplayForWindow(Window);
	if (!Display)
		Display = SDL_GetPrimaryDisplay();
	bool ModeSelected = true;
	if (Fullscreen)
	{
		// SDL only takes modes from its list. On Wayland the compositor scales them to the display.
		const SDL_DisplayMode* Desktop = SDL_GetDesktopDisplayMode(Display);
		SDL_DisplayMode Mode;
		const bool Other = Desktop && (SDLModePixels(Desktop, Desktop->w) != NewX || SDLModePixels(Desktop, Desktop->h) != NewY) &&
			SDLFindDisplayMode(Display, NewX, NewY, Desktop->refresh_rate, Mode);
		ModeSelected = SDL_SetWindowFullscreenMode(Window, Other ? &Mode : nullptr);
	}
	if (Fullscreen && Wayland)
	{
		if (!ModeSelected || !SDL_SetWindowFullscreen(Window, true) || !SDL_SyncWindow(Window) ||
			!(SDL_GetWindowFlags(Window) & SDL_WINDOW_FULLSCREEN))
		{
			GLog->Logf(TEXT("SDL Wayland fullscreen failed: %s"), appFromAnsi(SDL_GetError()));
			return 0;
		}
		SDL_GetWindowSizeInPixels(Window, &NewX, &NewY);
	}
	else if (Fullscreen)
	{
		SDL_Rect Bounds = {0, 0, NewX, NewY};
		SDL_GetDisplayBounds(Display, &Bounds);
		const bool Requested = ModeSelected && SDL_SetWindowFullscreen(Window, true);
		SDL_SyncWindow(Window);
		SDL_PumpEvents();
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
		if (!SDLSetWindowPixels(Window, NewX, NewY) ||
			(!Wayland && !SDL_SetWindowPosition(Window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED)))
		{
			GLog->Logf(TEXT("SDL window resize failed: %s"), appFromAnsi(SDL_GetError()));
			return 0;
		}
		SDL_SyncWindow(Window);
		SDL_GetWindowSizeInPixels(Window, &NewX, &NewY);
	}
	return NewX > 0 && NewY > 0;
}
