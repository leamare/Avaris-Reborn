#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
#include <vulkan/vulkan.h>

// What FVulkanRenderInterface produces: textures, vertices and flattened draw calls. The Vulkan
// and the OpenGL ES renderer both execute them. Formats and states use Vulkan's enums; only its
// headers are needed for that.

struct FVulkanSamplerState
{
	VkFilter Filter = VK_FILTER_LINEAR;
	VkSamplerMipmapMode MipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
	float LodBias = 0.f;
	float MaxLod = -1.f;
	VkSamplerAddressMode AddressU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
	VkSamplerAddressMode AddressV = VK_SAMPLER_ADDRESS_MODE_REPEAT;

	bool operator==(const FVulkanSamplerState& Other) const
	{
		return Filter == Other.Filter && MipmapMode == Other.MipmapMode && LodBias == Other.LodBias && MaxLod == Other.MaxLod &&
			AddressU == Other.AddressU && AddressV == Other.AddressV;
	}
};

struct FVulkanTexture
{
	VkImage Image = VK_NULL_HANDLE;
	VkDeviceMemory Memory = VK_NULL_HANDLE;
	VkImageView View = VK_NULL_HANDLE;
	VkImageView CubeView = VK_NULL_HANDLE;
	VkSampler Sampler = VK_NULL_HANDLE;
	VkSampler CubeSampler = VK_NULL_HANDLE;
	VkDescriptorSet Descriptor = VK_NULL_HANDLE;
	VkImageLayout Layout = VK_IMAGE_LAYOUT_UNDEFINED;
	FVulkanSamplerState SamplerState;
	VkFormat Format = VK_FORMAT_B8G8R8A8_UNORM;
	VkImageUsageFlags Usage = 0;
	int Width = 0;
	int Height = 0;
	int Revision = 0;
	std::string DebugName;
	std::vector<uint8_t> Pixels;
	std::vector<uint8_t> AdditionalMips;
	std::vector<VkDeviceSize> MipOffsets;
	uint32_t MipCount = 1;
	uint32_t ArrayLayers = 1;
	bool CubeCompatible = false;
	bool RenderTarget = false;
	bool TransferSource = false;
	VkImage DepthImage = VK_NULL_HANDLE;
	VkDeviceMemory DepthMemory = VK_NULL_HANDLE;
	VkImageView DepthView = VK_NULL_HANDLE;
	VkFramebuffer Framebuffer = VK_NULL_HANDLE;
	// Object names of the OpenGL ES renderer.
	uint32_t GLTexture = 0;
	uint32_t GLFramebuffer = 0;
	uint32_t GLDepth = 0;
};

enum EVulkanMaterialFlags
{
	VMF_Unlit = 1,
	VMF_Specular = 2,
	VMF_SpecularMaskDiffuse = 4,
	VMF_SpecularMaskTexture = 8,
	VMF_SpecularUnmasked = 16,
	VMF_SpecularMaskConstant = 32,
	VMF_SelfIlluminationMask = 64,
	VMF_SpecularLighting = 128,
	VMF_TerrainLayerTransparent = 256,
	VMF_DiffuseLighting2X = 512,
	VMF_IgnoreVertexColor = 1024,
	VMF_StaticProjectorModulate = 2048,
	VMF_ParticleSubdivisionBlend = 4096,
	VMF_MaskedAdd = 8192,
	VMF_DynamicProjectorModulate = 16384,
	VMF_CubeSpecular = 32768,
	VMF_ProjectorAlphaBlend = 65536,
};

struct FVulkanVertex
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
	float ProjectorAttenuation[4] = {1.f, 1.f, 1.f, 1.f};
	float FogDepth = 0.f;
	float ReflectionDirection[3] = {0.f, 0.f, 1.f};
};

struct FVulkanDrawCall
{
	const FVulkanTexture* Texture = nullptr;
	const FVulkanTexture* Texture2 = nullptr;
	const FVulkanTexture* MaskTexture = nullptr;
	const FVulkanTexture* LightmapTexture = nullptr;
	const FVulkanTexture* SpecularTexture = nullptr;
	const FVulkanTexture* SelfIlluminationTexture = nullptr;
	const FVulkanTexture* SpecularMaskTexture = nullptr;
	const FVulkanTexture* OpacityTexture = nullptr;
	const FVulkanTexture* ReflectionCubeTexture = nullptr;
	int MaterialFlags = 0;
	float OpacityScale = 1.f;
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
	int ClearDepth = 0;
	float ClearDepthValue = 1.f;
	int ClearStencil = 0;
	uint32_t ClearStencilValue = 0;
	int OcclusionQuery = -1;
	int OcclusionQueryStart = -1;
	int StencilTest = 0;
	VkCompareOp StencilCompare = VK_COMPARE_OP_ALWAYS;
	VkStencilOp StencilFail = VK_STENCIL_OP_KEEP;
	VkStencilOp StencilDepthFail = VK_STENCIL_OP_KEEP;
	VkStencilOp StencilPass = VK_STENCIL_OP_KEEP;
	uint32_t StencilReference = 0;
	uint32_t StencilCompareMask = 0xff;
	uint32_t StencilWriteMask = 0xff;
};

struct FVulkanFrame
{
	std::vector<FVulkanVertex> Vertices;
	std::vector<uint32_t> Indices;
	std::vector<FVulkanDrawCall> DrawCalls;
	float ClearColor[4] = {0.025f, 0.035f, 0.065f, 1.f};
};

struct SDL_Window;

bool VulkanSaveBMP(const char* Filename, int Width, int Height, const void* Pixels);

class FFrameContext
{
public:
	virtual ~FFrameContext() = default;

	const FVulkanTexture* CreateTexture(int Width, int Height, const void* Pixels, size_t Size, int Revision, const FVulkanSamplerState& SamplerState = FVulkanSamplerState());
	const FVulkanTexture* CreateCompressedTexture(int Width, int Height, VkFormat Format, const void* Pixels, size_t Size, int Revision, const FVulkanSamplerState& SamplerState = FVulkanSamplerState());
	const FVulkanTexture* CreateCubeTexture(int Width, const std::array<std::vector<std::vector<uint8_t>>, 6>& FaceMips, int Revision,
		const FVulkanSamplerState& SamplerState = FVulkanSamplerState());
	const FVulkanTexture* CreateRenderTarget(int Width, int Height);
	bool AddTextureMips(const FVulkanTexture* Texture, const std::vector<std::vector<uint8_t>>& Mips);
	bool UpdateTexture(const FVulkanTexture* Texture, int Width, int Height, const void* Pixels, size_t Size, int Revision);
	virtual void ReleaseTexture(const FVulkanTexture* Texture) = 0;

	virtual void BeginTargetBatch() = 0;
	virtual bool RenderToTexture(const FVulkanTexture* Target, const FVulkanFrame& Frame) = 0;
	virtual void PreserveFrame(const FVulkanFrame& Frame, const FVulkanTexture* Target = nullptr) = 0;
	virtual void ReleaseFrame(const FVulkanFrame& Frame) = 0;
	virtual bool BeginOcclusionQuery(uint32_t Query) = 0;
	virtual bool GetOcclusionQueryResults(uint32_t Query, uint64_t& Pixels) = 0;

	const char* GetError() const { return Error.c_str(); }

protected:
	// Sleeps until the display is due for another frame. For drivers that would queue frames
	// instead, which makes the cursor and camera trail the mouse.
	void PaceFrame(SDL_Window* Window);

	std::string Error;
	std::vector<std::unique_ptr<FVulkanTexture>> Textures;
	std::vector<FVulkanTexture*> PendingTextures;

private:
	uint64_t NextFrameTime = 0;
};
