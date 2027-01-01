// Direct3D 11 device that draws the frames FD3D11RenderInterface builds.
#pragma once

#include "D3D11Library.h"

#include <array>
#include <chrono>
#include <map>
#include <memory>
#include <tuple>
#include <vector>

#include <SDL3/SDL.h>

#include "D3D11Frame.h"
#include "AntiAliasing.h"
#include "ScreenEffect.h"

// A color texture with depth and stencil.
struct FD3D11Framebuffer
{
	ComPtr<ID3D11Texture2D> Texture;
	ComPtr<ID3D11RenderTargetView> Target;
	ComPtr<ID3D11ShaderResourceView> View;
	ComPtr<ID3D11DepthStencilView> DepthStencil;
	ComPtr<ID3D11ShaderResourceView> DepthView;
	int Width = 0;
	int Height = 0;
};

struct FD3D11SceneSettings
{
	int AntiAliasing = AA_FXAA;
	float Scale = 1.f;			// Width and height of the scene in relation to the window.
	int Upscaling = 0;			// 0 bilinear, 1 FSR 1, 2 FSR 3 instead of the anti-aliasing
	bool Occlusion = false;

	bool operator==(const FD3D11SceneSettings& Other) const
	{
		return AntiAliasing == Other.AntiAliasing && Scale == Other.Scale && Upscaling == Other.Upscaling && Occlusion == Other.Occlusion;
	}
};

// What belongs to a window.
struct FD3D11Surface
{
	HWND WindowHandle = nullptr;
	bool Paced = true;		// Its frames wait for the display.
	ComPtr<IDXGISwapChain1> SwapChain;
	UINT SwapChainFlags = 0;
	HANDLE FrameLatency = nullptr;
	FD3D11SceneSettings Active;		// What of the settings this device can do, with FSR 3 in place of the anti-aliasing.

	// Main is what the window shows. With anti-aliasing or a resolution of its own the 3D scene goes to Scene first,
	// then through Resolved (smaller than the window) and Upscaled (not sharpened yet) as far as they are needed.
	FD3D11Framebuffer Main;
	FD3D11Framebuffer Scene;
	FD3D11Framebuffer Resolved;
	FD3D11Framebuffer Upscaled;
	// The scene without color ahead of it, and the ambient occlusion from that.
	FD3D11Framebuffer SceneDepth;
	FD3D11Framebuffer OcclusionDistance;
	FD3D11Framebuffer Occluded;
	bool OcclusionRendered = false;
	// For FSR 3: where everything was, and how transparent the picture is where.
	FD3D11Framebuffer MotionVectors;
	FD3D11Framebuffer Reactive;
};

class FD3D11Motion;
class FD3D11Upscaler;

bool D3D11SaveBMP(const char* Filename, int Width, int Height, const void* Pixels);

// The amount of distortion is in pixels of the Xbox, whose screen had 480 lines.
constexpr float DISTORTION_HEIGHT = 480.f;

// Distortion, color remapping and screen effects sample what is drawn so far.
inline bool ReadsScene(int ShaderType)
{
	return (ShaderType >= 13 && ShaderType <= 16) || ShaderType == 88 || (ShaderType >= 91 && ShaderType <= 93) || ShaderType == 95 || ShaderType == 96 || IsScreenEffect(ShaderType);
}

class FD3D11Context : private FD3D11Surface
{
public:
	const FD3D11Texture* GetBlackTexture() const { return BlackTexture; }
	FD3D11Context();
	~FD3D11Context();
	FD3D11Context(const FD3D11Context&) = delete;
	FD3D11Context& operator=(const FD3D11Context&) = delete;

	bool Initialize(SDL_Window* Window);
	bool Initialize(HWND Window, int Width, int Height, bool InPaced);
	// For more than one window on this device: the one the next frames are for. Without a window they are only read back.
	bool SelectWindow(HWND Window, int Width, int Height);
	void Shutdown();
	bool IsValid() const { return bool(Device); }
	bool Resize(int Width, int Height);
	bool SetSceneSettings(const FD3D11SceneSettings& Settings);
	const FD3D11SceneSettings& GetSceneSettings() const { return SceneSettings; }
	// FSR 3 runs on this device.
	bool HasTemporalUpscaling() const { return TemporalUpscaling; }
	// Why it does not.
	const char* GetTemporalError() const { return TemporalError.c_str(); }
	// How far the camera has to be off its place in the next frame, in pixels of the window to the right and down.
	void GetJitter(float Jitter[2]) const;
	// 0 as the sampler does it, 1 bicubic, 2 edge-adaptive. Overlay is everything drawn over the scene: HUD and menus.
	void SetTextureFilter(int World, int Overlay) { WorldFilter = World; OverlayFilter = Overlay; }
	void SetAnisotropy(int Samples) { Anisotropy = Samples; }
	// Without Show the picture is there for ReadPixels only.
	bool Render(const FD3D11Frame& Frame, bool Show = true);
	// Whether a frame can be drawn in parts. The effects need all of it at once.
	bool CanDrawInParts() const { return Device && !Scene.Target && !IsTemporal(); }
	// Tells which of the hits (FD3D11DrawCall::Hit) can be seen in this part of the window.
	bool FindVisibleHits(const FD3D11Frame& Frame, int X, int Y, int Width, int Height, std::vector<uint8_t>& Visible);
	bool ReadPixels(std::vector<uint8_t>& Output);
	bool ReadTargetPixels(const FD3D11Texture* Target, std::vector<uint8_t>& Output);
	void SetDefaultTextureLodBias(float Bias);
	uint64_t GetFrameCount() const { return FrameCount; }
	int GetWidth() const { return Main.Width; }
	int GetHeight() const { return Main.Height; }
	const char* GetDeviceName() const { return DeviceName.c_str(); }
	const char* GetError() const { return Error.c_str(); }

	const FD3D11Texture* CreateTexture(int Width, int Height, const void* Pixels, size_t Size, int Revision, const FD3D11SamplerState& SamplerState = FD3D11SamplerState());
	const FD3D11Texture* CreateCompressedTexture(int Width, int Height, DXGI_FORMAT Format, const void* Pixels, size_t Size, int Revision, const FD3D11SamplerState& SamplerState = FD3D11SamplerState());
	const FD3D11Texture* CreateCubeTexture(int Width, const std::array<std::vector<std::vector<uint8_t>>, 6>& FaceMips, int Revision,
		const FD3D11SamplerState& SamplerState = FD3D11SamplerState());
	bool HasBC7Textures() const { return true; }
	const FD3D11Texture* CreateRenderTarget(int Width, int Height);
	bool AddTextureMips(const FD3D11Texture* Texture, const std::vector<std::vector<uint8_t>>& Mips);
	bool UpdateTexture(const FD3D11Texture* Texture, int Width, int Height, const void* Pixels, size_t Size, int Revision);
	// The texture stays alive until the next frame is done, frames under construction may use it.
	void ReleaseTexture(const FD3D11Texture* Texture);
	bool RenderToTexture(const FD3D11Texture* Target, const FD3D11Frame& Frame);
	// The small copy of the last picture that SE_Levels was drawn over, four bytes for each pixel.
	const std::vector<uint8_t>& GetSceneSamples() const { return SceneSamples; }
	bool BeginOcclusionQuery(uint32_t Query);
	bool GetOcclusionQueryResults(uint32_t Query, uint64_t& Pixels);

private:
	enum { NUM_TEXTURES = 10, NUM_QUERIES = 4096 };
	enum EPass { PASS_All, PASS_Scene, PASS_Overlay, PASS_Depth, PASS_Reactive, PASS_Hits };
	enum EQueryState : uint8_t { QUERY_Idle, QUERY_Recorded, QUERY_Issued };

	struct FQuery
	{
		ComPtr<ID3D11Query> Query;
		EQueryState State = QUERY_Idle;
	};
	struct FGeometry
	{
		ComPtr<ID3D11Buffer> Vertices;
		ComPtr<ID3D11Buffer> Indices;
		size_t VertexBytes = 0;
		size_t IndexBytes = 0;
	};
	// Last state sent to the device, so a draw only changes what differs.
	struct FState
	{
		ID3D11ShaderResourceView* Textures[NUM_TEXTURES] = {};
		ID3D11SamplerState* Samplers[NUM_TEXTURES] = {};
		ID3D11PixelShader* PixelShader = nullptr;
		ID3D11BlendState* Blend = nullptr;
		ID3D11DepthStencilState* DepthStencil = nullptr;
		ID3D11RasterizerState* Raster = nullptr;
		uint32_t StencilReference = 0;
		int Topology = -1;
		D3D11_VIEWPORT Viewport = {};
		uint32_t Constants[36] = {};
		bool Valid = false;			// Of PixelShader, Blend, DepthStencil, Raster and StencilReference.
		bool ConstantsValid = false;
	};
	typedef std::tuple<bool, D3D11_COMPARISON_FUNC, bool, D3D11_COMPARISON_FUNC, D3D11_STENCIL_OP, D3D11_STENCIL_OP, D3D11_STENCIL_OP, uint32_t, uint32_t> FDepthKey;

	bool Check(HRESULT Result, const char* Stage);
	bool Fail(const char* Message);
	bool CreateDevice();
	bool CreateSwapChain();
	bool CreateShaders();
	bool CreatePixelShader(const unsigned char* Source, size_t Size, const char* Entry, ComPtr<ID3D11PixelShader>& Shader, const D3D_SHADER_MACRO* Macros = nullptr);
	ID3D11PixelShader* GetPrimitiveShader(int Filter);
	ID3D11BlendState* GetBlendState(int Mode, int ColorWriteEnable);
	ID3D11DepthStencilState* GetDepthState(const FDepthKey& Key);
	bool CreateSampler(const FD3D11SamplerState& State, int MipCount, bool Cube, ComPtr<ID3D11SamplerState>& Sampler);
	unsigned GetSampleCounts();
	bool CreateTarget(FD3D11Framebuffer& Buffer, int Width, int Height, DXGI_FORMAT Format, int Samples = 1);
	bool CreateDepth(FD3D11Framebuffer& Buffer, int Width, int Height, int Samples = 1);
	bool CreateFramebuffers(int Width, int Height);
	bool CreateFramebufferSet(int Width, int Height);
	bool CreateTemporal();
	bool IsTemporal() const { return Active.Upscaling == 2; }
	bool UploadTexture(FD3D11Texture& Texture);
	bool UploadTextures();
	void DestroyReleasedTextures();
	void ResetStateCache();
	void SetConstants(const void* Data, size_t Size);
	bool UploadBuffer(ComPtr<ID3D11Buffer>& Buffer, size_t& Capacity, const void* Data, size_t Size, UINT Binding);
	bool UploadGeometry(FGeometry& Geometry, const FD3D11Frame& Frame);
	void BindGeometry(const FGeometry& Geometry);
	void SetTarget(ID3D11RenderTargetView* Target, ID3D11DepthStencilView* DepthStencil, ID3D11Texture2D* Texture);
	void BeginPass(ID3D11RenderTargetView* Target, ID3D11DepthStencilView* DepthStencil, ID3D11Texture2D* Texture, const float* ClearColor);
	bool CaptureScene(int ShaderType);
	bool RecordSceneSamples();
	void ReadSceneSamples();
	void ClearDepth(const FD3D11DrawCall& Call, const D3D11_VIEWPORT& Viewport, int Width, int Height);
	bool DrawFrame(const FD3D11Frame& Frame, EPass Pass, int Width, int Height, float ScaleX = 1.f, float ScaleY = 1.f);
	void SetDrawState(const FD3D11DrawCall& Call, bool Reactive);
	void BindTextures(const FD3D11DrawCall& Call);
	void SetMaterial(const FD3D11DrawCall& Call, bool Lit, int Reactive, int Width, int Height, float ScaleX);
	int GetReactive(const FD3D11Frame& Frame, const FD3D11DrawCall& Call) const;
	// For full screen passes. Depth is written if it gets a target for it.
	void BeginPost(ID3D11RenderTargetView* Target, ID3D11DepthStencilView* DepthStencil, int Width, int Height);
	void EndPost();
	void SetScissor(int Left, int Top, int Right, int Bottom);
	void DrawPost(ID3D11PixelShader* Shader, const FD3D11Framebuffer& Target, ID3D11ShaderResourceView* Color, int ColorWidth, int ColorHeight,
		ID3D11ShaderResourceView* Depth, int Stage = 0);
	bool Resolve();
	void FindMainViews(const FD3D11Frame& Frame);
	bool RenderDepth(const FD3D11Frame& Frame);
	void RenderOcclusion();
	bool RenderMotion(const FD3D11Frame& Frame);
	bool RenderReactive(const FD3D11Frame& Frame);
	bool Upscale();
	bool Present();
	void CloseSurface(FD3D11Surface& Surface);
	bool ReadTexture(ID3D11Texture2D* Texture, int Width, int Height, std::vector<uint8_t>& Output);

	ComPtr<IDXGIFactory2> Factory;
	ComPtr<ID3D11Device> Device;
	ComPtr<ID3D11DeviceContext> Commands;
	std::string DeviceName;
	std::string Error;
	std::string TemporalError;
	std::vector<std::unique_ptr<FD3D11Texture>> Textures;
	std::vector<FD3D11Texture*> PendingTextures;
	std::vector<std::unique_ptr<FD3D11Texture>> Released[2];
	uint64_t FrameCount = 0;
	FD3D11SceneSettings SceneSettings;
	bool TemporalUpscaling = false;
	int WorldFilter = 0;
	int OverlayFilter = 0;
	int Anisotropy = 0;
	float LightmapLodBias = 0.f;

	ComPtr<ID3D11VertexShader> PrimitiveVertexShader;
	ComPtr<ID3D11InputLayout> InputLayout;
	ComPtr<ID3D11PixelShader> PrimitiveShaders[3];		// By texture filter.
	ComPtr<ID3D11VertexShader> PostVertexShader;
	ComPtr<ID3D11PixelShader> FXAA;
	ComPtr<ID3D11PixelShader> SSAA;
	ComPtr<ID3D11PixelShader> MSAA;
	ComPtr<ID3D11PixelShader> UpscaleShader;
	ComPtr<ID3D11PixelShader> UpscaleMSAA;		// For a scene whose depth has several samples.
	ComPtr<ID3D11PixelShader> OcclusionShader;
	ComPtr<ID3D11PixelShader> OcclusionBlur;
	std::map<std::pair<int, int>, ComPtr<ID3D11BlendState>> BlendStates;
	std::map<FDepthKey, ComPtr<ID3D11DepthStencilState>> DepthStates;
	std::map<std::pair<int, int>, ComPtr<ID3D11RasterizerState>> RasterStates;
	ComPtr<ID3D11RasterizerState> PostRaster;
	ComPtr<ID3D11SamplerState> LinearClamp;
	ComPtr<ID3D11SamplerState> NearestClamp;
	ComPtr<ID3D11SamplerState> LightmapSampler;
	ComPtr<ID3D11Buffer> Constants;		// Of a draw call or a pass, for all stages.
	const FD3D11Texture* WhiteTexture = nullptr;
	const FD3D11Texture* BlackTexture = nullptr;
	const FD3D11Texture* WhiteCube = nullptr;
	std::vector<FQuery> Queries;
	// With FSR 3 the vertices of the last frame stay for the motion of what moves by itself.
	FGeometry MainGeometry[2];
	int MainSlot = 0;
	bool PreviousGeometry = false;
	FGeometry TargetGeometry;

	std::map<HWND, FD3D11Surface> OtherSurfaces;
	FD3D11Framebuffer Hits;		// What is drawn at the cursor.
	int HitOrigin[2] = {};
	std::vector<uint8_t>* VisibleHits = nullptr;
	std::unique_ptr<FD3D11Motion> Motion;
	std::unique_ptr<FD3D11Upscaler> Upscaler;	// Stays with its shaders once it was in use.
	std::vector<FD3D11View> MainViews;	// Of the frame, one for each part of the window.
	FD3D11View UpscalerView{};
	float UpscalerJitter[2] = {};
	std::chrono::steady_clock::time_point LastFrameTime;
	ComPtr<ID3D11Texture2D> Snapshot;
	ComPtr<ID3D11ShaderResourceView> SnapshotView;
	int SnapshotWidth = 0;
	int SnapshotHeight = 0;
	ComPtr<ID3D11Texture2D> SampleTexture;
	bool SamplesRecorded = false;
	std::vector<uint8_t> SceneSamples;
	ID3D11RenderTargetView* ActiveTarget = nullptr;
	ID3D11DepthStencilView* ActiveDepth = nullptr;
	ID3D11Texture2D* ActiveTexture = nullptr;
	FState State;
};
