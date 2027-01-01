// Original source: OpenGLDrv of the UT2004 source port, https://github.com/K-Adam/UT2004 (commit 0f3cb76, Mozilla Public License 2.0).
// OpenGL ES 3 context that draws the frames FOpenGLRenderInterface builds.
//
// From the original: context setup, framebuffers, sampler objects, program building, the GL state cache
// and the frame fence. Modified for Avaris: draws come as flattened draw calls that cover the UC2 materials.
#pragma once

#include <array>
#include <map>
#include <memory>
#include <vector>

#include <SDL3/SDL.h>

#include "OpenGLFrame.h"
#include "AntiAliasing.h"
#include "ScreenEffect.h"

// A color texture with depth and stencil.
struct FOpenGLFramebuffer
{
	GLuint Framebuffer = 0;
	GLuint Texture = 0;
	GLuint DepthTexture = 0;
	bool OwnsDepth = true;
	GLuint Samples[2] = {};		// Color and depth with several samples for each pixel, in place of the textures.
	int Width = 0;
	int Height = 0;
};

struct FOpenGLSceneSettings
{
	int AntiAliasing = AA_FXAA;
	float Scale = 1.f;			// Width and height of the scene in relation to the window.
	int Upscaling = 0;			// 0 bilinear, 1 FSR 1
	bool Occlusion = false;

	bool operator==(const FOpenGLSceneSettings& Other) const
	{
		return AntiAliasing == Other.AntiAliasing && Scale == Other.Scale && Upscaling == Other.Upscaling && Occlusion == Other.Occlusion;
	}
};

bool OpenGLSaveBMP(const char* Filename, int Width, int Height, const void* Pixels);

// The amount of distortion is in pixels of the Xbox, whose screen had 480 lines.
constexpr float DISTORTION_HEIGHT = 480.f;

// Distortion, color remapping and screen effects sample what is drawn so far.
inline bool ReadsScene(int ShaderType)
{
	return (ShaderType >= 13 && ShaderType <= 16) || ShaderType == 88 || (ShaderType >= 91 && ShaderType <= 93) || ShaderType == 95 || ShaderType == 96 || IsScreenEffect(ShaderType);
}

class FOpenGLContext
{
public:
	const FOpenGLTexture* GetBlackTexture() const { return BlackTexture; }
	FOpenGLContext() = default;
	~FOpenGLContext() { Shutdown(); }
	FOpenGLContext(const FOpenGLContext&) = delete;
	FOpenGLContext& operator=(const FOpenGLContext&) = delete;

	// The attributes a window for this renderer has to be created with.
	static void SetWindowAttributes();
	bool Initialize(SDL_Window* Window);
	void Shutdown();
	bool IsValid() const { return Context != nullptr; }
	bool Resize(int Width, int Height);
	bool SetAntiAliasingMode(int Mode);
	int GetAntiAliasingMode() const { return SceneSettings.AntiAliasing; }
	bool SetSceneSettings(const FOpenGLSceneSettings& Settings);
	// 0 as the sampler does it, 1 bicubic, 2 edge-adaptive. Overlay is everything drawn over the scene: HUD and menus.
	void SetTextureFilter(int World, int Overlay) { WorldFilter = World; OverlayFilter = Overlay; }
	void SetAnisotropy(int Samples) { Anisotropy = Samples; }
	bool Render(const FOpenGLFrame& Frame, bool Show = true);
	bool ReadPixels(std::vector<uint8_t>& Output);
	bool ReadTargetPixels(const FOpenGLTexture* Target, std::vector<uint8_t>& Output);
	void SetDefaultTextureLodBias(float Bias) { LightmapLodBias = Bias; }
	uint64_t GetFrameCount() const { return FrameCount; }
	int GetWidth() const { return Main.Width; }
	int GetHeight() const { return Main.Height; }
	const char* GetDeviceName() const { return DeviceName.c_str(); }
	const char* GetError() const { return Error.c_str(); }

	const FOpenGLTexture* CreateTexture(int Width, int Height, const void* Pixels, size_t Size, int Revision, const FOpenGLSamplerState& SamplerState = FOpenGLSamplerState());
	const FOpenGLTexture* CreateCompressedTexture(int Width, int Height, GLenum Format, const void* Pixels, size_t Size, int Revision, const FOpenGLSamplerState& SamplerState = FOpenGLSamplerState());
	const FOpenGLTexture* CreateCubeTexture(int Width, const std::array<std::vector<std::vector<uint8_t>>, 6>& FaceMips, int Revision,
		const FOpenGLSamplerState& SamplerState = FOpenGLSamplerState());
	bool HasBC7Textures() const { return BC7Textures; }
	// Without a graphics card, reading them takes far longer than reading plain ones.
	bool PrefersBC7Textures() const { return BC7Textures && !Software; }
	const FOpenGLTexture* CreateRenderTarget(int Width, int Height);
	bool AddTextureMips(const FOpenGLTexture* Texture, const std::vector<std::vector<uint8_t>>& Mips);
	bool UpdateTexture(const FOpenGLTexture* Texture, int Width, int Height, const void* Pixels, size_t Size, int Revision);
	// The texture stays alive until the next frame is done, frames under construction may use it.
	void ReleaseTexture(const FOpenGLTexture* Texture);
	bool RenderToTexture(const FOpenGLTexture* Target, const FOpenGLFrame& Frame);
	// Tells which of the hits (FOpenGLDrawCall::Hit) can be seen in this part of the window.
	bool FindVisibleHits(const FOpenGLFrame& Frame, int X, int Y, int Width, int Height, std::vector<uint8_t>& Visible);
	// The small copy of the last picture that SE_Levels was drawn over, four bytes for each pixel.
	const std::vector<uint8_t>& GetSceneSamples() const { return SceneSamples; }
	bool BeginOcclusionQuery(uint32_t Query);
	bool GetOcclusionQueryResults(uint32_t Query, uint64_t& Pixels);

private:
	enum { NUM_TEXTURES = 10, NUM_QUERIES = 4096 };
	enum EPass { PASS_All, PASS_Scene, PASS_Overlay, PASS_Depth, PASS_Hits };
	enum EQueryState : uint8_t { QUERY_Idle, QUERY_Recorded, QUERY_Issued };

	struct FQuery
	{
		GLuint Name = 0;
		EQueryState State = QUERY_Idle;
	};

	// Last state sent to GL, so a draw only changes what differs.
	struct FState
	{
		GLuint Textures[NUM_TEXTURES];
		GLuint Samplers[NUM_TEXTURES];
		float LodBias[NUM_TEXTURES];
		int Viewport[4];
		int BlendMode;
		int ColorWriteEnable;
		int DepthTest;
		int DepthWrite;
		int CullMode;
		int DepthBias;
		int StencilTest;
		int BaseVertex;
		int TextureFilter;
		int OcclusionStep;
	};

	// A full screen pass and its uniforms.
	struct FPost
	{
		GLuint Program = 0;
		GLint InvOutputResolution = -1;
		GLint InvSceneResolution = -1;
		GLint Stage = -1;
		GLint View = -1;
	};

	bool InitContext();
	bool Fail(const char* Message);
	GLuint CompileShader(GLenum Type, const std::string& Text);
	GLuint CompileProgram(const std::string& VertexSource, const std::string& FragmentSource);
	GLuint GetSampler(const FOpenGLSamplerState& State, bool Cube);
	bool CompilePost(FPost& Post, const std::string& FragmentSource);
	// Format 0 is depth alone. Without a depth of its own or a shared one it has only color.
	bool CreateFramebuffer(FOpenGLFramebuffer& Buffer, int Width, int Height, GLenum Format, bool Depth, GLuint SharedDepth = 0);
	bool CreateMultisampled(FOpenGLFramebuffer& Buffer, int Width, int Height, int Samples);
	void DestroyFramebuffer(FOpenGLFramebuffer& Buffer);
	bool CreateFramebuffers(int Width, int Height);
	void UploadTexture(FOpenGLTexture& Texture);
	void UploadTextures();
	void DestroyTexture(FOpenGLTexture& Texture);
	void DestroyReleasedTextures();
	void ResetStateCache();
	void UploadGeometry(const FOpenGLFrame& Frame);
	void SetAttributes(int BaseVertex);
	void BeginPass(GLuint Framebuffer, const float* ClearColor);
	void BindSampleFramebuffer(GLenum Target, int Level);
	bool CaptureScene(int ShaderType, int Width, int Height, bool FromSamples);
	void RecordSceneSamples();
	void ReadSceneSamples();
	bool DrawFrame(const FOpenGLFrame& Frame, EPass Pass, int Width, int Height, float ScaleX = 1.f, float ScaleY = 1.f);
	void SetDrawState(const FOpenGLDrawCall& Call);
	void BindTextures(const FOpenGLDrawCall& Call);
	void SetMaterial(const FOpenGLDrawCall& Call, bool Lit, int Width, int Height, float ScaleX);
	void BeginPost(const FOpenGLFramebuffer& Target, bool WriteDepth);
	void DrawPost(const FPost& Post, const FOpenGLFramebuffer& Target, const FOpenGLFramebuffer& Color, GLuint Depth, int Stage = 0);
	void EndPost();
	void Resolve();
	void RenderOcclusion(const FOpenGLFrame& Frame);
	void Present();
	// Sleeps until the display is due for another frame. Drivers would queue frames instead, which
	// makes the cursor and camera trail the mouse.
	void PaceFrame();

	SDL_Window* Window = nullptr;
	SDL_GLContext Context = nullptr;
	std::string DeviceName;
	std::string Error;
	std::vector<std::unique_ptr<FOpenGLTexture>> Textures;
	std::vector<FOpenGLTexture*> PendingTextures;
	uint64_t FrameCount = 0;
	FOpenGLSceneSettings SceneSettings;
	int WorldFilter = 0;
	int OverlayFilter = 0;
	int Anisotropy = 0;
	float MaxAnisotropy = 1.f;
	GLint MaxSamples = 0;
	int AntiAliasing = AA_FXAA;		// What of the setting this device can do.
	bool BC7Textures = false;
	bool Software = false;
	bool FloatTargets = false;
	float LightmapLodBias = 0.f;

	PFNGLDRAWELEMENTSBASEVERTEXOESPROC DrawElementsBaseVertex = nullptr;
	GLuint PrimitiveProgram = 0;
	GLuint DepthProgram = 0;
	FPost FXAA;
	FPost SSAA;
	FPost Upscale;
	FPost Occlusion;
	FPost OcclusionBlur;
	GLint MaterialConstants = -1;
	GLint FogColorBits = -1;
	GLint LodBiasLocation = -1;
	GLint TextureFilterLocation = -1;
	GLint OcclusionStepLocation = -1;
	GLuint VertexArray = 0;
	GLuint EmptyVertexArray = 0;
	GLuint VertexBuffer = 0;
	GLuint IndexBuffer = 0;
	const FOpenGLTexture* WhiteTexture = nullptr;
	const FOpenGLTexture* BlackTexture = nullptr;
	GLuint WhiteCube = 0;
	std::map<uint32_t, GLuint> Samplers;
	std::vector<FQuery> Queries;
	GLsync FrameFence = nullptr;
	bool PacePresents = false;
	uint64_t NextFrameTime = 0;

	// Main is what the window shows. With anti-aliasing or a resolution of its own the 3D scene goes to Scene first,
	// then through Resolved (smaller than the window) and Upscaled (not sharpened yet) as far as they are needed.
	// Multisampled is drawn to before the first of them that there is.
	FOpenGLFramebuffer Main;
	FOpenGLFramebuffer Hits;		// What is drawn at the cursor.
	int HitOrigin[2] = {};
	std::vector<uint8_t>* VisibleHits = nullptr;
	FOpenGLFramebuffer Multisampled;
	FOpenGLFramebuffer Scene;
	FOpenGLFramebuffer Resolved;
	FOpenGLFramebuffer Upscaled;
	// The scene without color ahead of it, and the ambient occlusion from that.
	FOpenGLFramebuffer SceneDepth;
	FOpenGLFramebuffer OcclusionDistance;
	FOpenGLFramebuffer Occluded;
	bool OcclusionRendered = false;
	GLuint Snapshot = 0;
	int SnapshotWidth = 0;
	int SnapshotHeight = 0;
	GLuint SampleFramebuffer = 0;
	GLuint SampleBuffer = 0;
	size_t RecordedSamples = 0;	// Bytes that are on their way into it.
	GLsync SampleFence = nullptr;
	std::vector<uint8_t> SceneSamples;
	FState State;
	std::vector<std::unique_ptr<FOpenGLTexture>> Released[2];
};
