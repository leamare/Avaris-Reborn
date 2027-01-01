// Original source: OpenGLDrv of the UT2004 source port, https://github.com/K-Adam/UT2004 (commit 0f3cb76, Mozilla Public License 2.0).
// OpenGL ES 3 context that draws the frames FOpenGLRenderInterface builds.
//
// From the original: context setup, framebuffers, sampler objects, program building, the GL state cache
// and the frame fence. Modified for Avaris: draws come as flattened draw calls that cover the UC2 materials.
//
// Every framebuffer holds the top row first, like Direct3D, because the vertex shader flips Y. Present turns the picture around for the window.

#include "OpenGLContext.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

#include "ESPrimitivevert.h"
#include "ESPrimitivefrag.h"
#include "ESPostvert.h"
#include "ESFXAAfrag.h"
#include "ESSSAAfrag.h"
#include "ESDepthfrag.h"
#include "ESUpscalefrag.h"
#include "ESOcclusionfrag.h"
#include "ESOcclusionBlurfrag.h"

#ifndef GL_TEXTURE_CUBE_MAP_SEAMLESS
#define GL_TEXTURE_CUBE_MAP_SEAMLESS 0x884F	// ES always does it.
#endif

// In units of the world, where a character is about 90 high.
static constexpr float OcclusionRadius = 64.f;
static constexpr float OcclusionStrength = 6.f;

#ifdef _WIN32
#define DEFINE_FUNCTION(Type, Name) Type Name;
OPENGL_FUNCTIONS(DEFINE_FUNCTION)
#undef DEFINE_FUNCTION
#endif

const char* LoadOpenGLFunctions()
{
#ifdef _WIN32
#define LOAD_FUNCTION(Type, Name) \
	if (!(Name = reinterpret_cast<Type>(SDL_GL_GetProcAddress(#Name)))) \
		return #Name;
	OPENGL_FUNCTIONS(LOAD_FUNCTION)
#undef LOAD_FUNCTION
#endif
	return nullptr;
}

#define SHADER(Name) std::string(reinterpret_cast<const char*>(Name), Name##_len)

void FOpenGLContext::SetWindowAttributes()
{
#ifdef _WIN32
	// Not every driver there has an ES profile. Desktop OpenGL 4.3 includes ES 3.0 and its shaders.
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
#else
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
#endif
	SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);
	SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
	SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);
	SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 0);
	// Main has the depth and stencil, the window only receives the final copy.
	SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
	SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 0);
	SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
	SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 0);
	SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, 0);
}

bool FOpenGLContext::Fail(const char* Message)
{
	Error = Message;
	return false;
}

bool FOpenGLContext::Initialize(SDL_Window* InWindow)
{
	Shutdown();
	Window = InWindow;
	if (!Window)
		return Fail("An SDL window is required");
	Context = SDL_GL_CreateContext(Window);
	if (!Context)
		return Fail(SDL_GetError());
	if (!InitContext())
	{
		const std::string Reason = Error;
		Shutdown();
		Error = Reason;
		return false;
	}
	return true;
}

bool FOpenGLContext::InitContext()
{
	if (const char* Missing = LoadOpenGLFunctions())
		return Fail((std::string("The OpenGL driver has no ") + Missing).c_str());
	const char* Version = reinterpret_cast<const char*>(glGetString(GL_VERSION));
	const bool ES = Version && !strncmp(Version, "OpenGL ES 3", 11);
	if (!ES && !SDL_GL_ExtensionSupported("GL_ARB_ES3_compatibility"))
		return Fail("No OpenGL ES 3 context");
	const char* Renderer = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
	DeviceName = std::string(Renderer ? Renderer : "unknown") + ", " + Version;
	if (!SDL_GL_ExtensionSupported("GL_EXT_texture_compression_s3tc"))
		return Fail("The driver has no S3TC texture compression, which the game's textures use");
	// Without it every base vertex change respecifies the attributes.
	if (!ES)
		DrawElementsBaseVertex = reinterpret_cast<PFNGLDRAWELEMENTSBASEVERTEXOESPROC>(SDL_GL_GetProcAddress("glDrawElementsBaseVertex"));
	else if (SDL_GL_ExtensionSupported("GL_OES_draw_elements_base_vertex"))
		DrawElementsBaseVertex = reinterpret_cast<PFNGLDRAWELEMENTSBASEVERTEXOESPROC>(SDL_GL_GetProcAddress("glDrawElementsBaseVertexOES"));
	else if (SDL_GL_ExtensionSupported("GL_EXT_draw_elements_base_vertex"))
		DrawElementsBaseVertex = reinterpret_cast<PFNGLDRAWELEMENTSBASEVERTEXOESPROC>(SDL_GL_GetProcAddress("glDrawElementsBaseVertexEXT"));

	PrimitiveProgram = CompileProgram(SHADER(ESPrimitivevert), SHADER(ESPrimitivefrag));
	DepthProgram = CompileProgram(SHADER(ESPrimitivevert), SHADER(ESDepthfrag));
	if (!PrimitiveProgram || !DepthProgram || !CompilePost(FXAA, SHADER(ESFXAAfrag)) || !CompilePost(SSAA, SHADER(ESSSAAfrag)) ||
		!CompilePost(Upscale, SHADER(ESUpscalefrag)) || !CompilePost(Occlusion, SHADER(ESOcclusionfrag)) ||
		!CompilePost(OcclusionBlur, SHADER(ESOcclusionBlurfrag)))
		return false;
	static const char* const SamplerNames[NUM_TEXTURES] = {"Texture", "Texture2", "MaskTexture", "LightmapTexture", "SpecularTexture",
		"SelfIlluminationTexture", "SpecularMaskTexture", "OpacityTexture", "ReflectionCubeTexture", "CombinerTexture"};
	glUseProgram(PrimitiveProgram);
	for (int Index = 0; Index < NUM_TEXTURES; ++Index)
		glUniform1i(glGetUniformLocation(PrimitiveProgram, SamplerNames[Index]), Index);
	glUniform1i(glGetUniformLocation(PrimitiveProgram, "OcclusionTexture"), NUM_TEXTURES);
	OcclusionStepLocation = glGetUniformLocation(PrimitiveProgram, "OcclusionStep");
	MaterialConstants = glGetUniformLocation(PrimitiveProgram, "MaterialConstants");
	FogColorBits = glGetUniformLocation(PrimitiveProgram, "FogColorBits");
	LodBiasLocation = glGetUniformLocation(PrimitiveProgram, "LodBias");
	TextureFilterLocation = glGetUniformLocation(PrimitiveProgram, "TextureFilter");
	Software = Renderer && strstr(Renderer, "llvmpipe");
	BC7Textures = !ES || SDL_GL_ExtensionSupported("GL_EXT_texture_compression_bptc");
	if (SDL_GL_ExtensionSupported("GL_EXT_texture_filter_anisotropic"))
		glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &MaxAnisotropy);
	glGetIntegerv(GL_MAX_SAMPLES, &MaxSamples);
	FloatTargets = !ES || SDL_GL_ExtensionSupported("GL_EXT_color_buffer_float") || SDL_GL_ExtensionSupported("GL_EXT_color_buffer_half_float");

	glGenVertexArrays(1, &EmptyVertexArray);
	glGenVertexArrays(1, &VertexArray);
	glGenBuffers(1, &VertexBuffer);
	glGenBuffers(1, &IndexBuffer);
	glBindVertexArray(VertexArray);
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, IndexBuffer);
	for (GLuint Index = 0; Index <= 13; ++Index)
		glEnableVertexAttribArray(Index);
	glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
	glPixelStorei(GL_PACK_ALIGNMENT, 1);
	glFrontFace(GL_CW);
	if (!ES)
		glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);

	const uint8_t White[] = {255, 255, 255, 255};
	WhiteTexture = CreateTexture(1, 1, White, sizeof(White), 0);
	const uint8_t Black[] = {0, 0, 0, 255};
	BlackTexture = CreateTexture(1, 1, Black, sizeof(Black), 0);
	glGenTextures(1, &WhiteCube);
	glBindTexture(GL_TEXTURE_CUBE_MAP, WhiteCube);
	glTexStorage2D(GL_TEXTURE_CUBE_MAP, 1, GL_RGBA8, 1, 1);
	for (int Face = 0; Face < 6; ++Face)
		glTexSubImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + Face, 0, 0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, White);
	// On Wayland SDL waits for the compositor. X11 drivers queue frames behind a swap interval, so
	// there Present keeps the pace; a compositor, which XWayland always has, prevents tearing.
	const char* Driver = SDL_GetCurrentVideoDriver();
	PacePresents = !Driver || SDL_strcmp(Driver, "wayland");
	SDL_GL_SetSwapInterval(PacePresents ? 0 : 1);
	Queries.resize(NUM_QUERIES);
	ResetStateCache();
	int Width = 0, Height = 0;
	SDL_GetWindowSizeInPixels(Window, &Width, &Height);
	return CreateFramebuffers(Width, Height);
}

GLuint FOpenGLContext::CompileShader(GLenum Type, const std::string& Text)
{
	const char* Source = Text.c_str();
	const GLuint Shader = glCreateShader(Type);
	glShaderSource(Shader, 1, &Source, nullptr);
	glCompileShader(Shader);
	GLint Status = 0;
	glGetShaderiv(Shader, GL_COMPILE_STATUS, &Status);
	if (Status)
		return Shader;
	char Log[2048] = "";
	glGetShaderInfoLog(Shader, sizeof(Log), nullptr, Log);
	Error = std::string("Shader compilation failed: ") + Log;
	glDeleteShader(Shader);
	return 0;
}

GLuint FOpenGLContext::CompileProgram(const std::string& VertexSource, const std::string& FragmentSource)
{
	const GLuint Vertex = CompileShader(GL_VERTEX_SHADER, VertexSource);
	const GLuint Fragment = Vertex ? CompileShader(GL_FRAGMENT_SHADER, FragmentSource) : 0;
	GLuint Program = 0;
	if (Fragment)
	{
		Program = glCreateProgram();
		glAttachShader(Program, Vertex);
		glAttachShader(Program, Fragment);
		glLinkProgram(Program);
		GLint Status = 0;
		glGetProgramiv(Program, GL_LINK_STATUS, &Status);
		if (!Status)
		{
			char Log[2048] = "";
			glGetProgramInfoLog(Program, sizeof(Log), nullptr, Log);
			Error = std::string("Program link failed: ") + Log;
			glDeleteProgram(Program);
			Program = 0;
		}
	}
	glDeleteShader(Vertex);
	glDeleteShader(Fragment);
	return Program;
}

bool FOpenGLContext::CompilePost(FPost& Post, const std::string& FragmentSource)
{
	Post.Program = CompileProgram(SHADER(ESPostvert), FragmentSource);
	if (!Post.Program)
		return false;
	Post.InvOutputResolution = glGetUniformLocation(Post.Program, "Params.InvOutputResolution");
	Post.InvSceneResolution = glGetUniformLocation(Post.Program, "Params.InvSceneResolution");
	Post.Stage = glGetUniformLocation(Post.Program, "Stage");
	Post.View = glGetUniformLocation(Post.Program, "View");
	// Color is texture 0 and depth 1, or the only one.
	const GLint Color = glGetUniformLocation(Post.Program, "ColorTexture");
	glUseProgram(Post.Program);
	if (Color >= 0)
		glUniform1i(glGetUniformLocation(Post.Program, "DepthTexture"), 1);
	return true;
}

GLuint FOpenGLContext::GetSampler(const FOpenGLSamplerState& Source, bool Cube)
{
	const bool Nearest = Source.Filter == GL_NEAREST;
	const bool MipNearest = Source.MipmapMode == GL_NEAREST;
	const bool ClampU = Cube || Source.AddressU == GL_CLAMP_TO_EDGE;
	const bool ClampV = Cube || Source.AddressV == GL_CLAMP_TO_EDGE;
	const uint32_t MaxLod = Source.MaxLod >= 0.f ? uint32_t(std::min(Source.MaxLod, 100.f) * 16.f) + 1 : 0;
	GLuint& Sampler = Samplers[Nearest | MipNearest << 1 | ClampU << 2 | ClampV << 3 | MaxLod << 4 | uint32_t(Anisotropy) << 16];
	if (Sampler)
		return Sampler;
	glGenSamplers(1, &Sampler);
	glSamplerParameteri(Sampler, GL_TEXTURE_WRAP_S, ClampU ? GL_CLAMP_TO_EDGE : GL_REPEAT);
	glSamplerParameteri(Sampler, GL_TEXTURE_WRAP_T, ClampV ? GL_CLAMP_TO_EDGE : GL_REPEAT);
	glSamplerParameteri(Sampler, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
	glSamplerParameteri(Sampler, GL_TEXTURE_MAG_FILTER, Nearest ? GL_NEAREST : GL_LINEAR);
	glSamplerParameteri(Sampler, GL_TEXTURE_MIN_FILTER, Nearest
		? (MipNearest ? GL_NEAREST_MIPMAP_NEAREST : GL_NEAREST_MIPMAP_LINEAR)
		: (MipNearest ? GL_LINEAR_MIPMAP_NEAREST : GL_LINEAR_MIPMAP_LINEAR));
	if (MaxLod)
		glSamplerParameterf(Sampler, GL_TEXTURE_MAX_LOD, Source.MaxLod);
	if (Anisotropy > 1 && MaxAnisotropy > 1.f && !Nearest)
		glSamplerParameterf(Sampler, GL_TEXTURE_MAX_ANISOTROPY_EXT, std::min(float(Anisotropy), MaxAnisotropy));
	return Sampler;
}

bool FOpenGLContext::CreateFramebuffer(FOpenGLFramebuffer& Buffer, int Width, int Height, GLenum Format, bool Depth, GLuint SharedDepth)
{
	DestroyFramebuffer(Buffer);
	Buffer.Width = Width;
	Buffer.Height = Height;
	Buffer.OwnsDepth = Depth && !SharedDepth;
	glActiveTexture(GL_TEXTURE0);
	if (Format)
	{
		glGenTextures(1, &Buffer.Texture);
		glBindTexture(GL_TEXTURE_2D, Buffer.Texture);
		glTexStorage2D(GL_TEXTURE_2D, 1, Format, Width, Height);
	}
	Buffer.DepthTexture = SharedDepth;
	if (Buffer.OwnsDepth)
	{
		glGenTextures(1, &Buffer.DepthTexture);
		glBindTexture(GL_TEXTURE_2D, Buffer.DepthTexture);
		glTexStorage2D(GL_TEXTURE_2D, 1, GL_DEPTH24_STENCIL8, Width, Height);
	}
	glGenFramebuffers(1, &Buffer.Framebuffer);
	glBindFramebuffer(GL_FRAMEBUFFER, Buffer.Framebuffer);
	if (Buffer.Texture)
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, Buffer.Texture, 0);
	if (Buffer.DepthTexture)
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_TEXTURE_2D, Buffer.DepthTexture, 0);
	State.Textures[0] = 0;
	return glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
}

bool FOpenGLContext::CreateMultisampled(FOpenGLFramebuffer& Buffer, int Width, int Height, int Samples)
{
	DestroyFramebuffer(Buffer);
	Buffer.Width = Width;
	Buffer.Height = Height;
	glGenRenderbuffers(2, Buffer.Samples);
	glGenFramebuffers(1, &Buffer.Framebuffer);
	glBindFramebuffer(GL_FRAMEBUFFER, Buffer.Framebuffer);
	for (int Index = 0; Index < 2; ++Index)
	{
		glBindRenderbuffer(GL_RENDERBUFFER, Buffer.Samples[Index]);
		glRenderbufferStorageMultisample(GL_RENDERBUFFER, Samples, Index ? GL_DEPTH24_STENCIL8 : GL_RGBA8, Width, Height);
		glFramebufferRenderbuffer(GL_FRAMEBUFFER, Index ? GL_DEPTH_STENCIL_ATTACHMENT : GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, Buffer.Samples[Index]);
	}
	return glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
}

void FOpenGLContext::DestroyFramebuffer(FOpenGLFramebuffer& Buffer)
{
	glDeleteFramebuffers(1, &Buffer.Framebuffer);
	glDeleteRenderbuffers(2, Buffer.Samples);
	glDeleteTextures(1, &Buffer.Texture);
	if (Buffer.OwnsDepth)
		glDeleteTextures(1, &Buffer.DepthTexture);
	Buffer = FOpenGLFramebuffer();
}

bool FOpenGLContext::CreateFramebuffers(int Width, int Height)
{
	if (Width <= 0 || Height <= 0)
		return Fail("Invalid framebuffer dimensions");
	for (FOpenGLFramebuffer* Buffer : {&Multisampled, &Scene, &Resolved, &Upscaled, &SceneDepth, &OcclusionDistance, &Occluded})
		DestroyFramebuffer(*Buffer);
	bool Complete = CreateFramebuffer(Main, Width, Height, GL_RGBA8, true);
	const int RenderWidth = std::max(1, int(std::lround(Width * SceneSettings.Scale)));
	const int RenderHeight = std::max(1, int(std::lround(Height * SceneSettings.Scale)));
	const bool Scaled = RenderWidth != Width || RenderHeight != Height;
	// A driver takes more samples if it does not have the exact amount.
	AntiAliasing = SupportedAntiAliasing(SceneSettings.AntiAliasing, unsigned(MaxSamples) * 2 - 1);
	const int Samples = AntiAliasing == AA_SSAA ? 2 : 1;
	const bool Filtered = AntiAliasing == AA_FXAA || AntiAliasing == AA_SSAA;
	if (MultisampleCount(AntiAliasing) > 1)
		Complete = CreateMultisampled(Multisampled, RenderWidth, RenderHeight, MultisampleCount(AntiAliasing)) && Complete;
	// At the size of the window the HUD can go on with the scene's depth. Otherwise the last pass brings it along.
	if (Filtered || Scaled)
		Complete = CreateFramebuffer(Scene, RenderWidth * Samples, RenderHeight * Samples, GL_RGBA8, true, Scaled || Samples > 1 ? 0 : Main.DepthTexture) && Complete;
	if (Filtered && Scaled)
		Complete = CreateFramebuffer(Resolved, RenderWidth, RenderHeight, GL_RGBA8, false) && Complete;
	if (SceneSettings.Upscaling == 1 && Scaled)
		Complete = CreateFramebuffer(Upscaled, Width, Height, GL_RGBA8, false) && Complete;
	if (SceneSettings.Occlusion && FloatTargets)
		Complete = CreateFramebuffer(SceneDepth, RenderWidth, RenderHeight, 0, true) &&
			CreateFramebuffer(OcclusionDistance, RenderWidth, RenderHeight, GL_RG16F, false) &&
			CreateFramebuffer(Occluded, RenderWidth, RenderHeight, GL_R8, false) && Complete;
	return Complete || Fail("Incomplete framebuffer");
}

bool FOpenGLContext::Resize(int Width, int Height)
{
	if (!Context)
		return Fail("OpenGL ES is not initialized");
	if (Width == Main.Width && Height == Main.Height)
		return true;
	return CreateFramebuffers(Width, Height);
}

bool FOpenGLContext::SetAntiAliasingMode(int Mode)
{
	if (Mode < 0 || Mode >= AA_Count)
		return Fail("Unsupported anti-aliasing mode");
	FOpenGLSceneSettings Settings = SceneSettings;
	Settings.AntiAliasing = Mode;
	return SetSceneSettings(Settings);
}

bool FOpenGLContext::SetSceneSettings(const FOpenGLSceneSettings& Settings)
{
	if (Settings == SceneSettings)
		return true;
	const FOpenGLSceneSettings Previous = SceneSettings;
	SceneSettings = Settings;
	if (!Context || CreateFramebuffers(Main.Width, Main.Height))
		return true;
	const std::string Reason = Error;
	SceneSettings = Previous;
	CreateFramebuffers(Main.Width, Main.Height);
	Error = Reason;
	return false;
}

void FOpenGLContext::UploadTexture(FOpenGLTexture& Texture)
{
	const bool Cube = Texture.Cube;
	const GLenum Target = Cube ? GL_TEXTURE_CUBE_MAP : GL_TEXTURE_2D;
	const bool Compressed = Texture.Format != GL_BGRA_EXT;
	const GLenum Format = Compressed ? Texture.Format : GL_RGBA8;
	const int BlockBytes = Format == GL_COMPRESSED_RGB_S3TC_DXT1_EXT || Format == GL_COMPRESSED_RGBA_S3TC_DXT1_EXT ? 8 : 16;
	glActiveTexture(GL_TEXTURE0);
	State.Textures[0] = 0;
	const bool New = !Texture.Texture;
	if (New)
		glGenTextures(1, &Texture.Texture);
	glBindTexture(Target, Texture.Texture);
	if (New)
	{
		glTexStorage2D(Target, Texture.MipCount, Format, Texture.Width, Texture.Height);
		if (!Compressed && !Texture.RenderTarget)
		{
			// The engine's pixels are BGRA.
			glTexParameteri(Target, GL_TEXTURE_SWIZZLE_R, GL_BLUE);
			glTexParameteri(Target, GL_TEXTURE_SWIZZLE_B, GL_RED);
		}
	}
	if (Texture.RenderTarget)
	{
		if (!New)
			return;
		glGenRenderbuffers(1, &Texture.DepthStencil);
		glBindRenderbuffer(GL_RENDERBUFFER, Texture.DepthStencil);
		glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, Texture.Width, Texture.Height);
		glGenFramebuffers(1, &Texture.Framebuffer);
		glBindFramebuffer(GL_FRAMEBUFFER, Texture.Framebuffer);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, Texture.Texture, 0);
		glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, Texture.DepthStencil);
		return;
	}
	// The first levels of all faces come first, then the remaining levels face by face.
	const uint8_t* First = Texture.Pixels.data();
	const uint8_t* Rest = Texture.AdditionalMips.data();
	for (int Face = 0; Face < (Cube ? 6 : 1); ++Face)
		for (uint32_t Level = 0; Level < Texture.MipCount; ++Level)
		{
			const int Width = std::max(1, Texture.Width >> Level), Height = std::max(1, Texture.Height >> Level);
			const GLsizei Bytes = Compressed ? (Width + 3) / 4 * ((Height + 3) / 4) * BlockBytes : Width * Height * 4;
			const uint8_t*& Source = Level ? Rest : First;
			const GLenum Image = Cube ? GL_TEXTURE_CUBE_MAP_POSITIVE_X + Face : GL_TEXTURE_2D;
			if (Compressed)
				glCompressedTexSubImage2D(Image, Level, 0, 0, Width, Height, Format, Bytes, Source);
			else
				glTexSubImage2D(Image, Level, 0, 0, Width, Height, GL_RGBA, GL_UNSIGNED_BYTE, Source);
			Source += Bytes;
		}
	Texture.Pixels.clear();
	Texture.AdditionalMips.clear();
}

void FOpenGLContext::UploadTextures()
{
	for (FOpenGLTexture* Texture : PendingTextures)
		UploadTexture(*Texture);
	PendingTextures.clear();
}

void FOpenGLContext::DestroyTexture(FOpenGLTexture& Texture)
{
	if (!Context)
		return;
	glDeleteFramebuffers(1, &Texture.Framebuffer);
	glDeleteRenderbuffers(1, &Texture.DepthStencil);
	glDeleteTextures(1, &Texture.Texture);
	// The name may be reused, so the cache must not take the new texture for this one.
	for (GLuint& Bound : State.Textures)
		if (Bound == Texture.Texture)
			Bound = 0;
}

void FOpenGLContext::ReleaseTexture(const FOpenGLTexture* Texture)
{
	const auto Existing = std::find_if(Textures.begin(), Textures.end(),
		[Texture](const std::unique_ptr<FOpenGLTexture>& Candidate) { return Candidate.get() == Texture; });
	if (!Texture || Existing == Textures.end())
		return;
	// The frame under construction may already reference it; keep the pending upload.
	Released[0].push_back(std::move(*Existing));
	Textures.erase(Existing);
}

void FOpenGLContext::DestroyReleasedTextures()
{
	for (const auto& Texture : Released[1])
	{
		PendingTextures.erase(std::remove(PendingTextures.begin(), PendingTextures.end(), Texture.get()), PendingTextures.end());
		DestroyTexture(*Texture);
	}
	Released[1] = std::move(Released[0]);
	Released[0].clear();
}

void FOpenGLContext::ResetStateCache()
{
	memset(&State, 0xff, sizeof(State));
	std::fill(State.Textures, State.Textures + NUM_TEXTURES, 0);
	std::fill(State.Samplers, State.Samplers + NUM_TEXTURES, 0);
	State.DepthBias = INT32_MIN;
}

void FOpenGLContext::UploadGeometry(const FOpenGLFrame& Frame)
{
	glBindVertexArray(VertexArray);
	glBindBuffer(GL_ARRAY_BUFFER, VertexBuffer);
	// New storage every time, the GPU may still read the last frame's.
	glBufferData(GL_ARRAY_BUFFER, Frame.Vertices.size() * sizeof(FOpenGLVertex), Frame.Vertices.data(), GL_STREAM_DRAW);
	glBufferData(GL_ELEMENT_ARRAY_BUFFER, Frame.Indices.size() * sizeof(uint32_t), Frame.Indices.data(), GL_STREAM_DRAW);
	State.BaseVertex = -1;
}

void FOpenGLContext::SetAttributes(int BaseVertex)
{
	if (State.BaseVertex == BaseVertex)
		return;
	State.BaseVertex = BaseVertex;
	const auto Attribute = [BaseVertex](GLuint Index, GLint Size, GLenum Type, size_t Offset)
	{
		glVertexAttribPointer(Index, Size, Type, Type == GL_UNSIGNED_BYTE, sizeof(FOpenGLVertex),
			reinterpret_cast<const void*>(BaseVertex * sizeof(FOpenGLVertex) + Offset));
	};
	Attribute(0, 4, GL_FLOAT, offsetof(FOpenGLVertex, Position));
	Attribute(1, 4, GL_UNSIGNED_BYTE, offsetof(FOpenGLVertex, Color));
	Attribute(2, 2, GL_FLOAT, offsetof(FOpenGLVertex, UV));
	Attribute(3, 2, GL_FLOAT, offsetof(FOpenGLVertex, UV2));
	Attribute(4, 2, GL_FLOAT, offsetof(FOpenGLVertex, UV3));
	Attribute(5, 2, GL_FLOAT, offsetof(FOpenGLVertex, UV4));
	Attribute(6, 2, GL_FLOAT, offsetof(FOpenGLVertex, UV5));
	Attribute(7, 2, GL_FLOAT, offsetof(FOpenGLVertex, UV6));
	Attribute(8, 2, GL_FLOAT, offsetof(FOpenGLVertex, UV7));
	Attribute(9, 2, GL_FLOAT, offsetof(FOpenGLVertex, UV8));
	Attribute(10, 4, GL_FLOAT, offsetof(FOpenGLVertex, ProjectorAttenuation));
	Attribute(11, 1, GL_FLOAT, offsetof(FOpenGLVertex, FogDepth));
	Attribute(12, 3, GL_FLOAT, offsetof(FOpenGLVertex, ReflectionDirection));
	Attribute(13, 2, GL_FLOAT, offsetof(FOpenGLVertex, UV9));
}

void FOpenGLContext::BeginPass(GLuint Framebuffer, const float* ClearColor)
{
	glBindFramebuffer(GL_FRAMEBUFFER, Framebuffer);
	// Clears obey the write masks.
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	glDepthMask(GL_TRUE);
	glStencilMask(0xff);
	State.ColorWriteEnable = State.DepthWrite = State.StencilTest = -1;
	glClearColor(ClearColor[0], ClearColor[1], ClearColor[2], ClearColor[3]);
	glClearDepthf(1.f);
	glClearStencil(0);
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
}

// Distortion samples what is drawn so far.
bool FOpenGLContext::CaptureScene(int ShaderType, int Width, int Height, bool FromSamples)
{
	glActiveTexture(GL_TEXTURE1);
	if (!Snapshot || SnapshotWidth != Width || SnapshotHeight != Height)
	{
		glDeleteTextures(1, &Snapshot);
		glGenTextures(1, &Snapshot);
		glBindTexture(GL_TEXTURE_2D, Snapshot);
		glTexStorage2D(GL_TEXTURE_2D, SceneSampleMip(Width, Height) + 1, GL_RGBA8, Width, Height);
		SnapshotWidth = Width;
		SnapshotHeight = Height;
	}
	glBindTexture(GL_TEXTURE_2D, Snapshot);
	State.Textures[1] = Snapshot;
	if (FromSamples)
	{
		BindSampleFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
		glBlitFramebuffer(0, 0, Width, Height, 0, 0, Width, Height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
		glBindFramebuffer(GL_DRAW_FRAMEBUFFER, Multisampled.Framebuffer);
	}
	else
		glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, Width, Height);
	if (NeedsSceneMips(ShaderType))
		glGenerateMipmap(GL_TEXTURE_2D);
	if (ShaderType == FIRST_SCREEN_EFFECT + SE_Levels && !RecordedSamples)
		RecordSceneSamples();
	return true;
}

// To get at a level of the snapshot.
void FOpenGLContext::BindSampleFramebuffer(GLenum Target, int Level)
{
	if (!SampleFramebuffer)
		glGenFramebuffers(1, &SampleFramebuffer);
	glBindFramebuffer(Target, SampleFramebuffer);
	glFramebufferTexture2D(Target, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, Snapshot, Level);
}

// Copies the smallest level of the snapshot to where a later frame can read it.
void FOpenGLContext::RecordSceneSamples()
{
	const int Level = SceneSampleMip(SnapshotWidth, SnapshotHeight);
	const int Width = std::max(SnapshotWidth >> Level, 1), Height = std::max(SnapshotHeight >> Level, 1);
	GLint Framebuffer = 0;
	glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &Framebuffer);
	if (!SampleBuffer)
	{
		glGenBuffers(1, &SampleBuffer);
		glBindBuffer(GL_PIXEL_PACK_BUFFER, SampleBuffer);
		glBufferData(GL_PIXEL_PACK_BUFFER, SCENE_SAMPLES * SCENE_SAMPLES * 4, nullptr, GL_STREAM_READ);
	}
	BindSampleFramebuffer(GL_READ_FRAMEBUFFER, Level);
	glBindBuffer(GL_PIXEL_PACK_BUFFER, SampleBuffer);
	glReadPixels(0, 0, Width, Height, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
	glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
	glBindFramebuffer(GL_READ_FRAMEBUFFER, Framebuffer);
	SampleFence = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
	RecordedSamples = size_t(Width) * Height * 4;
}

// Takes them once they are there, without waiting.
void FOpenGLContext::ReadSceneSamples()
{
	if (!RecordedSamples)
		return;
	const GLenum Status = glClientWaitSync(SampleFence, 0, 0);
	if (Status == GL_TIMEOUT_EXPIRED)
		return;
	glDeleteSync(SampleFence);
	SampleFence = nullptr;
	glBindBuffer(GL_PIXEL_PACK_BUFFER, SampleBuffer);
	if (const void* Mapped = glMapBufferRange(GL_PIXEL_PACK_BUFFER, 0, RecordedSamples, GL_MAP_READ_BIT))
	{
		SceneSamples.assign(static_cast<const uint8_t*>(Mapped), static_cast<const uint8_t*>(Mapped) + RecordedSamples);
		glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
	}
	glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
	RecordedSamples = 0;
}

// The levels are for the scene with the weapon in the hands, which is drawn between parts of the HUD.
static std::vector<FOpenGLDrawCall> SceneFirst(const std::vector<FOpenGLDrawCall>& Calls)
{
	std::vector<FOpenGLDrawCall> Result = Calls;
	const auto Last = std::find_if(Result.rbegin(), Result.rend(), [](const FOpenGLDrawCall& Call)
		{ return Call.ShaderType == FIRST_SCREEN_EFFECT + SE_Levels; });
	std::stable_partition(Result.begin(), Last.base(), [](const FOpenGLDrawCall& Call) { return Call.Layer == 0; });
	return Result;
}

static void Enable(GLenum Capability, bool On)
{
	if (On)
		glEnable(Capability);
	else
		glDisable(Capability);
}

void FOpenGLContext::SetDrawState(const FOpenGLDrawCall& Call)
{
	if (State.BlendMode != Call.BlendMode)
	{
		State.BlendMode = Call.BlendMode;
		Enable(GL_BLEND, Call.BlendMode != 0);
		GLenum Source = GL_ONE, Dest = GL_ZERO, SourceAlpha = GL_ONE, DestAlpha = GL_ZERO;
		switch (Call.BlendMode)
		{
		case 1: Source = GL_DST_COLOR; Dest = GL_SRC_COLOR; break;
		case 2: Source = GL_SRC_ALPHA; Dest = GL_ONE_MINUS_SRC_ALPHA; break;
		case 3: Dest = GL_ONE_MINUS_SRC_ALPHA; break;
		case 4: Dest = GL_ONE; break;
		case 5: Source = GL_ZERO; Dest = GL_ONE_MINUS_SRC_COLOR; break;
		case 6: Dest = GL_ONE_MINUS_SRC_COLOR; break;
		case 7: Source = GL_ZERO; Dest = GL_ONE; break;
		case 8: Source = SourceAlpha = GL_SRC_ALPHA; Dest = DestAlpha = GL_ONE; break;
		case 9: Source = GL_ONE_MINUS_DST_COLOR; Dest = GL_ONE_MINUS_SRC_COLOR; break;
		}
		glBlendFuncSeparate(Source, Dest, SourceAlpha, DestAlpha);
	}
	if (State.ColorWriteEnable != Call.ColorWriteEnable)
	{
		State.ColorWriteEnable = Call.ColorWriteEnable;
		const GLboolean Color = Call.ColorWriteEnable == 1 || Call.ColorWriteEnable == 2;
		glColorMask(Color, Color, Color, Call.ColorWriteEnable == 1 || Call.ColorWriteEnable == 3);
	}
	const int DepthTest = Call.DepthTest != 0, DepthWrite = Call.DepthWrite != 0;
	if (State.DepthTest != DepthTest || State.DepthWrite != DepthWrite)
	{
		State.DepthTest = DepthTest;
		State.DepthWrite = DepthWrite;
		// Without the test GL does not write depth either.
		Enable(GL_DEPTH_TEST, DepthTest || DepthWrite);
		glDepthFunc(DepthTest ? GL_LEQUAL : GL_ALWAYS);
		glDepthMask(DepthWrite);
	}
	if (State.CullMode != Call.CullMode)
	{
		State.CullMode = Call.CullMode;
		Enable(GL_CULL_FACE, Call.CullMode == 0 || Call.CullMode == 1);
		glCullFace(Call.CullMode == 1 ? GL_FRONT : GL_BACK);
	}
	if (State.DepthBias != Call.DepthBias)
	{
		State.DepthBias = Call.DepthBias;
		Enable(GL_POLYGON_OFFSET_FILL, Call.DepthBias != 0);
		glPolygonOffset(-5.f * Call.DepthBias / 65536.f, -1280.f * Call.DepthBias);
	}
	if (Call.StencilTest || State.StencilTest)
	{
		State.StencilTest = Call.StencilTest;
		Enable(GL_STENCIL_TEST, Call.StencilTest != 0);
		glStencilFunc(Call.StencilCompare, Call.StencilReference, Call.StencilCompareMask);
		glStencilOp(Call.StencilFail, Call.StencilDepthFail, Call.StencilPass);
		glStencilMask(Call.StencilWriteMask);
	}
}

void FOpenGLContext::BindTextures(const FOpenGLDrawCall& Call)
{
	static const FOpenGLSamplerState Linear;
	static const FOpenGLSamplerState Nearest = [] {
		FOpenGLSamplerState Result;
		Result.Filter = GL_NEAREST;
		Result.MaxLod = 0.f;
		Result.AddressU = Result.AddressV = GL_CLAMP_TO_EDGE;
		return Result;
	}();
	static const FOpenGLSamplerState Lightmap = [] {
		FOpenGLSamplerState Result;
		Result.AddressU = Result.AddressV = GL_CLAMP_TO_EDGE;
		return Result;
	}();
	const FOpenGLTexture* const Sources[NUM_TEXTURES] = {Call.Texture, Call.Texture2, Call.MaskTexture, Call.LightmapTexture, Call.SpecularTexture,
		Call.SelfIlluminationTexture, Call.SpecularMaskTexture, Call.OpacityTexture, Call.ReflectionCubeTexture, Call.CombinerTexture};
	const bool Terrain = Call.ShaderType == 1 || Call.ShaderType == 2 || Call.ShaderType == 100 || Call.ShaderType == 101;
	// A scene with fewer pixels than the window would otherwise show textures as if it was further away.
	const float SceneLodBias = Call.View >= 0 ? std::log2(SceneSettings.Scale) : 0.f;
	float LodBias[NUM_TEXTURES];
	for (int Index = 0; Index < NUM_TEXTURES; ++Index)
	{
		const bool Cube = Index == 8;
		const FOpenGLTexture* Source = Sources[Index];
		if (Cube && Source && !Source->Cube)
			Source = nullptr;
		const FOpenGLSamplerState* Sampling = Source ? &Source->SamplerState : &Linear;
		GLuint Name = Source ? Source->Texture : Cube ? WhiteCube : WhiteTexture->Texture;
		LodBias[Index] = Sampling->LodBias + SceneLodBias;
		if (Index == 1 && ReadsScene(Call.ShaderType))
		{
			Name = Snapshot;
			Sampling = IsScreenEffect(Call.ShaderType) ? &Lightmap : &Nearest;
			LodBias[Index] = 0.f;
		}
		else if (Index == 3 && Source && !Terrain)
		{
			Sampling = &Lightmap;
			LodBias[Index] = LightmapLodBias + SceneLodBias;
		}
		if (State.Textures[Index] != Name)
		{
			State.Textures[Index] = Name;
			glActiveTexture(GL_TEXTURE0 + Index);
			glBindTexture(Cube ? GL_TEXTURE_CUBE_MAP : GL_TEXTURE_2D, Name);
		}
		const GLuint Sampler = GetSampler(*Sampling, Cube);
		if (State.Samplers[Index] != Sampler)
		{
			State.Samplers[Index] = Sampler;
			glBindSampler(Index, Sampler);
		}
	}
	if (memcmp(State.LodBias, LodBias, sizeof(LodBias)))
	{
		memcpy(State.LodBias, LodBias, sizeof(LodBias));
		glUniform1fv(LodBiasLocation, NUM_TEXTURES, LodBias);
	}
	const int TextureFilter = !Call.Texture || Call.Texture->SamplerState.Filter == GL_NEAREST ? 0 : Call.Movie ? 2 : Call.Layer == 0 ? (ReadsScene(Call.ShaderType) ? 0 : WorldFilter) : OverlayFilter;
	if (State.TextureFilter != TextureFilter)
	{
		State.TextureFilter = TextureFilter;
		glUniform1i(TextureFilterLocation, TextureFilter);
	}
}

void FOpenGLContext::SetMaterial(const FOpenGLDrawCall& Call, bool Lit, int Width, int Height, float ScaleX)
{
	const bool Fog = Call.FogEnabled && !ReadsScene(Call.ShaderType);
	float Constants[32] = {Call.Tint[0], Call.Tint[1], Call.Tint[2], Call.Tint[3],
		Call.AlphaTest ? Call.AlphaRef : -1.f, Call.Texture ? 1.f : 0.f, float(Call.CombineOperation), Call.ModulateScale,
		float(Call.AlphaOperation), 0.f, Call.MaskTexture ? 1.f : 0.f, Call.InvertMask ? 1.f : 0.f,
		Call.LightmapTexture ? 1.f : 0.f, Call.LightmapScale, Call.LightingOnly ? 1.f : 0.f, float(Call.ShaderType),
		Call.ShaderColor[0], Call.ShaderColor[1], Call.ShaderColor[2], Call.ShaderColor[3],
		float(Call.MaterialFlags), Call.Specularity, float(Call.ProjectionCount), float(Call.ProjectorMode),
		Call.OpacityShifted ? 3.f : Call.OpacityTexture ? 1.f : Call.OpacityScale != 1.f ? 2.f : 0.f, Call.OpacityScale, float(Call.DetailEnabled), Fog ? Call.FogStart : 0.f,
		Fog ? Call.FogEnd : Call.DistortionAmount * Height / DISTORTION_HEIGHT, 1.f / Width, 1.f / Height, float(Call.TerrainLayerCount)};
	if (Call.MaterialFlags & OMF_Combiner)
		std::copy(Call.CombinerSteps, Call.CombinerSteps + MAX_COMBINER_STEPS, &Constants[16]);
	glUniform4fv(MaterialConstants, 8, Constants);
	glUniform1ui(FogColorBits, Call.FogColor);
	const int OcclusionStep = Lit && OcclusionRendered && Call.Occluded ? (AntiAliasing == AA_SSAA ? 2 : 1) : 0;
	if (State.OcclusionStep != OcclusionStep)
	{
		State.OcclusionStep = OcclusionStep;
		glUniform1i(OcclusionStepLocation, OcclusionStep);
	}
}

bool FOpenGLContext::DrawFrame(const FOpenGLFrame& Frame, EPass Pass, int Width, int Height, float ScaleX, float ScaleY)
{
	if (Frame.Vertices.empty())
		return true;
	GLuint Program = PrimitiveProgram;
	glUseProgram(Program);
	glBindVertexArray(VertexArray);
	// One query for each row of draw calls that show the same object.
	std::vector<std::pair<int, GLuint>> HitQueries;
	const auto SetHit = [&](int Hit)
	{
		const int Current = HitQueries.empty() ? -1 : HitQueries.back().first;
		if (Hit == Current)
			return;
		if (Current >= 0)
			glEndQuery(GL_ANY_SAMPLES_PASSED);
		HitQueries.emplace_back(Hit, 0);
		if (Hit < 0)
			return;
		glGenQueries(1, &HitQueries.back().second);
		glBeginQuery(GL_ANY_SAMPLES_PASSED, HitQueries.back().second);
	};
	int ActiveQuery = -1;
	const auto StartQuery = [&](int Query)
	{
		if (Query >= NUM_QUERIES)
			return;
		ActiveQuery = Query;
		if (!Queries[Query].Name)
			glGenQueries(1, &Queries[Query].Name);
		glBeginQuery(GL_ANY_SAMPLES_PASSED, Queries[Query].Name);
		Queries[Query].State = QUERY_Issued;
	};
	const auto EndQuery = [&]
	{
		glEndQuery(GL_ANY_SAMPLES_PASSED);
		ActiveQuery = -1;
	};
	const bool Everything = Pass == PASS_All || Pass == PASS_Hits;
	const std::vector<FOpenGLDrawCall> Sorted = Everything ? SceneFirst(Frame.DrawCalls) : std::vector<FOpenGLDrawCall>();
	for (const FOpenGLDrawCall& Call : Everything ? Sorted : Frame.DrawCalls)
	{
		if (!Everything && (Call.Layer == 0) != (Pass != PASS_Overlay))
			continue;
		if (Pass == PASS_Depth)
		{
			// Everything that changes depth, and the stencil marks other draw calls of the scene are cut with.
			const bool Marks = Call.StencilTest && (Call.StencilPass != GL_KEEP || Call.StencilDepthFail != GL_KEEP || Call.StencilFail != GL_KEEP);
			if (!Call.DepthWrite && !Marks)
				continue;
		}
		else if (Pass == PASS_Hits)
			SetHit(Call.ColorWriteEnable ? Call.Hit : -1);
		else if (ReadsScene(Call.ShaderType) && !CaptureScene(Call.ShaderType, Width, Height, Pass == PASS_Scene && Multisampled.Framebuffer))
			return false;
		if (Pass != PASS_Depth && Pass != PASS_Hits && ActiveQuery < 0 && (Call.OcclusionQueryStart >= 0 || Call.OcclusionQuery >= 0))
			StartQuery(Call.OcclusionQueryStart >= 0 ? Call.OcclusionQueryStart : Call.OcclusionQuery);
		int Viewport[4] = {0, 0, Width, Height};
		if (Call.Viewport[2] > 0.f && Call.Viewport[3] > 0.f)
			for (int Axis = 0; Axis < 2; ++Axis)
			{
				const float AxisScale = Axis ? ScaleY : ScaleX;
				Viewport[Axis] = int(std::lround(Call.Viewport[Axis] * AxisScale));
				Viewport[Axis + 2] = int(std::lround((Call.Viewport[Axis] + Call.Viewport[Axis + 2]) * AxisScale)) - Viewport[Axis];
			}
		if (Pass == PASS_Hits)
		{
			if (Call.Viewport[2] <= 0.f || Call.Viewport[3] <= 0.f)
			{
				Viewport[2] = Main.Width;
				Viewport[3] = Main.Height;
			}
			Viewport[0] -= HitOrigin[0];
			Viewport[1] -= HitOrigin[1];
		}
		if (Call.ClearDepth || Call.ClearStencil)
		{
			glEnable(GL_SCISSOR_TEST);
			glScissor(Viewport[0], Viewport[1], Viewport[2], Viewport[3]);
			glDepthMask(GL_TRUE);
			glStencilMask(0xff);
			State.DepthWrite = State.StencilTest = -1;
			glClearDepthf(Call.ClearDepthValue);
			glClearStencil(Call.ClearStencilValue);
			glClear((Call.ClearDepth ? GL_DEPTH_BUFFER_BIT : 0) | (Call.ClearStencil ? GL_STENCIL_BUFFER_BIT : 0));
			glDisable(GL_SCISSOR_TEST);
		}
		else
		{
			SetDrawState(Call);
			// Without an alpha test the depth pass needs no color.
			const bool DepthOnly = Pass == PASS_Depth && !Call.AlphaTest;
			if (Program != (DepthOnly ? DepthProgram : PrimitiveProgram))
			{
				Program = DepthOnly ? DepthProgram : PrimitiveProgram;
				glUseProgram(Program);
			}
			if (!DepthOnly)
				BindTextures(Call);
			if (memcmp(State.Viewport, Viewport, sizeof(Viewport)))
			{
				memcpy(State.Viewport, Viewport, sizeof(Viewport));
				glViewport(Viewport[0], Viewport[1], Viewport[2], Viewport[3]);
			}
			if (!DepthOnly)
				SetMaterial(Call, Pass != PASS_Depth && Pass != PASS_Hits, Width, Height, ScaleX);
			const GLenum Mode = Call.Topology ? GL_LINES : GL_TRIANGLES;
			if (Call.IndexCount)
			{
				const void* Offset = reinterpret_cast<const void*>(Call.FirstIndex * sizeof(uint32_t));
				SetAttributes(DrawElementsBaseVertex ? 0 : Call.FirstVertex);
				if (DrawElementsBaseVertex && Call.FirstVertex)
					DrawElementsBaseVertex(Mode, Call.IndexCount, GL_UNSIGNED_INT, Offset, Call.FirstVertex);
				else
					glDrawElements(Mode, Call.IndexCount, GL_UNSIGNED_INT, Offset);
			}
			else if (Call.VertexCount)
			{
				SetAttributes(0);
				glDrawArrays(Mode, Call.FirstVertex, Call.VertexCount);
			}
		}
		if (ActiveQuery >= 0 && Call.OcclusionQuery == ActiveQuery)
			EndQuery();
	}
	if (ActiveQuery >= 0)
		EndQuery();
	if (Pass != PASS_Hits)
		return true;
	SetHit(-1);
	for (const auto& [Hit, Query] : HitQueries)
	{
		GLuint Seen = 0;
		if (Query)
			glGetQueryObjectuiv(Query, GL_QUERY_RESULT, &Seen);
		glDeleteQueries(1, &Query);
		if (!Seen)
			continue;
		if (size_t(Hit) >= VisibleHits->size())
			VisibleHits->resize(Hit + 1);
		(*VisibleHits)[Hit] = 1;
	}
	return true;
}

bool FOpenGLContext::FindVisibleHits(const FOpenGLFrame& Frame, int X, int Y, int Width, int Height, std::vector<uint8_t>& Visible)
{
	Visible.clear();
	if (!Context || Width <= 0 || Height <= 0)
		return Fail("Nothing to look for hits in");
	if ((Hits.Width != Width || Hits.Height != Height) && !CreateFramebuffer(Hits, Width, Height, GL_RGBA8, true))
	{
		DestroyFramebuffer(Hits);
		return Fail("Incomplete framebuffer");
	}
	UploadTextures();
	UploadGeometry(Frame);
	BeginPass(Hits.Framebuffer, Frame.ClearColor);
	OcclusionRendered = false;
	HitOrigin[0] = X;
	HitOrigin[1] = Y;
	VisibleHits = &Visible;
	const bool Result = DrawFrame(Frame, PASS_Hits, Width, Height);
	VisibleHits = nullptr;
	return Result;
}

bool FOpenGLContext::RenderToTexture(const FOpenGLTexture* Target, const FOpenGLFrame& Frame)
{
	if (!Context || !Target || !Target->RenderTarget)
		return Fail("Invalid offscreen render target");
	UploadTextures();
	UploadGeometry(Frame);
	BeginPass(Target->Framebuffer, Frame.ClearColor);
	OcclusionRendered = false;
	return DrawFrame(Frame, PASS_All, Target->Width, Target->Height);
}

void FOpenGLContext::BeginPost(const FOpenGLFramebuffer& Target, bool WriteDepth)
{
	glBindFramebuffer(GL_FRAMEBUFFER, Target.Framebuffer);
	glBindVertexArray(EmptyVertexArray);
	glViewport(0, 0, Target.Width, Target.Height);
	glDisable(GL_BLEND);
	glDisable(GL_CULL_FACE);
	glDisable(GL_STENCIL_TEST);
	glDisable(GL_POLYGON_OFFSET_FILL);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	Enable(GL_DEPTH_TEST, WriteDepth);
	glDepthMask(WriteDepth);
	glDepthFunc(GL_ALWAYS);
}

void FOpenGLContext::EndPost()
{
	const int BaseVertex = State.BaseVertex;
	ResetStateCache();
	State.BaseVertex = BaseVertex;
}

static FOpenGLSamplerState GetPostSampler(GLenum Filter)
{
	FOpenGLSamplerState Result;
	Result.AddressU = Result.AddressV = GL_CLAMP_TO_EDGE;
	Result.Filter = Result.MipmapMode = Filter;
	return Result;
}

void FOpenGLContext::DrawPost(const FPost& Post, const FOpenGLFramebuffer& Target, const FOpenGLFramebuffer& Color, GLuint Depth, int Stage)
{
	// The picture becomes the one of the window here, and with a scene of its own size its depth too.
	const bool WriteDepth = &Target == &Main && Depth != Main.DepthTexture;
	BeginPost(Target, WriteDepth);
	if (WriteDepth)
	{
		glStencilMask(0xff);
		glClearStencil(0);
		glClear(GL_STENCIL_BUFFER_BIT);
	}
	glUseProgram(Post.Program);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, Color.Texture);
	glBindSampler(0, GetSampler(GetPostSampler(GL_LINEAR), false));
	glActiveTexture(GL_TEXTURE1);
	glBindTexture(GL_TEXTURE_2D, WriteDepth ? Depth : WhiteTexture->Texture);
	glBindSampler(1, GetSampler(GetPostSampler(GL_NEAREST), false));
	glUniform2f(Post.InvOutputResolution, 1.f / Target.Width, 1.f / Target.Height);
	glUniform2f(Post.InvSceneResolution, 1.f / Color.Width, 1.f / Color.Height);
	glUniform1i(Post.Stage, Stage);
	glDrawArrays(GL_TRIANGLES, 0, 3);
}

// The scene to Main, on which the HUD follows.
void FOpenGLContext::Resolve()
{
	if (Multisampled.Framebuffer)
	{
		glBindFramebuffer(GL_DRAW_FRAMEBUFFER, Scene.Framebuffer ? Scene.Framebuffer : Main.Framebuffer);
		glBlitFramebuffer(0, 0, Multisampled.Width, Multisampled.Height, 0, 0, Multisampled.Width, Multisampled.Height,
			GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT, GL_NEAREST);
		if (!Scene.Framebuffer)
		{
			glBindFramebuffer(GL_FRAMEBUFFER, Main.Framebuffer);
			return;
		}
	}
	const FOpenGLFramebuffer* Color = &Scene;
	const bool Filtered = AntiAliasing == AA_FXAA || AntiAliasing == AA_SSAA;
	const bool Scaled = Resolved.Framebuffer || !Filtered;
	if (Filtered)
	{
		DrawPost(AntiAliasing == AA_SSAA ? SSAA : FXAA, Scaled ? Resolved : Main, *Color, Scene.DepthTexture);
		Color = &Resolved;
	}
	if (Scaled && Upscaled.Framebuffer)
	{
		DrawPost(Upscale, Upscaled, *Color, 0, 1);
		DrawPost(Upscale, Main, Upscaled, Scene.DepthTexture, 2);
	}
	else if (Scaled)
		DrawPost(Upscale, Main, *Color, Scene.DepthTexture, 0);
	EndPost();
}

// Depth of the scene, and from it the light that corners do not get. A frame without a world has nothing to occlude.
void FOpenGLContext::RenderOcclusion(const FOpenGLFrame& Frame)
{
	// Sky and first person weapon may have cameras of their own. The one most of the picture is drawn with counts.
	std::vector<FOpenGLView> Views;
	for (const FOpenGLView& View : Frame.Views)
	{
		if (!View.Indices)
			continue;
		const auto Same = std::find_if(Views.begin(), Views.end(), [&View](const FOpenGLView& Other)
			{ return std::equal(View.Viewport, View.Viewport + 4, Other.Viewport); });
		if (Same == Views.end())
			Views.push_back(View);
		else if (Same->Indices < View.Indices)
			*Same = View;
	}
	OcclusionRendered = false;
	if (Views.empty() || !SceneDepth.Framebuffer)
		return;
	const int Width = SceneDepth.Width, Height = SceneDepth.Height;
	const float ScaleX = float(Width) / Main.Width, ScaleY = float(Height) / Main.Height;
	BeginPass(SceneDepth.Framebuffer, Frame.ClearColor);
	DrawFrame(Frame, PASS_Depth, Width, Height, ScaleX, ScaleY);

	BeginPost(OcclusionDistance, false);
	// Splitscreen views leave no gap, but what no view covers must not darken anything.
	const float Lit[] = {1.f, 60000.f, 0.f, 0.f};
	glClearBufferfv(GL_COLOR, 0, Lit);
	glUseProgram(Occlusion.Program);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, SceneDepth.DepthTexture);
	glBindSampler(0, GetSampler(GetPostSampler(GL_NEAREST), false));
	glEnable(GL_SCISSOR_TEST);
	for (const FOpenGLView& View : Views)
	{
		const auto& Projection = View.Projection;
		const float W = Projection[2][3];
		const float X = std::round(View.Viewport[0] * ScaleX), Y = std::round(View.Viewport[1] * ScaleY);
		const float ViewWidth = std::min(std::round(View.Viewport[2] * ScaleX), Width - X);
		const float ViewHeight = std::min(std::round(View.Viewport[3] * ScaleY), Height - Y);
		if (W == 0.f || Projection[0][0] == 0.f || Projection[1][1] == 0.f || X < 0.f || Y < 0.f || ViewWidth < 1.f || ViewHeight < 1.f)
			continue;
		// Rows of the picture go down, Y of the camera goes up.
		const float Constants[12] = {X, Y, ViewWidth, ViewHeight,
			W / Projection[0][0], W / Projection[1][1], Projection[2][0] / W, -Projection[2][1] / W,
			Projection[3][2] / W, Projection[2][2] / W, OcclusionRadius, OcclusionStrength};
		glScissor(int(X), int(Y), int(ViewWidth), int(ViewHeight));
		glUniform4fv(Occlusion.View, 3, Constants);
		glDrawArrays(GL_TRIANGLES, 0, 3);
	}
	glDisable(GL_SCISSOR_TEST);

	BeginPost(Occluded, false);
	glUseProgram(OcclusionBlur.Program);
	glBindTexture(GL_TEXTURE_2D, OcclusionDistance.Texture);
	glDrawArrays(GL_TRIANGLES, 0, 3);
	glActiveTexture(GL_TEXTURE0 + NUM_TEXTURES);
	glBindTexture(GL_TEXTURE_2D, Occluded.Texture);
	glBindSampler(NUM_TEXTURES, GetSampler(GetPostSampler(GL_NEAREST), false));
	EndPost();
	OcclusionRendered = true;
}

bool FOpenGLContext::Render(const FOpenGLFrame& Frame, bool Show)
{
	if (!Context)
		return Fail("OpenGL ES is not initialized");
	ReadSceneSamples();
	UploadTextures();
	UploadGeometry(Frame);
	RenderOcclusion(Frame);
	bool Drawn;
	const FOpenGLFramebuffer& Target = Multisampled.Framebuffer ? Multisampled : Scene;
	if (Target.Framebuffer)
	{
		BeginPass(Target.Framebuffer, Frame.ClearColor);
		Drawn = DrawFrame(Frame, PASS_Scene, Target.Width, Target.Height, float(Target.Width) / Main.Width, float(Target.Height) / Main.Height);
		Resolve();
		Drawn = Drawn && DrawFrame(Frame, PASS_Overlay, Main.Width, Main.Height);
	}
	else
	{
		BeginPass(Main.Framebuffer, Frame.ClearColor);
		Drawn = DrawFrame(Frame, PASS_All, Main.Width, Main.Height);
	}
	if (Show)
		Present();
	DestroyReleasedTextures();
	++FrameCount;
	if (const GLenum Code = glGetError())
	{
		Error = "OpenGL ES error " + std::to_string(Code);
		return false;
	}
	return Drawn;
}

void FOpenGLContext::Present()
{
	int Width = Main.Width, Height = Main.Height;
	SDL_GetWindowSizeInPixels(Window, &Width, &Height);
	glBindFramebuffer(GL_READ_FRAMEBUFFER, Main.Framebuffer);
	glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	State.ColorWriteEnable = -1;
	glBlitFramebuffer(0, 0, Main.Width, Main.Height, 0, Height, Width, 0, GL_COLOR_BUFFER_BIT,
		Width == Main.Width && Height == Main.Height ? GL_NEAREST : GL_LINEAR);
	// Where the window has an alpha after all, the one of the scene would let the desktop through.
	glBindFramebuffer(GL_FRAMEBUFFER, 0);
	glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_TRUE);
	glClearColor(0.f, 0.f, 0.f, 1.f);
	glClear(GL_COLOR_BUFFER_BIT);
	SDL_GL_SwapWindow(Window);
	// Waiting for the previous frame keeps the driver from queueing more, each queued frame is input lag.
	if (FrameFence)
	{
		glClientWaitSync(FrameFence, GL_SYNC_FLUSH_COMMANDS_BIT, 100000000);
		glDeleteSync(FrameFence);
	}
	FrameFence = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
	if (PacePresents)
		PaceFrame();
}

static void ReadFramebuffer(GLuint Framebuffer, int Width, int Height, std::vector<uint8_t>& Output)
{
	Output.resize(size_t(Width) * Height * 4);
	glBindFramebuffer(GL_FRAMEBUFFER, Framebuffer);
	glReadPixels(0, 0, Width, Height, GL_RGBA, GL_UNSIGNED_BYTE, Output.data());
	for (size_t Index = 0; Index < Output.size(); Index += 4)
		std::swap(Output[Index], Output[Index + 2]);
}

bool FOpenGLContext::ReadPixels(std::vector<uint8_t>& Output)
{
	Output.clear();
	if (!Context)
		return Fail("OpenGL ES is not initialized");
	ReadFramebuffer(Main.Framebuffer, Main.Width, Main.Height, Output);
	return true;
}

bool FOpenGLContext::ReadTargetPixels(const FOpenGLTexture* Target, std::vector<uint8_t>& Output)
{
	Output.clear();
	if (!Context || !Target || !Target->Framebuffer)
		return Fail("Invalid target readback");
	ReadFramebuffer(Target->Framebuffer, Target->Width, Target->Height, Output);
	return true;
}

bool FOpenGLContext::BeginOcclusionQuery(uint32_t Query)
{
	if (!Context || Query >= Queries.size())
		return false;
	Queries[Query].State = QUERY_Recorded;
	return true;
}

// ES only tells whether anything was visible, which is all the engine asks.
bool FOpenGLContext::GetOcclusionQueryResults(uint32_t Query, uint64_t& Pixels)
{
	if (!Context || Query >= Queries.size() || Queries[Query].State != QUERY_Issued)
		return false;
	GLuint Available = 0, Visible = 0;
	glGetQueryObjectuiv(Queries[Query].Name, GL_QUERY_RESULT_AVAILABLE, &Available);
	if (!Available)
		return false;
	glGetQueryObjectuiv(Queries[Query].Name, GL_QUERY_RESULT, &Visible);
	Pixels = Visible;
	Queries[Query].State = QUERY_Idle;
	return true;
}

void FOpenGLContext::Shutdown()
{
	if (Context)
	{
		for (auto* List : {&Textures, &Released[0], &Released[1]})
			for (const auto& Texture : *List)
				DestroyTexture(*Texture);
		for (FOpenGLFramebuffer* Buffer : {&Main, &Hits, &Multisampled, &Scene, &Resolved, &Upscaled, &SceneDepth, &OcclusionDistance, &Occluded})
			DestroyFramebuffer(*Buffer);
		glDeleteTextures(1, &Snapshot);
		glDeleteTextures(1, &WhiteCube);
		glDeleteFramebuffers(1, &SampleFramebuffer);
		glDeleteBuffers(1, &SampleBuffer);
		if (SampleFence)
			glDeleteSync(SampleFence);
		for (const auto& Sampler : Samplers)
			glDeleteSamplers(1, &Sampler.second);
		for (const FQuery& Query : Queries)
			glDeleteQueries(1, &Query.Name);
		if (FrameFence)
			glDeleteSync(FrameFence);
		glDeleteBuffers(1, &VertexBuffer);
		glDeleteBuffers(1, &IndexBuffer);
		glDeleteVertexArrays(1, &VertexArray);
		glDeleteVertexArrays(1, &EmptyVertexArray);
		glDeleteProgram(PrimitiveProgram);
		glDeleteProgram(DepthProgram);
		for (const FPost* Post : {&FXAA, &SSAA, &Upscale, &Occlusion, &OcclusionBlur})
			glDeleteProgram(Post->Program);
		SDL_GL_DestroyContext(Context);
	}
	Context = nullptr;
	Window = nullptr;
	Textures.clear();
	PendingTextures.clear();
	Released[0].clear();
	Released[1].clear();
	Samplers.clear();
	Queries.clear();
	FrameFence = nullptr;
	PrimitiveProgram = DepthProgram = 0;
	FXAA = SSAA = Upscale = Occlusion = OcclusionBlur = FPost();
	VertexArray = EmptyVertexArray = VertexBuffer = IndexBuffer = 0;
	WhiteTexture = BlackTexture = nullptr;
	Snapshot = WhiteCube = 0;
	SnapshotWidth = SnapshotHeight = 0;
	SampleFramebuffer = SampleBuffer = 0;
	RecordedSamples = 0;
	SampleFence = nullptr;
	Main = Multisampled = Scene = Resolved = Upscaled = SceneDepth = OcclusionDistance = Occluded = FOpenGLFramebuffer();
	OcclusionRendered = false;
}

bool OpenGLSaveBMP(const char* Filename, int Width, int Height, const void* Pixels)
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

const FOpenGLTexture* FOpenGLContext::CreateCompressedTexture(int Width, int Height, GLenum Format, const void* Pixels, size_t Size, int Revision, const FOpenGLSamplerState& SamplerState)
{
	if (Format != GL_COMPRESSED_RGB_S3TC_DXT1_EXT && Format != GL_COMPRESSED_RGBA_S3TC_DXT1_EXT && Format != GL_COMPRESSED_RGBA_S3TC_DXT3_EXT && Format != GL_COMPRESSED_RGBA_S3TC_DXT5_EXT &&
		!(BC7Textures && Format == GL_COMPRESSED_RGBA_BPTC_UNORM_EXT))
	{
		Error = "Unsupported compressed texture format";
		return nullptr;
	}
	size_t Expected = size_t((Width + 3) / 4) * ((Height + 3) / 4) * ((Format == GL_COMPRESSED_RGB_S3TC_DXT1_EXT || Format == GL_COMPRESSED_RGBA_S3TC_DXT1_EXT) ? 8 : 16);
	if (Width <= 0 || Height <= 0 || !Pixels || Size != Expected)
	{
		Error = "Invalid compressed texture upload dimensions";
		return nullptr;
	}
	const FOpenGLTexture* Result = CreateTexture(Width, Height, Pixels, Size, Revision, SamplerState);
	if (Result)
		const_cast<FOpenGLTexture*>(Result)->Format = Format;
	return Result;
}

const FOpenGLTexture* FOpenGLContext::CreateTexture(int Width, int Height, const void* Pixels, size_t Size, int Revision, const FOpenGLSamplerState& SamplerState)
{
	size_t Blocks = size_t((Width + 3) / 4) * ((Height + 3) / 4);
	if (Width <= 0 || Height <= 0 || !Pixels ||
		(Size != size_t(Width) * Height * 4 && Size != Blocks * 8 && Size != Blocks * 16))
	{
		Error = "Invalid texture upload dimensions";
		return nullptr;
	}
	std::unique_ptr<FOpenGLTexture> Texture(new FOpenGLTexture);
	Texture->Width = Width;
	Texture->Height = Height;
	Texture->Revision = Revision;
	Texture->SamplerState = SamplerState;
	Texture->Pixels.resize(Size);
	memcpy(Texture->Pixels.data(), Pixels, Size);
	FOpenGLTexture* Result = Texture.get();
	Textures.push_back(std::move(Texture));
	PendingTextures.push_back(Result);
	return Result;
}

const FOpenGLTexture* FOpenGLContext::CreateCubeTexture(int Width, const std::array<std::vector<std::vector<uint8_t>>, 6>& FaceMips, int Revision,
	const FOpenGLSamplerState& SamplerState)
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
	std::unique_ptr<FOpenGLTexture> Texture(new FOpenGLTexture);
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
	FOpenGLTexture* Result = Texture.get();
	Textures.push_back(std::move(Texture));
	PendingTextures.push_back(Result);
	return Result;
}

bool FOpenGLContext::AddTextureMips(const FOpenGLTexture* Texture, const std::vector<std::vector<uint8_t>>& Mips)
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
		const size_t BlockBytes = Texture->Format == GL_COMPRESSED_RGB_S3TC_DXT1_EXT || Texture->Format == GL_COMPRESSED_RGBA_S3TC_DXT1_EXT ? 8 : 16;
		const size_t Expected = Texture->Format == GL_BGRA_EXT ? size_t(Width) * Height * 4
			: size_t((Width + 3) / 4) * ((Height + 3) / 4) * BlockBytes;
		if (Mips[Level].size() != Expected)
		{
			Error = "Invalid texture mip dimensions";
			return false;
		}
		if (Level)
			Additional.insert(Additional.end(), Mips[Level].begin(), Mips[Level].end());
	}
	FOpenGLTexture* Updated = const_cast<FOpenGLTexture*>(Texture);
	Updated->AdditionalMips = std::move(Additional);
	Updated->MipCount = Mips.size();
	return true;
}

bool FOpenGLContext::UpdateTexture(const FOpenGLTexture* Texture, int Width, int Height, const void* Pixels, size_t Size, int Revision)
{
	if (!Texture || Width <= 0 || Height <= 0 || !Pixels || Size != size_t(Width) * Height * 4 ||
		Texture->Width != Width || Texture->Height != Height || Texture->Format != GL_BGRA_EXT || Texture->MipCount != 1)
	{
		Error = "Invalid streaming texture update";
		return false;
	}
	FOpenGLTexture* Updated = const_cast<FOpenGLTexture*>(Texture);
	Updated->Pixels.assign(static_cast<const uint8_t*>(Pixels), static_cast<const uint8_t*>(Pixels) + Size);
	Updated->Revision = Revision;
	if (std::find(PendingTextures.begin(), PendingTextures.end(), Updated) == PendingTextures.end())
		PendingTextures.push_back(Updated);
	return true;
}

const FOpenGLTexture* FOpenGLContext::CreateRenderTarget(int Width, int Height)
{
	if (Width <= 0 || Height <= 0)
	{
		Error = "Invalid render-target dimensions";
		return nullptr;
	}
	std::unique_ptr<FOpenGLTexture> Texture(new FOpenGLTexture);
	Texture->Width = Width;
	Texture->Height = Height;
	Texture->RenderTarget = true;
	Texture->SamplerState.AddressU = GL_CLAMP_TO_EDGE;
	Texture->SamplerState.AddressV = GL_CLAMP_TO_EDGE;
	FOpenGLTexture* Result = Texture.get();
	Textures.push_back(std::move(Texture));
	PendingTextures.push_back(Result);
	return Result;
}

void FOpenGLContext::PaceFrame()
{
	const SDL_DisplayMode* Mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(Window));
	const double Rate = Mode && Mode->refresh_rate > 0.f ? Mode->refresh_rate : 60.0;
	const uint64_t Interval = static_cast<uint64_t>(SDL_NS_PER_SECOND / Rate);
	const uint64_t Now = SDL_GetTicksNS();
	if (NextFrameTime + Interval < Now)
		NextFrameTime = Now;
	else if (NextFrameTime > Now)
		SDL_DelayPrecise(NextFrameTime - Now);
	NextFrameTime += Interval;
}
