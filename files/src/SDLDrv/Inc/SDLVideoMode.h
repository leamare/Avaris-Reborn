#pragma once

#include "SDLDrv.h"

#include <SDL3/SDL.h>

// Creates or adjusts the viewport's window for a renderer, whose API is given as an SDL window
// flag. NewX and NewY receive the size in pixels. Shared by the Vulkan and OpenGL ES devices.
inline UBOOL SDLSetVideoMode(UViewport* Viewport, INT& NewX, INT& NewY, UBOOL Fullscreen, SDL_WindowFlags ApiFlag)
{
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
		Window = SDL_CreateWindow("Avaris", NewX, NewY, ApiFlag | SDL_WINDOW_RESIZABLE);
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
	return NewX > 0 && NewY > 0;
}
