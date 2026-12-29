// Textures, vertices and flattened draw calls FD3D11RenderInterface produces and FD3D11Context draws.
// The UC2 material and vertex layer. Copied from the Vulkan renderer of this project on 2026-12-27 and
// independent of it since; a change of a material formula has to be made in both.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "D3D11Library.h"

struct FD3D11SamplerState
{
	bool Nearest = false;
	float LodBias = 0.f;
	float MaxLod = -1.f;
	D3D11_TEXTURE_ADDRESS_MODE AddressU = D3D11_TEXTURE_ADDRESS_WRAP;
	D3D11_TEXTURE_ADDRESS_MODE AddressV = D3D11_TEXTURE_ADDRESS_WRAP;

	bool operator==(const FD3D11SamplerState& Other) const
	{
		return Nearest == Other.Nearest && LodBias == Other.LodBias && MaxLod == Other.MaxLod &&
			AddressU == Other.AddressU && AddressV == Other.AddressV;
	}
};

struct FD3D11Texture
{
	ComPtr<ID3D11Texture2D> Texture;
	ComPtr<ID3D11ShaderResourceView> View;
	ComPtr<ID3D11SamplerState> Sampler;
	ComPtr<ID3D11RenderTargetView> Target;
	ComPtr<ID3D11DepthStencilView> DepthStencil;
	FD3D11SamplerState SamplerState;
	DXGI_FORMAT Format = DXGI_FORMAT_B8G8R8A8_UNORM;	// Or a BC one.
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

enum ED3D11MaterialFlags
{
	DMF_Unlit = 1,
	DMF_Specular = 2,
	DMF_SpecularMaskDiffuse = 4,
	DMF_SpecularMaskTexture = 8,
	DMF_SpecularUnmasked = 16,
	DMF_SpecularMaskConstant = 32,
	DMF_SelfIlluminationMask = 64,
	DMF_SpecularLighting = 128,
	DMF_TerrainLayerTransparent = 256,
	DMF_DiffuseLighting2X = 512,
	DMF_IgnoreVertexColor = 1024,
	DMF_StaticProjectorModulate = 2048,
	DMF_ParticleSubdivisionBlend = 4096,
	DMF_MaskedAdd = 8192,
	DMF_DynamicProjectorModulate = 16384,
	DMF_CubeSpecular = 32768,
	DMF_ProjectorAlphaBlend = 65536,
	DMF_Combiner = 131072,
	DMF_CombinerLit = 262144,
	DMF_AlphaMask = 524288,				// the alpha of the specular mask scales the opacity
	DMF_BlendByVertexAlpha = 1048576,	// from the color of the vertex to the texture
	DMF_VertexOpacity = 2097152,
};

// Where the blend factor of a combiner step comes from.
enum ED3D11CombinerMask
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
inline int D3D11CombinerStep(int Operation, int AlphaOperation, int Slot, int ScaleShift = 0, bool Swapped = false,
	bool InvertMask = false, int MaskSource = CMS_Current, int MaskValue = 0)
{
	return Operation | AlphaOperation << 3 | Slot << 6 | ScaleShift << 8 | (Swapped ? 1024 : 0) | (InvertMask ? 2048 : 0) |
		MaskSource << 12 | MaskValue << 15;
}

struct FD3D11Vertex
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

struct FD3D11DrawCall
{
	const FD3D11Texture* Texture = nullptr;
	const FD3D11Texture* Texture2 = nullptr;
	const FD3D11Texture* MaskTexture = nullptr;
	const FD3D11Texture* LightmapTexture = nullptr;
	const FD3D11Texture* SpecularTexture = nullptr;
	const FD3D11Texture* SelfIlluminationTexture = nullptr;
	const FD3D11Texture* SpecularMaskTexture = nullptr;
	const FD3D11Texture* OpacityTexture = nullptr;
	const FD3D11Texture* ReflectionCubeTexture = nullptr;
	const FD3D11Texture* CombinerTexture = nullptr;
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
	int View = -1;		// Of FD3D11Frame::Views.
	bool Occluded = false;	// Ambient occlusion darkens it.
	// To find it in the next frame. The key is of its mesh and the revision of what the mesh looks like, 0 without one.
	uint64_t MotionKey = 0;
	uint64_t MotionRevision = 0;
	float Local[4][4] = {};
	uint32_t StreamStart = 0;	// The first of its VertexCount vertices.
	int ClearDepth = 0;
	float ClearDepthValue = 1.f;
	int ClearStencil = 0;
	uint32_t ClearStencilValue = 0;
	int OcclusionQuery = -1;
	int OcclusionQueryStart = -1;
	int Hit = -1;		// What it shows of the objects the cursor is looking for.
	int StencilTest = 0;
	D3D11_COMPARISON_FUNC StencilCompare = D3D11_COMPARISON_ALWAYS;
	D3D11_STENCIL_OP StencilFail = D3D11_STENCIL_OP_KEEP;
	D3D11_STENCIL_OP StencilDepthFail = D3D11_STENCIL_OP_KEEP;
	D3D11_STENCIL_OP StencilPass = D3D11_STENCIL_OP_KEEP;
	uint32_t StencilReference = 0;
	uint32_t StencilCompareMask = 0xff;
	uint32_t StencilWriteMask = 0xff;
};

// The camera of a part of the frame, for passes that need positions back from depth. Matrices as the engine has them,
// for row vectors.
struct FD3D11View
{
	float Projection[4][4];
	float WorldToCamera[4][4];
	float Viewport[4];
	uint32_t Indices = 0;		// Drawn with it into depth.
};

struct FD3D11Frame
{
	std::vector<FD3D11Vertex> Vertices;
	std::vector<uint32_t> Indices;
	std::vector<FD3D11DrawCall> DrawCalls;
	std::vector<FD3D11View> Views;
	float Jitter[2] = {};	// How far the scene is moved from its place, in pixels of the window to the right and down.
	bool Continues = false;	// Drawn over what the frame before left, without clearing.
	float ClearColor[4] = {0.025f, 0.035f, 0.065f, 0.f};	// The alpha is how much a place glows.
};
