#ifndef AVARIS_TEST_GLES
#define private public
#include "VulkanContext.h"
#undef private
#endif

#include <SDL3/SDL.h>
#include <stdio.h>

// The same frames are checked on both renderers. VULKAN_ONLY holds checks of Vulkan objects.
#ifdef AVARIS_TEST_GLES
#include "GLESTestContext.h"
#define VULKAN_ONLY(...) true
#define BITMAP_FILE "OpenGLTests.bmp"
#else
#define VULKAN_ONLY(...) (__VA_ARGS__)
#define BITMAP_FILE "VulkanTests.bmp"
#endif

// OpenGL drivers may round a value halfway between two bytes either way.
static bool SameByte(int Value, int Expected)
{
#ifdef AVARIS_TEST_GLES
	return Value >= Expected - 1 && Value <= Expected + 1;
#else
	return Value == Expected;
#endif
}

static bool SameBytes(const uint8_t* Values, const uint8_t* Expected, size_t Count)
{
	for (size_t Index = 0; Index < Count; ++Index)
		if (!SameByte(Values[Index], Expected[Index]))
			return false;
	return true;
}

static void AddDepthTriangle(FVulkanFrame& Frame, float Depth, const float Tint[4], int DepthTest = 1, int DepthWrite = 1)
{
	const uint32_t FirstVertex = Frame.Vertices.size();
	for (int Index = 0; Index < 3; ++Index)
	{
		FVulkanVertex Vertex = {};
		Vertex.Position[0] = Index == 1 ? 3.f : -1.f;
		Vertex.Position[1] = Index == 2 ? 3.f : -1.f;
		Vertex.Position[2] = Depth;
		Vertex.Position[3] = 1.f;
		Vertex.Color = 0xffffffffU;
		Frame.Vertices.push_back(Vertex);
		Frame.Indices.push_back(FirstVertex + Index);
	}
	FVulkanDrawCall Call;
	Call.FirstIndex = Frame.Indices.size() - 3;
	Call.IndexCount = 3;
	Call.VertexCount = 3;
	Call.DepthTest = DepthTest;
	Call.DepthWrite = DepthWrite;
	for (int Index = 0; Index < 4; ++Index)
		Call.Tint[Index] = Tint[Index];
	Frame.DrawCalls.push_back(Call);
}

int main()
{
	if (!SDL_Init(SDL_INIT_VIDEO))
	{
		fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
		return 1;
	}
	const uint8_t BMPSample[] = {10, 20, 30, 40};
	char* Directory = SDL_GetCurrentDirectory();
	std::string BMPPath = Directory;
	BMPPath += "/" BITMAP_FILE;
	SDL_free(Directory);
	const bool Saved = VulkanSaveBMP(BMPPath.c_str(), 1, 1, BMPSample);
	SDL_Surface* Loaded = Saved ? SDL_LoadBMP(BMPPath.c_str()) : nullptr;
	uint8_t R = 0, G = 0, B = 0, A = 0;
	const bool Read = Loaded && SDL_ReadSurfacePixel(Loaded, 0, 0, &R, &G, &B, &A);
	if (Loaded)
		SDL_DestroySurface(Loaded);
	remove(BMPPath.c_str());
	if (!Read || R != 30 || G != 20 || B != 10 || A != 255)
	{
		fprintf(stderr, "Unexpected BMP round-trip pixel: RGBA=%u,%u,%u,%u; expected 30,20,10 without alpha\n", R, G, B, A);
		SDL_Quit();
		return 1;
	}

	SDL_Window* Window = SDL_CreateWindow(
		"Avaris Vulkan test", 1280, 720, SDL_WINDOW_VULKAN | SDL_WINDOW_HIDDEN);
	if (!Window)
	{
		fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
		SDL_Quit();
		return 1;
	}

	FVulkanContext Context;
	if (!Context.Initialize(Window))
	{
		fprintf(stderr, "Vulkan initialization failed: %s\n", Context.GetError());
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}

	std::vector<uint8_t> Pixels;
	if (Context.ReadPixels(Pixels))
	{
		fprintf(stderr, "Unrequested Vulkan readback unexpectedly succeeded\n");
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}
	std::array<std::vector<std::vector<uint8_t>>, 6> CubeFaces;
	const uint8_t CubeColors[6][4] = {
		{255, 0, 0, 255}, {0, 255, 0, 255}, {0, 0, 255, 255},
		{255, 255, 0, 255}, {255, 0, 255, 255}, {0, 255, 255, 255}};
	for (int Face = 0; Face < 6; ++Face)
	{
		CubeFaces[Face].resize(2);
		CubeFaces[Face][0].resize(2 * 2 * 4);
		for (int Pixel = 0; Pixel < 4; ++Pixel)
			memcpy(CubeFaces[Face][0].data() + Pixel * 4, CubeColors[Face], 4);
		CubeFaces[Face][1] = {static_cast<uint8_t>(40 + Face), static_cast<uint8_t>(50 + Face), static_cast<uint8_t>(60 + Face), 255};
	}
	FVulkanSamplerState CubemapSampler;
	CubemapSampler.LodBias = 1.f;
	CubemapSampler.MaxLod = 1.f;
	const FVulkanTexture* CubeTexture = Context.CreateCubeTexture(2, CubeFaces, 1, CubemapSampler);
	if (!CubeTexture || !CubeTexture->CubeCompatible || !VULKAN_ONLY(CubeTexture->ArrayLayers == 6) || CubeTexture->MipCount != 2 ||
		CubeTexture->Pixels.size() != 6 * 2 * 2 * 4 || CubeTexture->AdditionalMips.size() != 6 * 4)
	{
		fprintf(stderr, "Cubemap upload failed: texture=%p cube=%d mips=%u baseBytes=%llu extraBytes=%llu error=%s\n", CubeTexture,
			CubeTexture ? CubeTexture->CubeCompatible : 0, CubeTexture ? CubeTexture->MipCount : 0,
			(unsigned long long)(CubeTexture ? CubeTexture->Pixels.size() : 0), (unsigned long long)(CubeTexture ? CubeTexture->AdditionalMips.size() : 0), Context.GetError());
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}
	for (int Face = 0; Face < 6; ++Face)
		if (memcmp(CubeTexture->Pixels.data() + Face * 2 * 2 * 4, CubeColors[Face], 4) != 0 ||
			memcmp(CubeTexture->AdditionalMips.data() + Face * 4, CubeFaces[Face][1].data(), 4) != 0)
		{
			fprintf(stderr, "Cubemap face %d base/mip order or content mismatch\n", Face);
			Context.Shutdown();
			SDL_DestroyWindow(Window);
			SDL_Quit();
			return 1;
		}
	Context.RequestReadback();
	if (!Context.Present() || !VULKAN_ONLY(CubeTexture->Image != VK_NULL_HANDLE && CubeTexture->View != VK_NULL_HANDLE &&
		CubeTexture->Sampler != VK_NULL_HANDLE) || !Context.ReadPixels(Pixels))
	{
		fprintf(stderr, "Cubemap upload failed: %s\n", Context.GetError());
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}
	const uint8_t CubeBaseColor[] = {0, 64, 0, 255};
	const FVulkanTexture* CubeBaseTexture = Context.CreateTexture(1, 1, CubeBaseColor, sizeof(CubeBaseColor), 0);
	FVulkanSamplerState BaseOnlyCubeSampler;
	BaseOnlyCubeSampler.MaxLod = 0.f;
	const FVulkanTexture* BaseOnlyCube = Context.CreateCubeTexture(2, CubeFaces, 2, BaseOnlyCubeSampler);
	const size_t CubeSampleCenter = (720 / 2 * 1280 + 1280 / 2) * 4;
	FVulkanFrame CubeSampleFrame;
	for (int VertexIndex = 0; VertexIndex < 3; ++VertexIndex)
	{
		FVulkanVertex Vertex{};
		Vertex.Position[0] = VertexIndex == 1 ? 3.f : -1.f;
		Vertex.Position[1] = VertexIndex == 2 ? 3.f : -1.f;
		Vertex.Position[2] = 0.2f;
		Vertex.Position[3] = 1.f;
		Vertex.Color = 0xffffffffU;
		Vertex.ReflectionDirection[0] = 1.f;
		Vertex.ReflectionDirection[1] = VertexIndex == 1 ? 30000.f : -10000.f;
		Vertex.ReflectionDirection[2] = VertexIndex == 2 ? 30000.f : -10000.f;
		CubeSampleFrame.Vertices.push_back(Vertex);
		CubeSampleFrame.Indices.push_back(VertexIndex);
	}
	FVulkanDrawCall CubeSampleCall;
	CubeSampleCall.IndexCount = 3;
	CubeSampleCall.VertexCount = 3;
	CubeSampleCall.DepthTest = 0;
	CubeSampleCall.DepthWrite = 0;
	CubeSampleCall.Texture = CubeBaseTexture;
	CubeSampleCall.MaterialFlags = VMF_CubeSpecular;
	CubeSampleCall.ReflectionCubeTexture = CubeTexture;
	CubeSampleFrame.DrawCalls.push_back(CubeSampleCall);
	Context.RequestReadback();
	CubeSampleFrame.DrawCalls.back().ReflectionCubeTexture = BaseOnlyCube;
	Context.RequestReadback();
	const bool BaseMipRendered = Context.Render(CubeSampleFrame);
	std::vector<uint8_t> BaseMipPixels;
	const bool BaseMipRead = BaseMipRendered && Context.ReadPixels(BaseMipPixels);
	CubeSampleFrame.DrawCalls.back().ReflectionCubeTexture = CubeTexture;
	Context.RequestReadback();
	const bool CubeRendered = Context.Render(CubeSampleFrame);
	const bool CubeRead = CubeRendered && Context.ReadPixels(Pixels);
	if (!BaseMipRead || !CubeRead ||
		(Pixels[CubeSampleCenter] == BaseMipPixels[CubeSampleCenter] && Pixels[CubeSampleCenter + 1] == BaseMipPixels[CubeSampleCenter + 1] &&
			Pixels[CubeSampleCenter + 2] == BaseMipPixels[CubeSampleCenter + 2]))
	{
		fprintf(stderr, "Cubemap mip-biased sample did not differ from the base-only sampler: base BGR=%u,%u,%u mip BGR=%u,%u,%u rendered=%d read=%d error=%s\n",
			BaseMipRead && BaseMipPixels.size() > CubeSampleCenter + 2 ? BaseMipPixels[CubeSampleCenter] : 0,
			BaseMipRead && BaseMipPixels.size() > CubeSampleCenter + 2 ? BaseMipPixels[CubeSampleCenter + 1] : 0,
			BaseMipRead && BaseMipPixels.size() > CubeSampleCenter + 2 ? BaseMipPixels[CubeSampleCenter + 2] : 0,
			CubeRead && Pixels.size() > CubeSampleCenter + 2 ? Pixels[CubeSampleCenter] : 0, CubeRead && Pixels.size() > CubeSampleCenter + 2 ? Pixels[CubeSampleCenter + 1] : 0, CubeRead && Pixels.size() > CubeSampleCenter + 2 ? Pixels[CubeSampleCenter + 2] : 0, CubeRendered, CubeRead,
			Context.GetError());
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}
	for (FVulkanVertex& Vertex : CubeSampleFrame.Vertices)
	{
		Vertex.ReflectionDirection[0] = 0.f;
		Vertex.ReflectionDirection[1] = 0.f;
		Vertex.ReflectionDirection[2] = -1.f;
	}
	Context.RequestReadback();
	if (!Context.Render(CubeSampleFrame) || !Context.ReadPixels(Pixels) ||
		!SameByte(Pixels[CubeSampleCenter], CubeColors[5][0]) || !SameByte(Pixels[CubeSampleCenter + 1], CubeColors[5][1]) || !SameByte(Pixels[CubeSampleCenter + 2], CubeColors[5][2]))
	{
		fprintf(stderr, "Cubemap -Z face mapping mismatch: BGR=%u,%u,%u expected=%u,%u,%u\n", Pixels[CubeSampleCenter], Pixels[CubeSampleCenter + 1], Pixels[CubeSampleCenter + 2],
			CubeColors[5][0], CubeColors[5][1], CubeColors[5][2]);
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}

	for (int Frame = 0; Frame < 3; ++Frame)
	{
		if (Frame == 2)
			Context.RequestReadback();
		if (!Context.Present())
		{
			fprintf(stderr, "Vulkan present failed: %s\n", Context.GetError());
			Context.Shutdown();
			SDL_DestroyWindow(Window);
			SDL_Quit();
			return 1;
		}
	}
	if (!Context.ReadPixels(Pixels) || Pixels.size() != 1280 * 720 * 4 ||
		Pixels[0] < 15 || Pixels[0] > 18 || Pixels[1] < 7 || Pixels[1] > 10 ||
		Pixels[2] < 4 || Pixels[2] > 7 || !SameByte(Pixels[3], 255))
	{
		fprintf(stderr, "Unexpected Vulkan clear pixel: size=%llu BGRA=%u,%u,%u,%u\n",
			(unsigned long long)Pixels.size(), Pixels.size() > 3 ? Pixels[0] : 0,
			Pixels.size() > 3 ? Pixels[1] : 0, Pixels.size() > 3 ? Pixels[2] : 0,
			Pixels.size() > 3 ? Pixels[3] : 0);
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}
#ifndef AVARIS_TEST_GLES
	if (Context.RenderSemaphores.size() != Context.Images.size() || Context.ImageLayouts.size() != Context.Images.size())
	{
		fprintf(stderr, "Swapchain synchronization resources do not match the image count\n");
		return 1;
	}
	for (size_t Index = 0; Index < Context.Images.size(); ++Index)
	{
		if (Context.RenderSemaphores[Index] == VK_NULL_HANDLE || Context.ImageLayouts[Index] != VK_IMAGE_LAYOUT_PRESENT_SRC_KHR)
		{
			fprintf(stderr, "Invalid presentation semaphore or tracked image layout at index %llu\n", (unsigned long long)Index);
			return 1;
		}
		for (size_t Other = Index + 1; Other < Context.Images.size(); ++Other)
			if (Context.RenderSemaphores[Index] == Context.RenderSemaphores[Other])
			{
				fprintf(stderr, "Two swapchain images share a presentation semaphore\n");
				return 1;
			}
	}
#endif
	FVulkanFrame Geometry;
	const uint32_t Color = 200 | (40 << 8) | (10 << 16) | (255 << 24);
	Geometry.Vertices = {
		{{-1.f, 1.f, 0.f, 1.f}, Color, {0.f, 0.f}},
		{{3.f, 1.f, 0.f, 1.f}, Color, {0.f, 0.f}},
		{{-1.f, -3.f, 0.f, 1.f}, Color, {0.f, 0.f}},
	};
	Geometry.Indices = {0, 1, 2};
	Geometry.DrawCalls.push_back(FVulkanDrawCall());
	Geometry.DrawCalls.back().IndexCount = 3;
	Context.RequestReadback();
	if (!Context.Render(Geometry) || !Context.ReadPixels(Pixels))
	{
		fprintf(stderr, "Vulkan geometry render/readback failed: %s\n", Context.GetError());
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}
	const size_t Center = ((720 / 2) * 1280 + 640) * 4;
	if (!SameByte(Pixels[Center], 200) || !SameByte(Pixels[Center + 1], 40) || !SameByte(Pixels[Center + 2], 10) || !SameByte(Pixels[Center + 3], 255))
	{
		fprintf(stderr, "Unexpected Vulkan geometry pixel: BGRA=%u,%u,%u,%u\n",
			Pixels[Center], Pixels[Center + 1], Pixels[Center + 2], Pixels[Center + 3]);
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}
	FVulkanFrame BiasedGeometry = Geometry;
	BiasedGeometry.DrawCalls.back().DepthBias = 1;
#ifndef AVARIS_TEST_GLES
	const size_t UnbiasedPipelineCount = Context.Pipelines.size();
#endif
	Context.RequestReadback();
	if (!Context.Render(BiasedGeometry) || !Context.ReadPixels(Pixels) || !SameByte(Pixels[Center], 200) ||
		!SameByte(Pixels[Center + 1], 40) || !SameByte(Pixels[Center + 2], 10) || !VULKAN_ONLY(Context.Pipelines.size() > UnbiasedPipelineCount))
	{
		fprintf(stderr, "Depth bias did not preserve rendering and create distinct pipeline state\n");
		return 1;
	}
	FVulkanFrame DepthBiasOutcome;
	const float DepthRed[4] = {1.f, 0.f, 0.f, 1.f};
	const float DepthGreen[4] = {0.f, 1.f, 0.f, 1.f};
	for (int Write : {0, 1})
	{
		FVulkanFrame DepthReset;
		AddDepthTriangle(DepthReset, 0.25f, DepthRed);
		AddDepthTriangle(DepthReset, 1.f, DepthRed, 0, Write);
		DepthReset.DrawCalls.back().ColorWriteEnable = 0;
		AddDepthTriangle(DepthReset, 0.75f, DepthGreen);
		Context.RequestReadback();
		if (!Context.Render(DepthReset) || !Context.ReadPixels(Pixels))
			return 1;
		if (!SameByte(Pixels[Center], 0) || !SameByte(Pixels[Center + 1], (Write ? 255 : 0)) || !SameByte(Pixels[Center + 2], (Write ? 0 : 255)))
		{
			fprintf(stderr, "Depth comparison disabled, write=%d: BGR=%u,%u,%u; expected %s\n", Write,
				Pixels[Center], Pixels[Center + 1], Pixels[Center + 2], Write ? "green" : "red");
			return 1;
		}
	}
	AddDepthTriangle(DepthBiasOutcome, 0.5f, DepthRed);
	AddDepthTriangle(DepthBiasOutcome, 0.50005f, DepthGreen);
	DepthBiasOutcome.DrawCalls.back().DepthBias = 1;
	Context.RequestReadback();
	if (!Context.Render(DepthBiasOutcome) || !Context.ReadPixels(Pixels) ||
		!SameByte(Pixels[Center], 0) || !SameByte(Pixels[Center + 1], 255) || !SameByte(Pixels[Center + 2], 0))
	{
		fprintf(stderr, "Biased nearer-depth outcome is incorrect: BGR=%u,%u,%u; expected green\n",
			Pixels[Center], Pixels[Center + 1], Pixels[Center + 2]);
		return 1;
	}
#ifndef AVARIS_TEST_GLES
	if (Context.GetPipeline(0, 0, 1, 1, 1, FVulkanContext::PASS_Direct, nullptr, 2, 0) ==
		Context.GetPipeline(0, 0, 1, 1, 1, FVulkanContext::PASS_Direct, nullptr, 2, 256))
	{
		fprintf(stderr, "Depth-bias pipeline key aliases unbiased and 256-biased draws\n");
		return 1;
	}
#endif
	if (!Context.SetAntiAliasingMode(0))
	{
		fprintf(stderr, "Unable to disable AA for write-mask checks\n");
		return 1;
	}
	const int ExpectedWriteMasks[4] = {0, 2, 3, 1};
	for (int Mask = 0; Mask < 4; ++Mask)
	{
		FVulkanFrame Writes;
		Writes.ClearColor[0] = 10.f / 255.f;
		Writes.ClearColor[1] = 20.f / 255.f;
		Writes.ClearColor[2] = 30.f / 255.f;
		Writes.ClearColor[3] = 37.f / 255.f;
		const float WriteColor[4] = {200.f / 255.f, 40.f / 255.f, 10.f / 255.f, 90.f / 255.f};
		AddDepthTriangle(Writes, 0.f, WriteColor, 0, 0);
		Writes.DrawCalls.back().ColorWriteEnable = ExpectedWriteMasks[Mask];
		const uint8_t Expected[4][4] = {{30, 20, 10, 37}, {10, 40, 200, 37}, {30, 20, 10, 90}, {10, 40, 200, 90}};
		Context.RequestReadback();
		const bool WriteRendered = Context.Render(Writes);
		const bool WriteRead = WriteRendered && Context.ReadPixels(Pixels);
		if (!WriteRead || !SameByte(Pixels[Center], Expected[Mask][0]) || !SameByte(Pixels[Center + 1], Expected[Mask][1]) ||
			!SameByte(Pixels[Center + 2], Expected[Mask][2]) || !SameByte(Pixels[Center + 3], Expected[Mask][3]))
		{
			fprintf(stderr, "Vulkan write mask %d produced BGRA=%u,%u,%u,%u; expected %u,%u,%u,%u\n", Mask,
				Pixels[Center], Pixels[Center + 1], Pixels[Center + 2], Pixels[Center + 3],
				Expected[Mask][0], Expected[Mask][1], Expected[Mask][2], Expected[Mask][3]);
			Context.Shutdown();
			SDL_DestroyWindow(Window);
			SDL_Quit();
			return 1;
		}
	}
	if (!Context.SetAntiAliasingMode(1))
	{
		fprintf(stderr, "Unable to restore FXAA after write-mask checks\n");
		return 1;
	}

	for (int CullCase = 0; CullCase < 6; ++CullCase)
	{
		FVulkanFrame Culled;
		Culled.ClearColor[0] = Culled.ClearColor[1] = Culled.ClearColor[2] = 0.f;
		Culled.ClearColor[3] = 1.f;
		Culled.Vertices = Geometry.Vertices;
		Culled.Indices = Geometry.Indices;
		const bool Reversed = CullCase >= 3;
		if (Reversed)
			std::swap(Culled.Indices[1], Culled.Indices[2]);
		Culled.DrawCalls.push_back(FVulkanDrawCall());
		FVulkanDrawCall& Call = Culled.DrawCalls.back();
		Call.IndexCount = 3;
		const int CullModes[] = {0, 1, 2}; // ECullMode: CM_CW=0, CM_CCW=1, CM_None=2
		Call.CullMode = CullModes[CullCase % 3];
		Call.Tint[0] = Call.Tint[1] = Call.Tint[2] = Call.Tint[3] = 1.f;
		Context.RequestReadback();
		const bool CulledRender = Context.Render(Culled);
		const bool CulledRead = CulledRender && Context.ReadPixels(Pixels);
		const bool Visible = CulledRead && Pixels[Center] == 200 && Pixels[Center + 1] == 40 && Pixels[Center + 2] == 10;
		const bool Cleared = CulledRead && Pixels[Center] == 0 && Pixels[Center + 1] == 0 && Pixels[Center + 2] == 0;
		const bool ExpectVisible = Call.CullMode == 2 || (Call.CullMode == 0) == Reversed;
		if (!CulledRead || (ExpectVisible ? !Visible : !Cleared))
		{
			fprintf(stderr, "Vulkan cull mismatch: mode=%d reversed=%d expected=%d BGR=%u,%u,%u\n", Call.CullMode, Reversed, ExpectVisible,
				Pixels.size() > Center + 2 ? Pixels[Center] : 0, Pixels.size() > Center + 2 ? Pixels[Center + 1] : 0,
				Pixels.size() > Center + 2 ? Pixels[Center + 2] : 0);
			Context.Shutdown();
			SDL_DestroyWindow(Window);
			SDL_Quit();
			return 1;
		}
	}

#ifndef AVARIS_TEST_GLES
	VkBuffer ReusedGeometryBuffer = Context.FrameVertexBuffer.Buffer;
	VkBuffer ReusedIndexBuffer = Context.FrameIndexBuffer.Buffer;
	Context.RequestReadback();
	if (!Context.Render(Geometry) || !Context.ReadPixels(Pixels) || Context.FrameVertexBuffer.Buffer != ReusedGeometryBuffer ||
		Context.FrameIndexBuffer.Buffer != ReusedIndexBuffer)
	{
		fprintf(stderr, "Default-frame vertex buffer was not reused after the frame fence\n");
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}
#endif

	for (int Index = 0; Index < 3; ++Index)
	{
		FVulkanVertex HiddenVertex = Geometry.Vertices[Index];
		HiddenVertex.Color = 0xffffffffU;
		Geometry.Vertices.push_back(HiddenVertex);
	}
	FVulkanDrawCall HiddenCall = Geometry.DrawCalls.back();
	HiddenCall.FirstVertex = 3;
	HiddenCall.ColorWriteEnable = 0;
	Geometry.DrawCalls.push_back(HiddenCall);
	Context.RequestReadback();
	if (!Context.Render(Geometry) || !Context.ReadPixels(Pixels) ||
		!SameByte(Pixels[Center], 200) || !SameByte(Pixels[Center + 1], 40) || !SameByte(Pixels[Center + 2], 10) || !SameByte(Pixels[Center + 3], 255))
	{
		fprintf(stderr, "Color-disabled draw overwrote the previous pixel: BGRA=%u,%u,%u,%u\n",
			Pixels[Center], Pixels[Center + 1], Pixels[Center + 2], Pixels[Center + 3]);
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}

	Geometry.DrawCalls.pop_back();
	Geometry.Indices.push_back(3);
	Geometry.Indices.push_back(4);
	Geometry.Indices.push_back(5);
	FVulkanDrawCall SecondIndexedCall = Geometry.DrawCalls.back();
	SecondIndexedCall.FirstVertex = 0;
	SecondIndexedCall.FirstIndex = 3;
	Geometry.DrawCalls.push_back(SecondIndexedCall);
	Context.RequestReadback();
	if (!Context.Render(Geometry) || !Context.ReadPixels(Pixels) ||
		!SameByte(Pixels[Center], 255) || !SameByte(Pixels[Center + 1], 255) || !SameByte(Pixels[Center + 2], 255))
	{
		fprintf(stderr, "Second indexed draw did not honor its indices: BGRA=%u,%u,%u,%u; expected white\n",
			Pixels[Center], Pixels[Center + 1], Pixels[Center + 2], Pixels[Center + 3]);
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}
#ifndef AVARIS_TEST_GLES
	if (Context.FrameVertexBuffer.Capacity < Geometry.Vertices.size() * sizeof(FVulkanVertex) ||
		Context.FrameIndexBuffer.Capacity < Geometry.Indices.size() * sizeof(uint32_t))
	{
		fprintf(stderr, "Persistent frame buffers did not grow for expanded geometry\n");
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}
#endif
	Geometry.DrawCalls.pop_back();
	const uint8_t BC1Red[8] = {0x00, 0xf8, 0x1f, 0x00, 0, 0, 0, 0};
	for (FVulkanVertex& Vertex : Geometry.Vertices)
		Vertex.Color = 0xffffffffU;
	const FVulkanTexture* Compressed = Context.CreateCompressedTexture(4, 4, VK_FORMAT_BC1_RGBA_UNORM_BLOCK, BC1Red, sizeof(BC1Red), 0);
	if (!Compressed)
	{
		fprintf(stderr, "Unable to create BC1 texture: %s\n", Context.GetError());
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}
	Geometry.DrawCalls.back().Texture = Compressed;
	Context.RequestReadback();
	if (!Context.Render(Geometry) || !Context.ReadPixels(Pixels) ||
		!SameByte(Pixels[Center], 0) || !SameByte(Pixels[Center + 1], 0) || !SameByte(Pixels[Center + 2], 255) || !SameByte(Pixels[Center + 3], 255))
	{
		fprintf(stderr, "Unexpected BC1 pixel: BGRA=%u,%u,%u,%u\n",
			Pixels[Center], Pixels[Center + 1], Pixels[Center + 2], Pixels[Center + 3]);
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}

	const uint8_t BC1TransparentBlack[8] = {0x00, 0x00, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
	const FVulkanTexture* OpaqueBlack = Context.CreateCompressedTexture(4, 4, VK_FORMAT_BC1_RGB_UNORM_BLOCK, BC1TransparentBlack, sizeof(BC1TransparentBlack), 0);
	Geometry.DrawCalls.back().Texture = OpaqueBlack;
	Context.RequestReadback();
	if (!OpaqueBlack || !Context.Render(Geometry) || !Context.ReadPixels(Pixels) ||
		!SameByte(Pixels[Center], 0) || !SameByte(Pixels[Center + 1], 0) || !SameByte(Pixels[Center + 2], 0) || !SameByte(Pixels[Center + 3], 255))
	{
		fprintf(stderr, "Unexpected BC1 opaque-black pixel: BGRA=%u,%u,%u,%u; expected 0,0,0,255\n",
			Pixels[Center], Pixels[Center + 1], Pixels[Center + 2], Pixels[Center + 3]);
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}

	const uint8_t BC2Red[16] = {0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x00, 0xf8, 0x1f, 0x00, 0, 0, 0, 0};
	const FVulkanTexture* BC2Texture = Context.CreateCompressedTexture(4, 4, VK_FORMAT_BC2_UNORM_BLOCK, BC2Red, sizeof(BC2Red), 0);
	Geometry.DrawCalls.back().Texture = BC2Texture;
	Context.RequestReadback();
	if (!BC2Texture || !Context.Render(Geometry) || !Context.ReadPixels(Pixels) ||
		!SameByte(Pixels[Center], 0) || !SameByte(Pixels[Center + 1], 0) || !SameByte(Pixels[Center + 2], 255) || !SameByte(Pixels[Center + 3], 255))
	{
		fprintf(stderr, "Unexpected BC2 pixel: BGRA=%u,%u,%u,%u\n", Pixels[Center], Pixels[Center + 1], Pixels[Center + 2], Pixels[Center + 3]);
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}
	if (!Context.SetAntiAliasingMode(0))
	{
		fprintf(stderr, "Unable to disable AA for the BC2 alpha check: %s\n", Context.GetError());
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}
	const uint8_t BC2Alpha[16] = {0x00, 0xff, 0x00, 0xff, 0x00, 0xff, 0x00, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
	const FVulkanTexture* BC2AlphaTexture = Context.CreateCompressedTexture(4, 4, VK_FORMAT_BC2_UNORM_BLOCK, BC2Alpha, sizeof(BC2Alpha), 0);
	Geometry.DrawCalls.back().Texture = BC2AlphaTexture;
	Geometry.DrawCalls.back().BlendMode = 2;
	Context.RequestReadback();
	const bool BC2Rendered = Context.Render(Geometry);
	const bool BC2Read = BC2Rendered && Context.ReadPixels(Pixels);
	if (!BC2AlphaTexture || !BC2Read ||
		Pixels[Center + 3] == 0 || Pixels[Center + 3] == 255)
	{
		fprintf(stderr, "BC2 explicit alpha was not preserved: BGRA=%u,%u,%u,%u texture=%p format=%d rendered=%d read=%d error=%s\n", Pixels[Center], Pixels[Center + 1], Pixels[Center + 2], Pixels[Center + 3], BC2AlphaTexture, BC2AlphaTexture ? BC2AlphaTexture->Format : -1, BC2Rendered, BC2Read, Context.GetError());
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}
	Geometry.DrawCalls.back().BlendMode = 0;
	if (!Context.SetAntiAliasingMode(1))
	{
		fprintf(stderr, "Unable to restore FXAA after the BC2 alpha check: %s\n", Context.GetError());
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}

	const uint8_t BC3Red[16] = {0xff, 0xff, 0, 0, 0, 0, 0, 0, 0x00, 0xf8, 0x1f, 0x00, 0, 0, 0, 0};
	const FVulkanTexture* BC3Texture = Context.CreateCompressedTexture(4, 4, VK_FORMAT_BC3_UNORM_BLOCK, BC3Red, sizeof(BC3Red), 0);
	Geometry.DrawCalls.back().Texture = BC3Texture;
	Context.RequestReadback();
	if (!BC3Texture || !Context.Render(Geometry) || !Context.ReadPixels(Pixels) ||
		!SameByte(Pixels[Center], 0) || !SameByte(Pixels[Center + 1], 0) || !SameByte(Pixels[Center + 2], 255) || !SameByte(Pixels[Center + 3], 255))
	{
		fprintf(stderr, "Unexpected BC3 pixel: BGRA=%u,%u,%u,%u\n", Pixels[Center], Pixels[Center + 1], Pixels[Center + 2], Pixels[Center + 3]);
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}

	const uint8_t Pink[] = {32, 128, 255, 255};
	const FVulkanTexture* Uncompressed = Context.CreateTexture(1, 1, Pink, sizeof(Pink), 0);
	Geometry.DrawCalls.back().Texture = Uncompressed;
	Context.RequestReadback();
	if (!Uncompressed || !Context.Render(Geometry) || !Context.ReadPixels(Pixels) ||
		!SameByte(Pixels[Center], 32) || !SameByte(Pixels[Center + 1], 128) || !SameByte(Pixels[Center + 2], 255) || !SameByte(Pixels[Center + 3], 255))
	{
		fprintf(stderr, "Unexpected uncompressed pixel: BGRA=%u,%u,%u,%u\n",
			Pixels[Center], Pixels[Center + 1], Pixels[Center + 2], Pixels[Center + 3]);
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}

	const uint8_t Backdrop[] = {10, 20, 30, 255};
	const uint8_t TranslucentColor[] = {20, 30, 40, 128};
	const FVulkanTexture* BackdropTexture = Context.CreateTexture(1, 1, Backdrop, sizeof(Backdrop), 0);
	const FVulkanTexture* TranslucentTexture = Context.CreateTexture(1, 1, TranslucentColor, sizeof(TranslucentColor), 0);
	Geometry.DrawCalls.back().Texture = BackdropTexture;
	FVulkanDrawCall BlendCall = Geometry.DrawCalls.back();
	BlendCall.Texture = TranslucentTexture;
	BlendCall.BlendMode = 4;
	Geometry.DrawCalls.push_back(BlendCall);
	Context.RequestReadback();
	if (!Context.Render(Geometry) || !Context.ReadPixels(Pixels) ||
		!SameByte(Pixels[Center], 30) || !SameByte(Pixels[Center + 1], 50) || !SameByte(Pixels[Center + 2], 70))
	{
		fprintf(stderr, "Unexpected translucent pixel: BGRA=%u,%u,%u,%u; expected 30,50,70,255\n",
			Pixels[Center], Pixels[Center + 1], Pixels[Center + 2], Pixels[Center + 3]);
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}

	Geometry.DrawCalls.back().BlendMode = 6;
	Context.RequestReadback();
	if (!Context.Render(Geometry) || !Context.ReadPixels(Pixels) ||
		Pixels[Center] < 28 || Pixels[Center] > 30 ||
		Pixels[Center + 1] < 46 || Pixels[Center + 1] > 49 ||
		Pixels[Center + 2] < 63 || Pixels[Center + 2] > 66)
	{
		fprintf(stderr, "Unexpected brighten pixel: BGRA=%u,%u,%u,%u; expected approximately 29,48,65,255\n",
			Pixels[Center], Pixels[Center + 1], Pixels[Center + 2], Pixels[Center + 3]);
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}

	if (!Context.SetAntiAliasingMode(0))
		return 1;
	FVulkanFrame ProjectorModulation;
	const float ProjectorBackdrop[] = {0.6f, 0.4f, 0.2f, 1.f};
	AddDepthTriangle(ProjectorModulation, 0.5f, ProjectorBackdrop, 0, 0);
	const uint8_t ProjectorPixel[] = {32, 64, 192, 77};
	const FVulkanTexture* ProjectorTexture = Context.CreateTexture(1, 1, ProjectorPixel, sizeof(ProjectorPixel), 0);
	if (!ProjectorTexture)
		return 1;
	for (int Alpha : {0, 128, 255})
	{
		FVulkanFrame Modulated = ProjectorModulation;
		const float WhiteTint[] = {1.f, 1.f, 1.f, 1.f};
		AddDepthTriangle(Modulated, 0.5f, WhiteTint, 0, 0);
		for (size_t Vertex = Modulated.Vertices.size() - 3; Vertex < Modulated.Vertices.size(); ++Vertex)
			Modulated.Vertices[Vertex].Color = (uint32_t(Alpha) << 24) | 0x001a4d00U;
		FVulkanDrawCall& Call = Modulated.DrawCalls.back();
		Call.Texture = ProjectorTexture;
		Call.MaterialFlags = VMF_StaticProjectorModulate;
		Call.BlendMode = 1;
		Context.RequestReadback();
		if (!Context.Render(Modulated) || !Context.ReadPixels(Pixels))
			return 1;
		for (int Channel = 0; Channel < 3; ++Channel)
		{
			const float Source = 127.f + (ProjectorPixel[Channel] - 127.f) * Alpha / 255.f;
			const float Expected = ProjectorBackdrop[2 - Channel] * Source * 2.f;
			if (Pixels[Center + Channel] < Expected - 1.5f || Pixels[Center + Channel] > Expected + 1.5f)
			{
				fprintf(stderr, "Static modulated projector attenuation %d channel %d was %u; expected %.2f\n",
					Alpha, Channel, Pixels[Center + Channel], Expected);
				return 1;
			}
		}
	}

	const uint8_t GradientPixel[] = {255, 255, 255, 128};
	const FVulkanTexture* GradientTexture = Context.CreateTexture(1, 1, GradientPixel, sizeof(GradientPixel), 0);
	if (!GradientTexture)
		return 1;
	for (float Facing : {-1.f, 0.6f, 1.f})
	{
		FVulkanFrame DynamicProjector = ProjectorModulation;
		const float WhiteTint[] = {1.f, 1.f, 1.f, 1.f};
		AddDepthTriangle(DynamicProjector, 0.5f, WhiteTint, 0, 0);
		for (size_t Vertex = DynamicProjector.Vertices.size() - 3; Vertex < DynamicProjector.Vertices.size(); ++Vertex)
		{
			DynamicProjector.Vertices[Vertex].Color = 0x001a4d00U;
			DynamicProjector.Vertices[Vertex].ProjectorAttenuation[0] = Facing == 0.6f ? 0.8f : 0.f;
			DynamicProjector.Vertices[Vertex].ProjectorAttenuation[1] = 0.f;
			DynamicProjector.Vertices[Vertex].ProjectorAttenuation[2] = Facing;
		}
		FVulkanDrawCall& Call = DynamicProjector.DrawCalls.back();
		Call.Texture = ProjectorTexture;
		Call.Texture2 = GradientTexture;
		Call.MaterialFlags = VMF_DynamicProjectorModulate;
		Call.BlendMode = 1;
		Context.RequestReadback();
		if (!Context.Render(DynamicProjector) || !Context.ReadPixels(Pixels))
			return 1;
		for (int Channel = 0; Channel < 3; ++Channel)
		{
			const float Fade = (Facing > 0.f ? Facing : 0.f) * 128.f / 255.f;
			const float Expected = ProjectorBackdrop[2 - Channel] * (127.f + (ProjectorPixel[Channel] - 127.f) * Fade) * 2.f;
			if (Pixels[Center + Channel] < Expected - 1.5f || Pixels[Center + Channel] > Expected + 1.5f)
			{
				fprintf(stderr, "Dynamic projector facing %.2f channel %d was %u; expected %.2f\n",
					Facing, Channel, Pixels[Center + Channel], Expected);
				return 1;
			}
		}
	}

	FVulkanFrame ShadowAccumulation;
	if (!Context.SetAntiAliasingMode(0))
	{
		fprintf(stderr, "Unable to disable AA for shadow accumulation\n");
		return 1;
	}
	ShadowAccumulation.ClearColor[0] = ShadowAccumulation.ClearColor[1] = ShadowAccumulation.ClearColor[2] = 0.f;
	ShadowAccumulation.ClearColor[3] = 1.f;
	const float ShadowTap[] = {0.5f, 0.5f, 0.5f, 1.f / 9.f};
	for (int Tap = 0; Tap < 9; ++Tap)
	{
		AddDepthTriangle(ShadowAccumulation, 0.5f, ShadowTap, 0, 0);
		ShadowAccumulation.DrawCalls.back().Tint[0] = ShadowAccumulation.DrawCalls.back().Tint[1] =
			ShadowAccumulation.DrawCalls.back().Tint[2] = float(Tap + 1) / 9.f;
		ShadowAccumulation.DrawCalls.back().BlendMode = 8;
	}
	Context.RequestReadback();
	if (!Context.Render(ShadowAccumulation) || !Context.ReadPixels(Pixels) ||
		Pixels[Center] < 139 || Pixels[Center] > 145 || Pixels[Center + 1] < 139 || Pixels[Center + 1] > 145 ||
		Pixels[Center + 2] < 139 || Pixels[Center + 2] > 145 || !SameByte(Pixels[Center + 3], 255))
	{
		fprintf(stderr, "Nine-tap FB_ShadowBlend did not accumulate source-alpha contributions: BGRA=%u,%u,%u,%u; expected approximately 142,255\n",
			Pixels[Center], Pixels[Center + 1], Pixels[Center + 2], Pixels[Center + 3]);
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}

	printf("SHADOW ACCUMULATION BGRA=%u,%u,%u,%u expected approximately 142\n",
		Pixels[Center], Pixels[Center + 1], Pixels[Center + 2], Pixels[Center + 3]);
	if (!Context.SetAntiAliasingMode(1))
	{
		fprintf(stderr, "Unable to restore FXAA after shadow accumulation\n");
		return 1;
	}
	FVulkanFrame Textured;
	Textured.Vertices = {
		{{-1.f, 1.f, 0.f, 1.f}, 0xffffffffU, {0.f, 0.f}},
		{{1.f, 1.f, 0.f, 1.f}, 0xffffffffU, {1.f, 0.f}},
		{{-1.f, -1.f, 0.f, 1.f}, 0xffffffffU, {0.f, 1.f}},
		{{1.f, -1.f, 0.f, 1.f}, 0xffffffffU, {1.f, 1.f}},
	};
	Textured.Indices = {0, 1, 2, 2, 1, 3};
	const uint8_t TwoColors[] = {64, 0, 0, 255, 32, 128, 255, 255};
	Textured.DrawCalls.push_back(FVulkanDrawCall());
	Textured.DrawCalls.back().IndexCount = 6;
	const FVulkanTexture* TwoColorTexture = Context.CreateTexture(2, 1, TwoColors, sizeof(TwoColors), 0);
	Textured.DrawCalls.back().Texture = TwoColorTexture;
	const size_t LeftSample = ((720 / 2) * 1280 + 320) * 4;
	const size_t RightSample = ((720 / 2) * 1280 + 960) * 4;
	Context.RequestReadback();
	if (!Context.Render(Textured) || !Context.ReadPixels(Pixels) ||
		!SameByte(Pixels[LeftSample], 64) || !SameByte(Pixels[LeftSample + 1], 0) || !SameByte(Pixels[LeftSample + 2], 0) ||
		!SameByte(Pixels[RightSample], 32) || !SameByte(Pixels[RightSample + 1], 128) || !SameByte(Pixels[RightSample + 2], 255))
	{
		fprintf(stderr, "Unexpected UV samples: left BGR=%u,%u,%u right BGR=%u,%u,%u\n",
			Pixels[LeftSample], Pixels[LeftSample + 1], Pixels[LeftSample + 2],
			Pixels[RightSample], Pixels[RightSample + 1], Pixels[RightSample + 2]);
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}

	if (!Context.SetAntiAliasingMode(0))
		return 1;
	FVulkanFrame ProjectorAlphaBlend = Textured;
	const uint8_t ProjectorBase[] = {0, 0, 255, 64};
	const uint8_t ProjectorOverlay[] = {255, 0, 0, 192};
	ProjectorAlphaBlend.ClearColor[0] = ProjectorAlphaBlend.ClearColor[1] = ProjectorAlphaBlend.ClearColor[2] = 0.f;
	ProjectorAlphaBlend.ClearColor[3] = 1.f;
	ProjectorAlphaBlend.DrawCalls.back().Texture = Context.CreateTexture(1, 1, ProjectorBase, sizeof(ProjectorBase), 0);
	FVulkanSamplerState ProjectorSampler;
	ProjectorSampler.Filter = VK_FILTER_NEAREST;
	ProjectorAlphaBlend.DrawCalls.back().Texture2 = Context.CreateTexture(1, 1, ProjectorOverlay, sizeof(ProjectorOverlay), 0, ProjectorSampler);
	ProjectorAlphaBlend.DrawCalls.back().CombineOperation = 5;
	ProjectorAlphaBlend.DrawCalls.back().AlphaOperation = 4;
	ProjectorAlphaBlend.DrawCalls.back().MaterialFlags = VMF_ProjectorAlphaBlend;
	Context.RequestReadback();
	if (!Context.Render(ProjectorAlphaBlend) || !Context.ReadPixels(Pixels) ||
		!SameByte(Pixels[Center], 192) || !SameByte(Pixels[Center + 1], 0) || !SameByte(Pixels[Center + 2], 63) || !SameByte(Pixels[Center + 3], 192))
	{
		fprintf(stderr, "Projector PB_AlphaBlend must use projected alpha for RGB and output alpha: BGRA=%u,%u,%u,%u op=%d combine=%d expected 192,0,63,192 (base alpha=64, projected alpha=192)\n",
			Pixels[Center], Pixels[Center + 1], Pixels[Center + 2], Pixels[Center + 3],
			ProjectorAlphaBlend.DrawCalls.back().AlphaOperation, ProjectorAlphaBlend.DrawCalls.back().CombineOperation);
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}
	FVulkanFrame MasklessCurrentAlphaBlend = Textured;
	const uint8_t CombinerBase[] = {0, 0, 255, 64};
	const uint8_t CombinerOverlay[] = {255, 0, 0, 192};
	MasklessCurrentAlphaBlend.ClearColor[0] = MasklessCurrentAlphaBlend.ClearColor[1] = MasklessCurrentAlphaBlend.ClearColor[2] = 0.f;
	MasklessCurrentAlphaBlend.ClearColor[3] = 1.f;
	MasklessCurrentAlphaBlend.DrawCalls.back().Texture = Context.CreateTexture(1, 1, CombinerBase, sizeof(CombinerBase), 0);
	MasklessCurrentAlphaBlend.DrawCalls.back().Texture2 = Context.CreateTexture(1, 1, CombinerOverlay, sizeof(CombinerOverlay), 0);
	MasklessCurrentAlphaBlend.DrawCalls.back().CombineOperation = 5;
	MasklessCurrentAlphaBlend.DrawCalls.back().AlphaOperation = 4;
	Context.RequestReadback();
	if (!Context.Render(MasklessCurrentAlphaBlend) || !Context.ReadPixels(Pixels) ||
		!SameByte(Pixels[Center], 64) || !SameByte(Pixels[Center + 1], 0) || !SameByte(Pixels[Center + 2], 191) || !SameByte(Pixels[Center + 3], 192))
	{
		fprintf(stderr, "Non-projector maskless alpha combiner must blend RGB by current alpha: BGRA=%u,%u,%u,%u expected 64,0,191,192\n",
			Pixels[Center], Pixels[Center + 1], Pixels[Center + 2], Pixels[Center + 3]);
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}

	FVulkanFrame LightmappedBitmap = Textured;
	for (FVulkanVertex& Vertex : LightmappedBitmap.Vertices)
		Vertex.Color = 0xff202020U;
	LightmappedBitmap.DrawCalls.back().MaterialFlags = 1024;
	LightmappedBitmap.DrawCalls.back().LightmapTexture = Context.WhiteTexture;
	Context.RequestReadback();
	if (!Context.Render(LightmappedBitmap) || !Context.ReadPixels(Pixels) ||
		!SameByte(Pixels[LeftSample], 64) || !SameByte(Pixels[LeftSample + 1], 0) || !SameByte(Pixels[LeftSample + 2], 0))
	{
		fprintf(stderr, "Lightmapped plain bitmap incorrectly multiplied its dark vertex color: BGR=%u,%u,%u; expected 64,0,0\n",
			Pixels[LeftSample], Pixels[LeftSample + 1], Pixels[LeftSample + 2]);
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}

	FVulkanFrame PreviousAlphaBlend = Textured;
	const uint8_t PreviousAlphaFirst[] = {0, 0, 255, 64};
	const uint8_t PreviousAlphaSecond[] = {255, 0, 0, 192};
	PreviousAlphaBlend.ClearColor[0] = PreviousAlphaBlend.ClearColor[1] = PreviousAlphaBlend.ClearColor[2] = 0.f;
	PreviousAlphaBlend.ClearColor[3] = 1.f;
	PreviousAlphaBlend.DrawCalls.back().Texture = Context.CreateTexture(1, 1, PreviousAlphaFirst, sizeof(PreviousAlphaFirst), 0);
	PreviousAlphaBlend.DrawCalls.back().Texture2 = Context.CreateTexture(1, 1, PreviousAlphaSecond, sizeof(PreviousAlphaSecond), 0);
	PreviousAlphaBlend.DrawCalls.back().CombineOperation = 5;
	PreviousAlphaBlend.DrawCalls.back().AlphaOperation = 0;
	PreviousAlphaBlend.DrawCalls.back().MaskTexture = nullptr;
	Context.RequestReadback();
	if (!Context.Render(PreviousAlphaBlend) || !Context.ReadPixels(Pixels) ||
		!SameByte(Pixels[Center], 64) || !SameByte(Pixels[Center + 1], 0) || !SameByte(Pixels[Center + 2], 191))
	{
		fprintf(stderr, "CO_AlphaBlend_With_Mask Mask=None must blend by current alpha: BGRA=%u,%u,%u,%u expected 64,0,191,255 (current alpha=64, second alpha=192)\n",
			Pixels[Center], Pixels[Center + 1], Pixels[Center + 2], Pixels[Center + 3]);
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}

	FVulkanFrame Fogged = Textured;
	Fogged.DrawCalls.back().FogEnabled = 1;
	Fogged.DrawCalls.back().FogStart = 1000.f;
	Fogged.DrawCalls.back().FogEnd = 3000.f;
	Fogged.DrawCalls.back().FogColor = 0;
	const float FogDepths[] = {500.f, 2000.f, 4000.f};
	const uint8_t ExpectedFog[] = {64, 32, 0};
	for (int Index = 0; Index < 3; ++Index)
	{
		for (FVulkanVertex& Vertex : Fogged.Vertices)
			Vertex.FogDepth = FogDepths[Index];
		Context.RequestReadback();
		if (!Context.Render(Fogged) || !Context.ReadPixels(Pixels) ||
			!SameByte(Pixels[LeftSample], ExpectedFog[Index]) || !SameByte(Pixels[LeftSample + 1], 0) || !SameByte(Pixels[LeftSample + 2], 0))
		{
			fprintf(stderr, "Linear distance fog mismatch at depth %f: BGR=%u,%u,%u; expected %u,0,0\n", FogDepths[Index],
				Pixels[LeftSample], Pixels[LeftSample + 1], Pixels[LeftSample + 2], ExpectedFog[Index]);
			Context.Shutdown();
			SDL_DestroyWindow(Window);
			SDL_Quit();
			return 1;
		}
	}

#ifndef AVARIS_TEST_GLES
	VkDescriptorSet TerrainDescriptor = Context.GetDescriptor(TwoColorTexture, TwoColorTexture, TwoColorTexture, TwoColorTexture,
		nullptr, nullptr, nullptr, nullptr, false);
	VkDescriptorSet LightmapDescriptor = Context.GetDescriptor(TwoColorTexture, TwoColorTexture, TwoColorTexture, TwoColorTexture);
	if (TerrainDescriptor == LightmapDescriptor)
	{
		fprintf(stderr, "Terrain and lightmap descriptors share a cache entry despite different sampler requirements\n");
		return 1;
	}
#endif

	FVulkanSamplerState PointClamped;
	PointClamped.Filter = VK_FILTER_NEAREST;
	PointClamped.AddressU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	PointClamped.AddressV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	FVulkanFrame Filtered = Textured;
	for (FVulkanVertex& Vertex : Filtered.Vertices)
	{
		Vertex.UV[0] = Vertex.Position[0] < 0.f ? -0.25f : 0.25f;
		Vertex.UV[1] = Vertex.Position[1] > 0.f ? -1.f : 2.f;
	}
	Filtered.DrawCalls.back().Texture = Context.CreateTexture(2, 1, TwoColors, sizeof(TwoColors), 0, PointClamped);
	Context.RequestReadback();
	if (!Context.Render(Filtered) || !Context.ReadPixels(Pixels) ||
		!SameByte(Pixels[LeftSample], 64) || !SameByte(Pixels[LeftSample + 1], 0) || !SameByte(Pixels[LeftSample + 2], 0) ||
		!SameByte(Pixels[RightSample], 64) || !SameByte(Pixels[RightSample + 1], 0) || !SameByte(Pixels[RightSample + 2], 0))
	{
		fprintf(stderr, "Nearest/clamped sampling leaked or blurred edge texels: left BGR=%u,%u,%u right BGR=%u,%u,%u; expected 64,0,0 at both samples\n",
			Pixels[LeftSample], Pixels[LeftSample + 1], Pixels[LeftSample + 2],
			Pixels[RightSample], Pixels[RightSample + 1], Pixels[RightSample + 2]);
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}
	FVulkanSamplerState LinearWrapped;
	Filtered.DrawCalls.back().Texture = Context.CreateTexture(2, 1, TwoColors, sizeof(TwoColors), 0, LinearWrapped);
	Context.RequestReadback();
	if (!Context.Render(Filtered) || !Context.ReadPixels(Pixels) ||
		(Pixels[LeftSample] == 64 && Pixels[LeftSample + 1] == 0 && Pixels[LeftSample + 2] == 0))
	{
		fprintf(stderr, "Linear/wrapped sampling did not differ from nearest/clamped sampling: BGR=%u,%u,%u\n",
			Pixels[LeftSample], Pixels[LeftSample + 1], Pixels[LeftSample + 2]);
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}

	const uint8_t MipBasePixels[] = {
		0, 0, 255, 255, 0, 0, 255, 255,
		0, 0, 255, 255, 0, 0, 255, 255};
	const uint8_t MipSmallPixels[] = {0, 255, 0, 255};
	FVulkanSamplerState MipState;
	MipState.Filter = VK_FILTER_NEAREST;
	MipState.MipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
	const FVulkanTexture* MipTexture = Context.CreateTexture(2, 2, MipBasePixels, sizeof(MipBasePixels), 0, MipState);
	std::vector<std::vector<uint8_t>> MipLevels = {
		std::vector<uint8_t>(MipBasePixels, MipBasePixels + sizeof(MipBasePixels)),
		std::vector<uint8_t>(MipSmallPixels, MipSmallPixels + sizeof(MipSmallPixels))};
	if (!MipTexture || !Context.AddTextureMips(MipTexture, MipLevels) || MipTexture->MipCount != 2)
	{
		fprintf(stderr, "Unable to retain a two-level texture mip chain: %s\n", Context.GetError());
		return 1;
	}
	if (Context.UpdateTexture(MipTexture, 2, 2, MipBasePixels, sizeof(MipBasePixels), 1))
	{
		fprintf(stderr, "In-place streaming update incorrectly accepted a mipmapped texture\n");
		return 1;
	}
	FVulkanFrame Minified = Textured;
	Minified.DrawCalls.back().Texture = MipTexture;
	Minified.DrawCalls.back().Texture2 = nullptr;
	Minified.DrawCalls.back().MaskTexture = nullptr;
	for (FVulkanVertex& Vertex : Minified.Vertices)
	{
		Vertex.UV[0] = Vertex.Position[0] < 0.f ? 0.f : 2048.f;
		Vertex.UV[1] = Vertex.Position[1] > 0.f ? 0.f : 2048.f;
	}
	if (!Context.SetAntiAliasingMode(0))
		return 1;
	Context.RequestReadback();
	if (!Context.Render(Minified) || !Context.ReadPixels(Pixels) ||
		!SameByte(Pixels[Center], 0) || !SameByte(Pixels[Center + 1], 255) || !SameByte(Pixels[Center + 2], 0))
	{
		fprintf(stderr, "Minification did not sample the uploaded second mip: BGR=%u,%u,%u; expected green 0,255,0\n",
			Pixels[Center], Pixels[Center + 1], Pixels[Center + 2]);
		return 1;
	}
	MipState.LodBias = -4.f;
	const FVulkanTexture* BaseBiasTexture = Context.CreateTexture(2, 2, MipBasePixels, sizeof(MipBasePixels), 0, MipState);
	if (!BaseBiasTexture || !Context.AddTextureMips(BaseBiasTexture, MipLevels))
		return 1;
	Minified.DrawCalls.back().Texture = BaseBiasTexture;
	Context.RequestReadback();
	if (!Context.Render(Minified) || !Context.ReadPixels(Pixels) ||
		!SameByte(Pixels[Center], 0) || !SameByte(Pixels[Center + 1], 0) || !SameByte(Pixels[Center + 2], 255))
	{
		fprintf(stderr, "Negative LOD bias did not select the base texture: BGR=%u,%u,%u; expected red 0,0,255\n",
			Pixels[Center], Pixels[Center + 1], Pixels[Center + 2]);
		return 1;
	}
	MipState.LodBias = 0.f;
	MipState.MaxLod = 0.f;
	const FVulkanTexture* NearestTexture = Context.CreateTexture(2, 2, MipBasePixels, sizeof(MipBasePixels), 0, MipState);
	if (!NearestTexture || !Context.AddTextureMips(NearestTexture, MipLevels))
		return 1;
	Minified.DrawCalls.back().Texture = NearestTexture;
	Context.RequestReadback();
	if (!Context.Render(Minified) || !Context.ReadPixels(Pixels) ||
		!SameByte(Pixels[Center], 0) || !SameByte(Pixels[Center + 1], 0) || !SameByte(Pixels[Center + 2], 255))
	{
		fprintf(stderr, "Nearest-filter mip clamp did not select the base texture: BGR=%u,%u,%u; expected red 0,0,255\n",
			Pixels[Center], Pixels[Center + 1], Pixels[Center + 2]);
		return 1;
	}
	auto CheckCompressedMips = [&](VkFormat Format, uint32_t BlockBytes, const char* Label)
	{
		const uint16_t Colors[] = {0xf800, 0x07e0, 0x001f, 0xffe0};
		const uint8_t ExpectedBGR[4][3] = {{0, 0, 255}, {0, 255, 0}, {255, 0, 0}, {0, 255, 255}};
		std::vector<std::vector<uint8_t>> Mips;
		for (size_t Level = 0; Level < 4; ++Level)
		{
			std::vector<uint8_t> Block(BlockBytes, 0);
			if (BlockBytes == 16)
			{
				Block[0] = Block[1] = 0xff;
				if (Format == VK_FORMAT_BC2_UNORM_BLOCK)
					std::fill(Block.begin(), Block.begin() + 8, 0xff);
			}
			const size_t ColorOffset = BlockBytes == 8 ? 0 : 8;
			Block[ColorOffset] = Colors[Level] & 0xff;
			Block[ColorOffset + 1] = Colors[Level] >> 8;
			if (Level == 0)
			{
				Mips.emplace_back(BlockBytes * 4);
				for (size_t Index = 0; Index < 4; ++Index)
					memcpy(Mips.back().data() + Index * BlockBytes, Block.data(), BlockBytes);
			}
			else
				Mips.push_back(std::move(Block));
		}
		for (uint32_t Level = 0; Level < 4; ++Level)
		{
			FVulkanSamplerState Sampler = {};
			Sampler.Filter = VK_FILTER_NEAREST;
			Sampler.MipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
			Sampler.MaxLod = float(Level);
			const FVulkanTexture* Texture = Context.CreateCompressedTexture(8, 8, Format, Mips[0].data(), Mips[0].size(), Level, Sampler);
			if (!Texture || !Context.AddTextureMips(Texture, Mips))
			{
				fprintf(stderr, "Unable to retain %s mip level %u: %s\n", Label, Level, Context.GetError());
				return false;
			}
			Minified.DrawCalls.back().Texture = Texture;
			Context.RequestReadback();
			if (!Context.Render(Minified) || !Context.ReadPixels(Pixels) ||
				!SameByte(Pixels[Center], ExpectedBGR[Level][0]) || !SameByte(Pixels[Center + 1], ExpectedBGR[Level][1]) ||
				!SameByte(Pixels[Center + 2], ExpectedBGR[Level][2]))
			{
				fprintf(stderr, "%s mip level %u had BGR=%u,%u,%u expected=%u,%u,%u error=%s\n", Label, Level,
					Pixels.size() > Center + 2 ? Pixels[Center] : 0, Pixels.size() > Center + 2 ? Pixels[Center + 1] : 0,
					Pixels.size() > Center + 2 ? Pixels[Center + 2] : 0, ExpectedBGR[Level][0], ExpectedBGR[Level][1],
					ExpectedBGR[Level][2], Context.GetError());
				return false;
			}
		}
		return true;
	};
	if (!CheckCompressedMips(VK_FORMAT_BC1_RGB_UNORM_BLOCK, 8, "BC1 RGB") ||
		!CheckCompressedMips(VK_FORMAT_BC1_RGBA_UNORM_BLOCK, 8, "BC1 RGBA") ||
		!CheckCompressedMips(VK_FORMAT_BC2_UNORM_BLOCK, 16, "BC2") ||
		!CheckCompressedMips(VK_FORMAT_BC3_UNORM_BLOCK, 16, "BC3"))
		return 1;
	if (!Context.SetAntiAliasingMode(1))
		return 1;

	Textured.DrawCalls.back().Texture = nullptr;
	Textured.DrawCalls.back().MaskTexture = TwoColorTexture;
	Textured.DrawCalls.back().CombineOperation = 7;
	for (FVulkanVertex& Vertex : Textured.Vertices)
	{
		Vertex.UV3[0] = Vertex.UV[0];
		Vertex.UV3[1] = Vertex.UV[1];
		Vertex.UV2[0] = Vertex.UV2[1] = 0.f;
	}
	Context.RequestReadback();
	if (!Context.Render(Textured) || !Context.ReadPixels(Pixels) ||
		!SameByte(Pixels[LeftSample], 64) || !SameByte(Pixels[LeftSample + 1], 0) || !SameByte(Pixels[LeftSample + 2], 0) ||
		!SameByte(Pixels[RightSample], 32) || !SameByte(Pixels[RightSample + 1], 128) || !SameByte(Pixels[RightSample + 2], 255))
	{
		fprintf(stderr, "Unexpected third-UV samples: left BGR=%u,%u,%u right BGR=%u,%u,%u\n",
			Pixels[LeftSample], Pixels[LeftSample + 1], Pixels[LeftSample + 2],
			Pixels[RightSample], Pixels[RightSample + 1], Pixels[RightSample + 2]);
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}

	FVulkanFrame Specular = Textured;
	Specular.DrawCalls.back().Texture = TwoColorTexture;
	Specular.DrawCalls.back().SpecularTexture = TwoColorTexture;
	Specular.DrawCalls.back().CombineOperation = -1;
	Specular.DrawCalls.back().MaterialFlags = VMF_Specular | VMF_SpecularMaskDiffuse;
	for (FVulkanVertex& Vertex : Specular.Vertices)
		Vertex.UV5[0] = Vertex.UV[0];
	Context.RequestReadback();
	if (!Context.Render(Specular) || !Context.ReadPixels(Pixels) ||
		!SameByte(Pixels[LeftSample], 128) || !SameByte(Pixels[LeftSample + 1], 0) || !SameByte(Pixels[LeftSample + 2], 0) ||
		!SameByte(Pixels[RightSample], 64) || !SameByte(Pixels[RightSample + 1], 255) || !SameByte(Pixels[RightSample + 2], 255))
	{
		fprintf(stderr, "Unexpected diffuse-alpha specular samples: left BGR=%u,%u,%u right BGR=%u,%u,%u\n",
			Pixels[LeftSample], Pixels[LeftSample + 1], Pixels[LeftSample + 2],
			Pixels[RightSample], Pixels[RightSample + 1], Pixels[RightSample + 2]);
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}
	FVulkanFrame LitSpecular = Specular;
	FVulkanDrawCall& LitSpecularCall = LitSpecular.DrawCalls.back();
	const uint8_t LitDiffusePixel[] = {64, 64, 64, 128};
	const uint8_t LitSpecularPixel[] = {80, 80, 80, 255};
	LitSpecularCall.Texture = Context.CreateTexture(1, 1, LitDiffusePixel, sizeof(LitDiffusePixel), 0);
	LitSpecularCall.SpecularTexture = Context.CreateTexture(1, 1, LitSpecularPixel, sizeof(LitSpecularPixel), 0);
	LitSpecularCall.MaskTexture = nullptr;
	LitSpecularCall.MaterialFlags |= VMF_DiffuseLighting2X;
	for (FVulkanVertex& Vertex : LitSpecular.Vertices)
		Vertex.Color = 0x80808080U;
	if (!Context.SetAntiAliasingMode(0))
		return 1;
	Context.RequestReadback();
	if (!Context.Render(LitSpecular) || !Context.ReadPixels(Pixels))
		return 1;
	if (!SameByte(Pixels[Center], 84) || !SameByte(Pixels[Center + 1], 84) || !SameByte(Pixels[Center + 2], 84) || !SameByte(Pixels[Center + 3], 64))
	{
		fprintf(stderr, "2x diffuse before masked specular: BGRA=%u,%u,%u,%u; expected 84,84,84,64\n",
			Pixels[Center], Pixels[Center + 1], Pixels[Center + 2], Pixels[Center + 3]);
		return 1;
	}
	FVulkanFrame LitMaskedAdd = Textured;
	FVulkanDrawCall& MaskedAddCall = LitMaskedAdd.DrawCalls.back();
	const uint8_t ReflectionPixel[] = {180, 60, 180, 96};
	const uint8_t TorchPixel[] = {210, 120, 40, 128};
	MaskedAddCall.Texture = Context.CreateTexture(1, 1, ReflectionPixel, sizeof(ReflectionPixel), 0);
	MaskedAddCall.Texture2 = Context.CreateTexture(1, 1, TorchPixel, sizeof(TorchPixel), 0);
	MaskedAddCall.MaskTexture = MaskedAddCall.Texture2;
	MaskedAddCall.CombineOperation = 6;
	MaskedAddCall.MaterialFlags = VMF_MaskedAdd | VMF_DiffuseLighting2X;
	for (FVulkanVertex& Vertex : LitMaskedAdd.Vertices)
		Vertex.Color = 0xc8404040U;
	Context.RequestReadback();
	if (!Context.Render(LitMaskedAdd) || !Context.ReadPixels(Pixels))
		return 1;
	const uint8_t LitMaskedAddExpected[] = {128, 75, 65, 96};
	if (!SameBytes(Pixels.data() + Center, LitMaskedAddExpected, sizeof(LitMaskedAddExpected)))
	{
		fprintf(stderr, "DX8 lit masked add: BGRA=%u,%u,%u,%u; expected 128,75,65,96\n",
			Pixels[Center], Pixels[Center + 1], Pixels[Center + 2], Pixels[Center + 3]);
		return 1;
	}
	FVulkanFrame AtlasParticle = Textured;
	AtlasParticle.ClearColor[0] = AtlasParticle.ClearColor[1] = AtlasParticle.ClearColor[2] = 0.f;
	AtlasParticle.ClearColor[3] = 1.f;
	FVulkanDrawCall& AtlasCall = AtlasParticle.DrawCalls.back();
	const uint8_t AtlasPixels[] = {40, 80, 120, 32, 200, 160, 80, 160};
	AtlasCall.Texture = AtlasCall.Texture2 = Context.CreateTexture(2, 1, AtlasPixels, sizeof(AtlasPixels), 0);
	if (!AtlasCall.Texture)
		return 1;
	AtlasCall.MaskTexture = nullptr;
	AtlasCall.CombineOperation = -1;
	AtlasCall.MaterialFlags = VMF_ParticleSubdivisionBlend;
	AtlasCall.AlphaTest = true;
	for (FVulkanVertex& Vertex : AtlasParticle.Vertices)
	{
		Vertex.Color = 0x40808080U;
		Vertex.UV[0] = 0.25f;
		Vertex.UV2[0] = 0.75f;
	}
	for (int Threshold : {48, 80})
	{
		AtlasCall.AlphaRef = Threshold / 255.f;
		Context.RequestReadback();
		if (!Context.Render(AtlasParticle) || !Context.ReadPixels(Pixels))
			return 1;
		const uint8_t Blended[] = {40, 50, 55, 64};
		const uint8_t Rejected[] = {0, 0, 0, 255};
		if (!SameBytes(Pixels.data() + Center, Threshold == 48 ? Blended : Rejected, 4))
		{
			fprintf(stderr, "Particle subdivision alpha ref %d: BGRA=%u,%u,%u,%u\n", Threshold,
				Pixels[Center], Pixels[Center + 1], Pixels[Center + 2], Pixels[Center + 3]);
			return 1;
		}
	}
	if (!Context.SetAntiAliasingMode(1))
		return 1;
	FVulkanFrame SelfIlluminated = Textured;
	SelfIlluminated.DrawCalls.back().CombineOperation = -1;
	SelfIlluminated.DrawCalls.back().SelfIlluminationTexture = TwoColorTexture;
	SelfIlluminated.DrawCalls.back().MaterialFlags = VMF_SelfIlluminationMask;
	for (FVulkanVertex& Vertex : SelfIlluminated.Vertices)
		Vertex.UV6[0] = Vertex.UV[0];
	Context.RequestReadback();
	if (!Context.Render(SelfIlluminated) || !Context.ReadPixels(Pixels) ||
		!SameByte(Pixels[LeftSample], 64) || !SameByte(Pixels[LeftSample + 1], 0) || !SameByte(Pixels[LeftSample + 2], 0) ||
		!SameByte(Pixels[RightSample], 32) || !SameByte(Pixels[RightSample + 1], 128) || !SameByte(Pixels[RightSample + 2], 255))
	{
		fprintf(stderr, "Unexpected self-illumination samples: left BGR=%u,%u,%u right BGR=%u,%u,%u\n",
			Pixels[LeftSample], Pixels[LeftSample + 1], Pixels[LeftSample + 2],
			Pixels[RightSample], Pixels[RightSample + 1], Pixels[RightSample + 2]);
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}

	const uint8_t DetailBasePixel[] = {128, 128, 128, 128};
	const uint8_t DetailPixel[] = {32, 64, 128, 255};
	FVulkanFrame Detail = Textured;
	Detail.DrawCalls.back().Texture = Context.CreateTexture(1, 1, DetailBasePixel, sizeof(DetailBasePixel), 0);
	Detail.DrawCalls.back().Texture2 = Context.CreateTexture(1, 1, DetailPixel, sizeof(DetailPixel), 0);
	Detail.DrawCalls.back().MaskTexture = nullptr;
	Detail.DrawCalls.back().CombineOperation = -1;
	Detail.DrawCalls.back().MaterialFlags = 0;
	Detail.DrawCalls.back().DetailEnabled = 1;
	for (FVulkanVertex& Vertex : Detail.Vertices)
	{
		Vertex.UV2[0] = Vertex.UV[0];
		Vertex.UV2[1] = Vertex.UV[1];
	}
	if (!Context.SetAntiAliasingMode(0))
		return 1;
	Context.RequestReadback();
	if (!Context.Render(Detail) || !Context.ReadPixels(Pixels) ||
		!SameByte(Pixels[Center], 32) || !SameByte(Pixels[Center + 1], 64) || !SameByte(Pixels[Center + 2], 128) || !SameByte(Pixels[Center + 3], 128))
	{
		fprintf(stderr, "Detail texture did not apply original 2X RGB modulation: BGRA=%u,%u,%u,%u; expected 32,64,128,128\n",
			Pixels[Center], Pixels[Center + 1], Pixels[Center + 2], Pixels[Center + 3]);
		return 1;
	}
	const uint8_t LitDetailBasePixel[] = {224, 224, 224, 128};
	Detail.DrawCalls.back().Texture = Context.CreateTexture(1, 1, LitDetailBasePixel, sizeof(LitDetailBasePixel), 0);
	if (!Detail.DrawCalls.back().Texture)
		return 1;
	Detail.DrawCalls.back().MaterialFlags = VMF_DiffuseLighting2X;
	for (FVulkanVertex& Vertex : Detail.Vertices)
		Vertex.Color = 0xa0c0c0c0U;
	Context.RequestReadback();
	if (!Context.Render(Detail) || !Context.ReadPixels(Pixels))
		return 1;
	const uint8_t ExpectedLitDetail[] = {64, 128, 255, 80};
	if (!SameBytes(Pixels.data() + Center, ExpectedLitDetail, sizeof(ExpectedLitDetail)))
	{
		fprintf(stderr, "Lit detail must saturate the diffuse stage first: BGRA=%u,%u,%u,%u; expected 64,128,255,80\n",
			Pixels[Center], Pixels[Center + 1], Pixels[Center + 2], Pixels[Center + 3]);
		return 1;
	}
	if (!Context.SetAntiAliasingMode(1))
		return 1;

	const uint8_t SkinDiffuseColors[] = {64, 0, 0, 128, 32, 128, 255, 128};
	FVulkanFrame Skin = Textured;
	Skin.DrawCalls.back().Texture = Context.CreateTexture(2, 1, SkinDiffuseColors, sizeof(SkinDiffuseColors), 0);
	Skin.DrawCalls.back().SpecularTexture = TwoColorTexture;
	Skin.DrawCalls.back().SelfIlluminationTexture = TwoColorTexture;
	Skin.DrawCalls.back().SpecularMaskTexture = TwoColorTexture;
	Skin.DrawCalls.back().CombineOperation = -1;
	Skin.DrawCalls.back().ShaderType = 18;
	for (int Index = 0; Index < 4; ++Index)
	{
		Skin.DrawCalls.back().ShaderColor[Index] = 1.f;
		Skin.Vertices[Index].UV5[0] = Skin.Vertices[Index].UV[0];
		Skin.Vertices[Index].UV6[0] = Skin.Vertices[Index].UV[0];
		Skin.Vertices[Index].UV7[0] = Skin.Vertices[Index].UV[0];
	}
	Context.RequestReadback();
	if (!Context.Render(Skin) || !Context.ReadPixels(Pixels) ||
		!SameByte(Pixels[LeftSample], 224) || !SameByte(Pixels[LeftSample + 1], 0) || !SameByte(Pixels[LeftSample + 2], 0) ||
		!SameByte(Pixels[RightSample], 112) || !SameByte(Pixels[RightSample + 1], 255) || !SameByte(Pixels[RightSample + 2], 255))
	{
		fprintf(stderr, "Skin shader discarded specular/rim inputs: left BGR=%u,%u,%u right BGR=%u,%u,%u; expected 224,0,0 and 112,255,255\n",
			Pixels[LeftSample], Pixels[LeftSample + 1], Pixels[LeftSample + 2],
			Pixels[RightSample], Pixels[RightSample + 1], Pixels[RightSample + 2]);
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}
	Skin.DrawCalls.back().ShaderType = 20;
	Context.RequestReadback();
	if (!Context.Render(Skin) || !Context.ReadPixels(Pixels) ||
		!SameByte(Pixels[LeftSample], 192) || !SameByte(Pixels[LeftSample + 1], 0) || !SameByte(Pixels[LeftSample + 2], 0) ||
		!SameByte(Pixels[RightSample], 96) || !SameByte(Pixels[RightSample + 1], 255) || !SameByte(Pixels[RightSample + 2], 255))
	{
		// TeamSkinShader.psh, diffuse alpha set: c0 * t0 + t1 * t3.a + t2.
		fprintf(stderr, "Team skin shader has wrong team color: left BGR=%u,%u,%u right BGR=%u,%u,%u; expected 192,0,0 and 96,255,255\n",
			Pixels[LeftSample], Pixels[LeftSample + 1], Pixels[LeftSample + 2],
			Pixels[RightSample], Pixels[RightSample + 1], Pixels[RightSample + 2]);
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}
	FVulkanFrame TeamSpecularLit;
	TeamSpecularLit.Vertices = Skin.Vertices;
	TeamSpecularLit.Indices = Skin.Indices;
	TeamSpecularLit.DrawCalls.push_back(FVulkanDrawCall());
	FVulkanDrawCall& TeamSpecularCall = TeamSpecularLit.DrawCalls.back();
	TeamSpecularCall.IndexCount = 6;
	TeamSpecularCall.ShaderType = 21;
	const uint8_t TeamSpecularDiffusePixel[] = {32, 48, 64, 255};
	const uint8_t TeamSpecularPixel[] = {0, 0, 0, 255};
	const uint8_t TeamSpecularRimPixel[] = {16, 0, 0, 255};
	const FVulkanTexture* TeamSpecularDiffuse = Context.CreateTexture(1, 1, TeamSpecularDiffusePixel, sizeof(TeamSpecularDiffusePixel), 0);
	for (int Channel = 0; Channel < 4; ++Channel)
	{
		if (TeamSpecularDiffuse->Pixels[Channel] != TeamSpecularDiffusePixel[Channel])
			return 1;
	}
	TeamSpecularCall.Texture = TeamSpecularDiffuse;
	TeamSpecularCall.SpecularTexture = Context.CreateTexture(1, 1, TeamSpecularPixel, sizeof(TeamSpecularPixel), 0);
	TeamSpecularCall.SelfIlluminationTexture = Context.CreateTexture(1, 1, TeamSpecularRimPixel, sizeof(TeamSpecularRimPixel), 0);
	TeamSpecularCall.SpecularMaskTexture = Context.WhiteTexture;
	TeamSpecularCall.CombineOperation = -1;
	for (FVulkanVertex& Vertex : TeamSpecularLit.Vertices)
		Vertex.Color = 0xff404040U;
	TeamSpecularCall.ShaderColor[0] = 1.f;
	TeamSpecularCall.ShaderColor[1] = 0.25f;
	TeamSpecularCall.ShaderColor[2] = 0.f;
	TeamSpecularCall.ShaderColor[3] = 0.5f;
	// TeamSkinShader*.psh: a nonzero diffuse alpha selects the unlit team color
	// c0 * t0, a zero alpha the lit diffuse 2 * t0 * v0. Rim (blue 16) is added
	// unlit by type 20, times 2 * v0 by type 21 and times v0 by type 22, which
	// also scales the team color by the diffuse alpha and outputs c0.a.
	const uint8_t TeamAlphas[] = {255, 128, 0, 16};
	// The mask is 8 * alpha: the 16 the engine passes as c1 is clamped to 1.
	const int TeamExpected[3][4][3] = {
		{{16, 12, 64}, {16, 12, 64}, {32, 24, 32}, {24, 18, 48}},
		{{8, 12, 64}, {8, 12, 64}, {24, 24, 32}, {16, 18, 48}},
		{{4, 12, 64}, {4, 6, 32}, {20, 24, 32}, {12, 12, 18}}};
	for (int Type = 0; Type < 3; ++Type)
		for (int AlphaIndex = 0; AlphaIndex < 4; ++AlphaIndex)
		{
			const uint8_t TeamDiffusePixel[] = {32, 48, 64, TeamAlphas[AlphaIndex]};
			TeamSpecularCall.Texture = Context.CreateTexture(1, 1, TeamDiffusePixel, sizeof(TeamDiffusePixel), 0);
			TeamSpecularCall.ShaderType = 20 + Type;
			Context.RequestReadback();
			const bool Read = Context.Render(TeamSpecularLit) && Context.ReadPixels(Pixels);
			const int* Expected = TeamExpected[Type][AlphaIndex];
			bool Match = Read;
			for (int Channel = 0; Match && Channel < 3; ++Channel)
				Match = Pixels[LeftSample + Channel] >= Expected[Channel] - 1 && Pixels[LeftSample + Channel] <= Expected[Channel] + 1;
			if (!Match)
			{
				fprintf(stderr, "Team skin shader %d, diffuse alpha %u: BGR=%u,%u,%u; expected approximately %d,%d,%d\n",
					20 + Type, TeamAlphas[AlphaIndex], Pixels[LeftSample], Pixels[LeftSample + 1], Pixels[LeftSample + 2],
					Expected[0], Expected[1], Expected[2]);
				Context.Shutdown();
				SDL_DestroyWindow(Window);
				SDL_Quit();
				return 1;
			}
		}

	// Xbox registers saturate, so a bright highlight adds at most v0 (64).
	const uint8_t BrightPixel[] = {255, 255, 255, 255};
	const uint8_t BrightDiffusePixel[] = {32, 48, 64, 255};
	const FVulkanTexture* DarkSpecular = TeamSpecularCall.SpecularTexture;
	TeamSpecularCall.Texture = Context.CreateTexture(1, 1, BrightDiffusePixel, sizeof(BrightDiffusePixel), 0);
	TeamSpecularCall.SpecularTexture = Context.CreateTexture(1, 1, BrightPixel, sizeof(BrightPixel), 0);
	for (int ShaderType = 21; ShaderType <= 22; ++ShaderType)
	{
		TeamSpecularCall.ShaderType = ShaderType;
		Context.RequestReadback();
		const bool Read = Context.Render(TeamSpecularLit) && Context.ReadPixels(Pixels);
		if (!Read || abs(Pixels[LeftSample] - 64) > 1 || abs(Pixels[LeftSample + 1] - 76) > 1 || abs(Pixels[LeftSample + 2] - 128) > 1)
		{
			fprintf(stderr, "Team skin shader %d does not saturate its highlight: BGR=%u,%u,%u; expected approximately 64,76,128\n",
				ShaderType, Pixels[LeftSample], Pixels[LeftSample + 1], Pixels[LeftSample + 2]);
			Context.Shutdown();
			SDL_DestroyWindow(Window);
			SDL_Quit();
			return 1;
		}
	}
	TeamSpecularCall.SpecularTexture = DarkSpecular;

	if (!Context.SetAntiAliasingMode(0))
		return 1;
	TeamSpecularCall.SelfIlluminationTexture = nullptr;
	TeamSpecularCall.OpacityTexture = Context.WhiteTexture;
	TeamSpecularCall.BlendMode = 0;
	for (FVulkanVertex& Vertex : TeamSpecularLit.Vertices)
		Vertex.Color = 0xff404040U;
	for (int Index = 0; Index < 4; ++Index)
		TeamSpecularCall.ShaderColor[Index] = Index == 3 ? 1.f : 0.5f;
	const uint8_t OpacityDiffusePixel[] = {64, 0, 0, 255};
	const uint8_t OpacitySpecularPixel[] = {32, 0, 0, 255};
	const uint8_t OpacityRimPixel[] = {16, 0, 0, 255};
	const uint8_t OpacityAlphaPixel[] = {0, 0, 0, 192};
	TeamSpecularDiffuse = Context.CreateTexture(1, 1, OpacityDiffusePixel, sizeof(OpacityDiffusePixel), 0);
	TeamSpecularCall.Texture = TeamSpecularDiffuse;
	TeamSpecularCall.SpecularTexture = Context.CreateTexture(1, 1, OpacitySpecularPixel, sizeof(OpacitySpecularPixel), 0);
	const FVulkanTexture* OpacityRim = Context.CreateTexture(1, 1, OpacityRimPixel, sizeof(OpacityRimPixel), 0);
	TeamSpecularCall.MaskTexture = Context.CreateTexture(1, 1, OpacityAlphaPixel, sizeof(OpacityAlphaPixel), 0);
	for (int ShaderType = 23; ShaderType <= 26; ++ShaderType)
	{
		TeamSpecularCall.ShaderType = ShaderType;
		const bool TeamOpacity = ShaderType >= 25;
		TeamSpecularCall.SelfIlluminationTexture = TeamOpacity ? nullptr : OpacityRim;
		TeamSpecularCall.OpacityTexture = TeamOpacity ? Context.WhiteTexture : OpacityRim;
		TeamSpecularCall.ShaderColor[0] = 0.5f;
		TeamSpecularCall.ShaderColor[1] = TeamOpacity ? 0.f : 0.5f;
		TeamSpecularCall.ShaderColor[2] = TeamOpacity ? 0.25f : 0.5f;
		TeamSpecularCall.ShaderColor[3] = 0.6f;
		Context.RequestReadback();
		const bool OpacityRead = Context.Render(TeamSpecularLit) && Context.ReadPixels(Pixels);
		// Original opacity formulas: unlit uses diffuse*lighting+specular+rim,
		// lit includes rim in the lighting product, and team opacity replaces the
		// lit diffuse by c0 * t0 where the diffuse alpha is set. The red half of c0
		// must not leak in: the diffuse has no red.
		const int ExpectedBlue = TeamOpacity ? (ShaderType == 25 ? 48 : 32) : (ShaderType == 23 ? 64 : 28);
		const int ExpectedRed = 0;
		if (!OpacityRead || Pixels[LeftSample] < ExpectedBlue - 1 || Pixels[LeftSample] > ExpectedBlue + 1 ||
			!SameByte(Pixels[LeftSample + 1], 0) || Pixels[LeftSample + 2] < ExpectedRed - 1 || Pixels[LeftSample + 2] > ExpectedRed + 1 ||
			abs(Pixels[LeftSample + 3] - 218) > 1) // t2.a + c0_bias.a = 192 / 255 + 0.6 - 0.5
		{
			fprintf(stderr, "Opacity skin shader %d has wrong diffuse/specular/rim/team/alpha arithmetic: BGRA=%u,%u,%u,%u; expected approximately %d,0,%d,218\n",
				ShaderType, Pixels[LeftSample], Pixels[LeftSample + 1], Pixels[LeftSample + 2], Pixels[LeftSample + 3], ExpectedBlue, ExpectedRed);
			Context.Shutdown();
			SDL_DestroyWindow(Window);
			SDL_Quit();
			return 1;
		}
	}

	FVulkanFrame Team = Skin;
	Team.DrawCalls.back().ShaderType = 27;
	Team.DrawCalls.back().ShaderColor[0] = Team.DrawCalls.back().ShaderColor[1] = Team.DrawCalls.back().ShaderColor[2] = 0.5f;
	Context.RequestReadback();
	if (!Context.Render(Team) || !Context.ReadPixels(Pixels) ||
		!SameByte(Pixels[LeftSample], 96) || !SameByte(Pixels[LeftSample + 1], 0) || !SameByte(Pixels[LeftSample + 2], 0) ||
		!SameByte(Pixels[RightSample], 48) || !SameByte(Pixels[RightSample + 1], 192) || !SameByte(Pixels[RightSample + 2], 255))
	{
		fprintf(stderr, "Team shader discarded color interpolation: left BGR=%u,%u,%u right BGR=%u,%u,%u; expected 96,0,0 and 48,192,255\n",
			Pixels[LeftSample], Pixels[LeftSample + 1], Pixels[LeftSample + 2],
			Pixels[RightSample], Pixels[RightSample + 1], Pixels[RightSample + 2]);
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}
	FVulkanFrame EmissiveSpec = Textured;
	EmissiveSpec.DrawCalls.back().Texture = Skin.DrawCalls.back().Texture;
	EmissiveSpec.DrawCalls.back().SpecularTexture = TwoColorTexture;
	EmissiveSpec.DrawCalls.back().SelfIlluminationTexture = TwoColorTexture;
	EmissiveSpec.DrawCalls.back().CombineOperation = -1;
	EmissiveSpec.DrawCalls.back().ShaderType = 72;
	EmissiveSpec.DrawCalls.back().ShaderColor[0] = 0.25f;
	EmissiveSpec.DrawCalls.back().ShaderColor[1] = 0.25f;
	EmissiveSpec.DrawCalls.back().ShaderColor[2] = 0.5f;
	for (FVulkanVertex& Vertex : EmissiveSpec.Vertices)
	{
		Vertex.UV5[0] = Vertex.UV[0];
		Vertex.UV6[0] = Vertex.UV[0];
	}
	Context.RequestReadback();
	if (!Context.Render(EmissiveSpec) || !Context.ReadPixels(Pixels) ||
		!SameByte(Pixels[LeftSample], 32) || !SameByte(Pixels[LeftSample + 1], 0) || !SameByte(Pixels[LeftSample + 2], 0) ||
		!SameByte(Pixels[RightSample], 16) || !SameByte(Pixels[RightSample + 1], 32) || !SameByte(Pixels[RightSample + 2], 64))
	{
		fprintf(stderr, "Emissive-specular full-mask replacement failed: left BGR=%u,%u,%u right BGR=%u,%u,%u; expected 32,0,0 and 16,32,64\n",
			Pixels[LeftSample], Pixels[LeftSample + 1], Pixels[LeftSample + 2],
			Pixels[RightSample], Pixels[RightSample + 1], Pixels[RightSample + 2]);
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}
	const uint8_t EmptyMask[] = {255, 255, 255, 0};
	const uint8_t DistinctSpecularAlpha[] = {64, 0, 0, 192};
	const uint8_t DistinctSpecularMaskAlpha[] = {255, 255, 255, 64};
	const uint8_t DistinctEmissiveMaskAlpha[] = {255, 255, 255, 32};
	FVulkanFrame EmissiveSpecAlpha = EmissiveSpec;
	EmissiveSpecAlpha.DrawCalls.back().SpecularTexture = Context.CreateTexture(1, 1, DistinctSpecularAlpha, sizeof(DistinctSpecularAlpha), 0);
	EmissiveSpecAlpha.DrawCalls.back().SelfIlluminationTexture = Context.CreateTexture(1, 1, DistinctSpecularMaskAlpha, sizeof(DistinctSpecularMaskAlpha), 0);
	EmissiveSpecAlpha.DrawCalls.back().SpecularMaskTexture = Context.CreateTexture(1, 1, DistinctEmissiveMaskAlpha, sizeof(DistinctEmissiveMaskAlpha), 0);
	EmissiveSpecAlpha.DrawCalls.back().ShaderColor[3] = 0.5f;
	Context.RequestReadback();
	if (!Context.Render(EmissiveSpecAlpha) || !Context.ReadPixels(Pixels) || !SameByte(Pixels[LeftSample + 3], 96))
	{
		fprintf(stderr, "Emissive-specular output alpha did not use stage-1 specular alpha: got=%u expected=96 (stage2 mask alpha=64, emissive mask alpha=32, specular alpha=192)\n",
			Pixels[LeftSample + 3]);
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}
	FVulkanFrame EmissiveSpecRGB = EmissiveSpecAlpha;
	EmissiveSpecRGB.DrawCalls.back().SpecularMaskTexture = Context.CreateTexture(1, 1, EmptyMask, sizeof(EmptyMask), 0);
	Context.RequestReadback();
	if (!Context.Render(EmissiveSpecRGB) || !Context.ReadPixels(Pixels) ||
		!SameByte(Pixels[LeftSample], 144) || !SameByte(Pixels[LeftSample + 1], 0) || !SameByte(Pixels[LeftSample + 2], 0) || !SameByte(Pixels[LeftSample + 3], 96))
	{
		fprintf(stderr, "Emissive-specular stage2 mask must modulate RGB only: BGRA=%u,%u,%u,%u expected 144,0,0,96\n",
			Pixels[LeftSample], Pixels[LeftSample + 1], Pixels[LeftSample + 2], Pixels[LeftSample + 3]);
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}
	EmissiveSpec.DrawCalls.back().SpecularMaskTexture = Context.CreateTexture(1, 1, EmptyMask, sizeof(EmptyMask), 0);
	Context.RequestReadback();
	if (!Context.Render(EmissiveSpec) || !Context.ReadPixels(Pixels) ||
		!SameByte(Pixels[LeftSample], 192) || !SameByte(Pixels[LeftSample + 1], 0) || !SameByte(Pixels[LeftSample + 2], 0) ||
		!SameByte(Pixels[RightSample], 96) || !SameByte(Pixels[RightSample + 1], 255) || !SameByte(Pixels[RightSample + 2], 255))
	{
		fprintf(stderr, "Emissive-specular zero-mask lighting failed: left BGR=%u,%u,%u right BGR=%u,%u,%u; expected 192,0,0 and 96,255,255\n",
			Pixels[LeftSample], Pixels[LeftSample + 1], Pixels[LeftSample + 2],
			Pixels[RightSample], Pixels[RightSample + 1], Pixels[RightSample + 2]);
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}
	EmissiveSpec.DrawCalls.back().ShaderType = 73;
	Context.RequestReadback();
	if (!Context.Render(EmissiveSpec) || !Context.ReadPixels(Pixels) ||
		!SameByte(Pixels[LeftSample], 255) || !SameByte(Pixels[LeftSample + 1], 0) || !SameByte(Pixels[LeftSample + 2], 0) ||
		!SameByte(Pixels[RightSample], 128) || !SameByte(Pixels[RightSample + 1], 255) || !SameByte(Pixels[RightSample + 2], 255))
	{
		fprintf(stderr, "Emissive specular-lighting formula failed: left BGR=%u,%u,%u right BGR=%u,%u,%u; expected 255,0,0 and 128,255,255\n",
			Pixels[LeftSample], Pixels[LeftSample + 1], Pixels[LeftSample + 2],
			Pixels[RightSample], Pixels[RightSample + 1], Pixels[RightSample + 2]);
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}
	EmissiveSpecAlpha.DrawCalls.back().ShaderType = 73;
	Context.RequestReadback();
	if (!Context.Render(EmissiveSpecAlpha) || !Context.ReadPixels(Pixels) || !SameByte(Pixels[LeftSample + 3], 96))
	{
		fprintf(stderr, "Emissive specular-lighting output alpha did not use stage-1 specular alpha: got=%u expected=96\n",
			Pixels[LeftSample + 3]);
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}

	FVulkanFrame Emissive = Textured;
	Emissive.DrawCalls.back().Texture = TwoColorTexture;
	Emissive.DrawCalls.back().CombineOperation = -1;
	Emissive.DrawCalls.back().ShaderType = 71;
	Emissive.DrawCalls.back().ShaderColor[0] = 0.25f;
	Emissive.DrawCalls.back().ShaderColor[2] = 0.5f;
	Context.RequestReadback();
	if (!Context.Render(Emissive) || !Context.ReadPixels(Pixels) ||
		!SameByte(Pixels[LeftSample], 32) || !SameByte(Pixels[LeftSample + 1], 0) || !SameByte(Pixels[LeftSample + 2], 0) ||
		!SameByte(Pixels[RightSample], 16) || !SameByte(Pixels[RightSample + 1], 128) || !SameByte(Pixels[RightSample + 2], 64))
	{
		fprintf(stderr, "Unexpected emissive samples: left BGR=%u,%u,%u right BGR=%u,%u,%u\n",
			Pixels[LeftSample], Pixels[LeftSample + 1], Pixels[LeftSample + 2],
			Pixels[RightSample], Pixels[RightSample + 1], Pixels[RightSample + 2]);
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}
	const uint8_t HotMask[] = {255, 255, 255, 2};
	Emissive.DrawCalls.back().MaskTexture = Context.CreateTexture(1, 1, HotMask, sizeof(HotMask), 0);
	Context.RequestReadback();
	if (!Context.Render(Emissive) || !Context.ReadPixels(Pixels) ||
		!SameByte(Pixels[LeftSample], 32) || !SameByte(Pixels[LeftSample + 1], 0) || !SameByte(Pixels[LeftSample + 2], 0) ||
		!SameByte(Pixels[RightSample], 16) || !SameByte(Pixels[RightSample + 1], 128) || !SameByte(Pixels[RightSample + 2], 64))
	{
		fprintf(stderr, "Unexpected intermediate emissive-mask samples: left BGR=%u,%u,%u right BGR=%u,%u,%u\n",
			Pixels[LeftSample], Pixels[LeftSample + 1], Pixels[LeftSample + 2],
			Pixels[RightSample], Pixels[RightSample + 1], Pixels[RightSample + 2]);
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}
	const uint8_t TransparentMask[] = {255, 255, 255, 0};
	Emissive.DrawCalls.back().MaskTexture = Context.CreateTexture(1, 1, TransparentMask, sizeof(TransparentMask), 0);
	Context.RequestReadback();
	if (!Context.Render(Emissive) || !Context.ReadPixels(Pixels) ||
		!SameByte(Pixels[LeftSample], 128) || !SameByte(Pixels[LeftSample + 1], 0) || !SameByte(Pixels[LeftSample + 2], 0) ||
		!SameByte(Pixels[RightSample], 64) || !SameByte(Pixels[RightSample + 1], 255) || !SameByte(Pixels[RightSample + 2], 255))
	{
		fprintf(stderr, "Unexpected zero-mask emissive samples: left BGR=%u,%u,%u right BGR=%u,%u,%u\n",
			Pixels[LeftSample], Pixels[LeftSample + 1], Pixels[LeftSample + 2],
			Pixels[RightSample], Pixels[RightSample + 1], Pixels[RightSample + 2]);
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}

	const uint8_t OpaqueWhite[] = {255, 255, 255, 255};
	const uint8_t HalfRed[] = {0, 0, 255, 128};
	const uint8_t HalfGreen[] = {0, 255, 0, 128};
	const uint8_t HalfBlue[] = {255, 0, 0, 128};
	FVulkanFrame MultiProjector = Textured;
	MultiProjector.ClearColor[0] = MultiProjector.ClearColor[1] = MultiProjector.ClearColor[2] = 0.f;
	MultiProjector.ClearColor[3] = 1.f;
	MultiProjector.DrawCalls.back().Texture = Context.CreateTexture(1, 1, OpaqueWhite, sizeof(OpaqueWhite), 0);
	MultiProjector.DrawCalls.back().Texture2 = Context.CreateTexture(1, 1, HalfRed, sizeof(HalfRed), 0);
	MultiProjector.DrawCalls.back().MaskTexture = Context.CreateTexture(1, 1, HalfGreen, sizeof(HalfGreen), 0);
	MultiProjector.DrawCalls.back().LightmapTexture = Context.CreateTexture(1, 1, HalfBlue, sizeof(HalfBlue), 0);
	MultiProjector.DrawCalls.back().ShaderType = 90;
	MultiProjector.DrawCalls.back().ProjectionCount = 3;
	MultiProjector.DrawCalls.back().ProjectorMode = 2;
	MultiProjector.DrawCalls.back().BlendMode = 2;
	for (FVulkanVertex& Vertex : MultiProjector.Vertices)
	{
		Vertex.ProjectorAttenuation[0] = 0.25f;
		Vertex.ProjectorAttenuation[1] = 0.5f;
		Vertex.ProjectorAttenuation[2] = 0.75f;
	}
	Context.RequestReadback();
	if (!Context.Render(MultiProjector) || !Context.ReadPixels(Pixels) ||
		Pixels[LeftSample] < 69 || Pixels[LeftSample] > 75 ||
		Pixels[LeftSample + 1] < 45 || Pixels[LeftSample + 1] > 51 ||
		Pixels[LeftSample + 2] < 21 || Pixels[LeftSample + 2] > 27)
	{
		fprintf(stderr, "Three-projector original alpha composition failed: BGR=%u,%u,%u; expected approximately 72,48,24\n",
			Pixels[LeftSample], Pixels[LeftSample + 1], Pixels[LeftSample + 2]);
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}
	const uint8_t HalfOpacity[] = {255, 255, 255, 128};
	MultiProjector.DrawCalls.back().Texture = Context.CreateTexture(1, 1, HalfOpacity, sizeof(HalfOpacity), 0);
	Context.RequestReadback();
	if (!Context.Render(MultiProjector) || !Context.ReadPixels(Pixels) ||
		Pixels[LeftSample] < 33 || Pixels[LeftSample] > 39 ||
		Pixels[LeftSample + 1] < 21 || Pixels[LeftSample + 1] > 27 ||
		Pixels[LeftSample + 2] < 9 || Pixels[LeftSample + 2] > 15)
	{
		fprintf(stderr, "Multi-projector base opacity was not applied: BGR=%u,%u,%u; expected approximately 36,24,12\n",
			Pixels[LeftSample], Pixels[LeftSample + 1], Pixels[LeftSample + 2]);
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}

	FVulkanFrame Lightmapped = Textured;
	Lightmapped.DrawCalls.back().MaskTexture = nullptr;
	Lightmapped.DrawCalls.back().CombineOperation = -1;
	Lightmapped.DrawCalls.back().LightmapTexture = TwoColorTexture;
	Lightmapped.DrawCalls.back().LightmapScale = 2.f;
	for (FVulkanVertex& Vertex : Lightmapped.Vertices)
	{
		Vertex.UV4[0] = Vertex.Position[0] < 0.f ? -1.f : 2.f;
		Vertex.UV4[1] = 0.f;
	}
	const size_t LightmapLeft = ((720 / 2) * 1280 + 32) * 4;
	const size_t LightmapRight = ((720 / 2) * 1280 + 1248) * 4;
	Context.RequestReadback();
	if (!Context.Render(Lightmapped) || !Context.ReadPixels(Pixels) ||
		!SameByte(Pixels[LightmapLeft], 128) || !SameByte(Pixels[LightmapLeft + 1], 0) || !SameByte(Pixels[LightmapLeft + 2], 0) ||
		!SameByte(Pixels[LightmapRight], 64) || !SameByte(Pixels[LightmapRight + 1], 255) || !SameByte(Pixels[LightmapRight + 2], 255))
	{
		fprintf(stderr, "Unexpected clamped 2X lightmap samples: left BGR=%u,%u,%u right BGR=%u,%u,%u\n",
			Pixels[LightmapLeft], Pixels[LightmapLeft + 1], Pixels[LightmapLeft + 2],
			Pixels[LightmapRight], Pixels[LightmapRight + 1], Pixels[LightmapRight + 2]);
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}

	// D3D8 combines both operands before the lighting, so a masked glow is as dark as the rest of the surface.
	const uint8_t PanelPixel[] = {40, 80, 120, 255};
	const uint8_t GlowPixel[] = {200, 160, 100, 128};
	const uint8_t MaskPixel[] = {0, 0, 0, 255};
	const uint8_t HalfPixel[] = {128, 128, 128, 255};
	const FVulkanTexture* PanelTexture = Context.CreateTexture(1, 1, PanelPixel, sizeof(PanelPixel), 0);
	const FVulkanTexture* GlowTexture = Context.CreateTexture(1, 1, GlowPixel, sizeof(GlowPixel), 0);
	const FVulkanTexture* GlowMask = Context.CreateTexture(1, 1, MaskPixel, sizeof(MaskPixel), 0);
	const FVulkanTexture* HalfTexture = Context.CreateTexture(1, 1, HalfPixel, sizeof(HalfPixel), 0);
	// Gray only at the coordinates of its own slot (UV9).
	const uint8_t OffsetHalfPixels[] = {0, 0, 0, 0, 0, 0, 0, 0, 128, 128, 128, 255, 128, 128, 128, 255};
	const FVulkanTexture* OffsetHalfTexture = Context.CreateTexture(4, 1, OffsetHalfPixels, sizeof(OffsetHalfPixels), 0);
	const int Lit = 131072 | 262144, Bare = 131072, Unlit = 1024;
	const int Masked = VulkanCombinerStep(5, 0, 1, 0, false, false, CMS_Texture, 2);
	const struct
	{
		const char* Name;
		int Flags;
		int Steps[MAX_COMBINER_STEPS];
		bool Lightmap;
		uint32_t VertexColor;
		int Blue, Green, Red;
	} CombinerCases[] = {
		{"lightmapped shader", Lit | Unlit, {Masked}, true, 0xffffffffU, 100, 80, 50},
		{"lightmapped combiner", Bare | Unlit, {Masked}, true, 0xffffffffU, 100, 80, 50},
		{"vertex lit shader", Lit | 512, {Masked}, false, 0xff404040U, 100, 80, 50},
		{"vertex lit combiner", Bare, {Masked}, false, 0xff404040U, 200, 160, 100},
		{"vertex alpha mask", Lit | Unlit, {VulkanCombinerStep(5, 0, 1, 0, false, false, CMS_Vertex)}, false, 0x00ffffffU, 40, 80, 120},
		{"masked add", Lit | Unlit, {VulkanCombinerStep(6, 0, 1, 0, false, false, CMS_Operand)}, false, 0xffffffffU, 220, 200, 160},
		{"subtract", Lit | Unlit, {VulkanCombinerStep(4, 0, 1)}, false, 0xffffffffU, 160, 80, 0},
		{"multiply 2x", Lit | Unlit, {VulkanCombinerStep(2, 0, 1, 1)}, false, 0xffffffffU, 63, 100, 94},
		{"inverted mask", Lit | Unlit, {VulkanCombinerStep(5, 0, 1, 0, false, true, CMS_Texture, 2)}, false, 0xffffffffU, 40, 80, 120},
		// UCombiner(UCombiner(Panel * Glow) + Half)
		{"nested first operand", Lit | Unlit, {VulkanCombinerStep(3, 1, 3), VulkanCombinerStep(2, 0, 1)}, false, 0xffffffffU, 159, 178, 175},
		// UCombiner(UCombiner(Panel + Glow) - Half), the nested one is Material2
		{"nested second operand", Lit | Unlit, {VulkanCombinerStep(4, 0, 3, 0, true), VulkanCombinerStep(3, 0, 1)}, false, 0xffffffffU, 112, 112, 92},
		// The alpha of the inner combiner (255 * 128) is the blend factor of the outer one.
		{"nested alpha", Lit | Unlit, {VulkanCombinerStep(5, 0, 2), VulkanCombinerStep(0, 1, 1)}, false, 0xffffffffU, 20, 40, 60},
		// D3D8 blends a complex Material2 by the current alpha: its own one, that of a separate mask, inverted or not.
		{"inverted masked add", Lit | Unlit, {VulkanCombinerStep(6, 0, 1, 0, true, true)}, false, 0xffffffffU, 40, 80, 120},
		{"inverted masked add with a mask", Lit | Unlit, {VulkanCombinerStep(6, 0, 1, 0, true, true, CMS_Texture, 2)}, false, 0xffffffffU, 40, 80, 120},
		{"inverted alpha multiply", Lit | Unlit, {VulkanCombinerStep(5, 0, 2), VulkanCombinerStep(0, 1, 1, 0, false, true)}, false, 0xffffffffU, 40, 80, 120},
		{"constant mask", Lit | Unlit, {VulkanCombinerStep(5, 0, 1, 0, false, false, CMS_Constant, 64)}, false, 0xffffffffU, 80, 100, 115},
		{"three steps", Lit | Unlit, {VulkanCombinerStep(2, 0, 3), VulkanCombinerStep(2, 0, 1), VulkanCombinerStep(3, 0, 1)}, false, 0xffffffffU, 94, 76, 43},
	};
	for (const auto& Case : CombinerCases)
	{
		FVulkanFrame Combined = Textured;
		FVulkanDrawCall& Call = Combined.DrawCalls.back();
		Call.Texture = PanelTexture;
		Call.Texture2 = GlowTexture;
		Call.MaskTexture = GlowMask;
		Call.LightmapTexture = Case.Lightmap ? HalfTexture : nullptr;
		Call.LightmapScale = 1.f;
		Call.CombinerTexture = OffsetHalfTexture;
		std::copy(Case.Steps, Case.Steps + MAX_COMBINER_STEPS, Call.CombinerSteps);
		Call.MaterialFlags = Case.Flags;
		for (float& Tint : Call.Tint)
			Tint = 1.f;
		for (FVulkanVertex& Vertex : Combined.Vertices)
		{
			Vertex.Color = Case.VertexColor;
			Vertex.UV9[0] = 0.75f;
			Vertex.UV9[1] = 0.5f;
		}
		Context.RequestReadback();
		const int Expected[] = {Case.Blue, Case.Green, Case.Red};
		bool Matches = Context.Render(Combined) && Context.ReadPixels(Pixels);
		for (int Channel = 0; Matches && Channel < 3; ++Channel)
			Matches = Pixels[Center + Channel] >= Expected[Channel] - 1 && Pixels[Center + Channel] <= Expected[Channel] + 1;
		if (!Matches)
		{
			fprintf(stderr, "Combiner differs from D3D8 (%s): BGR=%u,%u,%u expected %d,%d,%d\n", Case.Name,
				Pixels[Center], Pixels[Center + 1], Pixels[Center + 2], Case.Blue, Case.Green, Case.Red);
			Context.Shutdown();
			SDL_DestroyWindow(Window);
			SDL_Quit();
			return 1;
		}
	}

	const uint8_t GlassDiffusePixel[] = {64, 128, 32, 64};
	const uint8_t GlassSpecularPixel[] = {32, 16, 8, 255};
	const FVulkanTexture* GlassDiffuse = Context.CreateTexture(1, 1, GlassDiffusePixel, sizeof(GlassDiffusePixel), 0);
	const FVulkanTexture* GlassSpecular = Context.CreateTexture(1, 1, GlassSpecularPixel, sizeof(GlassSpecularPixel), 0);
	FVulkanFrame SpecularInput = Textured;
	SpecularInput.DrawCalls.back().Texture = GlassSpecular;
	SpecularInput.DrawCalls.back().CombineOperation = -1;
	SpecularInput.DrawCalls.back().BlendMode = 0;
	Context.RequestReadback();
	if (!Context.Render(SpecularInput) || !Context.ReadPixels(Pixels))
		return 1;
	fprintf(stderr, "GLASS SPECULAR INPUT BGR=%u,%u,%u expected 32,16,8\n", Pixels[Center], Pixels[Center + 1], Pixels[Center + 2]);
	const FVulkanTexture* GlassMask = Context.CreateTexture(1, 1, GlassDiffusePixel, sizeof(GlassDiffusePixel), 0);
	bool GlassPassed = true;
	for (int Shader = 63; Shader <= 66; ++Shader)
	{
		FVulkanFrame Glass = Textured;
		Glass.ClearColor[0] = Glass.ClearColor[1] = Glass.ClearColor[2] = 0.f;
		Glass.ClearColor[3] = 1.f;
		Glass.DrawCalls.back().Texture = GlassDiffuse;
		Glass.DrawCalls.back().SpecularTexture = GlassSpecular;
		Glass.DrawCalls.back().MaskTexture = GlassMask;
		Glass.DrawCalls.back().CombineOperation = -1;
		Glass.DrawCalls.back().BlendMode = 2;
		Glass.DrawCalls.back().ShaderType = Shader;
		for (int Index = 0; Index < 3; ++Index)
			Glass.DrawCalls.back().Tint[Index] = 0.75f;
		if (Shader == 63)
		{
			FVulkanFrame RawGlass = Glass;
			RawGlass.DrawCalls.back().BlendMode = 0;
			Context.RequestReadback();
			if (Context.Render(RawGlass) && Context.ReadPixels(Pixels))
				fprintf(stderr, "GLASS RAW OUTPUT BGR=%u,%u,%u alpha=%u expected RGB 128,208,56; texture alpha=64\n",
					Pixels[Center], Pixels[Center + 1], Pixels[Center + 2], Pixels[Center + 3]);
		}
		Context.RequestReadback();
		const bool Rendered = Context.Render(Glass);
		const bool Read = Rendered && Context.ReadPixels(Pixels);
		const int ExpectedB = Shader == 63 ? 32 : Shader == 64 ? 36 : Shader == 65 ? 26 : 27;
		const int ExpectedG = Shader == 63 ? 52 : Shader == 64 ? 54 : Shader == 65 ? 49 : 50;
		const int ExpectedR = Shader == 63 ? 14 : Shader == 64 ? 15 : 13;
		if (!Read || !SameByte(Pixels[Center], ExpectedB) || !SameByte(Pixels[Center + 1], ExpectedG) || !SameByte(Pixels[Center + 2], ExpectedR))
		{
			fprintf(stderr, "Glass specular shader %d failed: BGR=%u,%u,%u; expected %d,%d,%d\n", Shader,
				Pixels[Center], Pixels[Center + 1], Pixels[Center + 2], ExpectedB, ExpectedG, ExpectedR);
			GlassPassed = false;
		}
	}
	FVulkanFrame DiffuseOpacity = Textured;
	DiffuseOpacity.ClearColor[0] = DiffuseOpacity.ClearColor[1] = DiffuseOpacity.ClearColor[2] = 0.f;
	DiffuseOpacity.ClearColor[3] = 1.f;
	DiffuseOpacity.DrawCalls.back().Texture = GlassDiffuse;
	DiffuseOpacity.DrawCalls.back().OpacityTexture = GlassDiffuse;
	DiffuseOpacity.DrawCalls.back().MaskTexture = nullptr;
	DiffuseOpacity.DrawCalls.back().CombineOperation = -1;
	DiffuseOpacity.DrawCalls.back().BlendMode = 2;
	DiffuseOpacity.DrawCalls.back().ShaderType = 94;
	Context.RequestReadback();
	const bool DiffuseOpacityRendered = Context.Render(DiffuseOpacity);
	const bool DiffuseOpacityRead = DiffuseOpacityRendered && Context.ReadPixels(Pixels);
	if (!DiffuseOpacityRead || !SameByte(Pixels[Center], 32) || !SameByte(Pixels[Center + 1], 64) || !SameByte(Pixels[Center + 2], 16))
	{
		fprintf(stderr, "Diffuse-opacity shader failed: BGR=%u,%u,%u; expected 32,64,16\n",
			Pixels[Center], Pixels[Center + 1], Pixels[Center + 2]);
		GlassPassed = false;
	}
	if (!GlassPassed)
	{
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}

	FVulkanFrame EmissiveSpecial = Textured;
	EmissiveSpecial.DrawCalls.back().Texture = GlassDiffuse;
	EmissiveSpecial.DrawCalls.back().SpecularTexture = GlassSpecular;
	EmissiveSpecial.DrawCalls.back().SpecularMaskTexture = GlassMask;
	EmissiveSpecial.DrawCalls.back().CombineOperation = -1;
	EmissiveSpecial.DrawCalls.back().BlendMode = 0;
	EmissiveSpecial.DrawCalls.back().ShaderType = 74;
	EmissiveSpecial.DrawCalls.back().ShaderColor[0] = 0.5f;
	EmissiveSpecial.DrawCalls.back().ShaderColor[1] = 0.75f;
	EmissiveSpecial.DrawCalls.back().ShaderColor[2] = 0.25f;
	EmissiveSpecial.DrawCalls.back().ShaderColor[3] = 1.f;
	for (FVulkanVertex& Vertex : EmissiveSpecial.Vertices)
	{
		Vertex.UV5[0] = Vertex.UV[0];
		Vertex.UV5[1] = Vertex.UV[1];
	}
	Context.RequestReadback();
	if (!Context.Render(EmissiveSpecial) || !Context.ReadPixels(Pixels) ||
		!SameByte(Pixels[Center], 8) || !SameByte(Pixels[Center + 1], 12) || !SameByte(Pixels[Center + 2], 4))
	{
		fprintf(stderr, "Emissive-specular material discarded its saturated specular stage: BGR=%u,%u,%u; expected 8,12,4\n",
			Pixels[Center], Pixels[Center + 1], Pixels[Center + 2]);
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}
	const uint8_t NoEmissionPixel[] = {255, 255, 255, 0};
	EmissiveSpecial.DrawCalls.back().SpecularMaskTexture = Context.CreateTexture(1, 1, NoEmissionPixel, sizeof(NoEmissionPixel), 0);
	Context.RequestReadback();
	if (!Context.Render(EmissiveSpecial) || !Context.ReadPixels(Pixels) ||
		!SameByte(Pixels[Center], 128) || !SameByte(Pixels[Center + 1], 255) || !SameByte(Pixels[Center + 2], 64))
	{
		fprintf(stderr, "Emissive-specular material changed its unmasked diffuse lighting: BGR=%u,%u,%u; expected 128,255,64\n",
			Pixels[Center], Pixels[Center + 1], Pixels[Center + 2]);
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}

	const uint8_t NeutralDistortionPixel[] = {128, 128, 128, 255};
	const uint8_t NegativeDistortionPixel[] = {128, 128, 0, 255};
	const uint8_t RejectMaskPixel[] = {255, 255, 255, 0};
	const FVulkanTexture* NeutralDistortion = Context.CreateTexture(1, 1, NeutralDistortionPixel, sizeof(NeutralDistortionPixel), 0);
	const FVulkanTexture* NegativeDistortion = Context.CreateTexture(1, 1, NegativeDistortionPixel, sizeof(NegativeDistortionPixel), 0);
	const FVulkanTexture* RejectMask = Context.CreateTexture(1, 1, RejectMaskPixel, sizeof(RejectMaskPixel), 0);
	bool DistortionPassed = true;
	for (int Mode = 0; Mode < AA_Count; ++Mode)
	{
		if (!Context.Resize(Mode == 1 ? 960 : 1280, Mode == 1 ? 540 : 720) || !Context.SetAntiAliasingMode(Mode))
		{
			fprintf(stderr, "Unable to select distortion test mode %d: %s\n", Mode, Context.GetError());
			DistortionPassed = false;
			break;
		}
		FVulkanFrame Distortion = Textured;
		for (FVulkanVertex& Vertex : Distortion.Vertices)
		{
			Vertex.UV3[0] = Vertex.UV[0];
			Vertex.UV3[1] = Vertex.UV[1];
		}
		Distortion.ClearColor[0] = Distortion.ClearColor[1] = Distortion.ClearColor[2] = 0.f;
		Distortion.ClearColor[3] = 1.f;
		Distortion.DrawCalls.back().Texture = Context.CreateTexture(2, 1, TwoColors, sizeof(TwoColors), 0, PointClamped);
		Distortion.DrawCalls.back().CombineOperation = -1;
		Distortion.DrawCalls.push_back(Distortion.DrawCalls.back());
		FVulkanDrawCall& Distort = Distortion.DrawCalls.back();
		Distort.Texture = NegativeDistortion;
		Distort.MaskTexture = GlassSpecular;
		Distort.ShaderType = 13;
		Distort.DistortionAmount = float(Context.GetWidth() / 4 + 32) * DISTORTION_HEIGHT / Context.GetHeight();
		Distort.AlphaTest = true;
		Distort.AlphaRef = 0.f;
		Distort.DepthTest = 0;
		Distort.DepthWrite = 0;
		const size_t OffsetSample = ((Context.GetHeight() / 2) * Context.GetWidth() + Context.GetWidth() / 4) * 4;
		FVulkanFrame Source = Distortion;
		Source.DrawCalls.resize(1);
		Context.RequestReadback();
		const bool SourceRead = Context.Render(Source) && Context.ReadPixels(Pixels);
		if (!SourceRead || !SameByte(Pixels[OffsetSample], 64) || !SameByte(Pixels[OffsetSample + 1], 0) || !SameByte(Pixels[OffsetSample + 2], 0))
		{
			fprintf(stderr, "Distortion mode %d source scene is invalid: BGR=%u,%u,%u; expected 64,0,0\n", Mode,
				Pixels[OffsetSample], Pixels[OffsetSample + 1], Pixels[OffsetSample + 2]);
			DistortionPassed = false;
		}
		Context.RequestReadback();
		const bool OffsetRead = Context.Render(Distortion) && Context.ReadPixels(Pixels);
		if (!OffsetRead || !SameByte(Pixels[OffsetSample], 32) || !SameByte(Pixels[OffsetSample + 1], 128) || !SameByte(Pixels[OffsetSample + 2], 255))
		{
			fprintf(stderr, "Distortion mode %d did not sample the scene at its offset: BGR=%u,%u,%u; expected 32,128,255\n", Mode,
				Pixels[OffsetSample], Pixels[OffsetSample + 1], Pixels[OffsetSample + 2]);
			DistortionPassed = false;
		}
		Distort.Texture = NeutralDistortion;
		Distort.MaskTexture = GlassSpecular;
		Context.RequestReadback();
		const bool NeutralRead = Context.Render(Distortion) && Context.ReadPixels(Pixels);
		if (!NeutralRead || !SameByte(Pixels[OffsetSample], 64) || !SameByte(Pixels[OffsetSample + 1], 0) || !SameByte(Pixels[OffsetSample + 2], 0))
		{
			fprintf(stderr, "Distortion mode %d zero-offset scene sample differs: BGR=%u,%u,%u; expected 64,0,0\n", Mode,
				Pixels[OffsetSample], Pixels[OffsetSample + 1], Pixels[OffsetSample + 2]);
			DistortionPassed = false;
		}
		std::vector<uint8_t> Snapshot;
		const uint32_t SnapshotWidth = Context.GetWidth() * (Mode == 2 ? 2 : 1);
		const uint32_t SnapshotHeight = Context.GetHeight() * (Mode == 2 ? 2 : 1);
		const size_t SnapshotSample = ((SnapshotHeight / 2) * SnapshotWidth + SnapshotWidth / 4) * 4;
		if (!Context.ReadSceneSnapshot(Snapshot) || Snapshot.size() != size_t(SnapshotWidth) * SnapshotHeight * 4 ||
			!VULKAN_ONLY(Context.SceneSnapshot->Usage & VK_IMAGE_USAGE_TRANSFER_SRC_BIT) ||
			!SameByte(Snapshot[SnapshotSample], 64) || !SameByte(Snapshot[SnapshotSample + 1], 0) || !SameByte(Snapshot[SnapshotSample + 2], 0))
		{
			fprintf(stderr, "Distortion mode %d snapshot is incorrect: BGR=%u,%u,%u; expected 64,0,0\n", Mode,
				Snapshot[SnapshotSample], Snapshot[SnapshotSample + 1], Snapshot[SnapshotSample + 2]);
			DistortionPassed = false;
		}
		Distort.Texture = NegativeDistortion;
		Distort.MaskTexture = RejectMask;
		Context.RequestReadback();
		const bool MaskRead = Context.Render(Distortion) && Context.ReadPixels(Pixels);
		if (!MaskRead || !SameByte(Pixels[OffsetSample], 64) || !SameByte(Pixels[OffsetSample + 1], 0) || !SameByte(Pixels[OffsetSample + 2], 0))
		{
			fprintf(stderr, "Distortion mode %d replaced masked-out scene pixels: BGR=%u,%u,%u; expected 64,0,0\n", Mode,
				Pixels[OffsetSample], Pixels[OffsetSample + 1], Pixels[OffsetSample + 2]);
			DistortionPassed = false;
		}
		if (Mode == 2)
		{
			Distort.Layer = 1;
			Distort.Texture = NeutralDistortion;
			Distort.MaskTexture = GlassSpecular;
			Context.RequestReadback();
			const bool OverlayRead = Context.Render(Distortion) && Context.ReadPixels(Pixels);
			if (!OverlayRead || !SameByte(Pixels[OffsetSample], 64) || !SameByte(Pixels[OffsetSample + 1], 0) || !SameByte(Pixels[OffsetSample + 2], 0))
			{
				fprintf(stderr, "SSAA overlay distortion continuation failed: BGR=%u,%u,%u; expected 64,0,0\n",
					Pixels[OffsetSample], Pixels[OffsetSample + 1], Pixels[OffsetSample + 2]);
				DistortionPassed = false;
			}
		}
	}
	if (!DistortionPassed || !Context.Resize(1280, 720) || !Context.SetAntiAliasingMode(1))
	{
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}

	const float Green[] = {0.f, 1.f, 0.f, 1.f};
	const float Red[] = {1.f, 0.f, 0.f, 1.f};
	FVulkanFrame DepthOrder;
	AddDepthTriangle(DepthOrder, 0.25f, Green);
	AddDepthTriangle(DepthOrder, 0.75f, Red);
	Context.RequestReadback();
	if (!Context.Render(DepthOrder) || !Context.ReadPixels(Pixels) ||
		!SameByte(Pixels[Center], 0) || !SameByte(Pixels[Center + 1], 255) || !SameByte(Pixels[Center + 2], 0))
	{
		fprintf(stderr, "Far geometry overwrote nearer geometry: BGRA=%u,%u,%u,%u; expected green\n",
			Pixels[Center], Pixels[Center + 1], Pixels[Center + 2], Pixels[Center + 3]);
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}

	const float White[] = {1.f, 1.f, 1.f, 1.f};
	AddDepthTriangle(DepthOrder, 0.5f, White, 0, 0);
	Context.RequestReadback();
	if (!Context.Render(DepthOrder) || !Context.ReadPixels(Pixels) ||
		!SameByte(Pixels[Center], 255) || !SameByte(Pixels[Center + 1], 255) || !SameByte(Pixels[Center + 2], 255))
	{
		fprintf(stderr, "Depth-test-disabled overlay did not render: BGRA=%u,%u,%u,%u; expected white\n",
			Pixels[Center], Pixels[Center + 1], Pixels[Center + 2], Pixels[Center + 3]);
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}

	FVulkanFrame ClearDepth;
	AddDepthTriangle(ClearDepth, 0.25f, Green);
	AddDepthTriangle(ClearDepth, 0.75f, Red);
	ClearDepth.DrawCalls.back().ClearDepth = 1;
	AddDepthTriangle(ClearDepth, 0.5f, White);
	Context.RequestReadback();
	if (!Context.Render(ClearDepth) || !Context.ReadPixels(Pixels) ||
		!SameByte(Pixels[Center], 255) || !SameByte(Pixels[Center + 1], 255) || !SameByte(Pixels[Center + 2], 255))
	{
		fprintf(stderr, "Ordered depth clear did not replace prior geometry: BGRA=%u,%u,%u,%u; expected white\n",
			Pixels[Center], Pixels[Center + 1], Pixels[Center + 2], Pixels[Center + 3]);
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}

	FVulkanFrame ReadOnlyDepth;
	AddDepthTriangle(ReadOnlyDepth, 0.25f, Green);
	AddDepthTriangle(ReadOnlyDepth, 0.5f, Red, 1, 0);
	AddDepthTriangle(ReadOnlyDepth, 0.375f, White, 1, 0);
	Context.RequestReadback();
	if (!Context.Render(ReadOnlyDepth) || !Context.ReadPixels(Pixels) ||
		!SameByte(Pixels[Center], 0) || !SameByte(Pixels[Center + 1], 255) || !SameByte(Pixels[Center + 2], 0))
	{
		fprintf(stderr, "Read-only depth created an occluding surface: BGRA=%u,%u,%u,%u; expected green\n",
			Pixels[Center], Pixels[Center + 1], Pixels[Center + 2], Pixels[Center + 3]);
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}

	for (int AAMode = 0; AAMode < AA_Count; ++AAMode)
	{
		if (!Context.SetAntiAliasingMode(AAMode))
		{
			fprintf(stderr, "Unable to select AA mode %d for stencil checks: %s\n", AAMode, Context.GetError());
			Context.Shutdown();
			SDL_DestroyWindow(Window);
			SDL_Quit();
			return 1;
		}
		FVulkanFrame SkyMask;
		AddDepthTriangle(SkyMask, 0.75f, Green);
		SkyMask.DrawCalls.back().StencilTest = 1;
		SkyMask.DrawCalls.back().StencilReference = 1;
		SkyMask.DrawCalls.back().StencilPass = VK_STENCIL_OP_REPLACE;
		AddDepthTriangle(SkyMask, 0.5f, Red);
		SkyMask.DrawCalls.back().StencilTest = 1;
		SkyMask.DrawCalls.back().StencilCompare = VK_COMPARE_OP_EQUAL;
		SkyMask.DrawCalls.back().StencilReference = 0;
		Context.RequestReadback();
		if (!Context.Render(SkyMask) || !Context.ReadPixels(Pixels) ||
			!SameByte(Pixels[Center], 0) || !SameByte(Pixels[Center + 1], 255) || !SameByte(Pixels[Center + 2], 0))
		{
			fprintf(stderr, "AA %d sky ignored the stencil mask: BGRA=%u,%u,%u,%u; expected world green\n",
				AAMode, Pixels[Center], Pixels[Center + 1], Pixels[Center + 2], Pixels[Center + 3]);
			Context.Shutdown();
			SDL_DestroyWindow(Window);
			SDL_Quit();
			return 1;
		}
		AddDepthTriangle(SkyMask, 0.5f, White, 1, 0);
		SkyMask.DrawCalls.back().ColorWriteEnable = 0;
		SkyMask.DrawCalls.back().StencilTest = 1;
		SkyMask.DrawCalls.back().StencilReference = 0;
		SkyMask.DrawCalls.back().StencilPass = VK_STENCIL_OP_REPLACE;
		AddDepthTriangle(SkyMask, 0.5f, Red);
		SkyMask.DrawCalls.back().StencilTest = 1;
		SkyMask.DrawCalls.back().StencilCompare = VK_COMPARE_OP_EQUAL;
		SkyMask.DrawCalls.back().StencilReference = 0;
		Context.RequestReadback();
		if (!Context.Render(SkyMask) || !Context.ReadPixels(Pixels) ||
			!SameByte(Pixels[Center], 0) || !SameByte(Pixels[Center + 1], 0) || !SameByte(Pixels[Center + 2], 255))
		{
			fprintf(stderr, "AA %d stencil replacement did not reveal sky: BGRA=%u,%u,%u,%u; expected red\n",
				AAMode, Pixels[Center], Pixels[Center + 1], Pixels[Center + 2], Pixels[Center + 3]);
			Context.Shutdown();
			SDL_DestroyWindow(Window);
			SDL_Quit();
			return 1;
		}
	}
	if (!Context.SetAntiAliasingMode(1))
	{
		fprintf(stderr, "Unable to restore FXAA after stencil checks: %s\n", Context.GetError());
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}

	const uint8_t AlphaTestColors[] = {255, 128, 32, 64, 255, 128, 32, 0, 255, 128, 32, 65};
	const FVulkanTexture* AlphaTestTexture = Context.CreateTexture(3, 1, AlphaTestColors, sizeof(AlphaTestColors), 0);
	bool AlphaTestsPassed = true;
	for (int Index = 0; Index < 4; ++Index)
	{
		FVulkanFrame AlphaTestFrame = Textured;
		AlphaTestFrame.ClearColor[0] = AlphaTestFrame.ClearColor[1] = AlphaTestFrame.ClearColor[2] = 0.f;
		AlphaTestFrame.ClearColor[3] = 1.f;
		AlphaTestFrame.DrawCalls.back().Texture = AlphaTestTexture;
		AlphaTestFrame.DrawCalls.back().MaskTexture = nullptr;
		AlphaTestFrame.DrawCalls.back().CombineOperation = -1;
		AlphaTestFrame.DrawCalls.back().AlphaTest = Index != 3;
		AlphaTestFrame.DrawCalls.back().AlphaRef = Index == 0 ? 64.f / 255.f : Index == 1 ? 0.f : Index == 2 ? 64.f / 255.f : 1.f;
		for (FVulkanVertex& Vertex : AlphaTestFrame.Vertices)
		{
			Vertex.UV[0] = (Index == 3 ? 2.5f : Index + 0.5f) / 3.f;
			Vertex.UV[1] = 0.f;
		}
		Context.RequestReadback();
		const bool AlphaRendered = Context.Render(AlphaTestFrame);
		const bool AlphaRead = AlphaRendered && Context.ReadPixels(Pixels);
		const bool ExpectedDraw = Index >= 2;
		const bool Correct = AlphaRead && (ExpectedDraw
			? Pixels[Center] == 255 && Pixels[Center + 1] == 128 && Pixels[Center + 2] == 32
			: Pixels[Center] == 0 && Pixels[Center + 1] == 0 && Pixels[Center + 2] == 0);
		if (!Correct)
		{
			fprintf(stderr, "Strict alpha test failed: alpha=%u ref=%f expected=%s BGRA=%u,%u,%u,%u\n",
				AlphaTestColors[Index * 4 + 3], AlphaTestFrame.DrawCalls.back().AlphaRef, ExpectedDraw ? "draw" : "discard",
				Pixels[Center], Pixels[Center + 1], Pixels[Center + 2], Pixels[Center + 3]);
			AlphaTestsPassed = false;
		}
	}
	if (!AlphaTestsPassed)
	{
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}

	const uint8_t OpaquePixel[] = {255, 128, 32, 255};
	const uint8_t ZeroOpacityPixel[] = {255, 255, 255, 0};
	const uint8_t HalfOpacityPixel[] = {255, 255, 255, 128};
	const FVulkanTexture* OpaqueTexture = Context.CreateTexture(1, 1, OpaquePixel, sizeof(OpaquePixel), 0);
	const FVulkanTexture* ZeroOpacityTexture = Context.CreateTexture(1, 1, ZeroOpacityPixel, sizeof(ZeroOpacityPixel), 0);
	const FVulkanTexture* HalfOpacityTexture = Context.CreateTexture(1, 1, HalfOpacityPixel, sizeof(HalfOpacityPixel), 0);
	bool OpacityPassed = true;
	for (int Index = 0; Index < 3; ++Index)
	{
		FVulkanFrame OpacityFrame = Textured;
		OpacityFrame.ClearColor[0] = OpacityFrame.ClearColor[1] = OpacityFrame.ClearColor[2] = 0.f;
		OpacityFrame.ClearColor[3] = 1.f;
		OpacityFrame.DrawCalls.back().Texture = OpaqueTexture;
		OpacityFrame.DrawCalls.back().MaskTexture = nullptr;
		OpacityFrame.DrawCalls.back().CombineOperation = -1;
		OpacityFrame.DrawCalls.back().BlendMode = 2;
		OpacityFrame.DrawCalls.back().AlphaTest = true;
		OpacityFrame.DrawCalls.back().AlphaRef = 0.f;
		OpacityFrame.DrawCalls.back().OpacityTexture = Index == 1 ? nullptr : Index == 2 ? HalfOpacityTexture : ZeroOpacityTexture;
		OpacityFrame.DrawCalls.back().OpacityScale = Index == 1 ? 0.f : 1.f;
		Context.RequestReadback();
		const bool OpacityRendered = Context.Render(OpacityFrame);
		const bool OpacityRead = OpacityRendered && Context.ReadPixels(Pixels);
		const bool Correct = OpacityRead && (Index == 2
			? Pixels[Center] >= 127 && Pixels[Center] <= 129 && Pixels[Center + 1] >= 63 && Pixels[Center + 1] <= 65 && Pixels[Center + 2] >= 15 && Pixels[Center + 2] <= 17
			: Pixels[Center] == 0 && Pixels[Center + 1] == 0 && Pixels[Center + 2] == 0);
		if (!Correct)
		{
			fprintf(stderr, "Shader opacity channel was discarded: case=%d BGRA=%u,%u,%u,%u\n", Index,
				Pixels[Center], Pixels[Center + 1], Pixels[Center + 2], Pixels[Center + 3]);
			OpacityPassed = false;
		}
	}
	if (!OpacityPassed)
	{
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}

	const FVulkanTexture* Retired = Context.CreateTexture(1, 1, Pink, sizeof(Pink), 0);
	if (!Context.Present())
	{
		fprintf(stderr, "Unable to upload the texture before retirement: %s\n", Context.GetError());
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}
#ifndef AVARIS_TEST_GLES
	Context.GetDescriptor(Uncompressed, Retired, nullptr);
#endif
	const size_t TexturesBeforeRelease = Context.GetTextureCount();
	Context.ReleaseTexture(Retired);
	if (Context.GetTextureCount() != TexturesBeforeRelease - 1 || Context.GetDeferredTextureCount() != 1)
	{
		fprintf(stderr, "Texture disposal did not retire exactly one GPU texture\n");
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}
	FVulkanFrame Retiring = Textured;
	Retiring.DrawCalls.clear();
	Retiring.DrawCalls.push_back(FVulkanDrawCall());
	Retiring.DrawCalls.back().IndexCount = 6;
	Retiring.DrawCalls.back().Texture = Retired;
	Context.RequestReadback();
	if (!Context.Render(Retiring) || !Context.ReadPixels(Pixels) ||
		!SameByte(Pixels[Center], 32) || !SameByte(Pixels[Center + 1], 128) || !SameByte(Pixels[Center + 2], 255))
	{
		fprintf(stderr, "A pending frame could not use its retired texture: BGR=%u,%u,%u\n",
			Pixels[Center], Pixels[Center + 1], Pixels[Center + 2]);
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}
	if (!Context.Present() || Context.GetDeferredTextureCount() != 0 || Context.GetTextureCount() != TexturesBeforeRelease - 1)
	{
		fprintf(stderr, "Retired GPU texture was not released after its pending frame\n");
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}

	if (!Context.SetAntiAliasingMode(0))
		return 1;
	const float OccluderTint[] = {1.f, 0.f, 0.f, 1.f};
	const float QueryTint[] = {1.f, 1.f, 1.f, 1.f};
	FVulkanFrame Occluder;
	AddDepthTriangle(Occluder, 0.f, OccluderTint);
	AddDepthTriangle(Occluder, 0.5f, QueryTint, 1, 0);
	Occluder.DrawCalls.back().ColorWriteEnable = 0;
	Occluder.DrawCalls.back().OcclusionQuery = 1;
	Context.BeginOcclusionQuery(1);
	Context.RequestReadback();
	if (!Context.Render(Occluder) || !Context.Present())
	{
		fprintf(stderr, "Unable to submit hidden occlusion query\n");
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}
	uint64_t HiddenPixels = 1;
	for (int Attempt = 0; Attempt < 4 && !Context.GetOcclusionQueryResults(1, HiddenPixels); ++Attempt)
		Context.Present();
	FVulkanFrame ReusedQuery = Textured;
	ReusedQuery.DrawCalls.back().Texture = nullptr;
	ReusedQuery.DrawCalls.back().ColorWriteEnable = 0;
	ReusedQuery.DrawCalls.back().DepthWrite = 0;
	ReusedQuery.DrawCalls.back().OcclusionQuery = 1;
	if (!Context.BeginOcclusionQuery(1) || !Context.Render(ReusedQuery) || !Context.Present())
	{
		fprintf(stderr, "Unable to reuse an occlusion query immediately after reading its result\n");
		return 1;
	}
	uint64_t ReusedPixels = 0;
	for (int Attempt = 0; Attempt < 4 && !Context.GetOcclusionQueryResults(1, ReusedPixels); ++Attempt)
		Context.Present();
	if (ReusedPixels == 0)
	{
		fprintf(stderr, "Immediately reused occlusion query returned no visible pixels\n");
		return 1;
	}
	if (!Context.BeginOcclusionQuery(1) || !Context.Render(ReusedQuery) || !Context.Present() ||
		!Context.BeginOcclusionQuery(1) || !Context.Render(ReusedQuery) || !Context.Present())
	{
		fprintf(stderr, "Unable to reuse an occlusion query without reading its previous result\n");
		return 1;
	}
	uint64_t UnreadReusedPixels = 0;
	for (int Attempt = 0; Attempt < 4 && !Context.GetOcclusionQueryResults(1, UnreadReusedPixels); ++Attempt)
		Context.Present();
	if (UnreadReusedPixels == 0)
	{
		fprintf(stderr, "Query reused with an unread previous result returned no visible pixels\n");
		return 1;
	}
	FVulkanFrame VisibleQuery = Textured;
	VisibleQuery.DrawCalls.back().Texture = nullptr;
	VisibleQuery.DrawCalls.back().ColorWriteEnable = 0;
	VisibleQuery.DrawCalls.back().DepthWrite = 0;
	VisibleQuery.DrawCalls.back().OcclusionQuery = 2;
	Context.BeginOcclusionQuery(2);
	if (!Context.Render(VisibleQuery) || !Context.Present())
	{
		fprintf(stderr, "Unable to submit visible occlusion query\n");
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}
	uint64_t VisiblePixels = 0;
	for (int Attempt = 0; Attempt < 4 && !Context.GetOcclusionQueryResults(2, VisiblePixels); ++Attempt)
		Context.Present();
	if (HiddenPixels != 0 || VisiblePixels == 0)
	{
		Context.ReadPixels(Pixels);
		fprintf(stderr, "Hidden framebuffer BGR=%u,%u,%u\n", Pixels[Center], Pixels[Center + 1], Pixels[Center + 2]);
		fprintf(stderr, "Occlusion query visibility mismatch: hidden=%llu visible=%llu\n",
			(unsigned long long)HiddenPixels, (unsigned long long)VisiblePixels);
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}
	FVulkanFrame TwoPassQuery;
	AddDepthTriangle(TwoPassQuery, 0.9f, QueryTint);
	AddDepthTriangle(TwoPassQuery, 0.5f, QueryTint);
	AddDepthTriangle(TwoPassQuery, 0.75f, QueryTint, 1, 0);
	TwoPassQuery.DrawCalls[1].ColorWriteEnable = 0;
	TwoPassQuery.DrawCalls[1].OcclusionQueryStart = 3;
	TwoPassQuery.DrawCalls[2].ColorWriteEnable = 0;
	TwoPassQuery.DrawCalls.back().OcclusionQuery = 3;
	Context.BeginOcclusionQuery(3);
	if (!Context.Render(TwoPassQuery) || !Context.Present())
	{
		fprintf(stderr, "Unable to submit two-pass actor occlusion query\n");
		return 1;
	}
	uint64_t TwoPassPixels = 0;
	for (int Attempt = 0; Attempt < 4 && !Context.GetOcclusionQueryResults(3, TwoPassPixels); ++Attempt)
		Context.Present();
	FVulkanFrame VisiblePassOnly = TwoPassQuery;
	VisiblePassOnly.DrawCalls[1].OcclusionQueryStart = -1;
	VisiblePassOnly.DrawCalls[1].OcclusionQuery = 4;
	VisiblePassOnly.DrawCalls[2].OcclusionQuery = -1;
	Context.BeginOcclusionQuery(4);
	if (!Context.Render(VisiblePassOnly) || !Context.Present())
		return 1;
	uint64_t FirstPassPixels = 0;
	for (int Attempt = 0; Attempt < 4 && !Context.GetOcclusionQueryResults(4, FirstPassPixels); ++Attempt)
		Context.Present();
	FVulkanFrame LastPassOnly = TwoPassQuery;
	LastPassOnly.DrawCalls[1].OcclusionQueryStart = -1;
	LastPassOnly.DrawCalls[2].OcclusionQuery = 5;
	Context.BeginOcclusionQuery(5);
	if (!Context.Render(LastPassOnly) || !Context.Present())
		return 1;
	uint64_t LastPassPixels = 1;
	for (int Attempt = 0; Attempt < 4 && !Context.GetOcclusionQueryResults(5, LastPassPixels); ++Attempt)
		Context.Present();
	printf("ACTOR QUERY range=%llu first=%llu last=%llu\n",
		(unsigned long long)TwoPassPixels, (unsigned long long)FirstPassPixels, (unsigned long long)LastPassPixels);
	if (FirstPassPixels == 0 || TwoPassPixels == 0 || LastPassPixels != 0)
	{
		fprintf(stderr, "Actor query ignored its visible first pass and reported only the depth-failing last pass\n");
		return 1;
	}

	for (int ClearFirst = 0; ClearFirst < 2; ++ClearFirst)
	{
		const int Query = 6 + ClearFirst;
		FVulkanFrame ClearQuery = Textured;
		ClearQuery.DrawCalls.back().Texture = nullptr;
		ClearQuery.DrawCalls.back().ColorWriteEnable = 0;
		FVulkanDrawCall Clear;
		Clear.ClearDepth = 1;
		Clear.ClearDepthValue = 1.f;
		Clear.ColorWriteEnable = 0;
		if (ClearFirst)
		{
			Clear.OcclusionQueryStart = Query;
			ClearQuery.DrawCalls.back().OcclusionQuery = Query;
			ClearQuery.DrawCalls.insert(ClearQuery.DrawCalls.begin(), Clear);
		}
		else
		{
			ClearQuery.DrawCalls.back().OcclusionQueryStart = Query;
			Clear.OcclusionQuery = Query;
			ClearQuery.DrawCalls.push_back(Clear);
		}
		Context.BeginOcclusionQuery(Query);
		if (!Context.Render(ClearQuery) || !Context.Present())
			return 1;
		uint64_t ClearPixels = 0;
		bool ClearComplete = false;
		for (int Attempt = 0; Attempt < 4; ++Attempt)
		{
			if (Context.GetOcclusionQueryResults(Query, ClearPixels))
			{
				ClearComplete = true;
				break;
			}
			Context.Present();
		}
		if (!ClearComplete || ClearPixels == 0)
		{
			fprintf(stderr, "Clear command broke actor query balance: clearFirst=%d complete=%d pixels=%llu\n",
				ClearFirst, ClearComplete, (unsigned long long)ClearPixels);
			return 1;
		}
	}

	const FVulkanTexture* Offscreen = Context.CreateRenderTarget(64, 64);
	std::vector<uint8_t> TargetPixels;
	if (!Offscreen || !Context.RenderToTexture(Offscreen, Textured) || !Context.ReadTargetPixels(Offscreen, TargetPixels) ||
		TargetPixels.size() != 64 * 64 * 4 ||
		TargetPixels[(32 * 64 + 16) * 4] < 60 || TargetPixels[(32 * 64 + 16) * 4] > 68 || TargetPixels[(32 * 64 + 16) * 4 + 1] > 6 || TargetPixels[(32 * 64 + 16) * 4 + 2] > 6 ||
		TargetPixels[(32 * 64 + 48) * 4] < 28 || TargetPixels[(32 * 64 + 48) * 4] > 36 || TargetPixels[(32 * 64 + 48) * 4 + 1] < 124 || TargetPixels[(32 * 64 + 48) * 4 + 1] > 132 || TargetPixels[(32 * 64 + 48) * 4 + 2] < 250)
	{
		fprintf(stderr, "Offscreen render target did not retain its rendered pixels: size=%llu left=%u,%u,%u right=%u,%u,%u error=%s\n",
			(unsigned long long)TargetPixels.size(), TargetPixels.size() > (32 * 64 + 16) * 4 + 2 ? TargetPixels[(32 * 64 + 16) * 4] : 0,
			TargetPixels.size() > (32 * 64 + 16) * 4 + 2 ? TargetPixels[(32 * 64 + 16) * 4 + 1] : 0,
			TargetPixels.size() > (32 * 64 + 16) * 4 + 2 ? TargetPixels[(32 * 64 + 16) * 4 + 2] : 0,
			TargetPixels.size() > (32 * 64 + 48) * 4 + 2 ? TargetPixels[(32 * 64 + 48) * 4] : 0,
			TargetPixels.size() > (32 * 64 + 48) * 4 + 2 ? TargetPixels[(32 * 64 + 48) * 4 + 1] : 0,
			TargetPixels.size() > (32 * 64 + 48) * 4 + 2 ? TargetPixels[(32 * 64 + 48) * 4 + 2] : 0, Context.GetError());
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}
	for (int Reuse = 0; Reuse < 2; ++Reuse)
	{
		if (!Context.BeginOcclusionQuery(1) || !Context.RenderToTexture(Offscreen, ReusedQuery) ||
			!Context.ReadTargetPixels(Offscreen, TargetPixels))
		{
			fprintf(stderr, "Unable to submit offscreen occlusion query reuse %d\n", Reuse);
			return 1;
		}
		uint64_t OffscreenQueryPixels = 0;
		if (!Context.GetOcclusionQueryResults(1, OffscreenQueryPixels) || OffscreenQueryPixels == 0)
		{
			fprintf(stderr, "Offscreen occlusion query reuse %d returned no visible pixels\n", Reuse);
			return 1;
		}
	}

	// What lies under the cursor: 0 everywhere, 1 before it on the left, 2 behind them, 3 on the right after the depth was
	// cleared there, 4 without color.
	{
		const float White[4] = {1.f, 1.f, 1.f, 1.f};
		const float Width = Context.GetWidth(), Height = Context.GetHeight();
		FVulkanFrame Looking;
		const auto Add = [&](int Hit, float Depth, float Left, float Right)
		{
			AddDepthTriangle(Looking, Depth, White);
			FVulkanDrawCall& Call = Looking.DrawCalls.back();
			Call.Hit = Hit;
			Call.Viewport[0] = Left;
			Call.Viewport[2] = Right - Left;
			Call.Viewport[3] = Height;
		};
		Add(0, 0.5f, 0.f, Width);
		Looking.DrawCalls.back().Viewport[2] = Looking.DrawCalls.back().Viewport[3] = 0.f;
		Add(1, 0.25f, 0.f, Width / 2);
		Add(2, 0.75f, 0.f, Width);
		FVulkanDrawCall Clear;
		Clear.ClearDepth = 1;
		Clear.ClearDepthValue = 1.f;
		Clear.Viewport[0] = Clear.Viewport[2] = Width / 2;
		Clear.Viewport[3] = Height;
		Looking.DrawCalls.push_back(Clear);
		Add(3, 0.9f, 0.f, Width);
		Add(4, 0.1f, 0.f, Width);
		Looking.DrawCalls.back().ColorWriteEnable = 0;
		const int Places[][2] = {{int(Width) / 4, int(Height) / 2}, {int(Width) - 2, int(Height) - 2}, {-20, -20}};
		const std::vector<uint8_t> Expected[] = {{1, 1}, {1, 0, 0, 1}, {}};
		for (int Place = 0; Place < 3; ++Place)
		{
			std::vector<uint8_t> Visible;
			if (Context.FindVisibleHits(Looking, Places[Place][0], Places[Place][1], 2, 2, Visible) && Visible == Expected[Place])
				continue;
			fprintf(stderr, "Hits at %d,%d:", Places[Place][0], Places[Place][1]);
			for (uint8_t Seen : Visible)
				fprintf(stderr, " %d", Seen);
			fprintf(stderr, " error=%s\n", Context.GetError());
			return 1;
		}
	}

	const FVulkanTexture* BatchedA = Context.CreateRenderTarget(64, 64);
	const FVulkanTexture* BatchedB = Context.CreateRenderTarget(64, 64);
	Context.BeginTargetBatch();
	const bool QueuedA = Context.RenderToTexture(BatchedA, Textured);
	FVulkanFrame DependentTarget = Textured;
	DependentTarget.DrawCalls.back().Texture = BatchedA;
	const bool QueuedB = Context.RenderToTexture(BatchedB, DependentTarget);
#ifndef AVARIS_TEST_GLES
	const uint64_t BatchedSubmissions = Context.GetGraphicsSubmitCount();
#endif
	Context.RequestReadback();
	const bool BatchedRendered = Context.Render(Textured);
	const bool BatchedRead = BatchedRendered && Context.ReadPixels(Pixels);
	std::vector<uint8_t> BatchedPixelsA, BatchedPixelsB;
	const bool BatchedReadA = BatchedRendered && Context.ReadTargetPixels(BatchedA, BatchedPixelsA);
	const bool BatchedReadB = BatchedRendered && Context.ReadTargetPixels(BatchedB, BatchedPixelsB);
	auto ValidBatchedPixels = [](const std::vector<uint8_t>& Target)
	{
		return Target.size() == 64 * 64 * 4 &&
			Target[(32 * 64 + 16) * 4] >= 60 && Target[(32 * 64 + 16) * 4] <= 68 &&
			Target[(32 * 64 + 16) * 4 + 1] <= 6 && Target[(32 * 64 + 16) * 4 + 2] <= 6 &&
			Target[(32 * 64 + 48) * 4] >= 28 && Target[(32 * 64 + 48) * 4] <= 36 &&
			Target[(32 * 64 + 48) * 4 + 1] >= 124 && Target[(32 * 64 + 48) * 4 + 1] <= 132 &&
			Target[(32 * 64 + 48) * 4 + 2] >= 250;
	};
	if (!QueuedA || !QueuedB || !BatchedRead || !BatchedReadA || !BatchedReadB ||
		!VULKAN_ONLY(Context.GetGraphicsSubmitCount() == BatchedSubmissions + 1) ||
		!ValidBatchedPixels(BatchedPixelsA) || !ValidBatchedPixels(BatchedPixelsB) ||
		!SameByte(Pixels[LeftSample], 64) || !SameByte(Pixels[RightSample + 1], 128))
	{
		fprintf(stderr, "Batched targets failed: queued=%d,%d rendered/read=%d,%d,%d,%d targetA=%d targetB=%d error=%s\n",
			QueuedA, QueuedB, BatchedRendered, BatchedRead, BatchedReadA, BatchedReadB,
			ValidBatchedPixels(BatchedPixelsA), ValidBatchedPixels(BatchedPixelsB), Context.GetError());
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}

	FVulkanFrame ReversedTarget = Textured;
	for (FVulkanVertex& Vertex : ReversedTarget.Vertices)
		Vertex.UV3[0] = 1.f - Vertex.UV3[0];
#ifndef AVARIS_TEST_GLES
	std::array<VkBuffer, 4> OffscreenHandles{};
#endif
	for (int Iteration = 0; Iteration < 3; ++Iteration)
	{
		if (Iteration == 2)
		{
			ReversedTarget.Vertices.resize(ReversedTarget.Vertices.size() * 4);
			ReversedTarget.Indices.resize(ReversedTarget.Indices.size() * 4);
		}
		Context.BeginTargetBatch();
#ifndef AVARIS_TEST_GLES
		const uint64_t StartSubmits = Context.GetGraphicsSubmitCount();
#endif
		if (!Context.RenderToTexture(BatchedA, Textured) || !Context.RenderToTexture(BatchedB, ReversedTarget) ||
			!Context.Render(Textured) || !VULKAN_ONLY(Context.GetGraphicsSubmitCount() == StartSubmits + 1) ||
			!Context.ReadTargetPixels(BatchedA, BatchedPixelsA) || !Context.ReadTargetPixels(BatchedB, BatchedPixelsB) ||
			!ValidBatchedPixels(BatchedPixelsA) || BatchedPixelsB.size() != 64 * 64 * 4 ||
			BatchedPixelsB[(32 * 64 + 16) * 4 + 2] < 250 || BatchedPixelsB[(32 * 64 + 48) * 4] < 60)
		{
			fprintf(stderr, "Repeated offscreen passes did not retain distinct geometry: %s\n", Context.GetError());
			return 1;
		}
#ifndef AVARIS_TEST_GLES
		if (!Context.DeferredBuffers.empty() || !Context.DeferredMemory.empty())
		{
			fprintf(stderr, "Batched offscreen geometry queued %zu temporary buffers and %zu allocations\n",
				Context.DeferredBuffers.size(), Context.DeferredMemory.size());
			return 1;
		}
		if (Context.TargetGeometryBuffers.size() != 2)
			return 1;
		const auto& A = Context.TargetGeometryBuffers[0];
		const auto& B = Context.TargetGeometryBuffers[1];
		const std::array<VkBuffer, 4> Handles{A.Vertices.Buffer, A.Indices.Buffer, B.Vertices.Buffer, B.Indices.Buffer};
		if (!A.Vertices.Mapped || !A.Indices.Mapped || !B.Vertices.Mapped || !B.Indices.Mapped ||
			Handles[0] == Handles[2] || Handles[1] == Handles[3] ||
			(Iteration == 1 && Handles != OffscreenHandles) ||
			(Iteration == 2 && (Handles[0] != OffscreenHandles[0] || Handles[1] != OffscreenHandles[1] ||
				B.Vertices.Capacity < ReversedTarget.Vertices.size() * sizeof(FVulkanVertex) ||
				B.Indices.Capacity < ReversedTarget.Indices.size() * sizeof(uint32_t))))
		{
			fprintf(stderr, "Offscreen geometry slots did not remain separate and reuse capacity\n");
			return 1;
		}
		OffscreenHandles = Handles;
#endif
	}

	const FVulkanTexture* ReleasedTarget = Context.CreateRenderTarget(64, 64);
	Context.BeginTargetBatch();
	const bool ReleasedQueued = Context.RenderToTexture(ReleasedTarget, Textured);
	Context.ReleaseTexture(ReleasedTarget);
	const bool ReleasedRendered = Context.Render(Textured);
	std::vector<uint8_t> ReleasedPixels;
	const bool ReleasedRead = ReleasedRendered && Context.ReadTargetPixels(ReleasedTarget, ReleasedPixels);
	if (!ReleasedQueued || !ReleasedRendered || !ReleasedRead || !ValidBatchedPixels(ReleasedPixels))
	{
		fprintf(stderr, "Queued target was freed before recording: queued=%d rendered=%d read=%d pixels=%d error=%s\n",
			ReleasedQueued, ReleasedRendered, ReleasedRead, ValidBatchedPixels(ReleasedPixels), Context.GetError());
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}
	if (!Context.Present())
	{
		fprintf(stderr, "Unable to retire a released queued target: %s\n", Context.GetError());
		return 1;
	}

#ifndef AVARIS_TEST_GLES
	VkPipeline DetailTriangle = Context.GetPipeline(1, 0, 2);
	VkPipeline DetailLine = Context.GetPipeline(1, 1, 2);
	VkPipeline MaskedLine = Context.GetPipeline(1, 1, 0);
	if (DetailTriangle == DetailLine || DetailLine == MaskedLine)
	{
		fprintf(stderr, "Detail/color-disabled pipeline key collision: triangle=%p line=%p maskedLine=%p\n",
			DetailTriangle, DetailLine, MaskedLine);
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}
	if (!Context.SetAntiAliasingMode(1))
		return 1;
	VkPipeline ShadowPipeline = Context.GetPipeline(8, 0, 1, 1, 1, FVulkanContext::PASS_Direct);
	VkPipeline SceneOverwritePipeline = Context.GetPipeline(0, 0, 1, 1, 1, FVulkanContext::PASS_Scene);
	if (ShadowPipeline == SceneOverwritePipeline)
	{
		fprintf(stderr, "Shadow/scene pipeline key collision: shadow=%p scene=%p\n", ShadowPipeline, SceneOverwritePipeline);
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}
	if (!Context.SetAntiAliasingMode(0))
		return 1;

	FVulkanDrawCall CullStencil;
	CullStencil.StencilTest = 1;
	CullStencil.StencilCompare = VK_COMPARE_OP_GREATER_OR_EQUAL;
	VkPipeline StencilPipeline = Context.GetPipeline(0, 0, 1, 1, 1, FVulkanContext::PASS_Direct, &CullStencil, 0);
	VkPipeline NoCullStencilPipeline = Context.GetPipeline(0, 0, 1, 1, 1, FVulkanContext::PASS_Direct, &CullStencil, 2);
	if (StencilPipeline == NoCullStencilPipeline)
	{
		fprintf(stderr, "Cull/stencil pipeline key collision: noCull=%p cullNone=%p\n", StencilPipeline, NoCullStencilPipeline);
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}

#endif
	const FVulkanTexture* AbandonedTarget = Context.CreateRenderTarget(64, 64);
	const FVulkanTexture* AbandonedSource = Context.CreateTexture(1, 1, Pink, sizeof(Pink), 0);
	FVulkanFrame Abandoned = Textured;
	Abandoned.DrawCalls.back().Texture = AbandonedSource;
	Context.BeginTargetBatch();
	Context.RenderToTexture(AbandonedTarget, Abandoned);
	Context.ReleaseTexture(AbandonedSource);
	Context.BeginTargetBatch();
	const bool AbandonedRendered = Context.Render(Textured);
	if (!AbandonedRendered || Context.GetPendingTextureCount() != 0)
	{
		fprintf(stderr, "Abandoned queue left a stale pending upload: rendered=%d pending=%llu error=%s\n",
			AbandonedRendered, (unsigned long long)Context.GetPendingTextureCount(), Context.GetError());
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}

	FVulkanFrame Terrain = Textured;
	Terrain.DrawCalls.back() = FVulkanDrawCall();
	Terrain.DrawCalls.back().IndexCount = 6;
	for (FVulkanVertex& Vertex : Terrain.Vertices)
		for (int UV = 0; UV < 4; ++UV)
		{
			Vertex.UV2[UV] = Vertex.UV3[UV] = Vertex.UV4[UV] = Vertex.UV5[UV] = Vertex.UV[UV];
			Vertex.UV6[UV] = Vertex.UV7[UV] = Vertex.UV8[UV] = Vertex.UV[UV];
		}
	const uint8_t TerrainWeight3[] = {255, 128, 64, 255};
	const uint8_t TerrainLayer0[] = {16, 32, 64, 128};
	const uint8_t TerrainLayer1[] = {8, 16, 32, 128};
	const uint8_t TerrainLayer2[] = {32, 64, 128, 128};
	const uint8_t TerrainLayer3[] = {255, 128, 0, 128};
	Terrain.DrawCalls.back().Texture = Context.CreateTexture(1, 1, TerrainWeight3, sizeof(TerrainWeight3), 0);
	Terrain.DrawCalls.back().Texture2 = Context.CreateTexture(1, 1, TerrainLayer0, sizeof(TerrainLayer0), 0);
	Terrain.DrawCalls.back().MaskTexture = Context.CreateTexture(1, 1, TerrainLayer1, sizeof(TerrainLayer1), 0);
	Terrain.DrawCalls.back().LightmapTexture = Context.CreateTexture(1, 1, TerrainLayer2, sizeof(TerrainLayer2), 0);
	Terrain.DrawCalls.back().SpecularTexture = Context.CreateTexture(1, 1, TerrainLayer3, sizeof(TerrainLayer3), 0);
	Terrain.DrawCalls.back().ShaderType = 1;
	Terrain.DrawCalls.back().TerrainLayerCount = 3;
	for (FVulkanVertex& Vertex : Terrain.Vertices)
		Vertex.Color = 0x80ffffffU;
	Context.RequestReadback();
	const bool Terrain3Rendered = Context.Render(Terrain);
	const bool Terrain3Read = Terrain3Rendered && Context.ReadPixels(Pixels);
	if (!Terrain3Read || !SameByte(Pixels[Center], 80) || !SameByte(Pixels[Center + 1], 160) || !SameByte(Pixels[Center + 2], 255) ||
		Pixels[Center + 3] < 224 || Pixels[Center + 3] > 226)
	{
		fprintf(stderr, "Three-layer packed terrain formula failed: BGRA=%u,%u,%u,%u; expected 80,160,255,225\n",
			Pixels[Center], Pixels[Center + 1], Pixels[Center + 2], Pixels[Center + 3]);
		return 1;
	}
	const uint8_t TerrainWeight4[] = {64, 128, 64, 255};
	Terrain.DrawCalls.back().Texture = Context.CreateTexture(1, 1, TerrainWeight4, sizeof(TerrainWeight4), 0);
	Terrain.DrawCalls.back().ShaderType = 2;
	Terrain.DrawCalls.back().TerrainLayerCount = 4;
	Context.RequestReadback();
	if (!Context.Render(Terrain) || !Context.ReadPixels(Pixels) ||
		!SameByte(Pixels[Center], 255) || !SameByte(Pixels[Center + 1], 255) || !SameByte(Pixels[Center + 2], 128) || !SameByte(Pixels[Center + 3], 255))
	{
		fprintf(stderr, "Four-layer packed terrain formula failed: BGRA=%u,%u,%u,%u; expected 255,255,128,255\n",
			Pixels[Center], Pixels[Center + 1], Pixels[Center + 2], Pixels[Center + 3]);
		return 1;
	}
	const uint8_t WeightColor0[] = {64, 255, 128, 128};
	const uint8_t WeightColor1[] = {128, 128, 255, 64};
	const uint8_t WeightLayer0[] = {16, 32, 64, 128};
	const uint8_t WeightLayer1[] = {8, 16, 32, 255};
	Terrain.DrawCalls.back().Texture = Context.CreateTexture(1, 1, WeightLayer0, sizeof(WeightLayer0), 0);
	Terrain.DrawCalls.back().Texture2 = Context.CreateTexture(1, 1, WeightColor0, sizeof(WeightColor0), 0);
	Terrain.DrawCalls.back().MaskTexture = Context.CreateTexture(1, 1, WeightLayer1, sizeof(WeightLayer1), 0);
	Terrain.DrawCalls.back().LightmapTexture = Context.CreateTexture(1, 1, WeightColor1, sizeof(WeightColor1), 0);
	Terrain.DrawCalls.back().ShaderType = 100;
	Terrain.DrawCalls.back().TerrainLayerCount = 2;
	for (FVulkanVertex& Vertex : Terrain.Vertices)
		Vertex.Color = 0xc0ffffffU;
	Context.RequestReadback();
	if (!Context.Render(Terrain) || !Context.ReadPixels(Pixels) ||
		!SameByte(Pixels[Center], 16) || !SameByte(Pixels[Center + 1], 80) || !SameByte(Pixels[Center + 2], 128) || !SameByte(Pixels[Center + 3], 192))
	{
		fprintf(stderr, "Independent terrain weight formula failed: BGRA=%u,%u,%u,%u; expected 16,80,128,192 from full-RGBA D3D stages and retained CURRENT alpha\n",
			Pixels[Center], Pixels[Center + 1], Pixels[Center + 2], Pixels[Center + 3]);
		return 1;
	}
	const uint8_t AlphaLayer[] = {25, 50, 100, 128};
	const uint8_t AlphaWeight[] = {255, 255, 255, 64};
	Terrain.ClearColor[0] = Terrain.ClearColor[1] = Terrain.ClearColor[2] = 0.f;
	Terrain.ClearColor[3] = 1.f;
	Terrain.DrawCalls.back().Texture = Context.CreateTexture(1, 1, AlphaLayer, sizeof(AlphaLayer), 0);
	Terrain.DrawCalls.back().Texture2 = Context.CreateTexture(1, 1, AlphaWeight, sizeof(AlphaWeight), 0);
	Terrain.DrawCalls.back().ShaderType = 101;
	Terrain.DrawCalls.back().TerrainLayerCount = 1;
	Terrain.DrawCalls.back().LightmapScale = 2.f;
	Terrain.DrawCalls.back().BlendMode = 2;
	Terrain.DrawCalls.back().AlphaTest = true;
	Terrain.DrawCalls.back().AlphaRef = 0.f;
	Context.RequestReadback();
	if (!Context.Render(Terrain) || !Context.ReadPixels(Pixels) ||
		Pixels[Center] < 12 || Pixels[Center] > 14 || Pixels[Center + 1] < 24 || Pixels[Center + 1] > 26 ||
		Pixels[Center + 2] < 49 || Pixels[Center + 2] > 51)
	{
		fprintf(stderr, "Alpha-mapped opaque terrain layer failed: BGR=%u,%u,%u; expected approximately 13,25,50\n",
			Pixels[Center], Pixels[Center + 1], Pixels[Center + 2]);
		return 1;
	}
	Terrain.DrawCalls.back().MaterialFlags = VMF_TerrainLayerTransparent;
	Context.RequestReadback();
	if (!Context.Render(Terrain) || !Context.ReadPixels(Pixels) ||
		Pixels[Center] < 5 || Pixels[Center] > 8 || Pixels[Center + 1] < 11 || Pixels[Center + 1] > 14 ||
		Pixels[Center + 2] < 24 || Pixels[Center + 2] > 26)
	{
		fprintf(stderr, "Alpha-mapped transparent terrain layer discarded texture alpha: BGR=%u,%u,%u; expected approximately 6,13,25\n",
			Pixels[Center], Pixels[Center + 1], Pixels[Center + 2]);
		return 1;
	}

	const uint64_t PresentedFrames = Context.GetFrameCount();
	if (!Context.Resize(1280, 720) || Context.GetFrameCount() != PresentedFrames)
	{
		fprintf(stderr, "Unexpected Vulkan frame state: before=%llu after=%llu error=%s\n",
			(unsigned long long)PresentedFrames, (unsigned long long)Context.GetFrameCount(), Context.GetError());
		Context.Shutdown();
		SDL_DestroyWindow(Window);
		SDL_Quit();
		return 1;
	}

	Context.Shutdown();
#ifndef AVARIS_TEST_GLES
	if (!Context.TargetGeometryBuffers.empty())
	{
		fprintf(stderr, "Offscreen geometry slots survived shutdown\n");
		return 1;
	}
#endif
	printf("VulkanTests: texture, material, lightmap, depth, and swapchain checks passed\n");
	SDL_DestroyWindow(Window);
	SDL_Quit();
	return 0;
}
