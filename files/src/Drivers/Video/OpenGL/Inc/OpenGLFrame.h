// Textures, vertices and flattened draw calls FOpenGLRenderInterface produces and FOpenGLContext draws.
// The UC2 material and vertex layer. Copied from the Vulkan renderer of this project on 2026-12-26 and
// independent of it since; a change of a material formula has to be made in both.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "OpenGLFunctions.h"

struct FOpenGLSamplerState
{
	GLenum Filter = GL_LINEAR;
	GLenum MipmapMode = GL_LINEAR;
	float LodBias = 0.f;
	float MaxLod = -1.f;
	GLenum AddressU = GL_REPEAT;
	GLenum AddressV = GL_REPEAT;

	bool operator==(const FOpenGLSamplerState& Other) const
	{
		return Filter == Other.Filter && MipmapMode == Other.MipmapMode && LodBias == Other.LodBias && MaxLod == Other.MaxLod &&
			AddressU == Other.AddressU && AddressV == Other.AddressV;
	}
};

struct FOpenGLTexture
{
	GLuint Texture = 0;
	GLuint Framebuffer = 0;
	GLuint DepthStencil = 0;
	FOpenGLSamplerState SamplerState;
	GLenum Format = GL_BGRA_EXT;	// Or one of the S3TC formats or BC7.
	int Width = 0;
	int Height = 0;
	int Revision = 0;
	unsigned UpscaleId = 0;	// Of the job that was started for it or made it, 0 if there was none.
	std::string DebugName;
	std::vector<uint8_t> Pixels;
	std::vector<uint8_t> AdditionalMips;
	uint32_t MipCount = 1;
	bool Cube = false;
	bool RenderTarget = false;
};

enum EOpenGLMaterialFlags
{
	OMF_Unlit = 1,
	OMF_Specular = 2,
	OMF_SpecularMaskDiffuse = 4,
	OMF_SpecularMaskTexture = 8,
	OMF_SpecularUnmasked = 16,
	OMF_SpecularMaskConstant = 32,
	OMF_SelfIlluminationMask = 64,
	OMF_SpecularLighting = 128,
	OMF_TerrainLayerTransparent = 256,
	OMF_DiffuseLighting2X = 512,
	OMF_IgnoreVertexColor = 1024,
	OMF_StaticProjectorModulate = 2048,
	OMF_ParticleSubdivisionBlend = 4096,
	OMF_MaskedAdd = 8192,
	OMF_DynamicProjectorModulate = 16384,
	OMF_CubeSpecular = 32768,
	OMF_ProjectorAlphaBlend = 65536,
	OMF_Combiner = 131072,
	OMF_CombinerLit = 262144,
	OMF_AlphaMask = 524288,				// the alpha of the specular mask scales the opacity
	OMF_BlendByVertexAlpha = 1048576,	// from the color of the vertex to the texture
	OMF_VertexOpacity = 2097152,
};

// Where the blend factor of a combiner step comes from.
enum EOpenGLCombinerMask
{
	CMS_Current = 0,
	CMS_Operand = 1,
	CMS_Vertex = 2,
	CMS_Texture = 3,
	CMS_Constant = 4,
};

enum { MAX_COMBINER_STEPS = 3 };

// One UCombiner for the fragment shader: blends the result so far (Current) with the texture in Slot
// (1 Texture2, 2 MaskTexture, 3 CombinerTexture). Swapped: the texture is Material1, Current is Material2.
// ScaleShift 1 and 2 are Modulate2X and Modulate4X. MaskValue is the slot of the mask or its constant alpha (0-255).
inline int OpenGLCombinerStep(int Operation, int AlphaOperation, int Slot, int ScaleShift = 0, bool Swapped = false,
	bool InvertMask = false, int MaskSource = CMS_Current, int MaskValue = 0)
{
	return Operation | AlphaOperation << 3 | Slot << 6 | ScaleShift << 8 | (Swapped ? 1024 : 0) | (InvertMask ? 2048 : 0) |
		MaskSource << 12 | MaskValue << 15;
}

struct FOpenGLVertex
{
	float Position[4];
	uint32_t Color;
	float UV[2];
	float UV2[2];
	float UV3[2];
	float UV4[2];
	float UV5[2];
	float UV6[2];
	float UV7[2];
	float UV8[2];
	float UV9[2];
	float ProjectorAttenuation[4] = {1.f, 1.f, 1.f, 1.f};
	float FogDepth = 0.f;
	float ReflectionDirection[3] = {0.f, 0.f, 1.f};
};

struct FOpenGLDrawCall
{
	const FOpenGLTexture* Texture = nullptr;
	const FOpenGLTexture* Texture2 = nullptr;
	const FOpenGLTexture* MaskTexture = nullptr;
	const FOpenGLTexture* LightmapTexture = nullptr;
	const FOpenGLTexture* SpecularTexture = nullptr;
	const FOpenGLTexture* SelfIlluminationTexture = nullptr;
	const FOpenGLTexture* SpecularMaskTexture = nullptr;
	const FOpenGLTexture* OpacityTexture = nullptr;
	const FOpenGLTexture* ReflectionCubeTexture = nullptr;
	const FOpenGLTexture* CombinerTexture = nullptr;
	int CombinerSteps[MAX_COMBINER_STEPS] = {}; // outermost UCombiner first, 0 = unused
	int MaterialFlags = 0;
	float OpacityScale = 1.f;
	bool Movie = false; // enlarged with the edge-adaptive filter
	bool OpacityShifted = false; // the alpha is that of the opacity texture plus OpacityScale
	float DistortionAmount = 0.f;
	int DetailEnabled = 0;
	float Specularity = 1.f;
	float LightmapScale = 1.f;
	int LightingOnly = 0;
	int ShaderType = -1;
	int ProjectionCount = 0;
	int ProjectorMode = 0;
	int TerrainLayerCount = 0;
	float ShaderColor[4] = {1.f, 1.f, 1.f, 1.f};
	int CombineOperation = -1;
	int AlphaOperation = 0;
	bool InvertMask = false;
	float ModulateScale = 1.f;
	uint32_t FirstIndex = 0;
	uint32_t IndexCount = 0;
	int32_t FirstVertex = 0;
	uint32_t VertexCount = 0;
	int Topology = 0;
	int CullMode = 2; // Engine CM_None
	int DepthBias = 0;
	int BlendMode = 0;
	int ColorWriteEnable = 1;
	int DepthTest = 1;
	int DepthWrite = 1;
	float AlphaRef = 0.f;
	bool AlphaTest = false;
	float Tint[4] = {1.f, 1.f, 1.f, 1.f};
	int FogEnabled = 0;
	float FogStart = 0.f;
	float FogEnd = 0.f;
	uint32_t FogColor = 0;
	float Viewport[4] = {0.f, 0.f, 0.f, 0.f};
	int Layer = 0;
	int View = -1;		// Of FOpenGLFrame::Views.
	bool Occluded = false;	// Ambient occlusion darkens it.
	int ClearDepth = 0;
	float ClearDepthValue = 1.f;
	int ClearStencil = 0;
	uint32_t ClearStencilValue = 0;
	int OcclusionQuery = -1;
	int OcclusionQueryStart = -1;
	int Hit = -1;		// What it shows of the objects the cursor is looking for.
	int StencilTest = 0;
	GLenum StencilCompare = GL_ALWAYS;
	GLenum StencilFail = GL_KEEP;
	GLenum StencilDepthFail = GL_KEEP;
	GLenum StencilPass = GL_KEEP;
	uint32_t StencilReference = 0;
	uint32_t StencilCompareMask = 0xff;
	uint32_t StencilWriteMask = 0xff;
};

// The camera of a part of the frame, for passes that need positions back from depth. Matrices as the engine has them,
// for row vectors.
struct FOpenGLView
{
	float Projection[4][4];
	float WorldToCamera[4][4];
	float Viewport[4];
	uint32_t Indices = 0;		// Drawn with it into depth.
};

struct FOpenGLFrame
{
	std::vector<FOpenGLVertex> Vertices;
	std::vector<uint32_t> Indices;
	std::vector<FOpenGLDrawCall> DrawCalls;
	std::vector<FOpenGLView> Views;
	float ClearColor[4] = {0.025f, 0.035f, 0.065f, 0.f};	// The alpha is how much a place glows.
};
