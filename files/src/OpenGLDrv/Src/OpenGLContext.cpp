// OpenGL ES 3 executor of the frames FVulkanRenderInterface builds.
//
// Started from OpenGLDrv of the UT2004 source port, https://github.com/K-Adam/UT2004 (commit
// 0f3cb76, Mozilla Public License 2.0): context setup, framebuffers, sampler objects, program
// building, the GL state cache and the frame fence. Modified for Avaris: draws come as the flattened
// draw calls of the Vulkan renderer with its shaders, which cover the UC2 materials.
//
// Every framebuffer holds the top row first, like Direct3D and Vulkan, because the shared vertex
// shader flips Y. Present turns the picture around for the window.

#include "OpenGLContext.h"

#include <algorithm>
#include <cstring>

#include "PrimitiveVertES.h"
#include "PrimitiveFragES.h"
#include "PostVertES.h"
#include "FXAAFragES.h"
#include "SSAAFragES.h"

void FOpenGLContext::SetWindowAttributes()
{
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
	SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);
	SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
	SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);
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
	const char* Version = reinterpret_cast<const char*>(glGetString(GL_VERSION));
	if (!Version || strncmp(Version, "OpenGL ES 3", 11))
		return Fail("No OpenGL ES 3 context");
	const char* Renderer = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
	DeviceName = std::string(Renderer ? Renderer : "unknown") + ", " + Version;
	if (!SDL_GL_ExtensionSupported("GL_EXT_texture_compression_s3tc"))
		return Fail("The driver has no S3TC texture compression, which the game's textures use");
	// Without it every base vertex change respecifies the attributes.
	if (SDL_GL_ExtensionSupported("GL_OES_draw_elements_base_vertex"))
		DrawElementsBaseVertex = reinterpret_cast<PFNGLDRAWELEMENTSBASEVERTEXOESPROC>(SDL_GL_GetProcAddress("glDrawElementsBaseVertexOES"));
	else if (SDL_GL_ExtensionSupported("GL_EXT_draw_elements_base_vertex"))
		DrawElementsBaseVertex = reinterpret_cast<PFNGLDRAWELEMENTSBASEVERTEXOESPROC>(SDL_GL_GetProcAddress("glDrawElementsBaseVertexEXT"));

	PrimitiveProgram = CompileProgram(PrimitiveVertES, PrimitiveFragES);
	FXAAProgram = CompileProgram(PostVertES, FXAAFragES);
	SSAAProgram = CompileProgram(PostVertES, SSAAFragES);
	if (!PrimitiveProgram || !FXAAProgram || !SSAAProgram)
		return false;
	static const char* const SamplerNames[NUM_TEXTURES] = {"Texture", "Texture2", "MaskTexture", "LightmapTexture", "SpecularTexture",
		"SelfIlluminationTexture", "SpecularMaskTexture", "OpacityTexture", "ReflectionCubeTexture"};
	glUseProgram(PrimitiveProgram);
	for (int Index = 0; Index < NUM_TEXTURES; ++Index)
		glUniform1i(glGetUniformLocation(PrimitiveProgram, SamplerNames[Index]), Index);
	MaterialConstants = glGetUniformLocation(PrimitiveProgram, "MaterialConstants");
	FogColorBits = glGetUniformLocation(PrimitiveProgram, "FogColorBits");
	LodBiasLocation = glGetUniformLocation(PrimitiveProgram, "LodBias");
	glUseProgram(SSAAProgram);
	glUniform1i(glGetUniformLocation(SSAAProgram, "DepthTexture"), 1);

	glGenVertexArrays(1, &EmptyVertexArray);
	glGenVertexArrays(1, &VertexArray);
	glGenBuffers(1, &VertexBuffer);
	glGenBuffers(1, &IndexBuffer);
	glBindVertexArray(VertexArray);
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, IndexBuffer);
	for (GLuint Index = 0; Index <= 12; ++Index)
		glEnableVertexAttribArray(Index);
	glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
	glPixelStorei(GL_PACK_ALIGNMENT, 1);
	glFrontFace(GL_CW);

	const uint8_t White[] = {255, 255, 255, 255};
	WhiteTexture = CreateTexture(1, 1, White, sizeof(White), 0);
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

GLuint FOpenGLContext::CompileShader(GLenum Type, const char* Source)
{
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

GLuint FOpenGLContext::CompileProgram(const char* VertexSource, const char* FragmentSource)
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

GLuint FOpenGLContext::GetSampler(const FVulkanSamplerState& Source, bool Cube)
{
	const bool Nearest = Source.Filter == VK_FILTER_NEAREST;
	const bool MipNearest = Source.MipmapMode == VK_SAMPLER_MIPMAP_MODE_NEAREST;
	const bool ClampU = Cube || Source.AddressU == VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	const bool ClampV = Cube || Source.AddressV == VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	const uint32_t MaxLod = Source.MaxLod >= 0.f ? uint32_t(std::min(Source.MaxLod, 100.f) * 16.f) + 1 : 0;
	GLuint& Sampler = Samplers[Nearest | MipNearest << 1 | ClampU << 2 | ClampV << 3 | MaxLod << 4];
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
	return Sampler;
}

void FOpenGLContext::CreateFramebuffer(FOpenGLFramebuffer& Buffer, int Width, int Height, GLuint SharedDepth)
{
	DestroyFramebuffer(Buffer);
	Buffer.Width = Width;
	Buffer.Height = Height;
	Buffer.OwnsDepth = !SharedDepth;
	glActiveTexture(GL_TEXTURE0);
	glGenTextures(1, &Buffer.Texture);
	glBindTexture(GL_TEXTURE_2D, Buffer.Texture);
	glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, Width, Height);
	Buffer.DepthTexture = SharedDepth;
	if (!SharedDepth)
	{
		glGenTextures(1, &Buffer.DepthTexture);
		glBindTexture(GL_TEXTURE_2D, Buffer.DepthTexture);
		glTexStorage2D(GL_TEXTURE_2D, 1, GL_DEPTH24_STENCIL8, Width, Height);
	}
	glGenFramebuffers(1, &Buffer.Framebuffer);
	glBindFramebuffer(GL_FRAMEBUFFER, Buffer.Framebuffer);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, Buffer.Texture, 0);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_TEXTURE_2D, Buffer.DepthTexture, 0);
	State.Textures[0] = 0;
}

void FOpenGLContext::DestroyFramebuffer(FOpenGLFramebuffer& Buffer)
{
	glDeleteFramebuffers(1, &Buffer.Framebuffer);
	glDeleteTextures(1, &Buffer.Texture);
	if (Buffer.OwnsDepth)
		glDeleteTextures(1, &Buffer.DepthTexture);
	Buffer = FOpenGLFramebuffer();
}

bool FOpenGLContext::CreateFramebuffers(int Width, int Height)
{
	if (Width <= 0 || Height <= 0)
		return Fail("Invalid framebuffer dimensions");
	CreateFramebuffer(Main, Width, Height);
	bool Complete = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
	// FXAA keeps the size, so the HUD can go on with the scene's depth. SSAA resolves depth too.
	if (AntiAliasingMode == 1)
		CreateFramebuffer(Scene, Width, Height, Main.DepthTexture);
	else if (AntiAliasingMode == 2)
		CreateFramebuffer(Scene, Width * 2, Height * 2);
	else
		DestroyFramebuffer(Scene);
	Complete = Complete && (!Scene.Framebuffer || glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE);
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
	if (Mode < 0 || Mode > 2)
		return Fail("Unsupported anti-aliasing mode");
	if (Mode == AntiAliasingMode)
		return true;
	AntiAliasingMode = Mode;
	return !Context || CreateFramebuffers(Main.Width, Main.Height);
}

void FOpenGLContext::UploadTexture(FVulkanTexture& Texture)
{
	const bool Cube = Texture.CubeCompatible;
	const GLenum Target = Cube ? GL_TEXTURE_CUBE_MAP : GL_TEXTURE_2D;
	const bool Compressed = Texture.Format != VK_FORMAT_B8G8R8A8_UNORM;
	const GLenum Format = Texture.Format == VK_FORMAT_BC1_RGB_UNORM_BLOCK ? GL_COMPRESSED_RGB_S3TC_DXT1_EXT
		: Texture.Format == VK_FORMAT_BC1_RGBA_UNORM_BLOCK ? GL_COMPRESSED_RGBA_S3TC_DXT1_EXT
		: Texture.Format == VK_FORMAT_BC2_UNORM_BLOCK ? GL_COMPRESSED_RGBA_S3TC_DXT3_EXT
		: Texture.Format == VK_FORMAT_BC3_UNORM_BLOCK ? GL_COMPRESSED_RGBA_S3TC_DXT5_EXT : GL_RGBA8;
	const int BlockBytes = Format == GL_COMPRESSED_RGB_S3TC_DXT1_EXT || Format == GL_COMPRESSED_RGBA_S3TC_DXT1_EXT ? 8 : 16;
	glActiveTexture(GL_TEXTURE0);
	State.Textures[0] = 0;
	const bool New = !Texture.GLTexture;
	if (New)
		glGenTextures(1, &Texture.GLTexture);
	glBindTexture(Target, Texture.GLTexture);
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
		glGenRenderbuffers(1, &Texture.GLDepth);
		glBindRenderbuffer(GL_RENDERBUFFER, Texture.GLDepth);
		glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, Texture.Width, Texture.Height);
		glGenFramebuffers(1, &Texture.GLFramebuffer);
		glBindFramebuffer(GL_FRAMEBUFFER, Texture.GLFramebuffer);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, Texture.GLTexture, 0);
		glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, Texture.GLDepth);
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
	Texture.MipOffsets.clear();
}

void FOpenGLContext::UploadTextures()
{
	for (FVulkanTexture* Texture : PendingTextures)
		UploadTexture(*Texture);
	PendingTextures.clear();
}

void FOpenGLContext::DestroyTexture(FVulkanTexture& Texture)
{
	if (!Context)
		return;
	glDeleteFramebuffers(1, &Texture.GLFramebuffer);
	glDeleteRenderbuffers(1, &Texture.GLDepth);
	glDeleteTextures(1, &Texture.GLTexture);
	// The name may be reused, so the cache must not take the new texture for this one.
	for (GLuint& Bound : State.Textures)
		if (Bound == Texture.GLTexture)
			Bound = 0;
}

void FOpenGLContext::ReleaseTexture(const FVulkanTexture* Texture)
{
	const auto Existing = std::find_if(Textures.begin(), Textures.end(),
		[Texture](const std::unique_ptr<FVulkanTexture>& Candidate) { return Candidate.get() == Texture; });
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

void FOpenGLContext::UploadGeometry(const FVulkanFrame& Frame)
{
	glBindVertexArray(VertexArray);
	glBindBuffer(GL_ARRAY_BUFFER, VertexBuffer);
	// New storage every time, the GPU may still read the last frame's.
	glBufferData(GL_ARRAY_BUFFER, Frame.Vertices.size() * sizeof(FVulkanVertex), Frame.Vertices.data(), GL_STREAM_DRAW);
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
		glVertexAttribPointer(Index, Size, Type, Type == GL_UNSIGNED_BYTE, sizeof(FVulkanVertex),
			reinterpret_cast<const void*>(BaseVertex * sizeof(FVulkanVertex) + Offset));
	};
	Attribute(0, 4, GL_FLOAT, offsetof(FVulkanVertex, Position));
	Attribute(1, 4, GL_UNSIGNED_BYTE, offsetof(FVulkanVertex, Color));
	Attribute(2, 2, GL_FLOAT, offsetof(FVulkanVertex, UV));
	Attribute(3, 2, GL_FLOAT, offsetof(FVulkanVertex, UV2));
	Attribute(4, 2, GL_FLOAT, offsetof(FVulkanVertex, UV3));
	Attribute(5, 2, GL_FLOAT, offsetof(FVulkanVertex, UV4));
	Attribute(6, 2, GL_FLOAT, offsetof(FVulkanVertex, UV5));
	Attribute(7, 2, GL_FLOAT, offsetof(FVulkanVertex, UV6));
	Attribute(8, 2, GL_FLOAT, offsetof(FVulkanVertex, UV7));
	Attribute(9, 2, GL_FLOAT, offsetof(FVulkanVertex, UV8));
	Attribute(10, 4, GL_FLOAT, offsetof(FVulkanVertex, ProjectorAttenuation));
	Attribute(11, 1, GL_FLOAT, offsetof(FVulkanVertex, FogDepth));
	Attribute(12, 3, GL_FLOAT, offsetof(FVulkanVertex, ReflectionDirection));
}

void FOpenGLContext::BeginPass(GLuint Framebuffer, const float* ClearColor)
{
	glBindFramebuffer(GL_FRAMEBUFFER, Framebuffer);
	// Clears obey the write masks, Vulkan's do not.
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
bool FOpenGLContext::CaptureScene(int Width, int Height)
{
	glActiveTexture(GL_TEXTURE1);
	if (!Snapshot || SnapshotWidth != Width || SnapshotHeight != Height)
	{
		glDeleteTextures(1, &Snapshot);
		glGenTextures(1, &Snapshot);
		glBindTexture(GL_TEXTURE_2D, Snapshot);
		glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, Width, Height);
		SnapshotWidth = Width;
		SnapshotHeight = Height;
	}
	glBindTexture(GL_TEXTURE_2D, Snapshot);
	State.Textures[1] = Snapshot;
	glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, Width, Height);
	return true;
}

static GLenum CompareFunction(VkCompareOp Compare)
{
	static const GLenum Functions[] = {GL_NEVER, GL_LESS, GL_EQUAL, GL_LEQUAL, GL_GREATER, GL_NOTEQUAL, GL_GEQUAL, GL_ALWAYS};
	return Functions[Compare];
}

static GLenum StencilOperation(VkStencilOp Operation)
{
	static const GLenum Operations[] = {GL_KEEP, GL_ZERO, GL_REPLACE, GL_INCR, GL_DECR, GL_INVERT, GL_INCR_WRAP, GL_DECR_WRAP};
	return Operations[Operation];
}

static void Enable(GLenum Capability, bool On)
{
	if (On)
		glEnable(Capability);
	else
		glDisable(Capability);
}

// The states of FVulkanContext::GetPipeline.
void FOpenGLContext::SetDrawState(const FVulkanDrawCall& Call)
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
		glStencilFunc(CompareFunction(Call.StencilCompare), Call.StencilReference, Call.StencilCompareMask);
		glStencilOp(StencilOperation(Call.StencilFail), StencilOperation(Call.StencilDepthFail), StencilOperation(Call.StencilPass));
		glStencilMask(Call.StencilWriteMask);
	}
}

void FOpenGLContext::BindTextures(const FVulkanDrawCall& Call)
{
	static const FVulkanSamplerState Linear;
	static const FVulkanSamplerState Nearest = [] {
		FVulkanSamplerState Result;
		Result.Filter = VK_FILTER_NEAREST;
		Result.AddressU = Result.AddressV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
		return Result;
	}();
	static const FVulkanSamplerState Lightmap = [] {
		FVulkanSamplerState Result;
		Result.AddressU = Result.AddressV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
		return Result;
	}();
	const FVulkanTexture* const Sources[NUM_TEXTURES] = {Call.Texture, Call.Texture2, Call.MaskTexture, Call.LightmapTexture, Call.SpecularTexture,
		Call.SelfIlluminationTexture, Call.SpecularMaskTexture, Call.OpacityTexture, Call.ReflectionCubeTexture};
	const bool Terrain = Call.ShaderType == 1 || Call.ShaderType == 2 || Call.ShaderType == 100 || Call.ShaderType == 101;
	float LodBias[NUM_TEXTURES];
	for (int Index = 0; Index < NUM_TEXTURES; ++Index)
	{
		const bool Cube = Index == 8;
		const FVulkanTexture* Source = Sources[Index];
		if (Cube && Source && !Source->CubeCompatible)
			Source = nullptr;
		const FVulkanSamplerState* Sampling = Source ? &Source->SamplerState : &Linear;
		GLuint Name = Source ? Source->GLTexture : Cube ? WhiteCube : WhiteTexture->GLTexture;
		LodBias[Index] = Sampling->LodBias;
		if (Index == 1 && Call.ShaderType == 13)
		{
			Name = Snapshot;
			Sampling = &Nearest;
			LodBias[Index] = 0.f;
		}
		else if (Index == 3 && Source && !Terrain)
		{
			Sampling = &Lightmap;
			LodBias[Index] = LightmapLodBias;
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
}

// The counterpart of FVulkanContext::RecordDrawCalls.
bool FOpenGLContext::DrawFrame(const FVulkanFrame& Frame, EPass Pass, int Width, int Height, int Scale)
{
	if (Frame.Vertices.empty())
		return true;
	glUseProgram(PrimitiveProgram);
	glBindVertexArray(VertexArray);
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
	for (const FVulkanDrawCall& Call : Frame.DrawCalls)
	{
		if (Pass != PASS_All && (Call.Layer == 0) != (Pass == PASS_Scene))
			continue;
		if (Call.ShaderType == 13 && !CaptureScene(Width, Height))
			return false;
		if (ActiveQuery < 0 && (Call.OcclusionQueryStart >= 0 || Call.OcclusionQuery >= 0))
			StartQuery(Call.OcclusionQueryStart >= 0 ? Call.OcclusionQueryStart : Call.OcclusionQuery);
		int Viewport[4] = {0, 0, Width, Height};
		if (Call.Viewport[2] > 0.f && Call.Viewport[3] > 0.f)
			for (int Index = 0; Index < 4; ++Index)
				Viewport[Index] = int(Call.Viewport[Index] * Scale);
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
			BindTextures(Call);
			if (memcmp(State.Viewport, Viewport, sizeof(Viewport)))
			{
				memcpy(State.Viewport, Viewport, sizeof(Viewport));
				glViewport(Viewport[0], Viewport[1], Viewport[2], Viewport[3]);
			}
			const bool Fog = Call.FogEnabled && Call.ShaderType != 13;
			const float Constants[32] = {Call.Tint[0], Call.Tint[1], Call.Tint[2], Call.Tint[3],
				Call.AlphaTest ? Call.AlphaRef : -1.f, Call.Texture ? 1.f : 0.f, float(Call.CombineOperation), Call.ModulateScale,
				float(Call.AlphaOperation), 0.f, Call.MaskTexture ? 1.f : 0.f, Call.InvertMask ? 1.f : 0.f,
				Call.LightmapTexture ? 1.f : 0.f, Call.LightmapScale, Call.LightingOnly ? 1.f : 0.f, float(Call.ShaderType),
				Call.ShaderColor[0], Call.ShaderColor[1], Call.ShaderColor[2], Call.ShaderColor[3],
				float(Call.MaterialFlags), Call.Specularity, float(Call.ProjectionCount), float(Call.ProjectorMode),
				Call.OpacityTexture ? 1.f : Call.OpacityScale != 1.f ? 2.f : 0.f, Call.OpacityScale, float(Call.DetailEnabled), Fog ? Call.FogStart : 0.f,
				Fog ? Call.FogEnd : Call.DistortionAmount * Scale, 1.f / Width, 1.f / Height, float(Call.TerrainLayerCount)};
			glUniform4fv(MaterialConstants, 8, Constants);
			glUniform1ui(FogColorBits, Call.FogColor);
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
	return true;
}

bool FOpenGLContext::RenderToTexture(const FVulkanTexture* Target, const FVulkanFrame& Frame)
{
	if (!Context || !Target || !Target->RenderTarget)
		return Fail("Invalid offscreen render target");
	UploadTextures();
	UploadGeometry(Frame);
	BeginPass(Target->GLFramebuffer, Frame.ClearColor);
	return DrawFrame(Frame, PASS_All, Target->Width, Target->Height, 1);
}

// Anti-aliased scene to Main, on which the HUD follows.
void FOpenGLContext::Resolve()
{
	const bool Supersampled = AntiAliasingMode == 2;
	const GLuint Program = Supersampled ? SSAAProgram : FXAAProgram;
	glBindFramebuffer(GL_FRAMEBUFFER, Main.Framebuffer);
	glUseProgram(Program);
	glBindVertexArray(EmptyVertexArray);
	glViewport(0, 0, Main.Width, Main.Height);
	glDisable(GL_BLEND);
	glDisable(GL_CULL_FACE);
	glDisable(GL_STENCIL_TEST);
	glDisable(GL_POLYGON_OFFSET_FILL);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	Enable(GL_DEPTH_TEST, Supersampled);
	glDepthMask(Supersampled);
	glDepthFunc(GL_ALWAYS);
	FVulkanSamplerState Clamp;
	Clamp.AddressU = Clamp.AddressV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, Scene.Texture);
	glBindSampler(0, GetSampler(Clamp, false));
	if (Supersampled)
	{
		glStencilMask(0xff);
		glClearStencil(0);
		glClear(GL_STENCIL_BUFFER_BIT);
		Clamp.Filter = VK_FILTER_NEAREST;
		glActiveTexture(GL_TEXTURE1);
		glBindTexture(GL_TEXTURE_2D, Scene.DepthTexture);
		glBindSampler(1, GetSampler(Clamp, false));
		glUniform2f(glGetUniformLocation(Program, "Params.InvOutputResolution"), 1.f / Main.Width, 1.f / Main.Height);
		glUniform2f(glGetUniformLocation(Program, "Params.InvSceneResolution"), 1.f / Scene.Width, 1.f / Scene.Height);
	}
	else
		glUniform2f(glGetUniformLocation(Program, "Params.InvResolution"), 1.f / Main.Width, 1.f / Main.Height);
	glDrawArrays(GL_TRIANGLES, 0, 3);
	const int BaseVertex = State.BaseVertex;
	ResetStateCache();
	State.BaseVertex = BaseVertex;
}

bool FOpenGLContext::Render(const FVulkanFrame& Frame)
{
	if (!Context)
		return Fail("OpenGL ES is not initialized");
	UploadTextures();
	UploadGeometry(Frame);
	bool Drawn;
	if (AntiAliasingMode)
	{
		BeginPass(Scene.Framebuffer, Frame.ClearColor);
		Drawn = DrawFrame(Frame, PASS_Scene, Scene.Width, Scene.Height, AntiAliasingMode == 2 ? 2 : 1);
		Resolve();
		Drawn = Drawn && DrawFrame(Frame, PASS_Overlay, Main.Width, Main.Height, 1);
	}
	else
	{
		BeginPass(Main.Framebuffer, Frame.ClearColor);
		Drawn = DrawFrame(Frame, PASS_All, Main.Width, Main.Height, 1);
	}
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
	SDL_GL_SwapWindow(Window);
	// Waiting for the previous frame keeps the driver from queueing more, each queued frame is input lag.
	if (FrameFence)
	{
		glClientWaitSync(FrameFence, GL_SYNC_FLUSH_COMMANDS_BIT, 100000000);
		glDeleteSync(FrameFence);
	}
	FrameFence = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
	if (PacePresents)
		PaceFrame(Window);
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

bool FOpenGLContext::ReadTargetPixels(const FVulkanTexture* Target, std::vector<uint8_t>& Output)
{
	Output.clear();
	if (!Context || !Target || !Target->GLFramebuffer)
		return Fail("Invalid target readback");
	ReadFramebuffer(Target->GLFramebuffer, Target->Width, Target->Height, Output);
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
		DestroyFramebuffer(Main);
		DestroyFramebuffer(Scene);
		glDeleteTextures(1, &Snapshot);
		glDeleteTextures(1, &WhiteCube);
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
		glDeleteProgram(FXAAProgram);
		glDeleteProgram(SSAAProgram);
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
	PrimitiveProgram = FXAAProgram = SSAAProgram = 0;
	VertexArray = EmptyVertexArray = VertexBuffer = IndexBuffer = 0;
	WhiteTexture = nullptr;
	Snapshot = WhiteCube = 0;
	SnapshotWidth = SnapshotHeight = 0;
	Main = FOpenGLFramebuffer();
	Scene = FOpenGLFramebuffer();
}
