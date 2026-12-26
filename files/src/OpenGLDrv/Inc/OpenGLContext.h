// OpenGL ES 3 executor of the frames FVulkanRenderInterface builds.
//
// Started from OpenGLDrv of the UT2004 source port, https://github.com/K-Adam/UT2004 (commit
// 0f3cb76, Mozilla Public License 2.0): context setup, framebuffers, sampler objects, program
// building, the GL state cache and the frame fence. Modified for Avaris: draws come as the flattened
// draw calls of the Vulkan renderer with its shaders, which cover the UC2 materials.
#pragma once

#include <map>
#include <memory>
#include <vector>

#include <SDL3/SDL.h>
#include <GLES3/gl3.h>
#include <GLES2/gl2ext.h>

#include "FrameContext.h"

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

class FOpenGLContext : public FFrameContext
{
public:
	~FOpenGLContext() override { Shutdown(); }

	// The attributes a window for this renderer has to be created with.
	static void SetWindowAttributes();
	bool Initialize(SDL_Window* Window);
	void Shutdown();
	bool IsValid() const { return Context != nullptr; }
	bool Resize(int Width, int Height);
	bool SetAntiAliasingMode(int Mode);
	int GetAntiAliasingMode() const { return AntiAliasingMode; }
	bool Render(const FVulkanFrame& Frame);
	bool ReadPixels(std::vector<uint8_t>& Output);
	bool ReadTargetPixels(const FVulkanTexture* Target, std::vector<uint8_t>& Output);
	void SetDefaultTextureLodBias(float Bias) { LightmapLodBias = Bias; }
	uint64_t GetFrameCount() const { return FrameCount; }
	int GetWidth() const { return Main.Width; }
	int GetHeight() const { return Main.Height; }
	const char* GetDeviceName() const { return DeviceName.c_str(); }

	void ReleaseTexture(const FVulkanTexture* Texture) override;
	// GL executes in order, so a target is simply drawn when its frame arrives.
	void BeginTargetBatch() override {}
	bool RenderToTexture(const FVulkanTexture* Target, const FVulkanFrame& Frame) override;
	// Released textures stay alive until the next frame is done, see DestroyReleasedTextures.
	void PreserveFrame(const FVulkanFrame&, const FVulkanTexture* = nullptr) override {}
	void ReleaseFrame(const FVulkanFrame&) override {}
	bool BeginOcclusionQuery(uint32_t Query) override;
	bool GetOcclusionQueryResults(uint32_t Query, uint64_t& Pixels) override;

private:
	enum { NUM_TEXTURES = 9, NUM_QUERIES = 4096 };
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
	GLuint CompileShader(GLenum Type, const char* Source);
	GLuint CompileProgram(const char* VertexSource, const char* FragmentSource);
	GLuint GetSampler(const FVulkanSamplerState& State, bool Cube);
	void CreateFramebuffer(FOpenGLFramebuffer& Buffer, int Width, int Height, GLuint SharedDepth = 0);
	void DestroyFramebuffer(FOpenGLFramebuffer& Buffer);
	bool CreateFramebuffers(int Width, int Height);
	void UploadTexture(FVulkanTexture& Texture);
	void UploadTextures();
	void DestroyTexture(FVulkanTexture& Texture);
	void DestroyReleasedTextures();
	void ResetStateCache();
	void UploadGeometry(const FVulkanFrame& Frame);
	void SetAttributes(int BaseVertex);
	void BeginPass(GLuint Framebuffer, const float* ClearColor);
	bool CaptureScene(int Width, int Height);
	bool DrawFrame(const FVulkanFrame& Frame, EPass Pass, int Width, int Height, int Scale);
	void SetDrawState(const FVulkanDrawCall& Call);
	void BindTextures(const FVulkanDrawCall& Call);
	void Resolve();
	void Present();

	SDL_Window* Window = nullptr;
	SDL_GLContext Context = nullptr;
	std::string DeviceName;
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
	const FVulkanTexture* WhiteTexture = nullptr;
	GLuint WhiteCube = 0;
	std::map<uint32_t, GLuint> Samplers;
	std::vector<FQuery> Queries;
	GLsync FrameFence = nullptr;
	bool PacePresents = false;

	// Main is what the window shows. With anti-aliasing the 3D scene goes to Scene first.
	FOpenGLFramebuffer Main;
	FOpenGLFramebuffer Scene;
	GLuint Snapshot = 0;
	int SnapshotWidth = 0;
	int SnapshotHeight = 0;
	FState State;
	std::vector<std::unique_ptr<FVulkanTexture>> Released[2];
};
