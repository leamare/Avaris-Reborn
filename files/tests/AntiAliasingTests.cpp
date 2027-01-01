#ifndef AVARIS_TEST_GLES
#include "VulkanContext.h"
#endif

#include <SDL3/SDL.h>
#ifdef AVARIS_TEST_GLES
#include "GLESTestContext.h"
#endif
#include <cstdio>
#include <cstdlib>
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

static std::vector<uint8_t> RenderSettings(FVulkanContext& Context, const FVulkanSceneSettings& Settings, const FVulkanFrame& Frame, int Width, int Height)
{
	return Context.SetSceneSettings(Settings) ? RenderMode(Context, Settings.AntiAliasing, Frame, Width, Height) : std::vector<uint8_t>();
}

// A surface in front of a camera at the origin, X to the right, Y up, Z away from it.
static void AddSurface(FVulkanFrame& Frame, const float (&Corners)[4][3], uint32_t Color, bool Occluded)
{
	const float (&Projection)[4][4] = Frame.Views[0].Projection;
	const uint32_t First = Frame.Vertices.size();
	for (const float (&Corner)[3] : Corners)
		Frame.Vertices.push_back({{Corner[0] * Projection[0][0], Corner[1] * Projection[1][1], Corner[2] * Projection[2][2] + Projection[3][2], Corner[2]}, Color, {0.f, 0.f}});
	FVulkanDrawCall Call;
	Call.FirstIndex = Frame.Indices.size();
	Call.IndexCount = 6;
	Call.View = 0;
	Call.Occluded = Occluded;
	Frame.Views[0].Indices += Call.IndexCount;
	Frame.Indices.insert(Frame.Indices.end(), {First, First + 1, First + 2, First + 2, First + 1, First + 3});
	Frame.DrawCalls.push_back(Call);
}

#ifndef AVARIS_TEST_GLES
// A wall 400 units away with fine noise on it, which slides to the right by Slide units, and a camera that stands Side
// units to the right of the origin.
static FVulkanFrame MakeWall(const FVulkanTexture* Noise, const FVulkanView& Camera, float Slide, float Side, bool Known)
{
	FVulkanFrame Frame;
	Frame.ClearColor[0] = Frame.ClearColor[1] = Frame.ClearColor[2] = 0.f;
	Frame.Views.push_back(Camera);
	Frame.Views[0].WorldToCamera[3][0] = -Side;
	const float X = Slide - Side;
	AddSurface(Frame, {{X - 600.f, 400.f, 400.f}, {X + 600.f, 400.f, 400.f}, {X - 600.f, -400.f, 400.f}, {X + 600.f, -400.f, 400.f}}, 0xffffffffU, false);
	for (int Corner = 0; Corner < 4; ++Corner)
	{
		Frame.Vertices[Corner].UV[0] = float(Corner & 1) * 3.f;
		Frame.Vertices[Corner].UV[1] = float(Corner >> 1) * 2.f;
	}
	FVulkanDrawCall& Call = Frame.DrawCalls[0];
	Call.Texture = Noise;
	Call.VertexCount = 4;
	Call.Viewport[2] = 1280.f;
	Call.Viewport[3] = 720.f;
	Call.MotionKey = Known;
	for (int Axis = 0; Axis < 4; ++Axis)
		Call.Local[Axis][Axis] = 1.f;
	Call.Local[3][0] = Slide;
	AddQuad(Frame, -0.95f, -0.85f, 0.85f, 0.95f, 0xffff00ffU, 1);
	return Frame;
}

// As the engine draws it: everything but the interface moves with the jitter of the frame.
static bool RenderJittered(FVulkanContext& Context, FVulkanFrame Frame, std::vector<uint8_t>* Pixels = nullptr)
{
	Context.GetJitter(Frame.Jitter);
	std::vector<bool> Moved(Frame.Vertices.size());
	for (const FVulkanDrawCall& Call : Frame.DrawCalls)
		for (uint32_t Index = 0; Index < Call.IndexCount && Call.Layer == 0; ++Index)
			Moved[Frame.Indices[Call.FirstIndex + Index]] = true;
	for (size_t Index = 0; Index < Moved.size(); ++Index)
		if (Moved[Index])
		{
			float (&Position)[4] = Frame.Vertices[Index].Position;
			Position[0] += Position[3] * 2.f * Frame.Jitter[0] / Context.GetWidth();
			Position[1] -= Position[3] * 2.f * Frame.Jitter[1] / Context.GetHeight();
		}
	if (Pixels)
		Context.RequestReadback();
	return Context.Render(Frame) && (!Pixels || Context.ReadPixels(*Pixels));
}

// Mean difference in the middle of the picture, from 0 to 255.
static double Difference(const std::vector<uint8_t>& A, const std::vector<uint8_t>& B)
{
	if (!IsSize(A, 1280, 720) || !IsSize(B, 1280, 720))
		return 255.;
	double Sum = 0.;
	for (int Y = 160; Y < 560; ++Y)
		for (int X = 320; X < 960; ++X)
			Sum += std::abs(A[(size_t(Y) * 1280 + X) * 4] - B[(size_t(Y) * 1280 + X) * 4]);
	return Sum / (400. * 640.);
}
#endif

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
	// Several samples smooth slanted edges, of the scene only.
	FVulkanFrame Slanted;
	Slanted.ClearColor[0] = Slanted.ClearColor[1] = Slanted.ClearColor[2] = 0.f;
	AddQuad(Slanted, -0.5f, 0.5f, -0.5f, 0.5f, 0xffffffffU, 0);
	Slanted.Vertices[0].Position[0] += 0.1f;
	Slanted.Vertices[1].Position[0] += 0.1f;
	AddQuad(Slanted, -0.95f, -0.85f, 0.85f, 0.95f, 0xffff00ffU, 1);
	const std::vector<uint8_t> SlantedOff = RenderMode(Context, AA_Off, Slanted, 1280, 720);
	for (int Mode = AA_MSAA2; Mode < AA_Count; ++Mode)
	{
		const std::vector<uint8_t> Smooth = RenderMode(Context, Mode, Slanted, 1280, 720);
		Require(IsSize(Smooth, 1280, 720) && IsSize(SlantedOff, 1280, 720), "MSAA did not render");
		if (!IsSize(Smooth, 1280, 720) || !IsSize(SlantedOff, 1280, 720))
			continue;
		const int Blended = CountBlended(Smooth);
		Require(CountBlended(SlantedOff) == 0 && Blended > 300 && Blended < 5000, "MSAA did not smooth the slanted edges");
		Require(IsBGR(Smooth, 1280, 640, 360, 255, 255, 255) && IsBGR(Smooth, 1280, 200, 360, 0, 0, 0), "MSAA changed surfaces");
		Require(IsBGR(Smooth, 1280, 64, 36, 255, 0, 255), "MSAA filtered the UI");
	}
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

	// Settings change from the console while a frame is recorded, and new textures with them. The old ones stay for it.
	{
		FVulkanFrame Recorded = Colors;
		Recorded.DrawCalls[0].Texture = Context.CreateTexture(2, 1, TwoColors, sizeof(TwoColors), 0);
		std::vector<uint8_t> Pixels;
		Context.Present();
		Context.PreserveFrame(Recorded);
		Context.ReleaseTexture(Recorded.DrawCalls[0].Texture);
		FVulkanSceneSettings Settings;
		Settings.Scale = 0.5f;
		const bool Changed = Context.SetSceneSettings(Settings);
		Require(Context.GetDeferredTextureCount() > 0, "a change of the settings destroyed a texture of the recorded frame");
		Context.RequestReadback();
		Require(Changed && Context.GetDeferredTextureCount() > 0 && Context.Render(Recorded) && Context.ReadPixels(Pixels) && IsSize(Pixels, 1280, 720) &&
			IsBGR(Pixels, 1280, 320, 360, 0, 0, 64) && IsBGR(Pixels, 1280, 960, 360, 255, 128, 32), "recorded frame is wrong after a change of the settings");
	}

	// A smaller scene under an interface of full resolution.
	for (int Mode = 0; Mode < AA_Count; ++Mode)
		for (int Upscaling = 0; Upscaling <= 1; ++Upscaling)
		{
			FVulkanSceneSettings Settings;
			Settings.AntiAliasing = Mode;
			Settings.Scale = 0.5f;
			Settings.Upscaling = Upscaling;
			const std::vector<uint8_t> Scaled = RenderSettings(Context, Settings, Edge, 1280, 720);
			const std::vector<uint8_t> ScaledDepth = RenderSettings(Context, Settings, Depth, 1280, 720);
			Require(IsSize(Scaled, 1280, 720) && IsSize(ScaledDepth, 1280, 720), "scaled scene did not render");
			if (!IsSize(Scaled, 1280, 720) || !IsSize(ScaledDepth, 1280, 720))
				continue;
			Require(IsBGR(Scaled, 1280, 300, 360, 0, 0, 0) && IsBGR(Scaled, 1280, 980, 360, 255, 255, 255), "scaled scene does not fill the window");
			Require(IsBGR(Scaled, 1280, 64, 36, 255, 0, 255) && IsBGR(Scaled, 1280, 34, 20, 255, 0, 255) && IsBGR(Scaled, 1280, 94, 52, 255, 0, 255), "scaling changed the UI");
			Require(IsBGR(ScaledDepth, 1280, 640, 360, 255, 255, 255), "UI is missing over a scaled scene");
		}

	// The scene keeps its depth in the window: a marker behind the wall stays hidden, one before it does not.
	for (int Setting = 0; Setting < 2 * AA_Count; ++Setting)
		for (int Marker = 0; Marker <= 1; ++Marker)
		{
			FVulkanFrame Kept;
			AddTriangle(Kept, 0.5f, 0xff00ff00U, 0);
			AddTriangle(Kept, Marker ? 0.75f : 0.25f, 0xffffffffU, 1);
			Kept.DrawCalls.back().DepthTest = 1;
			FVulkanSceneSettings Settings;
			Settings.AntiAliasing = Setting / 2;
			Settings.Scale = Setting & 1 ? 0.59f : 1.f;
			const std::vector<uint8_t> Pixels = RenderSettings(Context, Settings, Kept, 1280, 720);
			Require(IsSize(Pixels, 1280, 720) && (Marker ? IsBGR(Pixels, 1280, 640, 360, 0, 255, 0) : IsBGR(Pixels, 1280, 640, 360, 255, 255, 255)), "depth of the scene got lost on the way to the window");
		}

	// Floor and wall meet 400 units away. Ambient occlusion darkens the corner, open surfaces keep their color.
	FVulkanFrame Room;
	Room.ClearColor[0] = Room.ClearColor[1] = Room.ClearColor[2] = 0.f;
	FVulkanView View{};
	View.Projection[0][0] = 1.f;
	View.Projection[1][1] = 1280.f / 720.f;
	View.Projection[2][2] = 65536.f / (65536.f - 10.f);
	View.Projection[2][3] = 1.f;
	View.Projection[3][2] = -10.f * View.Projection[2][2];
	View.Viewport[2] = 1280.f;
	View.Viewport[3] = 720.f;
	Room.Views.push_back(View);
	AddSurface(Room, {{-600.f, 300.f, 400.f}, {600.f, 300.f, 400.f}, {-600.f, -50.f, 400.f}, {600.f, -50.f, 400.f}}, 0xff808080U, true);
	AddSurface(Room, {{-600.f, -50.f, 400.f}, {600.f, -50.f, 400.f}, {-600.f, -50.f, 20.f}, {600.f, -50.f, 20.f}}, 0xff808080U, true);
	FVulkanFrame Glowing = Room;
	for (FVulkanDrawCall& Call : Glowing.DrawCalls)
		Call.Occluded = false;
	for (int Mode = 0; Mode < AA_Count; ++Mode)
		for (float Scale : {1.f, 0.5f})
		{
			FVulkanSceneSettings Settings;
			Settings.AntiAliasing = Mode;
			Settings.Scale = Scale;
			const std::vector<uint8_t> Plain = RenderSettings(Context, Settings, Room, 1280, 720);
			Settings.Occlusion = true;
			const std::vector<uint8_t> Shaded = RenderSettings(Context, Settings, Room, 1280, 720);
			const std::vector<uint8_t> Unlit = RenderSettings(Context, Settings, Glowing, 1280, 720);
			Require(IsSize(Plain, 1280, 720) && IsSize(Shaded, 1280, 720) && IsSize(Unlit, 1280, 720), "ambient occlusion did not render");
			if (!IsSize(Plain, 1280, 720) || !IsSize(Shaded, 1280, 720) || !IsSize(Unlit, 1280, 720))
				continue;
			const auto Gray = [](const std::vector<uint8_t>& Pixels, int Y) { return int(Pixels[(size_t(Y) * 1280 + 640) * 4]); };
			Require(std::abs(Gray(Plain, 436) - 128) <= 1 && std::abs(Gray(Plain, 444) - 128) <= 1, "corner is dark without ambient occlusion");
			Require(Gray(Shaded, 436) < 115 && Gray(Shaded, 444) < 115, "ambient occlusion did not darken the corner");
			Require(std::abs(Gray(Shaded, 200) - 128) <= 1 && std::abs(Gray(Shaded, 600) - 128) <= 1, "ambient occlusion darkened open surfaces");
			Require(Unlit == Plain, "ambient occlusion changed surfaces without light");
		}

#ifndef AVARIS_TEST_GLES
	// FSR 3 collects the detail of a scene with a quarter of the pixels, also while the wall or the camera moves.
	FVulkanSceneSettings Temporal;
	Temporal.Scale = 0.5f;
	Temporal.Upscaling = 2;
	if (!Context.HasTemporalUpscaling())
		std::puts("AntiAliasingTests: this device has no FSR 3");
	else
	{
		std::vector<uint8_t> Grain(256 * 256 * 4);
		unsigned Seed = 1;
		for (size_t Index = 0; Index < Grain.size(); Index += 4)
		{
			Seed = Seed * 1103515245U + 12345U;
			Grain[Index] = Grain[Index + 1] = Grain[Index + 2] = uint8_t(64 + (Seed >> 16) % 128);
			Grain[Index + 3] = 255;
		}
		const FVulkanTexture* Noise = Context.CreateTexture(256, 256, Grain.data(), Grain.size(), 0);
		FVulkanView Camera = View;
		for (int Axis = 0; Axis < 4; ++Axis)
			Camera.WorldToCamera[Axis][Axis] = 1.f;
		// Units per frame, a unit is 1.6 pixels of the window.
		struct FCase { const char* Name; float Slide, Side; bool Known; double Error; } Cases[] = {
			{"still", 0.f, 0.f, true, 0.}, {"moving wall", 1.7f, 0.f, true, 0.}, {"moving camera", 0.f, 1.7f, true, 0.}, {"unknown motion", 1.7f, 0.f, false, 0.}};
		const int Frames = 40;
		double Bilinear = 0.;
		for (FCase& Case : Cases)
		{
			const FVulkanFrame Last = MakeWall(Noise, Camera, Case.Slide * (Frames - 1), Case.Side * (Frames - 1), Case.Known);
			FVulkanSceneSettings Settings;
			Settings.AntiAliasing = 0;
			const std::vector<uint8_t> Native = RenderSettings(Context, Settings, Last, 1280, 720);
			Settings.Scale = 0.5f;
			Bilinear = std::max(Bilinear, Difference(Native, RenderSettings(Context, Settings, Last, 1280, 720)));
			std::vector<uint8_t> Pixels;
			bool Rendered = Context.SetSceneSettings(Temporal);
			for (int Index = 0; Index < Frames && Rendered; ++Index)
				Rendered = RenderJittered(Context, MakeWall(Noise, Camera, Case.Slide * Index, Case.Side * Index, Case.Known), Index == Frames - 1 ? &Pixels : nullptr);
			Case.Error = Difference(Native, Pixels);
			std::printf("AntiAliasingTests: FSR 3, %s: %.2f from native, bilinear %.2f\n", Case.Name, Case.Error, Bilinear);
			// Without the motion of the wall the frames do not match, which shows that it counts.
			Require(Case.Known ? Case.Error < Bilinear * 0.75 : Case.Error > Bilinear, "FSR 3 does not follow the motion");
			Require(Rendered && IsSize(Pixels, 1280, 720), "FSR 3 did not render");
			if (IsSize(Pixels, 1280, 720))
				Require(IsBGR(Pixels, 1280, 64, 36, 255, 0, 255) && IsBGR(Pixels, 1280, 34, 20, 255, 0, 255), "FSR 3 changed the UI");
		}

		// After a cut to another place nothing of the last one is left.
		FVulkanFrame Far = MakeWall(nullptr, Camera, 5000.f, 5000.f, true);
		const FVulkanFrame Near = MakeWall(Noise, Camera, 0.f, 0.f, true);
		FVulkanSceneSettings Settings;
		Settings.AntiAliasing = 0;
		const std::vector<uint8_t> Native = RenderSettings(Context, Settings, Near, 1280, 720);
		std::vector<uint8_t> Pixels;
		bool Rendered = Context.SetSceneSettings(Temporal);
		for (int Index = 0; Index < 10 && Rendered; ++Index)
			Rendered = RenderJittered(Context, Far);
		Rendered = Rendered && RenderJittered(Context, Near, &Pixels);
		Require(Rendered && Difference(Native, Pixels) < Bilinear * 1.5, "FSR 3 kept the picture from before a cut");
		// Frames without a scene, and no frame at all.
		Require(Context.Render(FVulkanFrame()) && Context.Present() && RenderJittered(Context, Near), "FSR 3 needs a scene in every frame");
	}
#endif

	Context.Shutdown();
	SDL_DestroyWindow(Window);
	SDL_Quit();
	if (Valid)
		std::puts("AntiAliasingTests: Off, FXAA, SSAA 2x, MSAA, native UI, depth, colors, and resize checks passed");
	return Valid ? 0 : 1;
}
