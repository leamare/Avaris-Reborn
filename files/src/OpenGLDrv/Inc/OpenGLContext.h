// OpenGL ES 3 context that draws the frames FOpenGLRenderInterface builds.
//
// Started from OpenGLDrv of the UT2004 source port, https://github.com/K-Adam/UT2004 (commit
// 0f3cb76, Mozilla Public License 2.0): context setup, framebuffers, sampler objects, program
// building, the GL state cache and the frame fence. Modified for Avaris: draws come as flattened draw
// calls that cover the UC2 materials.
#pragma once

#include <array>
#include <map>
#include <memory>
#include <vector>

#include <SDL3/SDL.h>

#include "OpenGLFrame.h"

// A color texture with depth and stencil.
struct FOpenGLFramebuffer
{
	GLuint Framebuffer = 0;
	GLuint Texture = 0;
	GLuint DepthTexture = 0;
	bool OwnsDepth = true;
	int Width = 0;
	int Height = 0;
};

bool OpenGLSaveBMP(const char* Filename, int Width, int Height, const void* Pixels);

class FOpenGLContext
{
public:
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
	int GetAntiAliasingMode() const { return AntiAliasingMode; }
	bool Render(const FOpenGLFrame& Frame);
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
	const FOpenGLTexture* CreateRenderTarget(int Width, int Height);
	bool AddTextureMips(const FOpenGLTexture* Texture, const std::vector<std::vector<uint8_t>>& Mips);
	bool UpdateTexture(const FOpenGLTexture* Texture, int Width, int Height, const void* Pixels, size_t Size, int Revision);
	// The texture stays alive until the next frame is done, frames under construction may use it.
	void ReleaseTexture(const FOpenGLTexture* Texture);
	bool RenderToTexture(const FOpenGLTexture* Target, const FOpenGLFrame& Frame);
	bool BeginOcclusionQuery(uint32_t Query);
	bool GetOcclusionQueryResults(uint32_t Query, uint64_t& Pixels);

private:
	enum { NUM_TEXTURES = 10, NUM_QUERIES = 4096 };
	enum EPass { PASS_All, PASS_Scene, PASS_Overlay };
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
	};

	bool InitContext();
	bool Fail(const char* Message);
	GLuint CompileShader(GLenum Type, const std::string& Text);
	GLuint CompileProgram(const std::string& VertexSource, const std::string& FragmentSource);
	GLuint GetSampler(const FOpenGLSamplerState& State, bool Cube);
	void CreateFramebuffer(FOpenGLFramebuffer& Buffer, int Width, int Height, GLuint SharedDepth = 0);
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
	bool CaptureScene(int Width, int Height);
	bool DrawFrame(const FOpenGLFrame& Frame, EPass Pass, int Width, int Height, int Scale);
	void SetDrawState(const FOpenGLDrawCall& Call);
	void BindTextures(const FOpenGLDrawCall& Call);
	void Resolve();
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
	int AntiAliasingMode = 1;
	float LightmapLodBias = 0.f;

	PFNGLDRAWELEMENTSBASEVERTEXOESPROC DrawElementsBaseVertex = nullptr;
	GLuint PrimitiveProgram = 0;
	GLuint FXAAProgram = 0;
	GLuint SSAAProgram = 0;
	GLint MaterialConstants = -1;
	GLint FogColorBits = -1;
	GLint LodBiasLocation = -1;
	GLuint VertexArray = 0;
	GLuint EmptyVertexArray = 0;
	GLuint VertexBuffer = 0;
	GLuint IndexBuffer = 0;
	const FOpenGLTexture* WhiteTexture = nullptr;
	GLuint WhiteCube = 0;
	std::map<uint32_t, GLuint> Samplers;
	std::vector<FQuery> Queries;
	GLsync FrameFence = nullptr;
	bool PacePresents = false;
	uint64_t NextFrameTime = 0;

	// Main is what the window shows. With anti-aliasing the 3D scene goes to Scene first.
	FOpenGLFramebuffer Main;
	FOpenGLFramebuffer Scene;
	GLuint Snapshot = 0;
	int SnapshotWidth = 0;
	int SnapshotHeight = 0;
	FState State;
	std::vector<std::unique_ptr<FOpenGLTexture>> Released[2];
};
