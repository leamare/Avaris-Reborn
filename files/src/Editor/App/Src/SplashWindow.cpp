// The picture that is there while the editor starts: the logo and the name, on the colours of the launcher. It is drawn
// without the graphics card, which the engine is about to set up.
#include "SplashWindow.h"

#include <SDL3/SDL.h>

#include <algorithm>

#include "Logo.h"
#include "OutlineFont.h"

// Theme.cpp has the letters as well.
extern unsigned char MichromaTtf[];
extern unsigned int MichromaTtf_len;

struct FShade
{
	float Red, Green, Blue;
};

static FShade Mix(const FShade& From, const FShade& To, float Part)
{
	return { From.Red + (To.Red - From.Red) * Part, From.Green + (To.Green - From.Green) * Part, From.Blue + (To.Blue - From.Blue) * Part };
}

static void Blend(SDL_Surface* Picture, int X, int Y, const FShade& Color, float Cover)
{
	if (X < 0 || Y < 0 || X >= Picture->w || Y >= Picture->h)
		return;
	Uint8* const Pixel = (Uint8*)Picture->pixels + Y * Picture->pitch + X * 4;
	const float Parts[] = { Color.Blue, Color.Green, Color.Red };
	for (int Part = 0; Part < 3; ++Part)
		Pixel[Part] = (Uint8)(Pixel[Part] + (Parts[Part] * 255.f - Pixel[Part]) * Cover + 0.5f);
}

static void FillBackground(SDL_Surface* Picture)
{
	const FShade Dark = { 0.f, 0.08f, 0.07f }, Middle = { 0.01f, 0.23f, 0.2f }, Bright = { 0.02f, 0.38f, 0.33f };
	for (int Y = 0; Y < Picture->h; ++Y)
		for (int X = 0; X < Picture->w; ++X)
		{
			const float Across = (float)X / Picture->w, Down = (float)Y / Picture->h;
			Blend(Picture, X, Y, Mix(Mix(Dark, Middle, Across), Mix(Middle, Bright, Across), Down), 1.f);
		}
}

// Returns the width. Height is that of capitals, Line is where they stand.
static float PrintText(SDL_Surface* Picture, const FTrueTypeFont& Font, const char* Text, float Left, float Line, float Height, float Spacing, const FShade& Color)
{
	float Place = Left;
	for (; *Text; ++Text)
	{
		FOutline Outline;
		float Advance = 0.f;
		if (!Font.GetOutline(*Text, Outline, Advance))
			continue;
		if (Picture && !Outline.IsEmpty())
		{
			const int Corner = (int)Place - 2, Width = (int)(Advance * Height) + 6, Rows = (int)(Height * 1.5f) + 4, Top = (int)(Line - Height * 1.1f);
			Outline.Transform(Height, Height, Place - Corner, Line - Top);
			std::vector<uint8_t> Cover(Width * Rows);
			DrawOutline(Outline, Cover.data(), Width, Width, Rows);
			for (int Y = 0; Y < Rows; ++Y)
				for (int X = 0; X < Width; ++X)
					if (const uint8_t Part = Cover[Y * Width + X])
						Blend(Picture, Corner + X, Top + Y, Color, Part / 255.f);
		}
		Place += Advance * Height + Spacing;
	}
	return Place - Left - Spacing;
}

void FSplashWindow::Open()
{
	if (!SDL_InitSubSystem(SDL_INIT_VIDEO))
		return;
	const float Scale = (std::max)(SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay()), 1.f);
	const int Width = (int)(640 * Scale), Height = (int)(360 * Scale);
	Window = SDL_CreateWindow("Avaris Editor", Width, Height, SDL_WINDOW_BORDERLESS);
	SDL_Surface* const Shown = Window ? SDL_GetWindowSurface(Window) : nullptr;
	SDL_Surface* const Picture = Shown ? SDL_CreateSurface(Shown->w, Shown->h, SDL_PIXELFORMAT_XRGB8888) : nullptr;
	if (!Picture)
	{
		Close();
		return;
	}
	FillBackground(Picture);
	const float Unit = Picture->h / 360.f;
	if (SDL_Surface* const Logo = SDL_LoadPNG_IO(SDL_IOFromConstMem(LogoPng, LogoPng_len), true))
	{
		const int LogoHeight = (int)(225 * Unit), LogoWidth = LogoHeight * Logo->w / Logo->h;
		const SDL_Rect Place = { (Picture->w - LogoWidth) / 2, (int)(24 * Unit), LogoWidth, LogoHeight };
		SDL_BlitSurfaceScaled(Logo, nullptr, Picture, &Place, SDL_SCALEMODE_LINEAR);
		SDL_DestroySurface(Logo);
	}
	FTrueTypeFont Font;
	if (Font.Load(MichromaTtf, MichromaTtf_len))
	{
		const FShade White = { 0.86f, 0.9f, 0.89f };
		const float Size = 25 * Unit, Spacing = 4 * Unit;
		const float Length = PrintText(nullptr, Font, "AVARIS EDITOR", 0.f, 0.f, Size, Spacing, White);
		PrintText(Picture, Font, "AVARIS EDITOR", (Picture->w - Length) / 2.f, 312 * Unit, Size, Spacing, White);
	}
	// The same line of light as on the launcher's rows.
	const FShade From = { 0.05f, 0.35f, 0.3f }, To = { 0.2f, 0.8f, 0.68f };
	for (int Y = Picture->h - (int)(4 * Unit); Y < Picture->h; ++Y)
		for (int X = 0; X < Picture->w; ++X)
			Blend(Picture, X, Y, Mix(From, To, (float)X / Picture->w), 1.f);
	SDL_BlitSurface(Picture, nullptr, Shown, nullptr);
	SDL_DestroySurface(Picture);
	SDL_UpdateWindowSurface(Window);
	// Some systems only show it after they were asked what happened.
	SDL_SyncWindow(Window);
	SDL_PumpEvents();
	SDL_UpdateWindowSurface(Window);
}

void FSplashWindow::Close()
{
	if (!Window)
		return;
	// SDL may show the picture with OpenGL. Then it takes the context away from the window of the editor.
	SDL_Window* const Current = SDL_GL_GetCurrentWindow();
	const SDL_GLContext Context = SDL_GL_GetCurrentContext();
	SDL_DestroyWindow(Window);
	if (Context && Current != Window)
		SDL_GL_MakeCurrent(Current, Context);
	Window = nullptr;
}
