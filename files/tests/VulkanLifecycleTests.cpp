#include "EnginePrivate.h"
#include "FMallocAnsi.h"
#include "FConfigCacheIni.h"
#define private public
#include "VulkanDrv.h"
#undef private

#include <SDL3/SDL.h>
#include <cstdio>

static FMallocAnsi Malloc;

class FLifecycleCanvasStream : public FVertexStream
{
public:
	FCanvasVertex Vertices[4] = {
		FCanvasVertex(FVector(-1.f, 1.f, 0.f), FColor(255, 255, 255, 255), 0.f, 0.f),
		FCanvasVertex(FVector(1.f, 1.f, 0.f), FColor(255, 255, 255, 255), 1.f, 0.f),
		FCanvasVertex(FVector(-1.f, -1.f, 0.f), FColor(255, 255, 255, 255), 0.f, 1.f),
		FCanvasVertex(FVector(1.f, -1.f, 0.f), FColor(255, 255, 255, 255), 1.f, 1.f)};
	INT GetRevision() override { return 1; }
	INT GetSize() override { return sizeof(Vertices); }
	INT GetStride() override { return sizeof(FCanvasVertex); }
	INT GetComponents(FVertexComponent* Components) override
	{
		Components[0] = FVertexComponent(CT_Float3, FVF_Position);
		Components[1] = FVertexComponent(CT_Color, FVF_Diffuse);
		Components[2] = FVertexComponent(CT_Float2, FVF_TexCoord0);
		return 3;
	}
	void GetStreamData(void* Dest) override { appMemcpy(Dest, Vertices, sizeof(Vertices)); }
	void GetRawStreamData(void** Dest, INT FirstVertex) override { *Dest = &Vertices[FirstVertex]; }
};

int RunTests()
{
	if (!SDL_Init(SDL_INIT_VIDEO))
	{
		std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
		return 1;
	}
	SDL_Window* Window = SDL_CreateWindow("Avaris Vulkan lifecycle test", 1280, 720, SDL_WINDOW_VULKAN | SDL_WINDOW_HIDDEN);
	FVulkanContext Context;
	INT Failures = 0;
	if (!Window || !Context.Initialize(Window))
	{
		std::fprintf(stderr, "Vulkan lifecycle initialization failed: %s\n", Context.GetError());
		++Failures;
	}
	else
	{
		const uint8_t Red[] = {0, 0, 255, 255};
		const FVulkanTexture* Texture = Context.CreateTexture(1, 1, Red, sizeof(Red), 0);
		Context.Present();
		Context.GetDescriptor(Texture, nullptr, nullptr);
		Context.RequestReadback();
		Context.Shutdown();
		if (!Context.MaterialDescriptors.empty() || Context.ReadbackRequested)
		{
			std::fprintf(stderr, "FAIL: shutdown retained %llu descriptors and readback-requested=%d\n",
				(unsigned long long)Context.MaterialDescriptors.size(), Context.ReadbackRequested);
			++Failures;
		}
		else if (!Context.Initialize(Window))
		{
			std::fprintf(stderr, "Second Vulkan initialization failed: %s\n", Context.GetError());
			++Failures;
		}
		else
		{
			FVulkanFrame Geometry;
			Geometry.Vertices = {
				{{-1.f, 1.f, 0.f, 1.f}, 0xffffffffU, {0.f, 0.f}},
				{{3.f, 1.f, 0.f, 1.f}, 0xffffffffU, {0.f, 0.f}},
				{{-1.f, -3.f, 0.f, 1.f}, 0xffffffffU, {0.f, 0.f}},
			};
			Geometry.Indices = {0, 1, 2};
			Geometry.DrawCalls.push_back(FVulkanDrawCall());
			Geometry.DrawCalls.back().IndexCount = 3;
			Geometry.DrawCalls.back().Texture = Context.CreateTexture(1, 1, Red, sizeof(Red), 0);
			Context.RequestReadback();
			std::vector<uint8_t> Pixels;
			const size_t Center = ((720 / 2) * 1280 + 640) * 4;
			if (!Context.Render(Geometry) || !Context.ReadPixels(Pixels) || Pixels.size() != 1280 * 720 * 4 ||
				Pixels[Center] != 0 || Pixels[Center + 1] != 0 || Pixels[Center + 2] != 255 || Pixels[Center + 3] != 255)
			{
				std::fprintf(stderr, "FAIL: second Vulkan initialization could not render/read a red pixel: %s\n", Context.GetError());
				++Failures;
			}
			// A texture released within the frame that draws it must still be uploaded.
			const uint8_t Green[] = {0, 255, 0, 255};
			const FVulkanTexture* Transient = Context.CreateTexture(1, 1, Green, sizeof(Green), 0);
			Geometry.DrawCalls.back().Texture = Transient;
			Context.ReleaseTexture(Transient);
			const bool TransientHadView = Transient->View != VK_NULL_HANDLE;
			Context.RequestReadback();
			if (TransientHadView)
			{
				std::fprintf(stderr, "FAIL: transient texture unexpectedly had an image view before upload\n");
				++Failures;
			}
			else if (!Context.Render(Geometry) || !Context.ReadPixels(Pixels) || Pixels.size() != 1280 * 720 * 4 ||
				Pixels[Center] != 0 || Pixels[Center + 1] != 255 || Pixels[Center + 2] != 0 || Pixels[Center + 3] != 255)
			{
				std::fprintf(stderr, "FAIL: texture released before present was not drawn: %s pixel=%d,%d,%d,%d\n", Context.GetError(),
					Pixels.size() > Center + 3 ? Pixels[Center] : -1, Pixels.size() > Center + 3 ? Pixels[Center + 1] : -1,
					Pixels.size() > Center + 3 ? Pixels[Center + 2] : -1, Pixels.size() > Center + 3 ? Pixels[Center + 3] : -1);
				++Failures;
			}
		}
	}
	Context.Shutdown();
	if (Context.FrameVertexBuffer.Buffer != VK_NULL_HANDLE || Context.FrameIndexBuffer.Buffer != VK_NULL_HANDLE ||
		Context.FrameVertexBuffer.Mapped || Context.FrameIndexBuffer.Mapped)
	{
		std::fprintf(stderr, "FAIL: shutdown retained persistent frame buffers or mappings\n");
		++Failures;
	}
	{
		UVulkanRenderDevice* BumpDevice = new UVulkanRenderDevice;
		FVulkanContext* Gpu = BumpDevice->GetContext();
		UTexture* BumpTexture = ConstructObject<UTexture>(UTexture::StaticClass());
		BumpTexture->Format = TEXF_V8U8;
		BumpTexture->USize = 2;
		BumpTexture->VSize = 1;
		BumpTexture->UBits = 1;
		BumpTexture->VBits = 0;
		BumpTexture->bParametric = 1;
		BumpTexture->FilterMode = TF_NEAREST;
		BumpTexture->UClampMode = TC_Clamp;
		BumpTexture->VClampMode = TC_Clamp;
		new(BumpTexture->Mips)FMipmap(1, 0, 4);
		BumpTexture->Mips(0).DataArray.Load();
		const BYTE BumpBytes[] = {128, 128, 128, 0};
		appMemcpy(&BumpTexture->Mips(0).DataArray(0), BumpBytes, sizeof(BumpBytes));
		FStaticTexture StaticBump(BumpTexture);
		const FVulkanTexture* DistortionTexture = Gpu->Initialize(Window) ? BumpDevice->RenderInterface.GetTexture(&StaticBump) : nullptr;
		{
			// Only textures of the interface get upscaled with this setting, also when the world used them first.
			FVulkanRenderInterface& Interface = BumpDevice->RenderInterface;
			UTexture* Panel = ConstructObject<UTexture>(UTexture::StaticClass());
			Panel->Format = TEXF_RGBA8;
			Panel->FilterMode = TF_BILINEAR;
			Panel->USize = Panel->VSize = 16;
			Panel->UBits = Panel->VBits = 4;
			new(Panel->Mips)FMipmap(4, 4, 16 * 16 * 4);
			Panel->Mips(0).DataArray.Load();
			FStaticTexture StaticPanel(Panel);
			const FLOAT Perspective = Interface.State.Projection.M[2][3];
			const auto GetUpscaledWidth = [&]()
			{
				const FVulkanTexture* Used = Interface.GetTexture(&StaticPanel);
				for (INT Wait = 0; Wait < 200 && Used && Used->Width == 16; ++Wait)
				{
					SDL_Delay(1);
					Interface.UseUpscaledTextures();
					Used = Interface.GetTexture(&StaticPanel);
				}
				return Used ? Used->Width : 0;
			};
			BumpDevice->UpscaleTextures = 1;
			Interface.State.Projection.M[2][3] = 1.f;
			const INT World = GetUpscaledWidth();
			Interface.State.Projection.M[2][3] = 0.f;
			const INT Overlay = GetUpscaledWidth();
			const FVulkanTexture* Kept = Interface.GetTexture(&StaticPanel);
			Interface.State.Projection.M[2][3] = 1.f;
			if (World != 16 || Overlay != 32 || Interface.GetTexture(&StaticPanel) != Kept)
			{
				std::fprintf(stderr, "FAIL: interface-only upscaling gave widths %d in the world and %d in the interface, expected 16 and 32\n", World, Overlay);
				++Failures;
			}
			// The result for a texture that is gone by now must not end up on one that got its address.
			FTextureUpscaleJob Stale;
			Stale.Width = Stale.Height = 16;
			Stale.Mips.resize(1);
			Stale.Mips[0].resize(16 * 16 * 4);
			Stale.Source = &StaticPanel;
			Stale.Id = Kept->UpscaleId + 1;
			Interface.Upscaler.Add(std::move(Stale));
			for (INT Wait = 0; Wait < 50; ++Wait)
			{
				SDL_Delay(1);
				Interface.UseUpscaledTextures();
			}
			if (Interface.GetTexture(&StaticPanel) != Kept)
			{
				std::fprintf(stderr, "FAIL: an outdated upscaled texture was used\n");
				++Failures;
			}
			Interface.State.Projection.M[2][3] = Perspective;
			BumpDevice->UpscaleTextures = 0;
		}
		const uint8_t ScenePixels[] = {64, 0, 0, 255, 32, 128, 255, 255};
		FVulkanSamplerState PointClamped;
		PointClamped.Filter = VK_FILTER_NEAREST;
		PointClamped.AddressU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
		PointClamped.AddressV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
		const FVulkanTexture* SceneTexture = Gpu->CreateTexture(2, 1, ScenePixels, sizeof(ScenePixels), 0, PointClamped);
		const uint8_t WhitePixel[] = {255, 255, 255, 255};
		const FVulkanTexture* Mask = Gpu->CreateTexture(1, 1, WhitePixel, sizeof(WhitePixel), 0);
		FVulkanFrame Frame;
		Frame.Vertices = {
			{{-1.f, 1.f, 0.f, 1.f}, 0xffffffffU, {0.f, 0.f}},
			{{1.f, 1.f, 0.f, 1.f}, 0xffffffffU, {1.f, 0.f}},
			{{-1.f, -1.f, 0.f, 1.f}, 0xffffffffU, {0.f, 1.f}},
			{{1.f, -1.f, 0.f, 1.f}, 0xffffffffU, {1.f, 1.f}},
		};
		Frame.Indices = {0, 1, 2, 2, 1, 3};
		Frame.DrawCalls.push_back(FVulkanDrawCall());
		Frame.DrawCalls.back().IndexCount = 6;
		Frame.DrawCalls.back().Texture = SceneTexture;
		Frame.DrawCalls.push_back(Frame.DrawCalls.back());
		FVulkanDrawCall& Distort = Frame.DrawCalls.back();
		Distort.Texture = DistortionTexture;
		Distort.MaskTexture = Mask;
		Distort.ShaderType = PS_Distortion;
		Distort.DistortionAmount = (1280.f / 4.f + 32.f) * DISTORTION_HEIGHT / 720.f;
		Distort.AlphaTest = true;
		Distort.AlphaRef = 0.f;
		Distort.DepthTest = 0;
		Distort.DepthWrite = 0;
		Gpu->RequestReadback();
		std::vector<uint8_t> Output;
		const size_t Sample = ((720 / 2) * 1280 + 320) * 4;
		if (!DistortionTexture || !Gpu->Render(Frame) || !Gpu->ReadPixels(Output) ||
			Output[Sample] != 32 || Output[Sample + 1] != 128 || Output[Sample + 2] != 255)
		{
			std::fprintf(stderr, "FAIL: real V8U8 texture did not displace the sampled scene: %s\n", Gpu->GetError());
			++Failures;
		}
		{
			FVulkanRenderInterface& Queries = BumpDevice->RenderInterface;
			Queries.BeginFrame();
			Queries.SetViewport(0, 0, 1280, 720);
			FLifecycleCanvasStream QueryStream;
			for (FCanvasVertex& Vertex : QueryStream.Vertices)
				Vertex.Position.Z = 0.9f;
			Queries.SetDynamicStream(VS_FixedFunction, &QueryStream);
			Queries.DrawPrimitive(PT_TriangleList, 0, 1);
			for (FCanvasVertex& Vertex : QueryStream.Vertices)
				Vertex.Position.Z = 0.5f;
			Queries.SetDynamicStream(VS_FixedFunction, &QueryStream);
			const bool QueryBegan = Queries.BeginOcclusionQuery();
			Queries.DrawPrimitive(PT_TriangleList, 0, 1);
			for (FCanvasVertex& Vertex : QueryStream.Vertices)
				Vertex.Position.Z = 0.75f;
			Queries.SetDynamicStream(VS_FixedFunction, &QueryStream);
			Queries.DrawPrimitive(PT_TriangleList, 0, 1);
			const bool QuerySubmitted = Queries.EndOcclusionQuery(9);
			const bool QueryRendered = QueryBegan && QuerySubmitted && Gpu->Render(Queries.GetFrame());
			DWORD QueryPixels = 0;
			bool QueryComplete = false;
			for (INT Attempt = 0; Attempt < 4; ++Attempt)
			{
				if (Queries.GetOcclusionQueryResults(9, QueryPixels))
				{
					QueryComplete = true;
					break;
				}
				Gpu->Present();
			}
			if (!QueryRendered || !QueryComplete || QueryPixels == 0)
			{
				std::fprintf(stderr, "FAIL: interface-driven two-pass query submitted=%d rendered=%d complete=%d pixels=%u\n",
					QuerySubmitted, QueryRendered, QueryComplete, QueryPixels);
				++Failures;
			}
			Queries.BeginFrame();
		}
		FSolidColorTexture SpecularBase(FColor(10, 20, 30, 255));
		FSolidColorTexture SpecularSelf(FColor(100, 100, 100, 255));
		FSolidColorTexture SpecularSelfMask(FColor(255, 255, 255, 0));
		FSolidColorTexture SpecularColor(FColor(40, 80, 160, 255));
		FSolidColorTexture SpecularAlpha(FColor(255, 255, 255, 128));
		UProxyBitmapMaterial* SpecularBaseMaterial = new UProxyBitmapMaterial;
		UProxyBitmapMaterial* SpecularSelfMaterial = new UProxyBitmapMaterial;
		UProxyBitmapMaterial* SpecularSelfMaskMaterial = new UProxyBitmapMaterial;
		UProxyBitmapMaterial* SpecularColorMaterial = new UProxyBitmapMaterial;
		UProxyBitmapMaterial* SpecularAlphaMaterial = new UProxyBitmapMaterial;
		SpecularBaseMaterial->SetTextureInterface(&SpecularBase);
		SpecularSelfMaterial->SetTextureInterface(&SpecularSelf);
		SpecularSelfMaskMaterial->SetTextureInterface(&SpecularSelfMask);
		SpecularColorMaterial->SetTextureInterface(&SpecularColor);
		SpecularAlphaMaterial->SetTextureInterface(&SpecularAlpha);
		UTexPanner* SpecularPanner = ConstructObject<UTexPanner>(UTexPanner::StaticClass());
		SpecularPanner->Material = SpecularColorMaterial;
		UTexPanner* SpecularMaskPanner = ConstructObject<UTexPanner>(UTexPanner::StaticClass());
		SpecularMaskPanner->Material = SpecularAlphaMaterial;
		UShader* MaskedSpecularShader = ConstructObject<UShader>(UShader::StaticClass());
		MaskedSpecularShader->Diffuse = SpecularBaseMaterial;
		MaskedSpecularShader->SelfIllumination = SpecularSelfMaterial;
		MaskedSpecularShader->SelfIlluminationMask = SpecularSelfMaskMaterial;
		MaskedSpecularShader->Specular = SpecularPanner;
		MaskedSpecularShader->SpecularityMask = SpecularMaskPanner;
		MaskedSpecularShader->TwoSided = 1;
		UFinalBlend* MaskedSpecularBlend = ConstructObject<UFinalBlend>(UFinalBlend::StaticClass());
		MaskedSpecularBlend->Material = MaskedSpecularShader;
		MaskedSpecularBlend->FrameBufferBlending = FB_Overwrite;
		MaskedSpecularBlend->ZWrite = 1;
		MaskedSpecularBlend->ZTest = 1;
		MaskedSpecularBlend->TwoSided = 1;
		MaskedSpecularBlend->ColorWriteEnable = 1;
		MaskedSpecularBlend->AlphaWriteEnable = 0;
		BumpDevice->RenderInterface.EnableLighting(0, 0, 0, nullptr, 0);
		INT SpecularPasses = 0;
		BumpDevice->RenderInterface.SetMaterial(MaskedSpecularBlend, nullptr, nullptr, &SpecularPasses);
		FLifecycleCanvasStream SpecularStream;
		BumpDevice->RenderInterface.SetDynamicStream(VS_FixedFunction, &SpecularStream);
		BumpDevice->RenderInterface.SetIndexBuffer(nullptr, 0);
		BumpDevice->RenderInterface.DrawPrimitive(PT_TriangleStrip, 0, 2);
		FVulkanFrame SpecularFrame = BumpDevice->RenderInterface.GetFrame();
		SpecularFrame.ClearColor[0] = SpecularFrame.ClearColor[1] = SpecularFrame.ClearColor[2] = 0.f;
		SpecularFrame.ClearColor[3] = 37.f / 255.f;
		const bool SpecularAADisabled = Gpu->SetAntiAliasingMode(0);
		Gpu->RequestReadback();
		const bool SpecularRendered = Gpu->Render(SpecularFrame);
		const bool SpecularRead = SpecularRendered && Gpu->ReadPixels(Output);
		const bool SpecularAARestored = Gpu->SetAntiAliasingMode(1);
		const size_t SpecularCenter = ((720 / 2) * 1280 + 640) * 4;
		if (!SpecularAADisabled || !SpecularAARestored || SpecularPasses != 2 || SpecularFrame.DrawCalls.size() != 2 || !SpecularRead ||
			SpecularFrame.DrawCalls[1].ColorWriteEnable != 2 ||
			SpecularFrame.DrawCalls[1].BlendMode != FB_ShadowBlend || SpecularFrame.DrawCalls[1].DepthWrite ||
			Output[SpecularCenter] < 109 || Output[SpecularCenter] > 111 ||
			Output[SpecularCenter + 1] < 59 || Output[SpecularCenter + 1] > 61 ||
			Output[SpecularCenter + 2] < 29 || Output[SpecularCenter + 2] > 31 || Output[SpecularCenter + 3] != 37)
		{
			std::fprintf(stderr, "FAIL: generated masked-specular passes changed RGB/target alpha: AA=%d/%d passes=%d calls=%d read=%d write=%d blend=%d depth=%d BGRA=%u,%u,%u,%u; expected two calls and 110,60,30,37 (%s)\n",
				SpecularAADisabled, SpecularAARestored, SpecularPasses, (int)SpecularFrame.DrawCalls.size(), SpecularRead,
				SpecularFrame.DrawCalls[1].ColorWriteEnable, SpecularFrame.DrawCalls[1].BlendMode, SpecularFrame.DrawCalls[1].DepthWrite,
				Output[SpecularCenter], Output[SpecularCenter + 1],
				Output[SpecularCenter + 2], Output[SpecularCenter + 3], Gpu->GetError());
			++Failures;
		}
		FSolidColorTexture TerrainDiffuse(FColor(64, 32, 16, 255));
		FSolidColorTexture TerrainSpecular(FColor(32, 16, 8, 255));
		FSolidColorTexture TerrainMask(FColor(255, 255, 255, 255));
		UProxyBitmapMaterial* DiffuseMaterial = new UProxyBitmapMaterial;
		UProxyBitmapMaterial* SpecularMaterial = new UProxyBitmapMaterial;
		UProxyBitmapMaterial* MaskMaterial = new UProxyBitmapMaterial;
		DiffuseMaterial->SetTextureInterface(&TerrainDiffuse);
		SpecularMaterial->SetTextureInterface(&TerrainSpecular);
		MaskMaterial->SetTextureInterface(&TerrainMask);
		UShader* TerrainShader = ConstructObject<UShader>(UShader::StaticClass());
		TerrainShader->Diffuse = DiffuseMaterial;
		TerrainShader->Specular = SpecularMaterial;
		TerrainShader->SpecularityMask = MaskMaterial;
		UTerrainMaterial* ShaderTerrain = ConstructObject<UTerrainMaterial>(UTerrainMaterial::StaticClass());
		ShaderTerrain->Layers.Add(1);
		ShaderTerrain->Layers(0).Texture = TerrainShader;
		ShaderTerrain->Layers(0).AlphaWeight = MaskMaterial;
		ShaderTerrain->Layers(0).TextureMatrix = FMatrix::Identity;
		ShaderTerrain->RenderMethod = RM_AlphaMap;
		ShaderTerrain->FirstPass = 1;
		BumpDevice->RenderInterface.EnableLighting(0, 1, 1, nullptr, 0);
		BumpDevice->RenderInterface.SetMaterial(ShaderTerrain, nullptr, nullptr, nullptr);
		FLifecycleCanvasStream TerrainStream;
		BumpDevice->RenderInterface.SetDynamicStream(VS_FixedFunction, &TerrainStream);
		BumpDevice->RenderInterface.SetIndexBuffer(nullptr, 0);
		BumpDevice->RenderInterface.DrawPrimitive(PT_TriangleStrip, 0, 2);
		const FVulkanFrame& TerrainFrame = BumpDevice->RenderInterface.GetFrame();
		Gpu->RequestReadback();
		const bool TerrainRendered = Gpu->Render(TerrainFrame);
		const bool TerrainRead = TerrainRendered && Gpu->ReadPixels(Output);
		const size_t TerrainCenter = ((720 / 2) * 1280 + 640) * 4;
		if (!TerrainRead || Output[TerrainCenter] != 40 || Output[TerrainCenter + 1] != 80 || Output[TerrainCenter + 2] != 160)
		{
			std::fprintf(stderr, "FAIL: real shader-backed terrain discarded specular/2X diffuse: BGR=%u,%u,%u; expected 40,80,160 (%s)\n",
				Output[TerrainCenter], Output[TerrainCenter + 1], Output[TerrainCenter + 2], Gpu->GetError());
			++Failures;
		}
		BumpDevice->RenderInterface.Locked(nullptr, nullptr, nullptr);
		BumpDevice->RenderInterface.EnableLighting(0, 1, 0, nullptr, 0);
		BumpDevice->RenderInterface.SetMaterial(ShaderTerrain, nullptr, nullptr, nullptr);
		BumpDevice->RenderInterface.SetDynamicStream(VS_FixedFunction, &TerrainStream);
		BumpDevice->RenderInterface.SetIndexBuffer(nullptr, 0);
		BumpDevice->RenderInterface.DrawPrimitive(PT_TriangleStrip, 0, 2);
		const FVulkanFrame& OneXFrame = BumpDevice->RenderInterface.GetFrame();
		Gpu->RequestReadback();
		const bool OneXRendered = Gpu->Render(OneXFrame);
		const bool OneXRead = OneXRendered && Gpu->ReadPixels(Output);
		if (!OneXRead || Output[TerrainCenter] != 24 || Output[TerrainCenter + 1] != 48 || Output[TerrainCenter + 2] != 96)
		{
			std::fprintf(stderr, "FAIL: shader-backed terrain ignored LightingModulate2X=0: BGR=%u,%u,%u; expected 24,48,96 (%s)\n",
				Output[TerrainCenter], Output[TerrainCenter + 1], Output[TerrainCenter + 2], Gpu->GetError());
			++Failures;
		}
		BumpDevice->RenderInterface.FlushResources();
		FSolidColorTexture ProjectorBaseColor(FColor(0, 0, 255, 64));
		FSolidColorTexture ProjectorProjectedColor(FColor(255, 0, 0, 192));
		UProxyBitmapMaterial* ProjectorBase = new UProxyBitmapMaterial;
		UProxyBitmapMaterial* ProjectorProjected = new UProxyBitmapMaterial;
		ProjectorBase->SetTextureInterface(&ProjectorBaseColor);
		ProjectorProjected->SetTextureInterface(&ProjectorProjectedColor);
		UTexMatrix* ProjectorMatrix = ConstructObject<UTexMatrix>(UTexMatrix::StaticClass());
		ProjectorMatrix->Material = ProjectorProjected;
		ProjectorMatrix->Matrix = FMatrix::Identity;
		UProjectorMaterial* AlphaProjector = ConstructObject<UProjectorMaterial>(UProjectorMaterial::StaticClass());
		AlphaProjector->Projected = ProjectorMatrix;
		AlphaProjector->BaseMaterial = ProjectorBase;
		AlphaProjector->BaseMaterialBlending = PB_AlphaBlend;
		AlphaProjector->FrameBufferBlending = FB_Overwrite;
		AlphaProjector->bStaticProjector = 1;
		BumpDevice->RenderInterface.Locked(nullptr, nullptr, nullptr);
		BumpDevice->RenderInterface.SetMaterial(AlphaProjector, nullptr, nullptr, nullptr);
		BumpDevice->RenderInterface.Material.Emissive = true;	// Else the screen does not get its alpha.
		BumpDevice->RenderInterface.SetDynamicStream(VS_FixedFunction, &TerrainStream);
		BumpDevice->RenderInterface.SetIndexBuffer(nullptr, 0);
		BumpDevice->RenderInterface.DrawPrimitive(PT_TriangleStrip, 0, 2);
		const FVulkanFrame& ProjectorFrame = BumpDevice->RenderInterface.GetFrame();
		Gpu->RequestReadback();
		const bool ProjectorRendered = Gpu->Render(ProjectorFrame);
		const bool ProjectorRead = ProjectorRendered && Gpu->ReadPixels(Output);
		if (!ProjectorRead || Output[TerrainCenter] != 63 || Output[TerrainCenter + 1] != 0 ||
			Output[TerrainCenter + 2] != 192 || Output[TerrainCenter + 3] != 192)
		{
			std::fprintf(stderr, "FAIL: integrated PB_AlphaBlend projector draw: read=%d BGRA=%u,%u,%u,%u expected 63,0,192,192 (%s)\n",
				ProjectorRead, Output[TerrainCenter], Output[TerrainCenter + 1], Output[TerrainCenter + 2], Output[TerrainCenter + 3], Gpu->GetError());
			++Failures;
		}
		Gpu->Shutdown();
		BumpDevice->Destroy();
	}
	{
		FSolidColorTexture BaseColor(FColor(64, 32, 16, 255));
		FSolidColorTexture DetailColor(FColor(255, 255, 255, 255));
		UProxyBitmapMaterial* BaseBitmap = new UProxyBitmapMaterial;
		UProxyBitmapMaterial* DetailBitmap = new UProxyBitmapMaterial;
		BaseBitmap->SetTextureInterface(&BaseColor);
		DetailBitmap->SetTextureInterface(&DetailColor);
		UCombiner* Combiner = ConstructObject<UCombiner>(UCombiner::StaticClass());
		Combiner->Material1 = BaseBitmap;
		Combiner->Material2 = BaseBitmap;
		Combiner->CombineOperation = CO_Multiply;
		UShader* Shader = ConstructObject<UShader>(UShader::StaticClass());
		Shader->Diffuse = Combiner;
		Shader->Detail = DetailBitmap;
		Shader->DetailScale = 1.f;
		UVulkanRenderDevice* DetailDevice = new UVulkanRenderDevice;
		DetailDevice->DetailTextures = 1;
		FVulkanContext* Gpu = DetailDevice->GetContext();
		FLifecycleCanvasStream Stream;
		if (!Gpu->Initialize(Window))
		{
			std::fprintf(stderr, "FAIL: detail multipass GPU initialization: %s\n", Gpu->GetError());
			++Failures;
		}
		else
		{
			DetailDevice->RenderInterface.Locked(nullptr, nullptr, nullptr);
			FAuxRenderTarget FlushedRenderTarget(1280, 720, TEXF_RGBA8, FRenderTarget::RT_CREATE_COLOR);
			DetailDevice->RenderInterface.SetRenderTarget(&FlushedRenderTarget);
			const FVulkanTexture* FlushedTarget = DetailDevice->RenderInterface.RenderTargets[&FlushedRenderTarget];
			DetailDevice->RenderInterface.SetMaterial(Shader, nullptr, nullptr, nullptr);
			DetailDevice->RenderInterface.SetDynamicStream(VS_FixedFunction, &Stream);
			DetailDevice->RenderInterface.SetIndexBuffer(nullptr, 0);
			DetailDevice->RenderInterface.DrawPrimitive(PT_TriangleStrip, 0, 2);
			DetailDevice->RenderInterface.DefaultFrame = DetailDevice->RenderInterface.Frame;
			DetailDevice->RenderInterface.HasDefaultFrame = true;
			DetailDevice->RenderInterface.FlushResources();
			if (!DetailDevice->RenderInterface.HasDefaultFrame || DetailDevice->RenderInterface.DefaultFrame.DrawCalls.size() != 2)
			{
				std::fprintf(stderr, "FAIL: resource flush discarded the saved default frame\n");
				++Failures;
			}
			DetailDevice->RenderInterface.SetRenderTarget(nullptr);
			if (DetailDevice->RenderInterface.HasDefaultFrame || DetailDevice->RenderInterface.Frame.DrawCalls.size() != 2)
			{
				std::fprintf(stderr, "FAIL: target switch did not restore the flushed default frame\n");
				++Failures;
			}
			const FVulkanFrame PreservedDetailFrame = DetailDevice->RenderInterface.GetFrame();
			const FVulkanDrawCall* FlushedDraw = PreservedDetailFrame.DrawCalls.empty() ? nullptr : &PreservedDetailFrame.DrawCalls.back();
			const FVulkanTexture* DetailPass = FlushedDraw ? FlushedDraw->Texture : nullptr;
			const bool FlushedTextureReferenced = DetailPass && DetailDevice->GetContext()->FrameUsesTexture(DetailPass);
			const bool FlushedTextureValid = DetailPass && DetailDevice->GetContext()->GetTextureCount() > 0;
			if (!FlushedDraw || !DetailPass || !FlushedTextureReferenced || !FlushedTextureValid)
			{
				std::fprintf(stderr, "FAIL: resource flush left an invalid frame texture: draw=%p referenced=%d valid=%d\n",
					FlushedDraw, FlushedTextureReferenced, FlushedTextureValid);
				++Failures;
			}
			const bool PreservedQueued = DetailDevice->GetContext()->RenderToTexture(FlushedTarget, PreservedDetailFrame);
			const bool PreservedSubmitted = PreservedQueued && DetailDevice->GetContext()->Render(DetailDevice->RenderInterface.GetFrame());
			std::vector<uint8_t> FlushedPixels;
			const bool FlushedRead = PreservedSubmitted && DetailDevice->GetContext()->ReadTargetPixels(FlushedTarget, FlushedPixels);
			const size_t FlushedCenter = ((720 / 2) * 1280 + 640) * 4;
			if (!FlushedRead || FlushedPixels.size() < FlushedCenter + 3 || FlushedPixels[FlushedCenter] != 2 ||
				FlushedPixels[FlushedCenter + 1] != 8 || FlushedPixels[FlushedCenter + 2] != 32)
			{
				std::fprintf(stderr, "FAIL: flushed frame could not render/read correctly: queued=%d read=%d size=%llu (%s)\n",
					PreservedQueued, FlushedRead, (unsigned long long)FlushedPixels.size(), DetailDevice->GetContext()->GetError());
				++Failures;
			}
			std::vector<uint8_t> Pixels;
			const size_t Center = ((720 / 2) * 1280 + 640) * 4;
			Gpu->RequestReadback();
			const bool DetailRendered = Gpu->Render(DetailDevice->RenderInterface.GetFrame());
			const bool DetailRead = DetailRendered && Gpu->ReadPixels(Pixels);
			if (DetailDevice->RenderInterface.GetFrame().DrawCalls.size() != 2 || !DetailRead ||
				Pixels[Center] != 2 || Pixels[Center + 1] != 8 || Pixels[Center + 2] != 32)
			{
				std::fprintf(stderr, "FAIL: combiner detail GPU result: calls=%llu BGR=%u,%u,%u; expected 2,8,32 (%s)\n",
					(unsigned long long)DetailDevice->RenderInterface.GetFrame().DrawCalls.size(),
					Pixels.size() > Center + 2 ? Pixels[Center] : 0, Pixels.size() > Center + 1 ? Pixels[Center + 1] : 0,
					Pixels.size() > Center + 2 ? Pixels[Center + 2] : 0, Gpu->GetError());
				++Failures;
			}
			if (DetailDevice->GetContext()->FrameUsesTexture(DetailPass) || DetailDevice->GetContext()->FrameUsesTexture(FlushedTarget))
			{
				std::fprintf(stderr, "FAIL: submitted frames retained source=%d or target=%d references: frames=%llu textures=%llu\n",
					DetailDevice->GetContext()->FrameUsesTexture(DetailPass), DetailDevice->GetContext()->FrameUsesTexture(FlushedTarget),
					(unsigned long long)DetailDevice->GetContext()->PendingFrames.size(),
					(unsigned long long)DetailDevice->GetContext()->PreservedTextures.size());
				++Failures;
			}
			Gpu->RequestReadback();
			const bool EmptyPresent = Gpu->Present();
			std::vector<uint8_t> EmptyPixels;
			const bool EmptyRead = EmptyPresent && Gpu->ReadPixels(EmptyPixels);
			if (!EmptyRead || EmptyPixels.size() != 1280 * 720 * 4 ||
				EmptyPixels[FlushedCenter] != 17 || EmptyPixels[FlushedCenter + 1] != 9 || EmptyPixels[FlushedCenter + 2] != 6)
			{
				std::fprintf(stderr, "FAIL: empty present reused a stale frame: queued=%d read=%d size=%llu BGR=%u,%u,%u (%s)\n",
					EmptyPresent, EmptyRead, (unsigned long long)EmptyPixels.size(),
					EmptyPixels.size() > FlushedCenter + 2 ? EmptyPixels[FlushedCenter] : 0,
					EmptyPixels.size() > FlushedCenter + 2 ? EmptyPixels[FlushedCenter + 1] : 0,
					EmptyPixels.size() > FlushedCenter + 2 ? EmptyPixels[FlushedCenter + 2] : 0, Gpu->GetError());
				++Failures;
			}
			const uint8_t Pixel[] = {0, 0, 255, 255};
			const FVulkanTexture* QueuedTextureA = Gpu->CreateTexture(1, 1, Pixel, sizeof(Pixel), 0);
			const FVulkanTexture* QueuedTextureB = Gpu->CreateTexture(1, 1, Pixel, sizeof(Pixel), 0);
			const FVulkanTexture* QueuedTargetA = Gpu->CreateRenderTarget(1280, 720);
			const FVulkanTexture* QueuedTargetB = Gpu->CreateRenderTarget(1280, 720);
			FVulkanFrame QueuedFrameA = PreservedDetailFrame, QueuedFrameB = PreservedDetailFrame;
			for (FVulkanDrawCall& Call : QueuedFrameA.DrawCalls)
				Call.Texture = QueuedTextureA;
			for (FVulkanDrawCall& Call : QueuedFrameB.DrawCalls)
				Call.Texture = QueuedTextureB;
			Gpu->BeginTargetBatch();
			const bool QueuedA = Gpu->RenderToTexture(QueuedTargetA, QueuedFrameA);
			const bool QueuedB = Gpu->RenderToTexture(QueuedTargetB, QueuedFrameB);
			const bool QueuedSubmitted = QueuedA && QueuedB && Gpu->Render(FVulkanFrame());
			Gpu->ReleaseTexture(QueuedTextureA);
			Gpu->ReleaseTexture(QueuedTextureB);
			Gpu->ReleaseTexture(QueuedTargetA);
			Gpu->ReleaseTexture(QueuedTargetB);
			const bool CleanupPresent = QueuedSubmitted && Gpu->Present();
			// The white and the black fallback stay.
			if (!CleanupPresent || Gpu->GetTextureCount() != 2 || Gpu->GetDeferredTextureCount() != 0)
			{
				std::fprintf(stderr, "FAIL: multiple queued target passes retained GPU textures: queued=%d,%d submitted=%d live=%llu deferred=%llu (%s)\n",
					QueuedA, QueuedB, QueuedSubmitted, (unsigned long long)Gpu->GetTextureCount(),
					(unsigned long long)Gpu->GetDeferredTextureCount(), Gpu->GetError());
				++Failures;
			}

			class FGenericTarget : public FRenderTarget
			{
			public:
				INT GetWidth() override { return 1280; }
				INT GetHeight() override { return 720; }
				INT GetRevision() override { return 1; }
				INT GetFirstMip() override { return 0; }
				INT GetNumMips() override { return 1; }
				ETextureFormat GetFormat() override { return TEXF_RGBA8; }
			} GenericTarget;
			FSolidColorTexture TargetColor(FColor(107, 61, 29, 137));
			UProxyBitmapMaterial* TargetWriter = new UProxyBitmapMaterial;
			UProxyBitmapMaterial* TargetReader = new UProxyBitmapMaterial;
			TargetWriter->SetTextureInterface(&TargetColor);
			TargetReader->SetTextureInterface(&GenericTarget);
			auto& RI = DetailDevice->RenderInterface;
			RI.Locked(nullptr, nullptr, nullptr);
			const bool GenericSet = RI.SetRenderTarget(&GenericTarget);
			RI.SetMaterial(TargetWriter, nullptr, nullptr, nullptr);
			RI.SetDynamicStream(VS_FixedFunction, &Stream);
			RI.SetIndexBuffer(nullptr, 0);
			RI.DrawPrimitive(PT_TriangleStrip, 0, 2);
			const bool GenericQueued = GenericSet && RI.SetRenderTarget(nullptr);
			RI.SetMaterial(TargetReader, nullptr, nullptr, nullptr);
			RI.Material.Emissive = true;
			RI.SetDynamicStream(VS_FixedFunction, &Stream);
			RI.SetIndexBuffer(nullptr, 0);
			RI.DrawPrimitive(PT_TriangleStrip, 0, 2);
			Gpu->RequestReadback();
			std::vector<uint8_t> GenericPixels;
			const bool GenericRead = GenericQueued && Gpu->Render(RI.GetFrame()) && Gpu->ReadPixels(GenericPixels);
			const uint8_t ExpectedSample[] = {29, 61, 107, 137};
			if (!GenericRead || GenericPixels.size() < Center + 4 ||
				memcmp(GenericPixels.data() + Center, ExpectedSample, sizeof(ExpectedSample)))
			{
				std::fprintf(stderr, "FAIL: sampling generic render target: read=%d BGRA=%u,%u,%u,%u; expected 29,61,107,137 (%s)\n", GenericRead,
					GenericPixels.size() > Center ? GenericPixels[Center] : 0, GenericPixels.size() > Center + 1 ? GenericPixels[Center + 1] : 0,
					GenericPixels.size() > Center + 2 ? GenericPixels[Center + 2] : 0, GenericPixels.size() > Center + 3 ? GenericPixels[Center + 3] : 0, Gpu->GetError());
				++Failures;
			}
			UPSSkinShader* PlainSkin = ConstructObject<UPSSkinShader>(UPSSkinShader::StaticClass());
			PlainSkin->TextureStage0 = PlainSkin->Diffuse = PlainSkin->Specular = TargetReader;
			PlainSkin->PixelShaderType = PlainSkin->BaseShaderType = PS_SkinShader;
			PlainSkin->Color = FColor(255, 255, 255, 255);
			RI.SetMaterial(PlainSkin, nullptr, nullptr, nullptr);
			RI.SetDynamicStream(VS_FixedFunction, &Stream);
			RI.SetIndexBuffer(nullptr, 0);
			RI.DrawPrimitive(PT_TriangleStrip, 0, 2);
			const FVulkanDrawCall& PlainSkinCall = RI.GetFrame().DrawCalls.back();
			if (PlainSkinCall.ShaderType != PS_SkinShader || !Gpu->GetBlackTexture() || PlainSkinCall.SelfIlluminationTexture != Gpu->GetBlackTexture())
			{
				std::fprintf(stderr, "FAIL: a skin without rim light is drawn with a white one: shader=%d rim=%p\n",
					PlainSkinCall.ShaderType, PlainSkinCall.SelfIlluminationTexture);
				++Failures;
			}
			PlainSkin->TextureStage0 = PlainSkin->Diffuse = PlainSkin->Specular = nullptr;
			RI.DiscardFrame();
			RI.FlushResources();

			class FProjectorMeshIndices : public FIndexBuffer
			{
			public:
				const _WORD Values[3] = {0, 2, 1};
				INT GetRevision() override { return 1; }
				INT GetSize() override { return sizeof(Values); }
				INT GetIndexSize() override { return sizeof(_WORD); }
				void GetContents(void* Dest) override { appMemcpy(Dest, Values, sizeof(Values)); }
			} MeshIndices;
			FAuxRenderTarget Shadow(1280, 720, TEXF_RGBA8, FRenderTarget::RT_CREATE_COLOR);
			FSolidColorTexture MeshColor(FColor(180, 70, 19, 255));
			UProxyBitmapMaterial* MeshMaterial = new UProxyBitmapMaterial;
			MeshMaterial->SetTextureInterface(&MeshColor);
			FLifecycleCanvasStream MeshStream, ShadowStream;
			FVertexStream* MeshStreams[] = {&MeshStream};
			RI.Locked(nullptr, nullptr, nullptr);
			RI.SetMaterial(MeshMaterial, nullptr, nullptr, nullptr);
			RI.SetVertexStreams(VS_StaticMeshVertexColor, MeshStreams, 1);
			RI.SetIndexBuffer(&MeshIndices, 1);
			RI.Material.DetailPassTexture = RI.GetTexture(&TargetColor);
			RI.DrawPrimitive(PT_TriangleStrip, 0, 1, 0, 2);
			const auto ParentDecoded = RI.SharedDecodedVertices;
			RI.PushState();
			const bool ShadowSet = RI.SetRenderTarget(&GenericTarget);
			RI.SetMaterial(TargetWriter, nullptr, nullptr, nullptr);
			RI.SetDynamicStream(VS_FixedFunction, &ShadowStream);
			RI.SetIndexBuffer(nullptr, 0);
			RI.PushState();
			RI.SetMaterial(MeshMaterial, nullptr, nullptr, nullptr);
			RI.SetVertexStreams(VS_StaticMeshVertexColor, MeshStreams, 1);
			RI.SetIndexBuffer(&MeshIndices, 1);
			RI.PopState();
			RI.DrawPrimitive(PT_TriangleStrip, 0, 2);
			RI.PopState();
			RI.PushState();
			const bool BlurSet = RI.SetRenderTarget(&Shadow);
			RI.SetMaterial(TargetReader, nullptr, nullptr, nullptr);
			RI.Material.Emissive = true;
			RI.SetDynamicStream(VS_FixedFunction, &ShadowStream);
			RI.SetIndexBuffer(nullptr, 0);
			RI.DrawPrimitive(PT_TriangleStrip, 0, 2);
			const bool MeshTargetSet = RI.SetRenderTarget(nullptr);
			TargetColor.Flush();
			RI.PopState();
			const bool RestoredMeshState = ParentDecoded && RI.SharedDecodedVertices == ParentDecoded &&
				RI.CurrentVertexShaderEnum == VS_StaticMeshVertexColor && RI.Material.DetailPassTexture == nullptr && RI.Material.Texture != nullptr;
			RI.DrawPrimitive(PT_TriangleStrip, 0, 1, 0, 2);
			RI.SetMaterial(nullptr, nullptr, nullptr, nullptr);
			RI.Material.Texture = RI.GetTexture(&Shadow);
			RI.Material.Emissive = true;
			RI.SetDynamicStream(VS_FixedFunction, &ShadowStream);
			RI.SetIndexBuffer(nullptr, 0);
			RI.SetViewport(0, 0, 640, 720);
			RI.DrawPrimitive(PT_TriangleStrip, 0, 2);
			const FVulkanFrame& MeshFrame = RI.GetFrame();
			const std::vector<uint32_t> ExpectedMeshIndices{1, 3, 2, 5, 7, 6, 8, 9, 10, 9, 11, 10};
			const bool MeshGeometry = RestoredMeshState && MeshFrame.Indices == ExpectedMeshIndices && MeshFrame.Vertices.size() == 12;
			Gpu->RequestReadback();
			std::vector<uint8_t> MeshPixels;
			const bool MeshRead = ShadowSet && BlurSet && MeshTargetSet && MeshGeometry && Gpu->Render(MeshFrame) && Gpu->ReadPixels(MeshPixels);
			const size_t MeshSample = (540 * 1280 + 960) * 4;
			const uint8_t ExpectedMeshPixel[] = {19, 70, 180, 255};
			const size_t ShadowSample = (360 * 1280 + 320) * 4;
			if (!MeshRead || MeshPixels.size() < MeshSample + 4 ||
				memcmp(MeshPixels.data() + MeshSample, ExpectedMeshPixel, 4) ||
				memcmp(MeshPixels.data() + ShadowSample, ExpectedSample, 4))
			{
				std::fprintf(stderr, "FAIL: shadow/blur passes lost the parent mesh bindings: targets=%d/%d/%d indices=%d vertices=%llu read=%d BGRA=%u,%u,%u,%u\n",
					ShadowSet, BlurSet, MeshTargetSet, MeshGeometry, (unsigned long long)MeshFrame.Vertices.size(), MeshRead,
					MeshPixels.size() > MeshSample + 3 ? MeshPixels[MeshSample] : 0,
					MeshPixels.size() > MeshSample + 3 ? MeshPixels[MeshSample + 1] : 0,
					MeshPixels.size() > MeshSample + 3 ? MeshPixels[MeshSample + 2] : 0,
					MeshPixels.size() > MeshSample + 3 ? MeshPixels[MeshSample + 3] : 0);
				++Failures;
			}
			RI.DiscardFrame();
			RI.FlushResources();
		}
		DetailDevice->Destroy();
	}
	FSolidColorTexture White(FColor(255, 255, 255, 255));
	UProxyBitmapMaterial* Material = new UProxyBitmapMaterial;
	Material->SetTextureInterface(&White);
	UVulkanRenderDevice* RenderDevice = new UVulkanRenderDevice;
	RenderDevice->RenderInterface.SetMaterial(Material, nullptr, nullptr, nullptr);
	RenderDevice->RenderInterface.EnableLighting(0, 0, 1, &White, 0);
	RenderDevice->RenderInterface.PushState();
	RenderDevice->RenderInterface.Locked(nullptr, nullptr, nullptr);
	RenderDevice->RenderInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	UMaterialSequence* Sequence = new UMaterialSequence;
	Sequence->SequenceItems.AddZeroed();
	Sequence->SequenceItems(0).Material = Material;
	Sequence->SequenceItems(0).Time = 1.f;
	Sequence->SequenceItems(0).Action = MSA_ShowMaterial;
	Sequence->TotalTime = 1.f;
	RenderDevice->RenderInterface.SetMaterial(Sequence, nullptr, nullptr, nullptr);
	RenderDevice->RenderInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (RenderDevice->RenderInterface.Frame.DrawCalls.empty() || !RenderDevice->RenderInterface.Frame.DrawCalls.back().Texture)
	{
		std::fprintf(stderr, "FAIL: material sequence did not select its texture\n");
		++Failures;
	}
	FSolidColorTexture ProjectedColor(FColor(255, 0, 0, 128));
	UProxyBitmapMaterial* ProjectedMaterial = new UProxyBitmapMaterial;
	ProjectedMaterial->SetTextureInterface(&ProjectedColor);
	RenderDevice->RenderInterface.SetMaterial(ProjectedMaterial, nullptr, nullptr, nullptr);
	RenderDevice->RenderInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	const FVulkanTexture* ExpectedProjectedTexture = RenderDevice->RenderInterface.Frame.DrawCalls.back().Texture;
	UTexture* AlphaTexture = ConstructObject<UTexture>(UTexture::StaticClass());
	AlphaTexture->bAlphaTexture = 1;
	AlphaTexture->RenderInterface = appPointerIndex(&ProjectedColor);
	Sequence->SequenceItems(0).Material = AlphaTexture;
	RenderDevice->RenderInterface.SetMaterial(Sequence, nullptr, nullptr, nullptr);
	RenderDevice->RenderInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (RenderDevice->RenderInterface.Frame.DrawCalls.back().BlendMode != FB_AlphaBlend)
	{
		std::fprintf(stderr, "FAIL: alpha-enabled sequence uses overwrite blending\n");
		++Failures;
	}
	UTexture* MaskedTexture = ConstructObject<UTexture>(UTexture::StaticClass());
	MaskedTexture->bMasked = 1;
	MaskedTexture->RenderInterface = appPointerIndex(&ProjectedColor);
	UFinalBlend* FontBlend = ConstructObject<UFinalBlend>(UFinalBlend::StaticClass());
	FontBlend->Material = MaskedTexture;
	FontBlend->FrameBufferBlending = FB_AlphaBlend;
	FontBlend->AlphaTest = 1;
	FontBlend->AlphaRef = 0;
	FontBlend->ZTest = 0;
	FontBlend->ZWrite = 0;
	RenderDevice->RenderInterface.SetMaterial(FontBlend, nullptr, nullptr, nullptr);
	RenderDevice->RenderInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (RenderDevice->RenderInterface.Frame.DrawCalls.back().BlendMode != FB_AlphaBlend ||
		!RenderDevice->RenderInterface.Frame.DrawCalls.back().AlphaTest ||
		RenderDevice->RenderInterface.Frame.DrawCalls.back().AlphaRef != 0.f ||
		RenderDevice->RenderInterface.Frame.DrawCalls.back().DepthTest ||
		RenderDevice->RenderInterface.Frame.DrawCalls.back().DepthWrite)
	{
		std::fprintf(stderr, "FAIL: masked canvas font discarded its explicit alpha blend\n");
		++Failures;
	}
	UFinalBlend* AdditiveBlend = ConstructObject<UFinalBlend>(UFinalBlend::StaticClass());
	AdditiveBlend->Material = AlphaTexture;
	AdditiveBlend->FrameBufferBlending = FB_Brighten;
	AdditiveBlend->AlphaTest = 1;
	AdditiveBlend->AlphaRef = 0;
	RenderDevice->RenderInterface.SetMaterial(AdditiveBlend, nullptr, nullptr, nullptr);
	RenderDevice->RenderInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (RenderDevice->RenderInterface.Frame.DrawCalls.back().BlendMode != FB_Brighten)
	{
		std::fprintf(stderr, "FAIL: alpha texture overrode an explicit additive blend\n");
		++Failures;
	}
	RenderDevice->RenderInterface.SetMaterial(MaskedTexture, nullptr, nullptr, nullptr);
	RenderDevice->RenderInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (RenderDevice->RenderInterface.Frame.DrawCalls.back().BlendMode != FB_Overwrite ||
		RenderDevice->RenderInterface.Frame.DrawCalls.back().AlphaRef < 0.49f ||
		RenderDevice->RenderInterface.Frame.DrawCalls.back().AlphaRef > 0.51f)
	{
		std::fprintf(stderr, "FAIL: standalone masked texture lost its alpha test\n");
		++Failures;
	}
	UProjectorMaterial* Projector = ConstructObject<UProjectorMaterial>(UProjectorMaterial::StaticClass());
	Projector->Projected = ProjectedMaterial;
	Projector->BaseMaterial = Material;
	Projector->BaseMaterialBlending = PB_AlphaBlend;
	Projector->FrameBufferBlending = PB_AlphaBlend;
	RenderDevice->RenderInterface.SetMaterial(Projector, nullptr, nullptr, nullptr);
	RenderDevice->RenderInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (RenderDevice->RenderInterface.Frame.DrawCalls.empty() || RenderDevice->RenderInterface.Frame.DrawCalls.back().CombineOperation != 5 ||
		RenderDevice->RenderInterface.Frame.DrawCalls.back().DepthWrite || !RenderDevice->RenderInterface.Frame.DrawCalls.back().Texture2 ||
		RenderDevice->RenderInterface.Frame.DrawCalls.back().Texture2 != ExpectedProjectedTexture ||
		RenderDevice->RenderInterface.Frame.DrawCalls.back().Texture == ExpectedProjectedTexture)
	{
		std::fprintf(stderr, "FAIL: projector alpha composition was not retained\n");
		++Failures;
	}
	// A shadow on grass: the grass keeps its alpha.
	Projector->BaseMaterial = AlphaTexture;
	Projector->BaseMaterialBlending = PB_None;
	Projector->FrameBufferBlending = PB_Modulate;
	for (INT OnAlpha = 0; OnAlpha < 2; ++OnAlpha)
	{
		Projector->bProjectOnAlpha = OnAlpha;
		RenderDevice->RenderInterface.SetMaterial(Projector, nullptr, nullptr, nullptr);
		RenderDevice->RenderInterface.DrawPrimitive(PT_TriangleList, 0, 1);
		const FVulkanDrawCall& ShadowCall = RenderDevice->RenderInterface.Frame.DrawCalls.back();
		if (!(ShadowCall.MaterialFlags & VMF_DynamicProjectorModulate) || (ShadowCall.OpacityTexture != nullptr) != (OnAlpha != 0))
		{
			std::fprintf(stderr, "FAIL: projector ignored the alpha of the surface: flags=%d opacity=%p\n", ShadowCall.MaterialFlags, ShadowCall.OpacityTexture);
			++Failures;
		}
	}
	Projector->BaseMaterial = Material;
	AProjector* ProjectorOwner = ConstructObject<AProjector>(AProjector::StaticClass());
	FProjectorRenderInfo FirstEntry(ProjectorOwner), SecondEntry(ProjectorOwner), ThirdEntry(ProjectorOwner);
	FirstEntry.Material = ProjectedMaterial;
	SecondEntry.Material = AlphaTexture;
	ThirdEntry.Material = Material;
	FirstEntry.MaterialBlendingOp = SecondEntry.MaterialBlendingOp = ThirdEntry.MaterialBlendingOp = PB_AlphaBlend;
	FirstEntry.FrameBufferBlendingOp = SecondEntry.FrameBufferBlendingOp = ThirdEntry.FrameBufferBlendingOp = PB_AlphaBlend;
	UProjectorMultiMaterial* Multi = ConstructObject<UProjectorMultiMaterial>(UProjectorMultiMaterial::StaticClass());
	Multi->BaseMaterial = Material;
	Multi->FrameBufferBlending = PB_AlphaBlend;
	Multi->RenderEntries.Add(3);
	Multi->RenderEntries(0) = &FirstEntry;
	Multi->RenderEntries(1) = &SecondEntry;
	Multi->RenderEntries(2) = &ThirdEntry;
	RenderDevice->RenderInterface.SetMaterial(Multi, nullptr, nullptr, nullptr);
	RenderDevice->RenderInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (RenderDevice->RenderInterface.Frame.DrawCalls.back().ShaderType != 90 ||
		!RenderDevice->RenderInterface.Frame.DrawCalls.back().Texture2 ||
		!RenderDevice->RenderInterface.Frame.DrawCalls.back().MaskTexture ||
		!RenderDevice->RenderInterface.Frame.DrawCalls.back().LightmapTexture)
	{
		std::fprintf(stderr, "FAIL: multi-projector discarded later entries: shader=%d texture2=%p mask=%p lightmap=%p entries=%d\n",
			RenderDevice->RenderInterface.Frame.DrawCalls.back().ShaderType,
			RenderDevice->RenderInterface.Frame.DrawCalls.back().Texture2,
			RenderDevice->RenderInterface.Frame.DrawCalls.back().MaskTexture,
			RenderDevice->RenderInterface.Frame.DrawCalls.back().LightmapTexture,
			Multi->RenderEntries.Num());
		++Failures;
	}
	UShader* OpacityShader = ConstructObject<UShader>(UShader::StaticClass());
	OpacityShader->Diffuse = Material;
	OpacityShader->Opacity = AlphaTexture;
	RenderDevice->RenderInterface.SetMaterial(OpacityShader, nullptr, nullptr, nullptr);
	RenderDevice->RenderInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (!RenderDevice->RenderInterface.Frame.DrawCalls.back().AlphaTest ||
		RenderDevice->RenderInterface.Frame.DrawCalls.back().AlphaRef != 0.f)
	{
		std::fprintf(stderr, "FAIL: normal shader opacity used non-original cutoff: enabled=%d ref=%f\n",
			RenderDevice->RenderInterface.Frame.DrawCalls.back().AlphaTest, RenderDevice->RenderInterface.Frame.DrawCalls.back().AlphaRef);
		++Failures;
	}
	UFinalBlend* DisabledOpacity = ConstructObject<UFinalBlend>(UFinalBlend::StaticClass());
	DisabledOpacity->Material = OpacityShader;
	DisabledOpacity->FrameBufferBlending = FB_AlphaBlend;
	DisabledOpacity->AlphaTest = 0;
	RenderDevice->RenderInterface.SetMaterial(DisabledOpacity, nullptr, nullptr, nullptr);
	RenderDevice->RenderInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (RenderDevice->RenderInterface.Frame.DrawCalls.back().AlphaTest ||
		RenderDevice->RenderInterface.Frame.DrawCalls.back().BlendMode != FB_AlphaBlend)
	{
		std::fprintf(stderr, "FAIL: nested shader overrode outer final blend alpha state: enabled=%d ref=%f blend=%d material=%d,%d,%f\n",
			RenderDevice->RenderInterface.Frame.DrawCalls.back().AlphaTest,
			RenderDevice->RenderInterface.Frame.DrawCalls.back().AlphaRef,
			RenderDevice->RenderInterface.Frame.DrawCalls.back().BlendMode,
			RenderDevice->RenderInterface.Material.AlphaTest,
			RenderDevice->RenderInterface.Material.BlendMode,
			RenderDevice->RenderInterface.Material.AlphaRef);
		++Failures;
	}
	UPSTeamSkinShaderOpacity* TeamOpacity = ConstructObject<UPSTeamSkinShaderOpacity>(UPSTeamSkinShaderOpacity::StaticClass());
	TeamOpacity->TextureStage0 = Material;
	TeamOpacity->Diffuse = Material;
	TeamOpacity->PixelShaderType = PS_TeamSkinShaderOpacity;
	TeamOpacity->Opacity = AlphaTexture;
	RenderDevice->RenderInterface.SetMaterial(TeamOpacity, nullptr, nullptr, nullptr);
	RenderDevice->RenderInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	const FVulkanDrawCall& TeamOpacityCall = RenderDevice->RenderInterface.Frame.DrawCalls.back();
	if (!TeamOpacityCall.AlphaTest || TeamOpacityCall.AlphaRef < 0.49f || TeamOpacityCall.AlphaRef > 0.51f ||
		!TeamOpacityCall.MaskTexture)
	{
		std::fprintf(stderr, "FAIL: team skin opacity lost its mask/cutoff: enabled=%d ref=%f mask=%p\n",
			TeamOpacityCall.AlphaTest, TeamOpacityCall.AlphaRef, TeamOpacityCall.MaskTexture);
		++Failures;
	}
	UFinalBlend* TeamOpacityBlend = ConstructObject<UFinalBlend>(UFinalBlend::StaticClass());
	TeamOpacityBlend->Material = TeamOpacity;
	TeamOpacityBlend->FrameBufferBlending = FB_AlphaBlend;
	TeamOpacityBlend->AlphaTest = 0;
	TeamOpacityBlend->AlphaRef = 0;
	RenderDevice->RenderInterface.SetMaterial(TeamOpacityBlend, nullptr, nullptr, nullptr);
	RenderDevice->RenderInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	const FVulkanDrawCall& NestedTeamOpacityCall = RenderDevice->RenderInterface.Frame.DrawCalls.back();
	if (NestedTeamOpacityCall.AlphaTest || NestedTeamOpacityCall.AlphaRef != 0.f || NestedTeamOpacityCall.BlendMode != FB_AlphaBlend)
	{
		std::fprintf(stderr, "FAIL: skin opacity overwrote the outer final blend: enabled=%d ref=%f blend=%d\n",
			NestedTeamOpacityCall.AlphaTest, NestedTeamOpacityCall.AlphaRef, NestedTeamOpacityCall.BlendMode);
		++Failures;
	}
	UPSEmissiveSpecular* EmissiveSpecial = ConstructObject<UPSEmissiveSpecular>(UPSEmissiveSpecular::StaticClass());
	EmissiveSpecial->Diffuse = Material;
	EmissiveSpecial->Specular = ProjectedMaterial;
	EmissiveSpecial->EmissiveMask = AlphaTexture;
	EmissiveSpecial->PixelShaderType = PS_EmissiveSpecular;
	RenderDevice->RenderInterface.SetMaterial(EmissiveSpecial, nullptr, nullptr, nullptr);
	RenderDevice->RenderInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	const FVulkanDrawCall& EmissiveSpecialCall = RenderDevice->RenderInterface.Frame.DrawCalls.back();
	if (EmissiveSpecialCall.ShaderType != PS_EmissiveSpecular || !EmissiveSpecialCall.SpecularTexture || !EmissiveSpecialCall.SpecularMaskTexture)
	{
		std::fprintf(stderr, "FAIL: emissive-specular material discarded specular or mask inputs\n");
		++Failures;
	}
	UPSDiffuseOpacity* SimpleGlass = ConstructObject<UPSDiffuseOpacity>(UPSDiffuseOpacity::StaticClass());
	SimpleGlass->Diffuse = Material;
	SimpleGlass->Opacity = AlphaTexture;
	SimpleGlass->PixelShaderType = PS_DiffuseOpacity;
	RenderDevice->RenderInterface.SetMaterial(SimpleGlass, nullptr, nullptr, nullptr);
	RenderDevice->RenderInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	const FVulkanDrawCall& SimpleGlassCall = RenderDevice->RenderInterface.Frame.DrawCalls.back();
	if (SimpleGlassCall.ShaderType != PS_DiffuseOpacity || SimpleGlassCall.BlendMode != FB_AlphaBlend ||
		!SimpleGlassCall.AlphaTest || !SimpleGlassCall.OpacityTexture)
	{
		std::fprintf(stderr, "FAIL: diffuse-opacity material lost its blend or opacity stage\n");
		++Failures;
	}
	UPSDiffuseOpacitySpecularMask* MaskedGlass = ConstructObject<UPSDiffuseOpacitySpecularMask>(UPSDiffuseOpacitySpecularMask::StaticClass());
	MaskedGlass->Diffuse = Material;
	MaskedGlass->Specular = ProjectedMaterial;
	MaskedGlass->SpecMask = AlphaTexture;
	RenderDevice->RenderInterface.SetMaterial(MaskedGlass, nullptr, nullptr, nullptr);
	RenderDevice->RenderInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	const FVulkanDrawCall& MaskedGlassCall = RenderDevice->RenderInterface.Frame.DrawCalls.back();
	if (MaskedGlassCall.ShaderType != PS_DiffuseOpacitySpecularMask2 || MaskedGlassCall.BlendMode != FB_AlphaBlend ||
		MaskedGlassCall.AlphaTest || !MaskedGlassCall.SpecularTexture || !MaskedGlassCall.MaskTexture)
	{
		std::fprintf(stderr, "FAIL: glass specular-mask material lost its inputs: shader=%d blend=%d specular=%p mask=%p\n",
			MaskedGlassCall.ShaderType, MaskedGlassCall.BlendMode, MaskedGlassCall.SpecularTexture, MaskedGlassCall.MaskTexture);
		++Failures;
	}
	UPSDistortionMaterial* Distortion = ConstructObject<UPSDistortionMaterial>(UPSDistortionMaterial::StaticClass());
	Distortion->DistortionMaterial = Material;
	Distortion->Mask = AlphaTexture;
	Distortion->DistortionAmount = 100.f;
	Distortion->PixelShaderType = PS_Distortion;
	RenderDevice->RenderInterface.SetMaterial(Distortion, nullptr, nullptr, nullptr);
	RenderDevice->RenderInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	const FVulkanDrawCall& DistortionCall = RenderDevice->RenderInterface.Frame.DrawCalls.back();
	if (DistortionCall.ShaderType != PS_Distortion || !DistortionCall.MaskTexture || !DistortionCall.AlphaTest ||
		DistortionCall.AlphaRef != 0.f || !DistortionCall.DepthTest || DistortionCall.DepthWrite ||
		DistortionCall.BlendMode != FB_Overwrite || DistortionCall.DistortionAmount != 60.f)
	{
		std::fprintf(stderr, "FAIL: real distortion material lost its mask, depth, or amount state: shader=%d mask=%p alpha=%d ref=%f depth=%d,%d blend=%d amount=%f\n",
			DistortionCall.ShaderType, DistortionCall.MaskTexture, DistortionCall.AlphaTest, DistortionCall.AlphaRef,
			DistortionCall.DepthTest, DistortionCall.DepthWrite, DistortionCall.BlendMode, DistortionCall.DistortionAmount);
		++Failures;
	}
	UPSBlendedDistortionMaterial* Blended = Cast<UPSBlendedDistortionMaterial>(UObject::StaticConstructObject(UPSAdditiveDistortion::StaticClass()));
	Blended->DistortionMaterial = Material;
	Blended->Diffuse = AlphaTexture;
	Blended->DistortionAmount = 10.f;
	Blended->ConstantColor = FColor(10, 20, 30, 255);
	static const INT BlendedTypes[DIST_MAX] = {PS_AdditiveDistortion, PS_ModulatedDistortion, PS_SubtractiveDistortion};
	for (INT Mode = 0; Mode < DIST_MAX; ++Mode)
	{
		Blended->DiffuseBlendMode = Mode;
		RenderDevice->RenderInterface.SetMaterial(Blended, nullptr, nullptr, nullptr);
		RenderDevice->RenderInterface.DrawPrimitive(PT_TriangleList, 0, 1);
		const FVulkanDrawCall& BlendedCall = RenderDevice->RenderInterface.Frame.DrawCalls.back();
		if (BlendedCall.ShaderType != BlendedTypes[Mode] || !BlendedCall.Texture || !BlendedCall.MaskTexture || BlendedCall.DepthWrite ||
			BlendedCall.DistortionAmount != 10.f || !ReadsScene(BlendedCall.ShaderType))
		{
			std::fprintf(stderr, "FAIL: distortion with a color does not refract the scene: mode=%d shader=%d color=%p amount=%f\n",
				Mode, BlendedCall.ShaderType, BlendedCall.MaskTexture, BlendedCall.DistortionAmount);
			++Failures;
		}
	}
	UPSEmissiveShader* Glow = ConstructObject<UPSEmissiveShader>(UPSEmissiveShader::StaticClass());
	Glow->Diffuse = Material;
	Glow->EmissiveMask = AlphaTexture;
	Glow->EmissiveBlendMode = EBM_Normal;
	UFinalBlend* GlowBlend = ConstructObject<UFinalBlend>(UFinalBlend::StaticClass());
	GlowBlend->Material = Glow;
	GlowBlend->FrameBufferBlending = FB_AlphaBlend;
	GlowBlend->ZWrite = 0;
	RenderDevice->RenderInterface.SetMaterial(GlowBlend, nullptr, nullptr, nullptr);
	RenderDevice->RenderInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	const FVulkanDrawCall& GlowCall = RenderDevice->RenderInterface.Frame.DrawCalls.back();
	if (GlowCall.ShaderType != PS_EmissiveShaderDiffuseOnly || GlowCall.BlendMode != FB_AlphaBlend || GlowCall.DepthWrite)
	{
		std::fprintf(stderr, "FAIL: emissive material dropped the blending around it: shader=%d blend=%d depth write=%d\n",
			GlowCall.ShaderType, GlowCall.BlendMode, GlowCall.DepthWrite);
		++Failures;
	}
	UPSColorRemapMaterial* Remap = ConstructObject<UPSColorRemapMaterial>(UPSColorRemapMaterial::StaticClass());
	Remap->RemapTexture = Material;
	Remap->BlendAmount = 1.f;
	Remap->PixelShaderType = PS_ColorRemap;
	RenderDevice->RenderInterface.State.ViewportWidth = 0;	// This device has no window to measure.
	RenderDevice->RenderInterface.SetMaterial(Remap, nullptr, nullptr, nullptr);
	RenderDevice->RenderInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	const FVulkanDrawCall& RemapCall = RenderDevice->RenderInterface.Frame.DrawCalls.back();
	if (RemapCall.ShaderType != PS_ColorRemap || !RemapCall.Texture || !ReadsScene(RemapCall.ShaderType))
	{
		std::fprintf(stderr, "FAIL: color remap lost the scene or its ramp: shader=%d ramp=%p\n", RemapCall.ShaderType, RemapCall.Texture);
		++Failures;
	}
	RenderDevice->Exit(nullptr);
	Blended->Diffuse = nullptr;
	Glow->EmissiveMask = Glow->TextureStage3 = nullptr;
	Distortion->Mask = nullptr;
	SimpleGlass->Opacity = nullptr;
	MaskedGlass->SpecMask = nullptr;
	TeamOpacity->Opacity = nullptr;
	Multi->RenderEntries(0) = nullptr;
	Multi->RenderEntries(1) = nullptr;
	Multi->RenderEntries(2) = nullptr;
	AlphaTexture->RenderInterface = 0;
	MaskedTexture->RenderInterface = 0;
	bool StaleLightmap = RenderDevice->RenderInterface.State.LightmapTexture != nullptr;
	for (const auto& Saved : RenderDevice->RenderInterface.StateStack)
		StaleLightmap = StaleLightmap || Saved.State.LightmapTexture != nullptr || Saved.Material.Texture != nullptr;
	if (!RenderDevice->RenderInterface.TextureCache.empty() || StaleLightmap || RenderDevice->RenderInterface.Pending || !RenderDevice->RenderInterface.Frame.DrawCalls.empty())
	{
		std::fprintf(stderr, "FAIL: renderer Exit retained %llu cached textures, stale lightmap=%d, pending=%d, draw calls=%llu\n",
			(unsigned long long)RenderDevice->RenderInterface.TextureCache.size(), StaleLightmap,
			RenderDevice->RenderInterface.Pending, (unsigned long long)RenderDevice->RenderInterface.Frame.DrawCalls.size());
		++Failures;
	}
	RenderDevice->Destroy();
	if (Window)
		SDL_DestroyWindow(Window);
	SDL_Quit();
	if (!Failures)
		std::puts("VulkanLifecycleTests: Vulkan shutdown and reinitialization are clean");
	return Failures;
}

int main()
{
	GMalloc = &Malloc;
	GMalloc->Init();
	GLog = GNull;
	FName::StaticInit();
	GConfig = new FConfigCacheIni;
	GConfig->Init(TEXT("Default.ini"), TEXT("User.ini"), 0);
	UObject::StaticInit();
	const INT Result = RunTests();
	UObject::StaticExit();
	FName::StaticExit();
	if (SDL_WasInit(SDL_INIT_VIDEO))
		SDL_Quit();
	return Result;
}
