#ifndef AVARIS_TEST_GLES
#include "VulkanContext.h"
#endif

#include <SDL3/SDL.h>
#ifdef AVARIS_TEST_GLES
#include "GLESTestContext.h"
#endif
#include <cstdio>
#include <vector>

static void AddQuad(FVulkanFrame& Frame, float X0, float X1, float Y0, float Y1, uint32_t Color, int Layer)
{
	const uint32_t First = Frame.Vertices.size();
	Frame.Vertices.push_back({{X0, Y1, 0.f, 1.f}, Color, {0.f, 0.f}});
	Frame.Vertices.push_back({{X1, Y1, 0.f, 1.f}, Color, {0.f, 0.f}});
	Frame.Vertices.push_back({{X0, Y0, 0.f, 1.f}, Color, {0.f, 0.f}});
	Frame.Vertices.push_back({{X1, Y0, 0.f, 1.f}, Color, {0.f, 0.f}});
	FVulkanDrawCall Call;
	Call.FirstIndex = Frame.Indices.size();
	Call.IndexCount = 6;
	Call.DepthTest = 0;
	Call.DepthWrite = 0;
	Call.Layer = Layer;
	Frame.Indices.insert(Frame.Indices.end(), {First, First + 1, First + 2, First + 2, First + 1, First + 3});
	Frame.DrawCalls.push_back(Call);
}

static void AddTriangle(FVulkanFrame& Frame, float Depth, uint32_t Color, int Layer)
{
	const uint32_t First = Frame.Vertices.size();
	Frame.Vertices.push_back({{-1.f, 1.f, Depth, 1.f}, Color, {0.f, 0.f}});
	Frame.Vertices.push_back({{3.f, 1.f, Depth, 1.f}, Color, {0.f, 0.f}});
	Frame.Vertices.push_back({{-1.f, -3.f, Depth, 1.f}, Color, {0.f, 0.f}});
	FVulkanDrawCall Call;
	Call.FirstIndex = Frame.Indices.size();
	Call.IndexCount = 3;
	Call.DepthTest = Layer == 0;
	Call.DepthWrite = Layer == 0;
	Call.Layer = Layer;
	Frame.Indices.insert(Frame.Indices.end(), {First, First + 1, First + 2});
	Frame.DrawCalls.push_back(Call);
}

static std::vector<uint8_t> RenderMode(FVulkanContext& Context, int Mode, const FVulkanFrame& Frame, int Width, int Height)
{
	if (!Context.SetAntiAliasingMode(Mode) || !Context.Resize(Width, Height))
		return {};
	Context.RequestReadback();
	std::vector<uint8_t> Pixels;
	return Context.Render(Frame) && Context.ReadPixels(Pixels) ? Pixels : std::vector<uint8_t>();
}

static bool Check(bool Condition, const char* Message)
{
	if (!Condition)
		std::fprintf(stderr, "AntiAliasingTests: %s\n", Message);
	return Condition;
}

static bool IsSize(const std::vector<uint8_t>& Pixels, int Width, int Height)
{
	return Pixels.size() == size_t(Width) * Height * 4;
}

static bool IsBGR(const std::vector<uint8_t>& Pixels, int Width, int X, int Y, int R, int G, int B)
{
	const size_t Index = (size_t(Y) * Width + X) * 4;
	return Pixels[Index + 2] == R && Pixels[Index + 1] == G && Pixels[Index] == B;
}

static int CountBlended(const std::vector<uint8_t>& Pixels)
{
	int Count = 0;
	for (size_t Index = 2; Index < Pixels.size(); Index += 4)
		Count += Pixels[Index] > 0 && Pixels[Index] < 255;
	return Count;
}

int main()
{
	if (!SDL_Init(SDL_INIT_VIDEO))
		return 1;
	SDL_Window* Window = SDL_CreateWindow("Avaris anti-aliasing test", 1280, 720, SDL_WINDOW_VULKAN | SDL_WINDOW_HIDDEN);
	FVulkanContext Context;
	if (!Window || !Context.Initialize(Window))
	{
		std::fprintf(stderr, "Vulkan initialization failed: %s\n", Context.GetError());
		if (Window)
			SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}
	const int DefaultMode = Context.GetAntiAliasingMode();
	bool Valid = true;
	auto Require = [&Valid](bool Condition, const char* Message)
	{
		Valid = Check(Condition, Message) && Valid;
	};
	Require(DefaultMode == 1, "FXAA is not the default");

	FVulkanFrame Edge;
	Edge.ClearColor[0] = Edge.ClearColor[1] = Edge.ClearColor[2] = 0.f;
	for (int Row = 0; Row < 12; ++Row)
	{
		const float Top = 1.f - Row * (2.f / 12.f);
		const float Bottom = 1.f - (Row + 1) * (2.f / 12.f);
		const float Boundary = (1.f + ((Row & 1) ? 2.f : -2.f)) / 1280.f;
		AddQuad(Edge, -1.f, Boundary, Bottom, Top, 0xff000000U, 0);
		AddQuad(Edge, Boundary, 1.f, Bottom, Top, 0xffffffffU, 0);
	}
	AddQuad(Edge, -0.95f, -0.85f, 0.85f, 0.95f, 0xffff00ffU, 1);
	const std::vector<uint8_t> Off = RenderMode(Context, 0, Edge, 1280, 720);
	const std::vector<uint8_t> FXAA = RenderMode(Context, 1, Edge, 1280, 720);
	const std::vector<uint8_t> SSAA = RenderMode(Context, 2, Edge, 1280, 720);
	const std::vector<uint8_t> Resized = RenderMode(Context, 2, Edge, 960, 540);
	Require(IsSize(Off, 1280, 720), "Off did not render");
	Require(IsSize(FXAA, 1280, 720) && IsSize(SSAA, 1280, 720), "AA modes did not render");
	if (IsSize(Off, 1280, 720) && IsSize(FXAA, 1280, 720) && IsSize(SSAA, 1280, 720))
	{
		Require(CountBlended(Off) == 0, "Off blurred the stepped scene edge");
		Require(CountBlended(FXAA) > 0, "FXAA did not smooth the stepped scene edge");
		Require(CountBlended(SSAA) > 0, "SSAA did not smooth the stepped scene edge");
		Require(FXAA != Off && SSAA != Off, "AA modes did not change the scene");
		Require(IsBGR(Off, 1280, 64, 36, 255, 0, 255), "Off changed the UI");
		Require(IsBGR(FXAA, 1280, 64, 36, 255, 0, 255), "FXAA filtered the UI");
		Require(IsBGR(SSAA, 1280, 64, 36, 255, 0, 255), "SSAA filtered the UI");
	}
	Require(IsSize(Resized, 960, 540), "resize/reinitialization failed");
	if (IsSize(Resized, 960, 540))
		Require(IsBGR(Resized, 960, 48, 27, 255, 0, 255), "resize changed the UI");
	Require(!Context.SetAntiAliasingMode(99) && Context.GetAntiAliasingMode() == 2, "invalid mode was accepted");

	FVulkanFrame Right;
	Right.ClearColor[0] = Right.ClearColor[1] = Right.ClearColor[2] = 0.f;
	AddQuad(Right, 1.f / 1280.f, 1.f, -1.f, 1.f, 0xffffffffU, 0);
	const std::vector<uint8_t> RightOff = RenderMode(Context, 0, Right, 1280, 720);
	const std::vector<uint8_t> RightFXAA = RenderMode(Context, 1, Right, 1280, 720);
	const std::vector<uint8_t> RightSSAA = RenderMode(Context, 2, Right, 1280, 720);
	Require(IsSize(RightOff, 1280, 720) && IsSize(RightFXAA, 1280, 720) && IsSize(RightSSAA, 1280, 720), "right-half frames did not render");
	if (IsSize(RightOff, 1280, 720) && IsSize(RightFXAA, 1280, 720) && IsSize(RightSSAA, 1280, 720))
	{
		Require(IsBGR(RightOff, 1280, 800, 360, 255, 255, 255), "Off lost the right half");
		Require(IsBGR(RightFXAA, 1280, 800, 360, 255, 255, 255), "FXAA lost the right half");
		Require(IsBGR(RightSSAA, 1280, 800, 360, 255, 255, 255), "SSAA sampled only the top-left quarter");
		Require(IsBGR(RightOff, 1280, 80, 360, 0, 0, 0) && IsBGR(RightFXAA, 1280, 80, 360, 0, 0, 0) && IsBGR(RightSSAA, 1280, 80, 360, 0, 0, 0), "right-half background is incorrect");
	}

	FVulkanFrame Colors;
	Colors.ClearColor[0] = Colors.ClearColor[1] = Colors.ClearColor[2] = 0.f;
	AddQuad(Colors, -1.f, 1.f, -1.f, 1.f, 0xffffffffU, 0);
	Colors.Vertices[1].UV[0] = Colors.Vertices[3].UV[0] = 1.f;
	Colors.Vertices[0].UV[1] = Colors.Vertices[1].UV[1] = 0.f;
	Colors.Vertices[2].UV[1] = Colors.Vertices[3].UV[1] = 1.f;
	const uint8_t TwoColors[] = {64, 0, 0, 255, 32, 128, 255, 255};
	Colors.DrawCalls[0].Texture = Context.CreateTexture(2, 1, TwoColors, sizeof(TwoColors), 0);
	const std::vector<uint8_t> ColorPixels = RenderMode(Context, 2, Colors, 1280, 720);
	Require(IsSize(ColorPixels, 1280, 720), "two-color SSAA frame did not render");
	if (IsSize(ColorPixels, 1280, 720))
	{
		Require(IsBGR(ColorPixels, 1280, 320, 360, 0, 0, 64), "left scene color was not preserved");
		Require(IsBGR(ColorPixels, 1280, 960, 360, 255, 128, 32), "right scene color was not preserved");
	}

	FVulkanFrame Depth;
	AddTriangle(Depth, 0.25f, 0xff00ff00U, 0);
	AddTriangle(Depth, 0.75f, 0xff0000ffU, 0);
	const std::vector<uint8_t> DepthPixels = RenderMode(Context, 2, Depth, 1280, 720);
	Require(IsSize(DepthPixels, 1280, 720), "SSAA depth frame did not render");
	if (IsSize(DepthPixels, 1280, 720))
		Require(IsBGR(DepthPixels, 1280, 640, 360, 0, 255, 0), "SSAA depth let far geometry overwrite near geometry");
	AddTriangle(Depth, 0.5f, 0xffffffffU, 1);
	const std::vector<uint8_t> OverlayDepth = RenderMode(Context, 2, Depth, 1280, 720);
	Require(IsSize(OverlayDepth, 1280, 720), "SSAA overlay-depth frame did not render");
	if (IsSize(OverlayDepth, 1280, 720))
		Require(IsBGR(OverlayDepth, 1280, 640, 360, 255, 255, 255), "depth-test-disabled UI did not draw over SSAA depth");

	for (int DepthMode = 0; DepthMode <= 1; ++DepthMode)
	{
		FVulkanFrame Solid;
		AddQuad(Solid, -1.f, 1.f, -1.f, 1.f, 0xffffffffU, 0);
		Solid.DrawCalls[0].DepthTest = DepthMode;
		Solid.DrawCalls[0].DepthWrite = DepthMode;
		const std::vector<uint8_t> Control = RenderMode(Context, 2, Solid, 1280, 720);
		Require(IsSize(Control, 1280, 720) && IsBGR(Control, 1280, 640, 360, 255, 255, 255), "full-screen SSAA/depth control failed");
	}

	Context.Shutdown();
	SDL_DestroyWindow(Window);
	SDL_Quit();
	if (Valid)
		std::puts("AntiAliasingTests: Off, FXAA, SSAA 2x, native UI, depth, colors, and resize checks passed");
	return Valid ? 0 : 1;
}
