// Direct3D 11 device that draws the frames FD3D11RenderInterface builds.
//
// The depth of clip space and the rows of pictures are those of Direct3D 8, which the engine was made for.

#include "D3D11Context.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

#include "D3D11FSR.h"
#include "D3D11Motion.h"
#include "HLSLOcclusion.h"
#include "HLSLPost.h"
#include "HLSLPrimitive.h"
#include "TextureUpscale.h"

// In units of the world, where a character is about 90 high.
static constexpr float OcclusionRadius = 64.f;
static constexpr float OcclusionStrength = 6.f;
static constexpr DXGI_FORMAT ColorFormat = DXGI_FORMAT_B8G8R8A8_UNORM;
static constexpr UINT ConstantsSize = 256;

// The buffers of Primitive.hlsl and Post.hlsl.
struct FD3D11Material
{
	float Values[32];
	uint32_t FogColor;
	int32_t OcclusionStep;
	int32_t Reactive;
	int32_t Padding;
};

struct FPostConstants
{
	float InvOutputResolution[2];
	float InvSceneResolution[2];
	int32_t Stage;
	int32_t Padding[3];
};

FD3D11Context::FD3D11Context() = default;

FD3D11Context::~FD3D11Context()
{
	Shutdown();
}

bool FD3D11Context::Fail(const char* Message)
{
	Error = Message;
	return false;
}

bool FD3D11Context::Check(HRESULT Result, const char* Stage)
{
	return D3D11Check(Result, Stage, Error);
}

bool FD3D11Context::Initialize(SDL_Window* InWindow)
{
	if (!InWindow)
		return Fail("An SDL window is required");
	const HWND Handle = static_cast<HWND>(SDL_GetPointerProperty(SDL_GetWindowProperties(InWindow), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
	if (!Handle)
		return Fail("The window has no handle");
	int Width = 0, Height = 0;
	SDL_GetWindowSizeInPixels(InWindow, &Width, &Height);
	return Initialize(Handle, Width, Height, true);
}

bool FD3D11Context::Initialize(HWND InWindow, int Width, int Height, bool InPaced)
{
	Shutdown();
	Error.clear();
	WindowHandle = InWindow;
	Paced = InPaced;
	if (CreateDevice() && CreateShaders() && CreateFramebuffers(Width, Height))
		return true;
	const std::string Reason = Error;
	Shutdown();
	Error = Reason;
	return false;
}

bool FD3D11Context::CreateDevice()
{
	if (!Check(CreateDXGIFactory1(IID_PPV_ARGS(Factory.Receive())), "CreateDXGIFactory1"))
		return false;
	// Of a laptop with two graphics processors the faster one, which older systems choose by themselves.
	ComPtr<IDXGIAdapter1> Adapter;
	ComPtr<IDXGIFactory6> Factory6;
	if (SUCCEEDED(Factory->QueryInterface(IID_PPV_ARGS(Factory6.Receive()))))
		Factory6->EnumAdapterByGpuPreference(0, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, IID_PPV_ARGS(Adapter.Receive()));
	const D3D_FEATURE_LEVEL Levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0};
	const auto Create = [&](int First)
	{
		return D3D11CreateDevice(Adapter.Get(), Adapter ? D3D_DRIVER_TYPE_UNKNOWN : D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
			Levels + First, 2 - First, D3D11_SDK_VERSION, Device.Receive(), nullptr, Commands.Receive());
	};
	// Windows 7 does not know 11.1.
	HRESULT Result = Create(0);
	if (Result == E_INVALIDARG)
		Result = Create(1);
	if (!Check(Result, "D3D11CreateDevice"))
		return false;
	ComPtr<IDXGIDevice1> DXGIDevice;
	if (SUCCEEDED(Device->QueryInterface(IID_PPV_ARGS(DXGIDevice.Receive()))))
	{
		DXGIDevice->SetMaximumFrameLatency(1);
		ComPtr<IDXGIAdapter> Used;
		DXGI_ADAPTER_DESC Description{};
		if (SUCCEEDED(DXGIDevice->GetAdapter(Used.Receive())) && SUCCEEDED(Used->GetDesc(&Description)))
		{
			char Name[256] = "";
			WideCharToMultiByte(CP_UTF8, 0, Description.Description, -1, Name, sizeof(Name), nullptr, nullptr);
			DeviceName = Name;
		}
	}
	TemporalUpscaling = FD3D11Upscaler::IsSupported(Device.Get(), TemporalError);
	Queries.resize(NUM_QUERIES);
	return true;
}

bool FD3D11Context::CreatePixelShader(const unsigned char* Source, size_t Size, const char* Entry, ComPtr<ID3D11PixelShader>& Shader, const D3D_SHADER_MACRO* Macros)
{
	ComPtr<ID3DBlob> Code;
	return FD3D11Compiler::Compile(Source, Size, Entry, "ps_5_0", Code, Error, Macros) &&
		Check(Device->CreatePixelShader(Code->GetBufferPointer(), Code->GetBufferSize(), nullptr, Shader.Receive()), "CreatePixelShader");
}

bool FD3D11Context::CreateShaders()
{
	const D3D_SHADER_MACRO NoFilter[] = {{"TEXTURE_FILTER", "0"}, {}};
	ComPtr<ID3DBlob> Code, PostCode;
	if (!FD3D11Compiler::Compile(HLSLPrimitive, HLSLPrimitive_len, "VertexMain", "vs_5_0", Code, Error, NoFilter) ||
		!Check(Device->CreateVertexShader(Code->GetBufferPointer(), Code->GetBufferSize(), nullptr, PrimitiveVertexShader.Receive()), "CreateVertexShader") ||
		!FD3D11Compiler::Compile(HLSLPost, HLSLPost_len, "VertexMain", "vs_5_0", PostCode, Error) ||
		!Check(Device->CreateVertexShader(PostCode->GetBufferPointer(), PostCode->GetBufferSize(), nullptr, PostVertexShader.Receive()), "CreateVertexShader") ||
		!GetPrimitiveShader(0) ||
		!CreatePixelShader(HLSLPost, HLSLPost_len, "FXAAMain", FXAA) ||
		!CreatePixelShader(HLSLPost, HLSLPost_len, "SSAAMain", SSAA) ||
		!CreatePixelShader(HLSLPost, HLSLPost_len, "MSAAMain", MSAA) ||
		!CreatePixelShader(HLSLPost, HLSLPost_len, "UpscaleMSAAMain", UpscaleMSAA) ||
		!CreatePixelShader(HLSLPost, HLSLPost_len, "UpscaleMain", UpscaleShader) ||
		!CreatePixelShader(HLSLOcclusion, HLSLOcclusion_len, "OcclusionMain", OcclusionShader) ||
		!CreatePixelShader(HLSLOcclusion, HLSLOcclusion_len, "BlurMain", OcclusionBlur))
		return false;
	std::vector<D3D11_INPUT_ELEMENT_DESC> Elements;
	const auto Add = [&Elements](const char* Name, UINT Index, DXGI_FORMAT Format, size_t Offset)
		{ Elements.push_back({Name, Index, Format, 0, UINT(Offset), D3D11_INPUT_PER_VERTEX_DATA, 0}); };
	Add("POSITION", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, offsetof(FD3D11Vertex, Position));
	Add("COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, offsetof(FD3D11Vertex, Color));
	static const size_t UVs[] = {offsetof(FD3D11Vertex, UV), offsetof(FD3D11Vertex, UV2), offsetof(FD3D11Vertex, UV3), offsetof(FD3D11Vertex, UV4), offsetof(FD3D11Vertex, UV5),
		offsetof(FD3D11Vertex, UV6), offsetof(FD3D11Vertex, UV7), offsetof(FD3D11Vertex, UV8), offsetof(FD3D11Vertex, UV9)};
	for (UINT Index = 0; Index < 9; ++Index)
		Add("TEXCOORD", Index, DXGI_FORMAT_R32G32_FLOAT, UVs[Index]);
	Add("TEXCOORD", 9, DXGI_FORMAT_R32G32B32A32_FLOAT, offsetof(FD3D11Vertex, ProjectorAttenuation));
	Add("TEXCOORD", 10, DXGI_FORMAT_R32_FLOAT, offsetof(FD3D11Vertex, FogDepth));
	Add("TEXCOORD", 11, DXGI_FORMAT_R32G32B32_FLOAT, offsetof(FD3D11Vertex, ReflectionDirection));
	D3D11_RASTERIZER_DESC Raster{};
	Raster.FillMode = D3D11_FILL_SOLID;
	Raster.CullMode = D3D11_CULL_NONE;
	Raster.ScissorEnable = TRUE;
	Raster.DepthClipEnable = TRUE;
	D3D11_BUFFER_DESC Buffer{};
	Buffer.ByteWidth = ConstantsSize;
	Buffer.Usage = D3D11_USAGE_DYNAMIC;
	Buffer.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
	Buffer.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
	FD3D11SamplerState Clamp;
	Clamp.AddressU = Clamp.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
	FD3D11SamplerState Nearest = Clamp;
	Nearest.Nearest = true;
	Nearest.MaxLod = 0.f;
	if (!Check(Device->CreateInputLayout(Elements.data(), UINT(Elements.size()), Code->GetBufferPointer(), Code->GetBufferSize(), InputLayout.Receive()), "CreateInputLayout") ||
		!Check(Device->CreateRasterizerState(&Raster, PostRaster.Receive()), "CreateRasterizerState") ||
		!Check(Device->CreateBuffer(&Buffer, nullptr, Constants.Receive()), "CreateBuffer constants") ||
		!CreateSampler(Clamp, 1, false, LinearClamp) || !CreateSampler(Nearest, 1, false, NearestClamp))
		return false;
	const uint8_t White[] = {255, 255, 255, 255};
	WhiteTexture = CreateTexture(1, 1, White, sizeof(White), 0);
	const uint8_t Black[] = {0, 0, 0, 255};
	BlackTexture = CreateTexture(1, 1, Black, sizeof(Black), 0);
	std::array<std::vector<std::vector<uint8_t>>, 6> Faces;
	Faces.fill({std::vector<uint8_t>(White, White + 4)});
	WhiteCube = CreateCubeTexture(1, Faces, 0);
	return UploadTextures();
}

ID3D11PixelShader* FD3D11Context::GetPrimitiveShader(int Filter)
{
	Filter = std::clamp(Filter, 0, 2);
	if (!PrimitiveShaders[Filter])
	{
		static const char* const Names[] = {"0", "1", "2"};
		const D3D_SHADER_MACRO Macros[] = {{"TEXTURE_FILTER", Names[Filter]}, {}};
		CreatePixelShader(HLSLPrimitive, HLSLPrimitive_len, "PixelMain", PrimitiveShaders[Filter], Macros);
	}
	return PrimitiveShaders[Filter].Get();
}

// Mode -1 keeps the largest value, for the transparency that FSR 3 wants to know.
ID3D11BlendState* FD3D11Context::GetBlendState(int Mode, int ColorWriteEnable)
{
	ComPtr<ID3D11BlendState>& State = BlendStates[{Mode, ColorWriteEnable}];
	if (State)
		return State.Get();
	D3D11_BLEND_DESC Info{};
	D3D11_RENDER_TARGET_BLEND_DESC& Blend = Info.RenderTarget[0];
	Blend.BlendEnable = Mode != 0;
	D3D11_BLEND Source = D3D11_BLEND_ONE, Dest = D3D11_BLEND_ZERO, SourceAlpha = D3D11_BLEND_ONE, DestAlpha = D3D11_BLEND_ZERO;
	switch (Mode)
	{
	case -1: Dest = DestAlpha = D3D11_BLEND_ONE; break;
	case 1: Source = D3D11_BLEND_DEST_COLOR; Dest = D3D11_BLEND_SRC_COLOR; break;
	case 2: Source = D3D11_BLEND_SRC_ALPHA; Dest = D3D11_BLEND_INV_SRC_ALPHA; break;
	case 3: Dest = D3D11_BLEND_INV_SRC_ALPHA; break;
	case 4: Dest = D3D11_BLEND_ONE; break;
	case 5: Source = D3D11_BLEND_ZERO; Dest = D3D11_BLEND_INV_SRC_COLOR; break;
	case 6: Dest = D3D11_BLEND_INV_SRC_COLOR; break;
	case 7: Source = D3D11_BLEND_ZERO; Dest = D3D11_BLEND_ONE; break;
	case 8: Source = SourceAlpha = D3D11_BLEND_SRC_ALPHA; Dest = DestAlpha = D3D11_BLEND_ONE; break;
	case 9: Source = D3D11_BLEND_INV_DEST_COLOR; Dest = D3D11_BLEND_INV_SRC_COLOR; break;
	}
	Blend.SrcBlend = Source;
	Blend.DestBlend = Dest;
	Blend.SrcBlendAlpha = SourceAlpha;
	Blend.DestBlendAlpha = DestAlpha;
	Blend.BlendOp = Blend.BlendOpAlpha = Mode < 0 ? D3D11_BLEND_OP_MAX : D3D11_BLEND_OP_ADD;
	Blend.RenderTargetWriteMask = ColorWriteEnable == 1 || ColorWriteEnable == 2
		? D3D11_COLOR_WRITE_ENABLE_RED | D3D11_COLOR_WRITE_ENABLE_GREEN | D3D11_COLOR_WRITE_ENABLE_BLUE : 0;
	if (ColorWriteEnable == 1 || ColorWriteEnable == 3)
		Blend.RenderTargetWriteMask |= D3D11_COLOR_WRITE_ENABLE_ALPHA;
	Check(Device->CreateBlendState(&Info, State.Receive()), "CreateBlendState");
	return State.Get();
}

ID3D11DepthStencilState* FD3D11Context::GetDepthState(const FDepthKey& Key)
{
	ComPtr<ID3D11DepthStencilState>& State = DepthStates[Key];
	if (State)
		return State.Get();
	D3D11_DEPTH_STENCIL_DESC Info{};
	const bool Write = std::get<0>(Key);
	Info.DepthFunc = std::get<1>(Key);
	Info.DepthEnable = Write || Info.DepthFunc != D3D11_COMPARISON_ALWAYS;
	Info.DepthWriteMask = Write ? D3D11_DEPTH_WRITE_MASK_ALL : D3D11_DEPTH_WRITE_MASK_ZERO;
	Info.StencilEnable = std::get<2>(Key);
	Info.FrontFace.StencilFunc = std::get<3>(Key);
	Info.FrontFace.StencilFailOp = std::get<4>(Key);
	Info.FrontFace.StencilDepthFailOp = std::get<5>(Key);
	Info.FrontFace.StencilPassOp = std::get<6>(Key);
	Info.BackFace = Info.FrontFace;
	Info.StencilReadMask = UINT8(std::get<7>(Key));
	Info.StencilWriteMask = UINT8(std::get<8>(Key));
	Check(Device->CreateDepthStencilState(&Info, State.Receive()), "CreateDepthStencilState");
	return State.Get();
}

static std::tuple<bool, D3D11_COMPARISON_FUNC, bool, D3D11_COMPARISON_FUNC, D3D11_STENCIL_OP, D3D11_STENCIL_OP, D3D11_STENCIL_OP, uint32_t, uint32_t>
	DepthOnly(bool Write, D3D11_COMPARISON_FUNC Compare)
{
	return {Write, Compare, false, D3D11_COMPARISON_ALWAYS, D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_KEEP, 0xff, 0xff};
}

D3D11_RASTERIZER_DESC D3D11RasterState(int CullMode, int DepthBias)
{
	D3D11_RASTERIZER_DESC Raster{};
	Raster.FillMode = D3D11_FILL_SOLID;
	Raster.CullMode = CullMode == 0 ? D3D11_CULL_BACK : CullMode == 1 ? D3D11_CULL_FRONT : D3D11_CULL_NONE;
	Raster.FrontCounterClockwise = TRUE;
	Raster.DepthBias = -1280 * DepthBias;
	Raster.SlopeScaledDepthBias = -5.f * DepthBias / 65536.f;
	Raster.DepthClipEnable = TRUE;
	return Raster;
}

bool FD3D11Context::CreateSampler(const FD3D11SamplerState& Source, int MipCount, bool Cube, ComPtr<ID3D11SamplerState>& Sampler)
{
	D3D11_SAMPLER_DESC Info{};
	const bool Anisotropic = Anisotropy > 1 && !Source.Nearest && MipCount > 1;
	Info.Filter = Anisotropic ? D3D11_FILTER_ANISOTROPIC : Source.Nearest ? D3D11_FILTER_MIN_MAG_POINT_MIP_LINEAR : D3D11_FILTER_MIN_MAG_MIP_LINEAR;
	Info.AddressU = Cube ? D3D11_TEXTURE_ADDRESS_CLAMP : Source.AddressU;
	Info.AddressV = Cube ? D3D11_TEXTURE_ADDRESS_CLAMP : Source.AddressV;
	Info.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
	Info.MipLODBias = std::clamp(Source.LodBias, D3D11_MIP_LOD_BIAS_MIN, D3D11_MIP_LOD_BIAS_MAX);
	Info.MaxAnisotropy = Anisotropic ? std::min(Anisotropy, 16) : 1;
	Info.ComparisonFunc = D3D11_COMPARISON_NEVER;
	Info.MaxLOD = Source.MaxLod >= 0.f ? Source.MaxLod : D3D11_FLOAT32_MAX;
	return Check(Device->CreateSamplerState(&Info, Sampler.Receive()), "CreateSamplerState");
}

void FD3D11Context::SetDefaultTextureLodBias(float Bias)
{
	if (Bias != LightmapLodBias)
		LightmapSampler.Reset();
	LightmapLodBias = Bias;
}

// The amounts of samples that color and depth of a scene can have, as bits.
unsigned FD3D11Context::GetSampleCounts()
{
	unsigned Result = 0;
	for (UINT Count = 2; Count <= 8; Count *= 2)
	{
		UINT Color = 0, Depth = 0;
		if (SUCCEEDED(Device->CheckMultisampleQualityLevels(ColorFormat, Count, &Color)) && Color &&
			SUCCEEDED(Device->CheckMultisampleQualityLevels(DXGI_FORMAT_D24_UNORM_S8_UINT, Count, &Depth)) && Depth)
			Result |= Count;
	}
	return Result;
}

bool FD3D11Context::CreateTarget(FD3D11Framebuffer& Buffer, int Width, int Height, DXGI_FORMAT Format, int Samples)
{
	Buffer.Width = Width;
	Buffer.Height = Height;
	const CD3D11_TEXTURE2D_DESC Info(Format, Width, Height, 1, 1, D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE,
		D3D11_USAGE_DEFAULT, 0, Samples);
	return Check(Device->CreateTexture2D(&Info, nullptr, Buffer.Texture.Receive()), "CreateTexture2D target") &&
		Check(Device->CreateRenderTargetView(Buffer.Texture.Get(), nullptr, Buffer.Target.Receive()), "CreateRenderTargetView") &&
		Check(Device->CreateShaderResourceView(Buffer.Texture.Get(), nullptr, Buffer.View.Receive()), "CreateShaderResourceView target");
}

bool FD3D11Context::CreateDepth(FD3D11Framebuffer& Buffer, int Width, int Height, int Samples)
{
	Buffer.Width = Width;
	Buffer.Height = Height;
	const CD3D11_TEXTURE2D_DESC Info(DXGI_FORMAT_R24G8_TYPELESS, Width, Height, 1, 1, D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE,
		D3D11_USAGE_DEFAULT, 0, Samples);
	const CD3D11_DEPTH_STENCIL_VIEW_DESC Target(Samples > 1 ? D3D11_DSV_DIMENSION_TEXTURE2DMS : D3D11_DSV_DIMENSION_TEXTURE2D, DXGI_FORMAT_D24_UNORM_S8_UINT);
	const CD3D11_SHADER_RESOURCE_VIEW_DESC View(Samples > 1 ? D3D11_SRV_DIMENSION_TEXTURE2DMS : D3D11_SRV_DIMENSION_TEXTURE2D, DXGI_FORMAT_R24_UNORM_X8_TYPELESS, 0, 1);
	ComPtr<ID3D11Texture2D> Texture;
	return Check(Device->CreateTexture2D(&Info, nullptr, Texture.Receive()), "CreateTexture2D depth") &&
		Check(Device->CreateDepthStencilView(Texture.Get(), &Target, Buffer.DepthStencil.Receive()), "CreateDepthStencilView") &&
		Check(Device->CreateShaderResourceView(Texture.Get(), &View, Buffer.DepthView.Receive()), "CreateShaderResourceView depth");
}

bool FD3D11Context::CreateSwapChain()
{
	if (!WindowHandle)
		return true;
	if (SwapChain)
		return Check(SwapChain->ResizeBuffers(0, Main.Width, Main.Height, DXGI_FORMAT_UNKNOWN, SwapChainFlags), "ResizeBuffers");
	DXGI_SWAP_CHAIN_DESC1 Info{};
	Info.Width = Main.Width;
	Info.Height = Main.Height;
	Info.Format = ColorFormat;
	Info.SampleDesc.Count = 1;
	Info.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
	Info.BufferCount = 2;
	Info.Scaling = DXGI_SCALING_STRETCH;
	Info.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
	Info.Flags = Paced ? DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT : 0;
	HRESULT Result = Factory->CreateSwapChainForHwnd(Device.Get(), WindowHandle, &Info, nullptr, nullptr, SwapChain.Receive());
	if (FAILED(Result))
	{
		// Before Windows 10.
		Info.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
		Info.Flags = 0;
		Result = Factory->CreateSwapChainForHwnd(Device.Get(), WindowHandle, &Info, nullptr, nullptr, SwapChain.Receive());
	}
	if (!Check(Result, "CreateSwapChainForHwnd"))
		return false;
	SwapChainFlags = Info.Flags;
	// SDL has the window and its modes.
	Factory->MakeWindowAssociation(WindowHandle, DXGI_MWA_NO_WINDOW_CHANGES | DXGI_MWA_NO_ALT_ENTER);
	ComPtr<IDXGISwapChain2> SwapChain2;
	if (SwapChainFlags && SUCCEEDED(SwapChain->QueryInterface(IID_PPV_ARGS(SwapChain2.Receive()))) && SUCCEEDED(SwapChain2->SetMaximumFrameLatency(1)))
	{
		FrameLatency = SwapChain2->GetFrameLatencyWaitableObject();
		// For the first frame, the others wait after the one before.
		WaitForSingleObjectEx(FrameLatency, 1000, TRUE);
	}
	return true;
}

bool FD3D11Context::CreateFramebufferSet(int Width, int Height)
{
	for (FD3D11Framebuffer* Buffer : {&Main, &Scene, &Resolved, &Upscaled, &SceneDepth, &OcclusionDistance, &Occluded, &MotionVectors, &Reactive})
		*Buffer = FD3D11Framebuffer();
	Active = SceneSettings;
	if (Active.Upscaling == 2)
	{
		if (TemporalUpscaling)
			Active.AntiAliasing = AA_Off;
		else
			Active.Upscaling = 1;
	}
	if (!CreateTarget(Main, Width, Height, ColorFormat) || !CreateDepth(Main, Width, Height))
		return false;
	const int RenderWidth = std::max(1, int(std::lround(Width * Active.Scale)));
	const int RenderHeight = std::max(1, int(std::lround(Height * Active.Scale)));
	const bool Scaled = RenderWidth != Width || RenderHeight != Height;
	if (Active.AntiAliasing >= AA_MSAA2)
		Active.AntiAliasing = SupportedAntiAliasing(Active.AntiAliasing, GetSampleCounts());
	const int Samples = Active.AntiAliasing == AA_SSAA ? 2 : 1, Multisamples = MultisampleCount(Active.AntiAliasing);
	if (Active.AntiAliasing || Scaled || IsTemporal())
	{
		if (!CreateTarget(Scene, RenderWidth * Samples, RenderHeight * Samples, ColorFormat, Multisamples))
			return false;
		// At the size of the window the HUD can go on with the scene's depth. Otherwise the last pass brings it along.
		if (Scaled || Samples > 1 || Multisamples > 1)
		{
			if (!CreateDepth(Scene, RenderWidth * Samples, RenderHeight * Samples, Multisamples))
				return false;
		}
		else
		{
			Scene.DepthStencil = Main.DepthStencil;
			Scene.DepthView = Main.DepthView;
		}
	}
	return (!Active.AntiAliasing || !Scaled || CreateTarget(Resolved, RenderWidth, RenderHeight, ColorFormat)) &&
		(Active.Upscaling != 1 || !Scaled || CreateTarget(Upscaled, Width, Height, ColorFormat)) &&
		(!(Active.Occlusion || IsTemporal()) || CreateDepth(SceneDepth, RenderWidth, RenderHeight)) &&
		(!Active.Occlusion || (CreateTarget(OcclusionDistance, RenderWidth, RenderHeight, DXGI_FORMAT_R16G16_FLOAT) &&
			CreateTarget(Occluded, RenderWidth, RenderHeight, DXGI_FORMAT_R8_UNORM))) &&
		(!IsTemporal() || CreateTemporal());
}

bool FD3D11Context::CreateTemporal()
{
	if (!CreateTarget(MotionVectors, SceneDepth.Width, SceneDepth.Height, DXGI_FORMAT_R16G16_FLOAT) ||
		!CreateTarget(Reactive, SceneDepth.Width, SceneDepth.Height, DXGI_FORMAT_R8_UNORM))
		return false;
	Motion = std::make_unique<FD3D11Motion>();
	if (!Upscaler)
		Upscaler = std::make_unique<FD3D11Upscaler>();
	LastFrameTime = std::chrono::steady_clock::now();
	if (!Motion->Initialize(Device.Get()))
		return Fail(Motion->GetError());
	return Upscaler->Initialize(Device.Get(), Commands.Get(), {SceneDepth.Width, SceneDepth.Height, Main.Width, Main.Height}) || Fail(Upscaler->GetError());
}

bool FD3D11Context::CreateFramebuffers(int Width, int Height)
{
	if (Width <= 0 || Height <= 0)
		return Fail("Invalid framebuffer dimensions");
	Commands->OMSetRenderTargets(0, nullptr, nullptr);
	Commands->ClearState();
	bool Complete = CreateFramebufferSet(Width, Height);
	if (!Complete && IsTemporal())
	{
		TemporalError = Error;
		TemporalUpscaling = false;
		Complete = CreateFramebufferSet(Width, Height);
	}
	if (!IsTemporal())
	{
		Motion.reset();
		if (Upscaler)
			Upscaler->Shutdown();
	}
	return Complete && CreateSwapChain();
}

bool FD3D11Context::Resize(int Width, int Height)
{
	if (!Device)
		return Fail("Direct3D 11 is not initialized");
	if (Width == Main.Width && Height == Main.Height)
		return true;
	return CreateFramebuffers(Width, Height);
}

void FD3D11Context::CloseSurface(FD3D11Surface& Surface)
{
	if (Surface.FrameLatency)
		CloseHandle(Surface.FrameLatency);
	Surface = FD3D11Surface();
}

bool FD3D11Context::SelectWindow(HWND Window, int Width, int Height)
{
	if (!Device)
		return Fail("Direct3D 11 is not initialized");
	if (Window != WindowHandle)
	{
		const bool WasPaced = Paced;
		FD3D11Surface& Current = *this;
		OtherSurfaces[WindowHandle] = std::move(Current);
		Current = std::move(OtherSurfaces[Window]);
		OtherSurfaces.erase(Window);
		WindowHandle = Window;
		Paced = WasPaced;
		// Nobody tells when a window is gone.
		for (auto Entry = OtherSurfaces.begin(); Entry != OtherSurfaces.end();)
		{
			if (!Entry->first || IsWindow(Entry->first))
			{
				++Entry;
				continue;
			}
			CloseSurface(Entry->second);
			Entry = OtherSurfaces.erase(Entry);
		}
	}
	return Resize(std::max(Width, 1), std::max(Height, 1));
}

bool FD3D11Context::SetSceneSettings(const FD3D11SceneSettings& Settings)
{
	if (Settings == SceneSettings)
		return true;
	const FD3D11SceneSettings Previous = SceneSettings;
	SceneSettings = Settings;
	// The others are made anew when it is their turn.
	for (auto& Entry : OtherSurfaces)
		Entry.second.Main = FD3D11Framebuffer();
	const int Width = Main.Width, Height = Main.Height;
	if (!Device || !Main.Target || CreateFramebuffers(Width, Height))
		return true;
	const std::string Reason = Error;
	SceneSettings = Previous;
	CreateFramebuffers(Width, Height);
	Error = Reason;
	return false;
}

void FD3D11Context::GetJitter(float Jitter[2]) const
{
	Jitter[0] = Jitter[1] = 0.f;
	if (!IsTemporal())
		return;
	FD3D11Upscaler::GetJitter(uint32_t(FrameCount), Scene.Width, Main.Width, Jitter);
	Jitter[0] *= float(Main.Width) / Scene.Width;
	Jitter[1] *= float(Main.Height) / Scene.Height;
}

bool FD3D11Context::UploadTexture(FD3D11Texture& Texture)
{
	const bool Compressed = Texture.Format != ColorFormat;
	if (Texture.Texture)
	{
		if (!Texture.RenderTarget)
			Commands->UpdateSubresource(Texture.Texture.Get(), 0, nullptr, Texture.Pixels.data(), Texture.Width * 4, 0);
		Texture.Pixels.clear();
		return true;
	}
	D3D11_TEXTURE2D_DESC Info{};
	Info.Width = Texture.Width;
	Info.Height = Texture.Height;
	Info.MipLevels = Texture.MipCount;
	Info.ArraySize = Texture.Cube ? 6 : 1;
	Info.Format = Texture.Format;
	Info.SampleDesc.Count = 1;
	Info.BindFlags = D3D11_BIND_SHADER_RESOURCE | (Texture.RenderTarget ? D3D11_BIND_RENDER_TARGET : 0);
	Info.MiscFlags = Texture.Cube ? D3D11_RESOURCE_MISC_TEXTURECUBE : 0;
	// Compressed ones have to be whole blocks, except for the smaller levels.
	const bool Decode = Compressed && (Texture.Width % 4 || Texture.Height % 4);
	if (Decode)
		Info.Format = ColorFormat;
	std::vector<std::vector<uint8_t>> Decoded;
	std::vector<D3D11_SUBRESOURCE_DATA> Data;
	// The first levels of all faces come first, then the remaining levels face by face.
	const uint8_t* First = Texture.Pixels.data();
	const uint8_t* Rest = Texture.AdditionalMips.data();
	for (UINT Face = 0; Face < Info.ArraySize && !Texture.RenderTarget; ++Face)
		for (UINT Level = 0; Level < Info.MipLevels; ++Level)
		{
			const int Width = std::max(1, Texture.Width >> Level), Height = std::max(1, Texture.Height >> Level);
			const UINT Row = Compressed ? (Width + 3) / 4 * (Texture.Format == DXGI_FORMAT_BC1_UNORM ? 8 : 16) : Width * 4;
			const size_t Bytes = size_t(Row) * (Compressed ? (Height + 3) / 4 : Height);
			const uint8_t*& Source = Level ? Rest : First;
			if (Decode)
			{
				const ETextureEncoding Encoding = Texture.Format == DXGI_FORMAT_BC1_UNORM ? ETextureEncoding::BC1Alpha :
					Texture.Format == DXGI_FORMAT_BC2_UNORM ? ETextureEncoding::BC2 : ETextureEncoding::BC3;
				Decoded.push_back(DecodeTexture(std::vector<uint8_t>(Source, Source + Bytes), Width, Height, Encoding));
				Data.push_back({Decoded.back().data(), UINT(Width) * 4, 0});
			}
			else
				Data.push_back({Source, Row, 0});
			Source += Bytes;
		}
	if (!Check(Device->CreateTexture2D(&Info, Data.empty() ? nullptr : Data.data(), Texture.Texture.Receive()), "CreateTexture2D") ||
		!Check(Device->CreateShaderResourceView(Texture.Texture.Get(), nullptr, Texture.View.Receive()), "CreateShaderResourceView") ||
		!CreateSampler(Texture.SamplerState, Texture.MipCount, Texture.Cube, Texture.Sampler))
		return false;
	Texture.Pixels.clear();
	Texture.AdditionalMips.clear();
	if (!Texture.RenderTarget)
		return true;
	FD3D11Framebuffer Depth;
	if (!CreateDepth(Depth, Texture.Width, Texture.Height))
		return false;
	Texture.DepthStencil = Depth.DepthStencil;
	return Check(Device->CreateRenderTargetView(Texture.Texture.Get(), nullptr, Texture.Target.Receive()), "CreateRenderTargetView texture");
}

bool FD3D11Context::UploadTextures()
{
	bool Result = true;
	for (FD3D11Texture* Texture : PendingTextures)
		Result = UploadTexture(*Texture) && Result;
	PendingTextures.clear();
	return Result;
}

void FD3D11Context::ReleaseTexture(const FD3D11Texture* Texture)
{
	const auto Existing = std::find_if(Textures.begin(), Textures.end(),
		[Texture](const std::unique_ptr<FD3D11Texture>& Candidate) { return Candidate.get() == Texture; });
	if (!Texture || Existing == Textures.end())
		return;
	// The frame under construction may already reference it; keep the pending upload.
	Released[0].push_back(std::move(*Existing));
	Textures.erase(Existing);
}

void FD3D11Context::DestroyReleasedTextures()
{
	for (const auto& Texture : Released[1])
		PendingTextures.erase(std::remove(PendingTextures.begin(), PendingTextures.end(), Texture.get()), PendingTextures.end());
	// A new texture may get the address of one of these, so the cache must not take it for the old one.
	if (!Released[1].empty())
		ResetStateCache();
	Released[1] = std::move(Released[0]);
	Released[0].clear();
}

void FD3D11Context::ResetStateCache()
{
	State = FState();
}

void FD3D11Context::SetConstants(const void* Data, size_t Size)
{
	D3D11_MAPPED_SUBRESOURCE Mapped{};
	if (FAILED(Commands->Map(Constants.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &Mapped)))
		return;
	memcpy(Mapped.pData, Data, Size);
	Commands->Unmap(Constants.Get(), 0);
}

bool FD3D11Context::UploadBuffer(ComPtr<ID3D11Buffer>& Buffer, size_t& Capacity, const void* Data, size_t Size, UINT Binding)
{
	if (!Size)
		return true;
	if (Capacity < Size)
	{
		Capacity = 0;
		const CD3D11_BUFFER_DESC Info(UINT(Size + Size / 2), Binding, D3D11_USAGE_DYNAMIC, D3D11_CPU_ACCESS_WRITE);
		if (!Check(Device->CreateBuffer(&Info, nullptr, Buffer.Receive()), "CreateBuffer geometry"))
			return false;
		Capacity = Info.ByteWidth;
	}
	D3D11_MAPPED_SUBRESOURCE Mapped{};
	if (!Check(Commands->Map(Buffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &Mapped), "Map geometry"))
		return false;
	memcpy(Mapped.pData, Data, Size);
	Commands->Unmap(Buffer.Get(), 0);
	return true;
}

bool FD3D11Context::UploadGeometry(FGeometry& Geometry, const FD3D11Frame& Frame)
{
	return UploadBuffer(Geometry.Vertices, Geometry.VertexBytes, Frame.Vertices.data(), Frame.Vertices.size() * sizeof(FD3D11Vertex), D3D11_BIND_VERTEX_BUFFER) &&
		UploadBuffer(Geometry.Indices, Geometry.IndexBytes, Frame.Indices.data(), Frame.Indices.size() * sizeof(uint32_t), D3D11_BIND_INDEX_BUFFER);
}

void FD3D11Context::BindGeometry(const FGeometry& Geometry)
{
	ID3D11Buffer* const Vertices = Geometry.Vertices.Get();
	const UINT Stride = sizeof(FD3D11Vertex), Offset = 0;
	Commands->IASetVertexBuffers(0, 1, &Vertices, &Stride, &Offset);
	Commands->IASetIndexBuffer(Geometry.Indices.Get(), DXGI_FORMAT_R32_UINT, 0);
	Commands->IASetInputLayout(InputLayout.Get());
	Commands->VSSetShader(PrimitiveVertexShader.Get(), nullptr, 0);
	ID3D11Buffer* const Buffer = Constants.Get();
	Commands->PSSetConstantBuffers(0, 1, &Buffer);
	ResetStateCache();
}

void FD3D11Context::SetTarget(ID3D11RenderTargetView* Target, ID3D11DepthStencilView* DepthStencil, ID3D11Texture2D* Texture)
{
	ActiveTarget = Target;
	ActiveDepth = DepthStencil;
	ActiveTexture = Texture;
	Commands->OMSetRenderTargets(1, &Target, DepthStencil);
}

void FD3D11Context::BeginPass(ID3D11RenderTargetView* Target, ID3D11DepthStencilView* DepthStencil, ID3D11Texture2D* Texture, const float* ClearColor)
{
	SetTarget(Target, DepthStencil, Texture);
	if (Target)
		Commands->ClearRenderTargetView(Target, ClearColor);
	Commands->ClearDepthStencilView(DepthStencil, D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.f, 0);
}

// Distortion samples what is drawn so far.
bool FD3D11Context::CaptureScene(int ShaderType)
{
	if (!ActiveTexture)
		return Fail("No scene to distort");
	D3D11_TEXTURE2D_DESC Info{};
	ActiveTexture->GetDesc(&Info);
	if (!Snapshot || SnapshotWidth != int(Info.Width) || SnapshotHeight != int(Info.Height))
	{
		const CD3D11_TEXTURE2D_DESC Copy(ColorFormat, Info.Width, Info.Height, 1, SceneSampleMip(Info.Width, Info.Height) + 1,
			D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET, D3D11_USAGE_DEFAULT, 0, 1, 0, D3D11_RESOURCE_MISC_GENERATE_MIPS);
		SampleTexture.Reset();
		SamplesRecorded = false;
		if (!Check(Device->CreateTexture2D(&Copy, nullptr, Snapshot.Receive()), "CreateTexture2D snapshot") ||
			!Check(Device->CreateShaderResourceView(Snapshot.Get(), nullptr, SnapshotView.Receive()), "CreateShaderResourceView snapshot"))
			return false;
		SnapshotWidth = Info.Width;
		SnapshotHeight = Info.Height;
		ResetStateCache();
	}
	if (Info.SampleDesc.Count > 1)
		Commands->ResolveSubresource(Snapshot.Get(), 0, ActiveTexture, 0, ColorFormat);
	else
		Commands->CopySubresourceRegion(Snapshot.Get(), 0, 0, 0, 0, ActiveTexture, 0, nullptr);
	if (NeedsSceneMips(ShaderType))
		Commands->GenerateMips(SnapshotView.Get());
	return ShaderType != FIRST_SCREEN_EFFECT + SE_Levels || SamplesRecorded || RecordSceneSamples();
}

// Copies the smallest level of the snapshot to where a later frame can read it.
bool FD3D11Context::RecordSceneSamples()
{
	const int Level = SceneSampleMip(SnapshotWidth, SnapshotHeight);
	if (!SampleTexture)
	{
		const CD3D11_TEXTURE2D_DESC Info(ColorFormat, std::max(SnapshotWidth >> Level, 1), std::max(SnapshotHeight >> Level, 1), 1, 1, 0,
			D3D11_USAGE_STAGING, D3D11_CPU_ACCESS_READ);
		if (!Check(Device->CreateTexture2D(&Info, nullptr, SampleTexture.Receive()), "CreateTexture2D scene samples"))
			return false;
	}
	Commands->CopySubresourceRegion(SampleTexture.Get(), 0, 0, 0, 0, Snapshot.Get(), Level, nullptr);
	SamplesRecorded = true;
	return true;
}

// Takes them once they are there, without waiting.
void FD3D11Context::ReadSceneSamples()
{
	D3D11_MAPPED_SUBRESOURCE Mapped{};
	if (!SamplesRecorded || Commands->Map(SampleTexture.Get(), 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &Mapped) != S_OK)
		return;
	D3D11_TEXTURE2D_DESC Info{};
	SampleTexture->GetDesc(&Info);
	SceneSamples.resize(size_t(Info.Width) * Info.Height * 4);
	for (UINT Row = 0; Row < Info.Height; ++Row)
		memcpy(SceneSamples.data() + size_t(Row) * Info.Width * 4, static_cast<const uint8_t*>(Mapped.pData) + size_t(Row) * Mapped.RowPitch, size_t(Info.Width) * 4);
	Commands->Unmap(SampleTexture.Get(), 0);
	if (ColorFormat == DXGI_FORMAT_B8G8R8A8_UNORM)
		for (size_t Index = 0; Index < SceneSamples.size(); Index += 4)
			std::swap(SceneSamples[Index], SceneSamples[Index + 2]);
	SamplesRecorded = false;
}

// The levels are for the scene with the weapon in the hands, which is drawn between parts of the HUD.
static std::vector<FD3D11DrawCall> SceneFirst(const std::vector<FD3D11DrawCall>& Calls)
{
	std::vector<FD3D11DrawCall> Result = Calls;
	const auto Last = std::find_if(Result.rbegin(), Result.rend(), [](const FD3D11DrawCall& Call)
		{ return Call.ShaderType == FIRST_SCREEN_EFFECT + SE_Levels; });
	std::stable_partition(Result.begin(), Last.base(), [](const FD3D11DrawCall& Call) { return Call.Layer == 0; });
	return Result;
}

void FD3D11Context::SetDrawState(const FD3D11DrawCall& Call, bool Reactive)
{
	ID3D11BlendState* const Blend = Reactive ? GetBlendState(-1, 1) : GetBlendState(Call.BlendMode, Call.ColorWriteEnable);
	// What lies on a surface moves with it and needs no mask.
	const D3D11_COMPARISON_FUNC Compare = !Call.DepthTest ? D3D11_COMPARISON_ALWAYS : Reactive ? D3D11_COMPARISON_LESS : D3D11_COMPARISON_LESS_EQUAL;
	ID3D11DepthStencilState* const DepthStencil = GetDepthState(Call.StencilTest && !Reactive
		? FDepthKey(Call.DepthWrite != 0, Compare, true, Call.StencilCompare, Call.StencilFail, Call.StencilDepthFail, Call.StencilPass, Call.StencilCompareMask, Call.StencilWriteMask)
		: DepthOnly(Call.DepthWrite != 0, Compare));
	ComPtr<ID3D11RasterizerState>& Raster = RasterStates[{Call.CullMode, Call.DepthBias}];
	if (!Raster)
	{
		const D3D11_RASTERIZER_DESC Info = D3D11RasterState(Call.CullMode, Call.DepthBias);
		Check(Device->CreateRasterizerState(&Info, Raster.Receive()), "CreateRasterizerState");
	}
	if (!State.Valid || State.Blend != Blend)
		Commands->OMSetBlendState(Blend, nullptr, 0xffffffff);
	if (!State.Valid || State.DepthStencil != DepthStencil || State.StencilReference != Call.StencilReference)
		Commands->OMSetDepthStencilState(DepthStencil, Call.StencilReference);
	if (!State.Valid || State.Raster != Raster.Get())
		Commands->RSSetState(Raster.Get());
	State.Blend = Blend;
	State.DepthStencil = DepthStencil;
	State.StencilReference = Call.StencilReference;
	State.Raster = Raster.Get();
}

void FD3D11Context::BindTextures(const FD3D11DrawCall& Call)
{
	const FD3D11Texture* const Sources[NUM_TEXTURES] = {Call.Texture, Call.Texture2, Call.MaskTexture, Call.LightmapTexture, Call.SpecularTexture,
		Call.SelfIlluminationTexture, Call.SpecularMaskTexture, Call.OpacityTexture, Call.ReflectionCubeTexture, Call.CombinerTexture};
	const bool Terrain = Call.ShaderType == 1 || Call.ShaderType == 2 || Call.ShaderType == 100 || Call.ShaderType == 101;
	for (UINT Index = 0; Index < NUM_TEXTURES; ++Index)
	{
		const bool Cube = Index == 8;
		const FD3D11Texture* Source = Sources[Index];
		if (Source && (!Source->View || Source->Cube != Cube))
			Source = nullptr;
		const bool Lightmap = Index == 3 && Source && !Terrain;
		if (!Source)
			Source = Cube ? WhiteCube : WhiteTexture;
		ID3D11ShaderResourceView* View = Source->View.Get();
		ID3D11SamplerState* Sampler = Source->Sampler.Get();
		if (Index == 1 && ReadsScene(Call.ShaderType))
		{
			View = SnapshotView.Get();
			Sampler = (IsScreenEffect(Call.ShaderType) ? LinearClamp : NearestClamp).Get();
		}
		else if (Lightmap)
		{
			if (!LightmapSampler)
			{
				FD3D11SamplerState Info;
				Info.AddressU = Info.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
				Info.LodBias = LightmapLodBias;
				CreateSampler(Info, 1, false, LightmapSampler);
			}
			Sampler = LightmapSampler.Get();
		}
		if (State.Textures[Index] != View)
			Commands->PSSetShaderResources(Index, 1, &View);
		if (State.Samplers[Index] != Sampler)
			Commands->PSSetSamplers(Index, 1, &Sampler);
		State.Textures[Index] = View;
		State.Samplers[Index] = Sampler;
	}
}

void FD3D11Context::SetMaterial(const FD3D11DrawCall& Call, bool Lit, int ReactiveMode, int Width, int Height, float ScaleX)
{
	const bool Fog = Call.FogEnabled && !ReadsScene(Call.ShaderType);
	FD3D11Material Material = {{Call.Tint[0], Call.Tint[1], Call.Tint[2], Call.Tint[3],
		Call.AlphaTest ? Call.AlphaRef : -1.f, Call.Texture ? 1.f : 0.f, float(Call.CombineOperation), Call.ModulateScale,
		float(Call.AlphaOperation), 0.f, Call.MaskTexture ? 1.f : 0.f, Call.InvertMask ? 1.f : 0.f,
		Call.LightmapTexture ? 1.f : 0.f, Call.LightmapScale, Call.LightingOnly ? 1.f : 0.f, float(Call.ShaderType),
		Call.ShaderColor[0], Call.ShaderColor[1], Call.ShaderColor[2], Call.ShaderColor[3],
		float(Call.MaterialFlags), Call.Specularity, float(Call.ProjectionCount), float(Call.ProjectorMode),
		Call.OpacityShifted ? 3.f : Call.OpacityTexture ? 1.f : Call.OpacityScale != 1.f ? 2.f : 0.f, Call.OpacityScale, float(Call.DetailEnabled), Fog ? Call.FogStart : 0.f,
		Fog ? Call.FogEnd : Call.DistortionAmount * Height / DISTORTION_HEIGHT, 1.f / Width, 1.f / Height, float(Call.TerrainLayerCount)}, Call.FogColor};
	if (Call.MaterialFlags & DMF_Combiner)
		std::copy(Call.CombinerSteps, Call.CombinerSteps + MAX_COMBINER_STEPS, &Material.Values[16]);
	Material.OcclusionStep = Lit && OcclusionRendered && Call.Occluded ? (Active.AntiAliasing == AA_SSAA ? 2 : 1) : 0;
	Material.Reactive = ReactiveMode;
	static_assert(sizeof(Material) == sizeof(State.Constants), "The cache holds one material");
	if (State.ConstantsValid && !memcmp(State.Constants, &Material, sizeof(Material)))
		return;
	memcpy(State.Constants, &Material, sizeof(Material));
	State.ConstantsValid = true;
	SetConstants(&Material, sizeof(Material));
}

// A part of the target needs a triangle, the clear of Direct3D 11 takes all of it.
void FD3D11Context::ClearDepth(const FD3D11DrawCall& Call, const D3D11_VIEWPORT& Viewport, int Width, int Height)
{
	if (!ActiveDepth)
		return;
	if (Viewport.TopLeftX <= 0.f && Viewport.TopLeftY <= 0.f && Viewport.TopLeftX + Viewport.Width >= Width && Viewport.TopLeftY + Viewport.Height >= Height)
	{
		Commands->ClearDepthStencilView(ActiveDepth, (Call.ClearDepth ? D3D11_CLEAR_DEPTH : 0) | (Call.ClearStencil ? D3D11_CLEAR_STENCIL : 0),
			Call.ClearDepthValue, UINT8(Call.ClearStencilValue));
		return;
	}
	D3D11_VIEWPORT Flat = Viewport;
	Flat.MinDepth = Flat.MaxDepth = Call.ClearDepthValue;
	Commands->RSSetViewports(1, &Flat);
	SetScissor(0, 0, Width, Height);
	Commands->RSSetState(PostRaster.Get());
	// The triangle has no colors, but without this it would leave some.
	Commands->OMSetBlendState(GetBlendState(0, 0), nullptr, 0xffffffff);
	Commands->OMSetDepthStencilState(GetDepthState(FDepthKey(Call.ClearDepth != 0, D3D11_COMPARISON_ALWAYS, Call.ClearStencil != 0, D3D11_COMPARISON_ALWAYS,
		D3D11_STENCIL_OP_REPLACE, D3D11_STENCIL_OP_REPLACE, D3D11_STENCIL_OP_REPLACE, 0xff, 0xff)), Call.ClearStencilValue);
	Commands->IASetInputLayout(nullptr);
	Commands->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	Commands->VSSetShader(PostVertexShader.Get(), nullptr, 0);
	Commands->PSSetShader(nullptr, nullptr, 0);
	Commands->Draw(3, 0);
	Commands->IASetInputLayout(InputLayout.Get());
	Commands->VSSetShader(PrimitiveVertexShader.Get(), nullptr, 0);
	State.Valid = false;
	State.Topology = -1;
	State.Viewport = D3D11_VIEWPORT();
}

// How the picture gets from the draw call something that has no depth and motion of its own: 1 by its alpha, 2 by its
// brightness, 3 by how far it is from the gray that changes nothing, 4 by both alpha and brightness. 0 for the others.
int FD3D11Context::GetReactive(const FD3D11Frame& Frame, const FD3D11DrawCall& Call) const
{
	if (Call.DepthWrite || Call.DepthBias || Call.ClearDepth || Call.ClearStencil || ReadsScene(Call.ShaderType) || Call.View < 0 ||
		(Call.ColorWriteEnable != 1 && Call.ColorWriteEnable != 2))
		return 0;
	const FD3D11View& View = Frame.Views[Call.View];
	if (std::none_of(MainViews.begin(), MainViews.end(), [&View](const FD3D11View& Other)
		{ return !memcmp(View.Projection, Other.Projection, sizeof(View.Projection)) && !memcmp(View.WorldToCamera, Other.WorldToCamera, sizeof(View.WorldToCamera)); }))
		return 0;
	switch (Call.BlendMode)
	{
	case 1: return 3;
	case 2:
	case 3: return 1;
	case 4:
	case 5:
	case 6:
	case 9: return 2;
	case 8: return 4;
	}
	return 0;
}

bool FD3D11Context::DrawFrame(const FD3D11Frame& Frame, EPass Pass, int Width, int Height, float ScaleX, float ScaleY)
{
	if (Frame.Vertices.empty())
		return true;
	if ((Pass == PASS_All || Pass == PASS_Scene) && OcclusionRendered)
	{
		ID3D11ShaderResourceView* const View = Occluded.View.Get();
		Commands->PSSetShaderResources(NUM_TEXTURES, 1, &View);
	}
	// One query for each row of draw calls that show the same object.
	std::vector<std::pair<int, ComPtr<ID3D11Query>>> HitQueries;
	const auto SetHit = [&](int Hit)
	{
		const int Current = HitQueries.empty() ? -1 : HitQueries.back().first;
		if (Hit == Current)
			return;
		if (Current >= 0)
			Commands->End(HitQueries.back().second.Get());
		HitQueries.emplace_back(-1, ComPtr<ID3D11Query>());
		const CD3D11_QUERY_DESC Info(D3D11_QUERY_OCCLUSION);
		if (Hit < 0 || FAILED(Device->CreateQuery(&Info, HitQueries.back().second.Receive())))
			return;
		HitQueries.back().first = Hit;
		Commands->Begin(HitQueries.back().second.Get());
	};
	int ActiveQuery = -1;
	const auto StartQuery = [&](int Query)
	{
		if (Query >= NUM_QUERIES)
			return;
		const CD3D11_QUERY_DESC Info(D3D11_QUERY_OCCLUSION);
		if (!Queries[Query].Query && FAILED(Device->CreateQuery(&Info, Queries[Query].Query.Receive())))
			return;
		ActiveQuery = Query;
		Commands->Begin(Queries[Query].Query.Get());
		Queries[Query].State = QUERY_Issued;
	};
	const auto EndQuery = [&]
	{
		Commands->End(Queries[ActiveQuery].Query.Get());
		ActiveQuery = -1;
	};
	bool Result = true;
	const bool Everything = Pass == PASS_All || Pass == PASS_Hits;
	const std::vector<FD3D11DrawCall> Sorted = Everything ? SceneFirst(Frame.DrawCalls) : std::vector<FD3D11DrawCall>();
	for (const FD3D11DrawCall& Call : Everything ? Sorted : Frame.DrawCalls)
	{
		if (!Everything && (Call.Layer == 0) != (Pass != PASS_Overlay))
			continue;
		int ReactiveMode = 0;
		if (Pass == PASS_Depth)
		{
			// Everything that changes depth, and the stencil marks other draw calls of the scene are cut with.
			const bool Marks = Call.StencilTest && (Call.StencilPass != D3D11_STENCIL_OP_KEEP || Call.StencilDepthFail != D3D11_STENCIL_OP_KEEP || Call.StencilFail != D3D11_STENCIL_OP_KEEP);
			if (!Call.DepthWrite && !Marks)
				continue;
		}
		else if (Pass == PASS_Reactive)
		{
			ReactiveMode = GetReactive(Frame, Call);
			if (!ReactiveMode)
				continue;
		}
		else if (Pass == PASS_Hits)
			SetHit(Call.ColorWriteEnable ? Call.Hit : -1);
		else
		{
			if (ReadsScene(Call.ShaderType) && !CaptureScene(Call.ShaderType))
			{
				Result = false;
				break;
			}
			if (ActiveQuery < 0 && (Call.OcclusionQueryStart >= 0 || Call.OcclusionQuery >= 0))
				StartQuery(Call.OcclusionQueryStart >= 0 ? Call.OcclusionQueryStart : Call.OcclusionQuery);
		}
		D3D11_VIEWPORT Viewport = {0.f, 0.f, float(Width), float(Height), 0.f, 1.f};
		if (Call.Viewport[2] > 0.f && Call.Viewport[3] > 0.f)
			Viewport = {Call.Viewport[0] * ScaleX, Call.Viewport[1] * ScaleY, Call.Viewport[2] * ScaleX, Call.Viewport[3] * ScaleY, 0.f, 1.f};
		if (Pass == PASS_Hits)
		{
			if (Call.Viewport[2] <= 0.f || Call.Viewport[3] <= 0.f)
				Viewport = {0.f, 0.f, float(Main.Width), float(Main.Height), 0.f, 1.f};
			Viewport.TopLeftX -= HitOrigin[0];
			Viewport.TopLeftY -= HitOrigin[1];
		}
		if (Call.ClearDepth || Call.ClearStencil)
			ClearDepth(Call, Viewport, Width, Height);
		else
		{
			SetDrawState(Call, ReactiveMode != 0);
			// Without an alpha test the depth pass needs no color.
			ID3D11PixelShader* Shader = nullptr;
			if (Pass != PASS_Depth || Call.AlphaTest)
			{
				Shader = GetPrimitiveShader(!Call.Texture || Call.Texture->SamplerState.Nearest ? 0 : Call.Movie ? 2 : Call.Layer == 0 ? (ReadsScene(Call.ShaderType) ? 0 : WorldFilter) : OverlayFilter);
				if (!Shader)
				{
					Result = false;
					break;
				}
				BindTextures(Call);
				SetMaterial(Call, Pass == PASS_All || Pass == PASS_Scene, ReactiveMode, Width, Height, ScaleX);
			}
			if (!State.Valid || State.PixelShader != Shader)
				Commands->PSSetShader(Shader, nullptr, 0);
			State.PixelShader = Shader;
			State.Valid = true;
			if (memcmp(&State.Viewport, &Viewport, sizeof(Viewport)))
				Commands->RSSetViewports(1, &Viewport);
			State.Viewport = Viewport;
			if (State.Topology != Call.Topology)
				Commands->IASetPrimitiveTopology(Call.Topology ? D3D11_PRIMITIVE_TOPOLOGY_LINELIST : D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
			State.Topology = Call.Topology;
			if (Call.IndexCount)
				Commands->DrawIndexed(Call.IndexCount, Call.FirstIndex, Call.FirstVertex);
			else if (Call.VertexCount)
				Commands->Draw(Call.VertexCount, Call.FirstVertex);
		}
		if (ActiveQuery >= 0 && Call.OcclusionQuery == ActiveQuery)
			EndQuery();
	}
	if (ActiveQuery >= 0)
		EndQuery();
	if (Pass != PASS_Hits)
		return Result;
	SetHit(-1);
	Commands->Flush();
	for (const auto& [Hit, Query] : HitQueries)
	{
		UINT64 Pixels = 0;
		HRESULT Ready = Query ? S_FALSE : E_FAIL;
		while (Ready == S_FALSE)
			Ready = Commands->GetData(Query.Get(), &Pixels, sizeof(Pixels), 0);
		if (Ready == S_OK && Pixels && Hit >= 0)
		{
			if (size_t(Hit) >= VisibleHits->size())
				VisibleHits->resize(Hit + 1);
			(*VisibleHits)[Hit] = 1;
		}
	}
	return Result;
}

bool FD3D11Context::FindVisibleHits(const FD3D11Frame& Frame, int X, int Y, int Width, int Height, std::vector<uint8_t>& Visible)
{
	Visible.clear();
	if (!Device || Width <= 0 || Height <= 0)
		return Fail("Nothing to look for hits in");
	if (Hits.Width != Width || Hits.Height != Height)
	{
		Hits = FD3D11Framebuffer();
		if (!CreateTarget(Hits, Width, Height, ColorFormat) || !CreateDepth(Hits, Width, Height))
		{
			Hits = FD3D11Framebuffer();
			return false;
		}
	}
	if (!UploadTextures() || !UploadGeometry(TargetGeometry, Frame))
		return false;
	BindGeometry(TargetGeometry);
	BeginPass(Hits.Target.Get(), Hits.DepthStencil.Get(), Hits.Texture.Get(), Frame.ClearColor);
	OcclusionRendered = false;
	HitOrigin[0] = X;
	HitOrigin[1] = Y;
	VisibleHits = &Visible;
	const bool Result = DrawFrame(Frame, PASS_Hits, Width, Height);
	VisibleHits = nullptr;
	return Result;
}

bool FD3D11Context::RenderToTexture(const FD3D11Texture* Target, const FD3D11Frame& Frame)
{
	if (!Device || !Target || !Target->RenderTarget)
		return Fail("Invalid offscreen render target");
	if (!UploadTextures() || !UploadGeometry(TargetGeometry, Frame))
		return false;
	BindGeometry(TargetGeometry);
	// It may still be bound from the last frame.
	ID3D11ShaderResourceView* const Nothing[NUM_TEXTURES + 1] = {};
	Commands->PSSetShaderResources(0, NUM_TEXTURES + 1, Nothing);
	BeginPass(Target->Target.Get(), Target->DepthStencil.Get(), Target->Texture.Get(), Frame.ClearColor);
	OcclusionRendered = false;
	return DrawFrame(Frame, PASS_All, Target->Width, Target->Height);
}

void FD3D11Context::SetScissor(int Left, int Top, int Right, int Bottom)
{
	const D3D11_RECT Area = {Left, Top, Right, Bottom};
	Commands->RSSetScissorRects(1, &Area);
}

void FD3D11Context::BeginPost(ID3D11RenderTargetView* Target, ID3D11DepthStencilView* DepthStencil, int Width, int Height)
{
	// The target of one pass is the source of the next.
	ID3D11ShaderResourceView* const Nothing[NUM_TEXTURES + 1] = {};
	Commands->PSSetShaderResources(0, NUM_TEXTURES + 1, Nothing);
	Commands->OMSetRenderTargets(1, &Target, DepthStencil);
	const D3D11_VIEWPORT Viewport = {0.f, 0.f, float(Width), float(Height), 0.f, 1.f};
	Commands->RSSetViewports(1, &Viewport);
	SetScissor(0, 0, Width, Height);
	Commands->RSSetState(PostRaster.Get());
	Commands->OMSetBlendState(nullptr, nullptr, 0xffffffff);
	Commands->OMSetDepthStencilState(GetDepthState(DepthOnly(DepthStencil != nullptr, D3D11_COMPARISON_ALWAYS)), 0);
	Commands->IASetInputLayout(nullptr);
	Commands->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	Commands->VSSetShader(PostVertexShader.Get(), nullptr, 0);
	ID3D11SamplerState* const Samplers[] = {LinearClamp.Get(), NearestClamp.Get()};
	Commands->PSSetSamplers(0, 2, Samplers);
}

void FD3D11Context::EndPost()
{
	ID3D11ShaderResourceView* const Nothing[4] = {};
	Commands->PSSetShaderResources(0, 4, Nothing);
	Commands->IASetInputLayout(InputLayout.Get());
	Commands->VSSetShader(PrimitiveVertexShader.Get(), nullptr, 0);
	ResetStateCache();
}

void FD3D11Context::DrawPost(ID3D11PixelShader* Shader, const FD3D11Framebuffer& Target, ID3D11ShaderResourceView* Color, int ColorWidth, int ColorHeight,
	ID3D11ShaderResourceView* Depth, int Stage)
{
	// The picture becomes the one of the window here, and with a scene of its own size its depth too.
	const bool WriteDepth = &Target == &Main && Depth && Depth != Main.DepthView.Get();
	BeginPost(Target.Target.Get(), WriteDepth ? Main.DepthStencil.Get() : nullptr, Target.Width, Target.Height);
	if (WriteDepth)
		Commands->ClearDepthStencilView(Main.DepthStencil.Get(), D3D11_CLEAR_STENCIL, 1.f, 0);
	if (!Depth)
		Depth = WhiteTexture->View.Get();
	// The shaders for several samples have them at places of their own.
	ID3D11ShaderResourceView* const Sources[] = {Color, Depth, Color, Depth};
	Commands->PSSetShaderResources(0, 4, Sources);
	Commands->PSSetShader(Shader, nullptr, 0);
	const FPostConstants Values = {{1.f / Target.Width, 1.f / Target.Height}, {1.f / ColorWidth, 1.f / ColorHeight}, Stage};
	SetConstants(&Values, sizeof(Values));
	Commands->Draw(3, 0);
}

// The scene to Main, on which the HUD follows.
bool FD3D11Context::Resolve()
{
	ID3D11ShaderResourceView* const Depth = Scene.DepthView.Get();
	if (IsTemporal())
	{
		if (!Upscale())
			return false;
		DrawPost(UpscaleShader.Get(), Main, Upscaler->GetOutput(), Main.Width, Main.Height, Depth, 0);
		EndPost();
		return true;
	}
	const FD3D11Framebuffer* Color = &Scene;
	const bool Scaled = Resolved.Target || !Active.AntiAliasing;
	const int Multisamples = MultisampleCount(Active.AntiAliasing);
	ID3D11PixelShader* const Upscale = Multisamples > 1 ? UpscaleMSAA.Get() : UpscaleShader.Get();
	if (Active.AntiAliasing)
	{
		DrawPost(Multisamples > 1 ? MSAA.Get() : Active.AntiAliasing == AA_SSAA ? SSAA.Get() : FXAA.Get(), Scaled ? Resolved : Main,
			Color->View.Get(), Color->Width, Color->Height, Depth, Multisamples);
		Color = &Resolved;
	}
	if (Scaled && Upscaled.Target)
	{
		DrawPost(UpscaleShader.Get(), Upscaled, Color->View.Get(), Color->Width, Color->Height, nullptr, 1);
		DrawPost(Upscale, Main, Upscaled.View.Get(), Upscaled.Width, Upscaled.Height, Depth, 2);
	}
	else if (Scaled)
		DrawPost(Upscale, Main, Color->View.Get(), Color->Width, Color->Height, Depth, 0);
	EndPost();
	return true;
}

// Sky and first person weapon may have cameras of their own. The one most of the picture is drawn with counts.
void FD3D11Context::FindMainViews(const FD3D11Frame& Frame)
{
	MainViews.clear();
	for (const FD3D11View& View : Frame.Views)
	{
		if (!View.Indices)
			continue;
		const auto Same = std::find_if(MainViews.begin(), MainViews.end(), [&View](const FD3D11View& Other)
			{ return std::equal(View.Viewport, View.Viewport + 4, Other.Viewport); });
		if (Same == MainViews.end())
			MainViews.push_back(View);
		else if (Same->Indices < View.Indices)
			*Same = View;
	}
}

// Depth of the scene, and from it the light that corners do not get. A frame without a world has nothing to occlude.
bool FD3D11Context::RenderDepth(const FD3D11Frame& Frame)
{
	OcclusionRendered = false;
	FindMainViews(Frame);
	if (!SceneDepth.DepthStencil || (MainViews.empty() && !IsTemporal()))
		return true;
	BeginPass(nullptr, SceneDepth.DepthStencil.Get(), nullptr, nullptr);
	const bool Result = DrawFrame(Frame, PASS_Depth, SceneDepth.Width, SceneDepth.Height,
		float(SceneDepth.Width) / Main.Width, float(SceneDepth.Height) / Main.Height);
	if (Active.Occlusion && !MainViews.empty())
		RenderOcclusion();
	return Result;
}

void FD3D11Context::RenderOcclusion()
{
	const int Width = SceneDepth.Width, Height = SceneDepth.Height;
	const float ScaleX = float(Width) / Main.Width, ScaleY = float(Height) / Main.Height;
	BeginPost(OcclusionDistance.Target.Get(), nullptr, Width, Height);
	// Splitscreen views leave no gap, but what no view covers must not darken anything.
	const float Lit[] = {1.f, 60000.f, 0.f, 0.f};
	Commands->ClearRenderTargetView(OcclusionDistance.Target.Get(), Lit);
	Commands->PSSetShader(OcclusionShader.Get(), nullptr, 0);
	ID3D11ShaderResourceView* Source = SceneDepth.DepthView.Get();
	Commands->PSSetShaderResources(0, 1, &Source);
	for (const FD3D11View& View : MainViews)
	{
		const auto& Projection = View.Projection;
		const float W = Projection[2][3];
		const float X = std::round(View.Viewport[0] * ScaleX), Y = std::round(View.Viewport[1] * ScaleY);
		const float ViewWidth = std::min(std::round(View.Viewport[2] * ScaleX), Width - X);
		const float ViewHeight = std::min(std::round(View.Viewport[3] * ScaleY), Height - Y);
		if (W == 0.f || Projection[0][0] == 0.f || Projection[1][1] == 0.f || X < 0.f || Y < 0.f || ViewWidth < 1.f || ViewHeight < 1.f)
			continue;
		// Rows of the picture go down, Y of the camera goes up.
		const float Values[12] = {X, Y, ViewWidth, ViewHeight,
			W / Projection[0][0], W / Projection[1][1], Projection[2][0] / W, -Projection[2][1] / W,
			Projection[3][2] / W, Projection[2][2] / W, OcclusionRadius, OcclusionStrength};
		SetScissor(int(X), int(Y), int(X + ViewWidth), int(Y + ViewHeight));
		SetConstants(Values, sizeof(Values));
		Commands->Draw(3, 0);
	}
	BeginPost(Occluded.Target.Get(), nullptr, Width, Height);
	Commands->PSSetShader(OcclusionBlur.Get(), nullptr, 0);
	Source = OcclusionDistance.View.Get();
	Commands->PSSetShaderResources(0, 1, &Source);
	Commands->Draw(3, 0);
	EndPost();
	OcclusionRendered = true;
}

bool FD3D11Context::RenderMotion(const FD3D11Frame& Frame)
{
	const FGeometry& Geometry = MainGeometry[MainSlot];
	ID3D11Buffer* const PreviousVertices = PreviousGeometry ? MainGeometry[1 - MainSlot].Vertices.Get() : nullptr;
	Motion->Update(Frame, MainViews, PreviousVertices != nullptr);
	const int Width = MotionVectors.Width, Height = MotionVectors.Height;
	const float ScaleX = float(Width) / Main.Width, ScaleY = float(Height) / Main.Height;
	UpscalerView = FD3D11View();
	UpscalerJitter[0] = Frame.Jitter[0] * ScaleX;
	UpscalerJitter[1] = Frame.Jitter[1] * ScaleY;
	BeginPost(MotionVectors.Target.Get(), nullptr, Width, Height);
	const float Still[4] = {};
	Commands->ClearRenderTargetView(MotionVectors.Target.Get(), Still);
	Commands->PSSetShader(Motion->GetCameraShader(), nullptr, 0);
	ID3D11ShaderResourceView* const Depth = SceneDepth.DepthView.Get();
	Commands->PSSetShaderResources(0, 1, &Depth);
	for (size_t Index = 0; Index < MainViews.size(); ++Index)
	{
		const float (&Area)[4] = MainViews[Index].Viewport;
		if (Area[2] * Area[3] > UpscalerView.Viewport[2] * UpscalerView.Viewport[3])
			UpscalerView = MainViews[Index];
		if (Index >= Motion->GetCameras().size() || Area[2] <= 0.f || Area[3] <= 0.f)
			continue;
		float Values[24];
		memcpy(Values, Motion->GetCameras()[Index].ToPrevious, 16 * sizeof(float));
		const float Rest[8] = {Area[0] * ScaleX, Area[1] * ScaleY, 1.f / (Area[2] * ScaleX), 1.f / (Area[3] * ScaleY),
			2.f * Frame.Jitter[0] / Area[2], -2.f * Frame.Jitter[1] / Area[3], 0.5f * Area[2] / Main.Width, -0.5f * Area[3] / Main.Height};
		std::copy(Rest, Rest + 8, Values + 16);
		SetScissor(int(std::lround(Area[0] * ScaleX)), int(std::lround(Area[1] * ScaleY)),
			int(std::lround((Area[0] + Area[2]) * ScaleX)), int(std::lround((Area[1] + Area[3]) * ScaleY)));
		SetConstants(Values, sizeof(Values));
		Commands->Draw(3, 0);
	}
	BeginPost(MotionVectors.Target.Get(), SceneDepth.DepthStencil.Get(), Width, Height);
	// Only where it is what the picture shows.
	Commands->OMSetDepthStencilState(GetDepthState(DepthOnly(false, D3D11_COMPARISON_EQUAL)), 0);
	const bool Result = Motion->Draw(Commands.Get(), Frame, Geometry.Vertices.Get(), PreviousVertices, Main.Width, Main.Height, ScaleX, ScaleY);
	EndPost();
	BindGeometry(Geometry);
	return Result || Fail(Motion->GetError());
}

bool FD3D11Context::RenderReactive(const FD3D11Frame& Frame)
{
	SetTarget(Reactive.Target.Get(), SceneDepth.DepthStencil.Get(), nullptr);
	const float Solid[4] = {};
	Commands->ClearRenderTargetView(Reactive.Target.Get(), Solid);
	return DrawFrame(Frame, PASS_Reactive, Reactive.Width, Reactive.Height, float(Reactive.Width) / Main.Width, float(Reactive.Height) / Main.Height);
}

bool FD3D11Context::Upscale()
{
	SetTarget(nullptr, nullptr, nullptr);
	FD3D11Upscaler::FFrame Frame;
	Frame.Color = Scene.View.Get();
	Frame.Depth = SceneDepth.DepthView.Get();
	Frame.Motion = MotionVectors.View.Get();
	Frame.Reactive = Reactive.View.Get();
	std::copy(UpscalerJitter, UpscalerJitter + 2, Frame.Jitter);
	const auto& Projection = UpscalerView.Projection;
	if (Projection[2][2] > 1.f && Projection[1][1] != 0.f)
	{
		Frame.Near = -Projection[3][2] / Projection[2][2];
		Frame.Far = Projection[3][2] / (1.f - Projection[2][2]);
		Frame.FieldOfView = 2.f * std::atan(std::fabs(Projection[2][3] / Projection[1][1]));
	}
	const std::chrono::steady_clock::time_point Now = std::chrono::steady_clock::now();
	Frame.Milliseconds = std::clamp(std::chrono::duration<float, std::milli>(Now - LastFrameTime).count(), 1.f, 200.f);
	LastFrameTime = Now;
	Frame.Reset = Motion->IsCut();
	return Upscaler->Dispatch(Frame) || Fail(Upscaler->GetError());
}

bool FD3D11Context::Render(const FD3D11Frame& Frame, bool Show)
{
	if (!Device)
		return Fail("Direct3D 11 is not initialized");
	ReadSceneSamples();
	if (IsTemporal())
		MainSlot = 1 - MainSlot;
	bool Drawn = UploadTextures() && UploadGeometry(MainGeometry[MainSlot], Frame);
	BindGeometry(MainGeometry[MainSlot]);
	Drawn = Drawn && RenderDepth(Frame);
	if (Drawn && IsTemporal())
		Drawn = RenderMotion(Frame) && RenderReactive(Frame);
	PreviousGeometry = IsTemporal() && Drawn && !Frame.Vertices.empty();
	if (Scene.Target)
	{
		BeginPass(Scene.Target.Get(), Scene.DepthStencil.Get(), Scene.Texture.Get(), Frame.ClearColor);
		Drawn = Drawn && DrawFrame(Frame, PASS_Scene, Scene.Width, Scene.Height, float(Scene.Width) / Main.Width, float(Scene.Height) / Main.Height) && Resolve();
		SetTarget(Main.Target.Get(), Main.DepthStencil.Get(), Main.Texture.Get());
		Drawn = Drawn && DrawFrame(Frame, PASS_Overlay, Main.Width, Main.Height);
	}
	else
	{
		if (Frame.Continues)
			SetTarget(Main.Target.Get(), Main.DepthStencil.Get(), Main.Texture.Get());
		else
			BeginPass(Main.Target.Get(), Main.DepthStencil.Get(), Main.Texture.Get(), Frame.ClearColor);
		Drawn = Drawn && DrawFrame(Frame, PASS_All, Main.Width, Main.Height);
	}
	Drawn = (!Show || Present()) && Drawn;
	DestroyReleasedTextures();
	++FrameCount;
	return Drawn;
}

bool FD3D11Context::Present()
{
	if (!SwapChain)
		return true;
	ComPtr<ID3D11Texture2D> BackBuffer;
	if (!Check(SwapChain->GetBuffer(0, IID_PPV_ARGS(BackBuffer.Receive())), "GetBuffer"))
		return false;
	SetTarget(nullptr, nullptr, nullptr);
	Commands->CopyResource(BackBuffer.Get(), Main.Texture.Get());
	const HRESULT Result = SwapChain->Present(Paced ? 1 : 0, 0);
	if (Result == DXGI_ERROR_DEVICE_REMOVED)
		return Check(Device->GetDeviceRemovedReason(), "The device was lost, Present");
	// Until the display is due for another frame. Input that is read after this is as fresh as it can be.
	if (FrameLatency)
		WaitForSingleObjectEx(FrameLatency, 1000, TRUE);
	return Check(Result, "Present");
}

bool FD3D11Context::ReadTexture(ID3D11Texture2D* Texture, int Width, int Height, std::vector<uint8_t>& Output)
{
	const CD3D11_TEXTURE2D_DESC Info(ColorFormat, Width, Height, 1, 1, 0, D3D11_USAGE_STAGING, D3D11_CPU_ACCESS_READ);
	ComPtr<ID3D11Texture2D> Copy;
	if (!Check(Device->CreateTexture2D(&Info, nullptr, Copy.Receive()), "CreateTexture2D readback"))
		return false;
	Commands->CopyResource(Copy.Get(), Texture);
	D3D11_MAPPED_SUBRESOURCE Mapped{};
	if (!Check(Commands->Map(Copy.Get(), 0, D3D11_MAP_READ, 0, &Mapped), "Map readback"))
		return false;
	Output.resize(size_t(Width) * Height * 4);
	for (int Row = 0; Row < Height; ++Row)
		memcpy(Output.data() + size_t(Row) * Width * 4, static_cast<const uint8_t*>(Mapped.pData) + size_t(Row) * Mapped.RowPitch, size_t(Width) * 4);
	Commands->Unmap(Copy.Get(), 0);
	return true;
}

bool FD3D11Context::ReadPixels(std::vector<uint8_t>& Output)
{
	Output.clear();
	if (!Device)
		return Fail("Direct3D 11 is not initialized");
	return ReadTexture(Main.Texture.Get(), Main.Width, Main.Height, Output);
}

bool FD3D11Context::ReadTargetPixels(const FD3D11Texture* Target, std::vector<uint8_t>& Output)
{
	Output.clear();
	if (!Device || !Target || !Target->Target)
		return Fail("Invalid target readback");
	return ReadTexture(Target->Texture.Get(), Target->Width, Target->Height, Output);
}

bool FD3D11Context::BeginOcclusionQuery(uint32_t Query)
{
	if (!Device || Query >= Queries.size())
		return false;
	Queries[Query].State = QUERY_Recorded;
	return true;
}

bool FD3D11Context::GetOcclusionQueryResults(uint32_t Query, uint64_t& Pixels)
{
	if (!Device || Query >= Queries.size() || Queries[Query].State != QUERY_Issued)
		return false;
	UINT64 Visible = 0;
	if (Commands->GetData(Queries[Query].Query.Get(), &Visible, sizeof(Visible), D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK)
		return false;
	Pixels = Visible;
	Queries[Query].State = QUERY_Idle;
	return true;
}

void FD3D11Context::Shutdown()
{
	if (Commands)
	{
		Commands->ClearState();
		Commands->Flush();
	}
	Textures.clear();
	PendingTextures.clear();
	Released[0].clear();
	Released[1].clear();
	WhiteTexture = BlackTexture = WhiteCube = nullptr;
	Queries.clear();
	Motion.reset();
	Upscaler.reset();
	CloseSurface(*this);
	for (auto& Entry : OtherSurfaces)
		CloseSurface(Entry.second);
	OtherSurfaces.clear();
	Hits = FD3D11Framebuffer();
	Snapshot.Reset();
	SnapshotView.Reset();
	SampleTexture.Reset();
	SamplesRecorded = false;
	MainGeometry[0] = MainGeometry[1] = TargetGeometry = FGeometry();
	PreviousGeometry = false;
	PrimitiveVertexShader.Reset();
	PostVertexShader.Reset();
	InputLayout.Reset();
	for (ComPtr<ID3D11PixelShader>* Shader : {&PrimitiveShaders[0], &PrimitiveShaders[1], &PrimitiveShaders[2], &FXAA, &SSAA, &MSAA, &UpscaleShader, &UpscaleMSAA, &OcclusionShader, &OcclusionBlur})
		Shader->Reset();
	BlendStates.clear();
	DepthStates.clear();
	RasterStates.clear();
	PostRaster.Reset();
	for (ComPtr<ID3D11SamplerState>* Sampler : {&LinearClamp, &NearestClamp, &LightmapSampler})
		Sampler->Reset();
	Constants.Reset();
	ResetStateCache();
	ActiveTarget = nullptr;
	ActiveDepth = nullptr;
	ActiveTexture = nullptr;
	Commands.Reset();
	Device.Reset();
	Factory.Reset();
}

bool D3D11SaveBMP(const char* Filename, int Width, int Height, const void* Pixels)
{
	if (!Filename || Width <= 0 || Height <= 0 || !Pixels)
		return false;
	SDL_Surface* Surface = SDL_CreateSurfaceFrom(Width, Height, SDL_PIXELFORMAT_BGRX32, const_cast<void*>(Pixels), Width * 4);
	if (!Surface)
		return false;
	const bool Result = SDL_SaveBMP(Surface, Filename);
	SDL_DestroySurface(Surface);
	return Result;
}

const FD3D11Texture* FD3D11Context::CreateCompressedTexture(int Width, int Height, DXGI_FORMAT Format, const void* Pixels, size_t Size, int Revision, const FD3D11SamplerState& SamplerState)
{
	if (Format != DXGI_FORMAT_BC1_UNORM && Format != DXGI_FORMAT_BC2_UNORM && Format != DXGI_FORMAT_BC3_UNORM && Format != DXGI_FORMAT_BC7_UNORM)
	{
		Error = "Unsupported compressed texture format";
		return nullptr;
	}
	size_t Expected = size_t((Width + 3) / 4) * ((Height + 3) / 4) * (Format == DXGI_FORMAT_BC1_UNORM ? 8 : 16);
	if (Width <= 0 || Height <= 0 || !Pixels || Size != Expected)
	{
		Error = "Invalid compressed texture upload dimensions";
		return nullptr;
	}
	const FD3D11Texture* Result = CreateTexture(Width, Height, Pixels, Size, Revision, SamplerState);
	if (Result)
		const_cast<FD3D11Texture*>(Result)->Format = Format;
	return Result;
}

const FD3D11Texture* FD3D11Context::CreateTexture(int Width, int Height, const void* Pixels, size_t Size, int Revision, const FD3D11SamplerState& SamplerState)
{
	size_t Blocks = size_t((Width + 3) / 4) * ((Height + 3) / 4);
	if (Width <= 0 || Height <= 0 || !Pixels ||
		(Size != size_t(Width) * Height * 4 && Size != Blocks * 8 && Size != Blocks * 16))
	{
		Error = "Invalid texture upload dimensions";
		return nullptr;
	}
	std::unique_ptr<FD3D11Texture> Texture(new FD3D11Texture);
	Texture->Width = Width;
	Texture->Height = Height;
	Texture->Revision = Revision;
	Texture->SamplerState = SamplerState;
	Texture->Pixels.resize(Size);
	memcpy(Texture->Pixels.data(), Pixels, Size);
	FD3D11Texture* Result = Texture.get();
	Textures.push_back(std::move(Texture));
	PendingTextures.push_back(Result);
	return Result;
}

const FD3D11Texture* FD3D11Context::CreateCubeTexture(int Width, const std::array<std::vector<std::vector<uint8_t>>, 6>& FaceMips, int Revision,
	const FD3D11SamplerState& SamplerState)
{
	if (Width <= 0 || size_t(Width) > (std::numeric_limits<size_t>::max)() / size_t(Width) / 4)
	{
		Error = "Invalid cubemap face dimensions";
		return nullptr;
	}
	const size_t FaceCount = FaceMips[0].size();
	size_t MaxMipCount = 1;
	for (size_t Dimension = size_t(Width); Dimension > 1; Dimension /= 2)
		++MaxMipCount;
	if (!FaceCount || FaceCount > MaxMipCount)
	{
		Error = "Cubemap mip count exceeds its dimensions";
		return nullptr;
	}
	std::vector<size_t> MipSizes(FaceCount);
	size_t FaceBytes = 0;
	size_t MipWidth = size_t(Width);
	for (size_t Level = 0; Level < FaceCount; ++Level)
	{
		if (MipWidth > (std::numeric_limits<size_t>::max)() / MipWidth / 4)
		{
			Error = "Cubemap mip dimensions overflow";
			return nullptr;
		}
		MipSizes[Level] = MipWidth * MipWidth * 4;
		if (FaceBytes > (std::numeric_limits<size_t>::max)() - MipSizes[Level])
		{
			Error = "Cubemap mip data size overflow";
			return nullptr;
		}
		FaceBytes += MipSizes[Level];
		MipWidth = std::max<size_t>(1, MipWidth / 2);
	}
	for (const auto& Face : FaceMips)
	{
		if (Face.size() != FaceCount)
		{
			Error = "Cubemap faces have different mip counts";
			return nullptr;
		}
		for (size_t Level = 0; Level < FaceCount; ++Level)
			if (Face[Level].size() != MipSizes[Level])
			{
				Error = "Cubemap requires equally sized RGBA8 mip levels on all faces";
				return nullptr;
			}
	}
	if (FaceBytes > (std::numeric_limits<size_t>::max)() / FaceMips.size())
	{
		Error = "Cubemap total data size overflow";
		return nullptr;
	}
	std::unique_ptr<FD3D11Texture> Texture(new FD3D11Texture);
	Texture->Width = Width;
	Texture->Height = Width;
	Texture->Revision = Revision;
	Texture->SamplerState = SamplerState;
	Texture->MipCount = FaceCount;
	Texture->Cube = true;
	Texture->Pixels.reserve(MipSizes[0] * FaceMips.size());
	Texture->AdditionalMips.reserve((FaceBytes - MipSizes[0]) * FaceMips.size());
	for (const auto& Face : FaceMips)
	{
		Texture->Pixels.insert(Texture->Pixels.end(), Face[0].begin(), Face[0].end());
		for (size_t Level = 1; Level < FaceCount; ++Level)
			Texture->AdditionalMips.insert(Texture->AdditionalMips.end(), Face[Level].begin(), Face[Level].end());
	}
	FD3D11Texture* Result = Texture.get();
	Textures.push_back(std::move(Texture));
	PendingTextures.push_back(Result);
	return Result;
}

bool FD3D11Context::AddTextureMips(const FD3D11Texture* Texture, const std::vector<std::vector<uint8_t>>& Mips)
{
	if (!Texture || Texture->RenderTarget || Texture->Texture || Mips.empty() || Mips[0].size() != Texture->Pixels.size())
	{
		Error = "Invalid texture mip upload state";
		return false;
	}
	uint32_t Dimension = std::max(Texture->Width, Texture->Height), MaxLevels = 1;
	while (Dimension > 1)
	{
		Dimension /= 2;
		++MaxLevels;
	}
	if (Mips.size() > MaxLevels)
	{
		Error = "Too many texture mip levels";
		return false;
	}
	std::vector<uint8_t> Additional;
	for (size_t Level = 0; Level < Mips.size(); ++Level)
	{
		const int Width = std::max(1, Texture->Width >> Level);
		const int Height = std::max(1, Texture->Height >> Level);
		const size_t BlockBytes = Texture->Format == DXGI_FORMAT_BC1_UNORM ? 8 : 16;
		const size_t Expected = Texture->Format == DXGI_FORMAT_B8G8R8A8_UNORM ? size_t(Width) * Height * 4
			: size_t((Width + 3) / 4) * ((Height + 3) / 4) * BlockBytes;
		if (Mips[Level].size() != Expected)
		{
			Error = "Invalid texture mip dimensions";
			return false;
		}
		if (Level)
			Additional.insert(Additional.end(), Mips[Level].begin(), Mips[Level].end());
	}
	FD3D11Texture* Updated = const_cast<FD3D11Texture*>(Texture);
	Updated->AdditionalMips = std::move(Additional);
	Updated->MipCount = Mips.size();
	return true;
}

bool FD3D11Context::UpdateTexture(const FD3D11Texture* Texture, int Width, int Height, const void* Pixels, size_t Size, int Revision)
{
	if (!Texture || Width <= 0 || Height <= 0 || !Pixels || Size != size_t(Width) * Height * 4 ||
		Texture->Width != Width || Texture->Height != Height || Texture->Format != DXGI_FORMAT_B8G8R8A8_UNORM || Texture->MipCount != 1)
	{
		Error = "Invalid streaming texture update";
		return false;
	}
	FD3D11Texture* Updated = const_cast<FD3D11Texture*>(Texture);
	Updated->Pixels.assign(static_cast<const uint8_t*>(Pixels), static_cast<const uint8_t*>(Pixels) + Size);
	Updated->Revision = Revision;
	if (std::find(PendingTextures.begin(), PendingTextures.end(), Updated) == PendingTextures.end())
		PendingTextures.push_back(Updated);
	return true;
}

const FD3D11Texture* FD3D11Context::CreateRenderTarget(int Width, int Height)
{
	if (Width <= 0 || Height <= 0)
	{
		Error = "Invalid render-target dimensions";
		return nullptr;
	}
	std::unique_ptr<FD3D11Texture> Texture(new FD3D11Texture);
	Texture->Width = Width;
	Texture->Height = Height;
	Texture->RenderTarget = true;
	Texture->SamplerState.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
	Texture->SamplerState.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
	FD3D11Texture* Result = Texture.get();
	Textures.push_back(std::move(Texture));
	PendingTextures.push_back(Result);
	return Result;
}
