// The texture settings: filters in the shader, anisotropy and upscaled textures.
#ifndef AVARIS_TEST_GLES
#include "VulkanContext.h"
#endif

#include "TextureUpscale.h"
#include <SDL3/SDL.h>
#ifdef AVARIS_TEST_GLES
#include "GLESTestContext.h"
#define VK_FORMAT_BC7_UNORM_BLOCK GL_COMPRESSED_RGBA_BPTC_UNORM_EXT
#endif
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <vector>

static const int ViewSize = 512;
static bool Valid = true;

static void Require(bool Condition, const char* Message)
{
	if (!Condition)
		std::fprintf(stderr, "TextureFilterTests: %s\n", Message);
	Valid = Valid && Condition;
}

static std::vector<uint8_t> MakeTexture(int Size, uint8_t (*Value)(int X, int Y))
{
	std::vector<uint8_t> Pixels(size_t(Size) * Size * 4, 255);
	for (int Y = 0; Y < Size; ++Y)
		for (int X = 0; X < Size; ++X)
			std::fill_n(&Pixels[(size_t(Y) * Size + X) * 4], 3, Value(X, Y));
	return Pixels;
}

static uint8_t Diagonal(int X, int Y) { return X * 2 + Y < 24 ? 64 : 192; }
static uint8_t Gray(int, int) { return 100; }
static uint8_t Stripes(int X, int) { return X & 2 ? 255 : 0; }
static uint8_t FirstColumn(int X, int) { return X == 0 ? 255 : 0; }

// The green channel of a square that fills the view.
static std::vector<uint8_t> Draw(FVulkanContext& Context, const FVulkanTexture* Texture, int Layer, float U = 1.f, float V = 1.f, const FVulkanTexture* Lightmap = nullptr)
{
	FVulkanFrame Frame;
	for (int Corner = 0; Corner < 4; ++Corner)
	{
		const float X = Corner & 1, Y = Corner >> 1;
		Frame.Vertices.push_back({{X * 2.f - 1.f, 1.f - Y * 2.f, 0.f, 1.f}, 0xffffffffU, {X * U, Y * V}});
		Frame.Vertices.back().UV4[0] = X;
		Frame.Vertices.back().UV4[1] = Y;
	}
	Frame.Indices = {0, 1, 2, 2, 1, 3};
	FVulkanDrawCall Call;
	Call.IndexCount = 6;
	Call.DepthTest = Call.DepthWrite = 0;
	Call.Layer = Layer;
	Call.Texture = Texture;
	Call.LightmapTexture = Lightmap;
	Frame.DrawCalls.push_back(Call);
	Context.RequestReadback();
	std::vector<uint8_t> Pixels, Result;
	if (!Texture || !Context.Render(Frame) || !Context.ReadPixels(Pixels) || Pixels.size() != size_t(ViewSize) * ViewSize * 4)
	{
		Require(false, Texture ? Context.GetError() : "texture was not created");
		return std::vector<uint8_t>(size_t(ViewSize) * ViewSize, 0);
	}
	for (size_t Index = 1; Index < Pixels.size(); Index += 4)
		Result.push_back(Pixels[Index]);
	return Result;
}

static int CountBetween(const std::vector<uint8_t>& Pixels, int Low, int High)
{
	return std::count_if(Pixels.begin(), Pixels.end(), [=](uint8_t Value) { return Value > Low && Value < High; });
}

static bool IsWithin(const std::vector<uint8_t>& Pixels, int Low, int High)
{
	return std::all_of(Pixels.begin(), Pixels.end(), [=](uint8_t Value) { return Value >= Low && Value <= High; });
}

static void TestUpscale()
{
	FTextureUpscaleJob Job;
	Job.Width = Job.Height = 16;
	Job.Result = ETextureEncoding::RGBA8;
	Job.Mips = {MakeTexture(16, Diagonal), MakeTexture(8, Gray)};
	UpscaleTexture(Job);
	Require(Job.Width == 32 && Job.Height == 32 && Job.Mips.size() == 3, "upscaling did not add one level");
	Require(Job.Mips[0].size() == 32 * 32 * 4 && Job.Mips[1].size() == 16 * 16 * 4 && Job.Mips[2].size() == 8 * 8 * 4, "upscaled levels have the wrong size");
	Require(Job.Mips[1] == MakeTexture(16, Diagonal), "upscaling changed the original level");
	std::vector<uint8_t> Green;
	for (size_t Index = 1; Index < Job.Mips[0].size(); Index += 4)
		Green.push_back(Job.Mips[0][Index]);
	Require(IsWithin(Green, 63, 193) && Green[16 * 32 + 8] == 64 && Green[16 * 32 + 24] == 192, "upscaling went past the colours of the texture");

	for (int Wrap = 0; Wrap < 2; ++Wrap)
	{
		FTextureUpscaleJob Edge;
		Edge.Width = Edge.Height = 8;
		Edge.Result = ETextureEncoding::RGBA8;
		Edge.WrapU = Wrap != 0;
		Edge.Mips = {MakeTexture(8, FirstColumn)};
		UpscaleTexture(Edge);
		const int Last = Edge.Mips[0][(8 * 16 + 15) * 4];
		Require(Wrap ? Last > 0 : Last == 0, Wrap ? "a tiling texture got a seam" : "a clamped texture took colour from its other side");
	}

	// A result that is kept in a file is only taken for the same picture.
	FTextureUpscaleJob Large;
	Large.Width = 16;
	Large.Height = 8;
	Large.Passes = 2;
	Large.Checksum = 7;
	Large.Encoding = ETextureEncoding::RGBA8;
	Large.Mips = {std::vector<uint8_t>(16 * 8 * 4, 100)};
	FTextureUpscaleJob Again = Large, Other = Large;
	UpscaleTexture(Large);
	Require(Large.Width == 64 && Large.Height == 32 && Large.Mips.size() == 3 && Large.Mips[0].size() == 64 * 32 && Large.Mips[1].size() == 32 * 16, "two passes did not add two levels");
	std::vector<uint8_t> File = PackUpscaled(Large);
	Require(!UnpackUpscaled(Again, File.data(), File.size() - 1), "a file that is cut off was taken");
	Require(UnpackUpscaled(Again, File.data(), File.size()) && Again.Loaded && Again.Width == 64 && Again.Mips == Large.Mips, "a kept result is not the same");
	Other.Checksum = 8;
	Require(!UnpackUpscaled(Other, File.data(), File.size()) && Other.Width == 16 && Other.Mips.size() == 1, "the file of another picture was taken");

	// Threads give back every job once.
	FTextureUpscaler Upscaler;
	for (int Index = 0; Index < 20; ++Index)
	{
		FTextureUpscaleJob Item;
		Item.Width = Item.Height = 16;
		Item.Revision = Index;
		Item.Mips = {MakeTexture(16, Gray)};
		Upscaler.Add(std::move(Item));
	}
	int Sum = 0, Count = 0;
	for (int Wait = 0; Count < 20 && Wait < 5000; ++Wait)
	{
		FTextureUpscaleJob Item;
		if (Upscaler.Take(Item))
		{
			Sum += Item.Revision;
			++Count;
		}
		else
			SDL_Delay(1);
	}
	Require(Count == 20 && Sum == 190, "the upscaling threads lost a texture");
	Upscaler.Add(std::move(Job));
	Upscaler.Clear();
	SDL_Delay(50);
	Require(!Upscaler.Take(Job), "a cleared texture came back");
}

int main()
{
	if (!SDL_Init(SDL_INIT_VIDEO))
		return 1;
	SDL_Window* Window = SDL_CreateWindow("Avaris texture filter test", ViewSize, ViewSize, SDL_WINDOW_VULKAN | SDL_WINDOW_HIDDEN);
	FVulkanContext Context;
	if (!Window || !Context.Initialize(Window) || !Context.SetAntiAliasingMode(0))
	{
		std::fprintf(stderr, "Initialization failed: %s\n", Context.GetError());
		return 1;
	}
	TestUpscale();

	const std::vector<uint8_t> DiagonalPixels = MakeTexture(16, Diagonal), GrayPixels = MakeTexture(16, Gray);
	const FVulkanTexture* Edge = Context.CreateTexture(16, 16, DiagonalPixels.data(), DiagonalPixels.size(), 0);
	const FVulkanTexture* Flat = Context.CreateTexture(16, 16, GrayPixels.data(), GrayPixels.size(), 0);
	FVulkanSamplerState NearestState;
	NearestState.Filter = VK_FILTER_NEAREST;
	const FVulkanTexture* Nearest = Context.CreateTexture(16, 16, DiagonalPixels.data(), DiagonalPixels.size(), 0, NearestState);

	for (int Layer = 0; Layer < 2; ++Layer)
	{
		Context.SetTextureFilter(0, 0);
		const std::vector<uint8_t> Original = Draw(Context, Edge, Layer), OriginalNearest = Draw(Context, Nearest, Layer);
		std::vector<uint8_t> Modes[3];
		for (int Mode = 1; Mode <= 2; ++Mode)
		{
			Context.SetTextureFilter(Layer ? 0 : Mode, Layer ? Mode : 0);
			Modes[Mode] = Draw(Context, Edge, Layer);
			Require(IsWithin(Draw(Context, Flat, Layer), 99, 101), "a filter changed an even colour");
			Require(Draw(Context, Nearest, Layer) == OriginalNearest, "a filter smoothed a texture without smoothing");
			Context.SetTextureFilter(Layer ? Mode : 0, Layer ? 0 : Mode);
			Require(Draw(Context, Edge, Layer) == Original, "the filter of the world and of the interface are not separate");
		}
		Require(Modes[1] != Original && Modes[2] != Original && Modes[1] != Modes[2], "a filter has no effect");
		Require(IsWithin(Modes[2], 63, 193), "the edge adaptive filter went past the colours of the texture");
		const int Soft = CountBetween(Original, 70, 186), Sharp = CountBetween(Modes[2], 70, 186);
		if (Sharp * 4 > Soft * 3)
		{
			std::fprintf(stderr, "TextureFilterTests: layer %d, blended pixels %d, edge adaptive %d\n", Layer, Soft, Sharp);
			Require(false, "the edge adaptive filter did not sharpen the edge");
		}
	}
	Context.SetTextureFilter(0, 0);

	// Detail textures have a bias towards their smaller levels, which are gray here. Enlarged only the first level counts.
	const FVulkanTexture* Biased[2] = {};
	for (int Index = 0; Index < 2; ++Index)
	{
		std::vector<std::vector<uint8_t>> Mips = {MakeTexture(64, Stripes)};
		for (int Size = 32; Size; Size /= 2)
			Mips.push_back(MakeTexture(Size, Gray));
		FVulkanSamplerState State;
		State.LodBias = Index ? 0.8f : 0.f;
		Biased[Index] = Context.CreateTexture(64, 64, Mips[0].data(), Mips[0].size(), 0, State);
		Require(Biased[Index] && Context.AddTextureMips(Biased[Index], Mips), "levels were not added");
	}
	for (int Mode = 0; Mode <= 2; ++Mode)
	{
		Context.SetTextureFilter(Mode, 0);
		Require(Draw(Context, Biased[0], 0) == Draw(Context, Biased[1], 0), "a filter read a smaller level of a texture with a bias");
	}
	Context.SetTextureFilter(0, 0);

	// The bias of the lightmaps is a setting that can change at any time.
	{
		std::vector<std::vector<uint8_t>> Mips = {MakeTexture(1024, Stripes)};
		for (int Size = 512; Size; Size /= 2)
			Mips.push_back(MakeTexture(Size, Gray));
		const uint8_t White[] = {255, 255, 255, 255};
		const FVulkanTexture* Surface = Context.CreateTexture(1, 1, White, sizeof(White), 0);
		const FVulkanTexture* Lightmap = Context.CreateTexture(1024, 1024, Mips[0].data(), Mips[0].size(), 0);
		Require(Lightmap && Context.AddTextureMips(Lightmap, Mips), "levels were not added");
		for (int Step = 0; Step < 3; ++Step)
		{
			Context.SetDefaultTextureLodBias(Step == 1 ? -1.f : 0.f);
			const std::vector<uint8_t> Lit = Draw(Context, Surface, 0, 1.f, 1.f, Lightmap);
			Require(Step == 1 ? CountBetween(Lit, 5, 250) == 0 : IsWithin(Lit, 99, 101), "the bias of the lightmaps did not change");
		}
	}

	// Stripes along a surface seen at a flat angle: the smaller levels are gray.
	int Contrast[2] = {};
	for (int Index = 0; Index < 2; ++Index)
	{
		Context.SetAnisotropy(Index ? 16 : 1);
		std::vector<std::vector<uint8_t>> Mips = {MakeTexture(64, Stripes)};
		for (int Size = 32; Size; Size /= 2)
			Mips.push_back(MakeTexture(Size, Size > 16 ? Stripes : Gray));
		FVulkanSamplerState State;
		State.LodBias = 0.f;
		const FVulkanTexture* Texture = Context.CreateTexture(64, 64, Mips[0].data(), Mips[0].size(), 0, State);
		Require(Texture && Context.AddTextureMips(Texture, Mips), "levels were not added");
		for (uint8_t Value : Draw(Context, Texture, 0, ViewSize / 64.f, ViewSize / 64.f * 8.f))
			Contrast[Index] += std::abs(Value - 100) > 60;
	}
	Require(Contrast[0] == 0 && Contrast[1] > ViewSize * ViewSize / 2, "anisotropy did not keep the detail");

	// An upscaled texture as the renderers upload it.
#ifdef AVARIS_TEST_GLES
	const bool HasBC7 = Context.HasBC7Textures();
#else
	const bool HasBC7 = true;
#endif
	if (HasBC7)
	{
		FTextureUpscaleJob Job;
		Job.Width = Job.Height = 16;
		Job.Mips = {DiagonalPixels};
		UpscaleTexture(Job);
		const FVulkanTexture* Upscaled = Context.CreateCompressedTexture(Job.Width, Job.Height, VK_FORMAT_BC7_UNORM_BLOCK, Job.Mips[0].data(), Job.Mips[0].size(), 0);
		Require(Upscaled && Context.AddTextureMips(Upscaled, Job.Mips), "the upscaled texture was not accepted");
		const std::vector<uint8_t> Original = Draw(Context, Edge, 1), Result = Draw(Context, Upscaled, 1);
		Require(IsWithin(Result, 60, 196), "compression changed the colours of the upscaled texture");
		int Far = 0;
		for (size_t Index = 0; Index < Result.size(); ++Index)
			Far += std::abs(Result[Index] - Original[Index]) > 70;
		Require(Far == 0, "the upscaled texture is shifted");
		Require(CountBetween(Result, 70, 186) * 4 < CountBetween(Original, 70, 186) * 3, "the upscaled texture is not sharper");
	}
	else
		std::puts("TextureFilterTests: no BC7 textures here, their upload is not checked");

	Context.Shutdown();
	SDL_DestroyWindow(Window);
	SDL_Quit();
	if (Valid)
		std::puts("TextureFilterTests: filters, anisotropy and upscaling passed");
	return Valid ? 0 : 1;
}
