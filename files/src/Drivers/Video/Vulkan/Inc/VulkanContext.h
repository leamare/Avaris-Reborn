#pragma once

#include <list>
#include <iterator>
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <initializer_list>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include <vulkan/vulkan.h>
#include "VulkanScene.h"
#include "ScreenEffect.h"

struct SDL_Window;

bool VulkanSaveBMP(const char* Filename, int Width, int Height, const void* Pixels);
// The same in every pass over a draw call, or the depth differs.
VkPipelineRasterizationStateCreateInfo VulkanRasterState(int CullMode, int DepthBias);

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
	unsigned UpscaleId = 0;	// Of the job that was started for it or made it, 0 if there was none.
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
	VMF_Combiner = 131072,
	VMF_CombinerLit = 262144,
	VMF_AlphaMask = 524288,				// the alpha of the specular mask scales the opacity
	VMF_BlendByVertexAlpha = 1048576,	// from the color of the vertex to the texture
	VMF_VertexOpacity = 2097152,
};

// Where the blend factor of a combiner step comes from.
enum EVulkanCombinerMask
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
inline int VulkanCombinerStep(int Operation, int AlphaOperation, int Slot, int ScaleShift = 0, bool Swapped = false,
	bool InvertMask = false, int MaskSource = CMS_Current, int MaskValue = 0)
{
	return Operation | AlphaOperation << 3 | Slot << 6 | ScaleShift << 8 | (Swapped ? 1024 : 0) | (InvertMask ? 2048 : 0) |
		MaskSource << 12 | MaskValue << 15;
}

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
	float UV9[2];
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
	const FVulkanTexture* CombinerTexture = nullptr;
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
	int View = -1;		// Of FVulkanFrame::Views.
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
	std::vector<FVulkanView> Views;
	float Jitter[2] = {};	// How far the scene is moved from its place, in pixels of the window to the right and down.
	float ClearColor[4] = {0.025f, 0.035f, 0.065f, 0.f};	// The alpha is how much a place glows.
};

struct FVulkanGeometryBuffer
{
	VkBuffer Buffer = VK_NULL_HANDLE;
	VkDeviceMemory Memory = VK_NULL_HANDLE;
	VkDeviceSize Capacity = 0;
	void* Mapped = nullptr;
};

// The amount of distortion is in pixels of the Xbox, whose screen had 480 lines.
constexpr float DISTORTION_HEIGHT = 480.f;

// Distortion, color remapping and screen effects sample what is drawn so far.
inline bool ReadsScene(int ShaderType)
{
	return (ShaderType >= 13 && ShaderType <= 16) || ShaderType == 88 || (ShaderType >= 91 && ShaderType <= 93) || ShaderType == 95 || ShaderType == 96 || IsScreenEffect(ShaderType);
}

class FVulkanContext
{
public:
	const FVulkanTexture* GetBlackTexture() const { return BlackTexture; }
	FVulkanContext() = default;
	~FVulkanContext();
	FVulkanContext(const FVulkanContext&) = delete;
	FVulkanContext& operator=(const FVulkanContext&) = delete;

	bool Initialize(SDL_Window* Window);
	bool Resize(int Width, int Height);
	bool Present(const FVulkanFrame* Frame = nullptr);
	bool Render(const FVulkanFrame& Frame);
	void PreserveFrame(const FVulkanFrame& Frame, const FVulkanTexture* Target = nullptr);
	void ReleaseFrame(const FVulkanFrame& Frame);
	const FVulkanTexture* CreateRenderTarget(int Width, int Height);
	void BeginTargetBatch()
	{
		// A frame may be locked several times before it is shown, so what is queued stays. Of the passes
		// for one target only the last counts, which also bounds the queue when nothing is shown.
		for (auto Pass = TargetPasses.begin(); Pass != TargetPasses.end();)
			if (std::any_of(std::next(Pass), TargetPasses.end(), [&](const FTargetPass& Later) { return Later.Target == Pass->Target; }))
			{
				ReleaseFrame(Pass->Frame);
				Pass = TargetPasses.erase(Pass);
			}
			else
				++Pass;
		TargetBatchActive = true;
	}
	uint64_t GetGraphicsSubmitCount() const { return GraphicsSubmitCount; }
	bool RenderToTexture(const FVulkanTexture* Target, const FVulkanFrame& Frame);
	// Tells which of the hits (FVulkanDrawCall::Hit) can be seen in this part of the window.
	bool FindVisibleHits(const FVulkanFrame& Frame, int X, int Y, int Width, int Height, std::vector<uint8_t>& Visible);
	bool SetAntiAliasingMode(int Mode);
	int GetAntiAliasingMode() const { return SceneSettings.AntiAliasing; }
	bool SetSceneSettings(const FVulkanSceneSettings& Settings);
	const FVulkanSceneSettings& GetSceneSettings() const { return SceneSettings; }
	// Without it the scene is upscaled with FSR 1 instead of FSR 3.
	bool HasTemporalUpscaling() const { return TemporalUpscaling; }
	// For the next frame. Not zero with an upscaling that needs it.
	void GetJitter(float Jitter[2]) const;
	// 0 as the sampler does it, 1 bicubic, 2 edge-adaptive. Overlay is everything drawn over the scene: HUD and menus.
	void SetTextureFilter(int World, int Overlay) { WorldFilter = World; OverlayFilter = Overlay; }
	// For textures created from now on.
	void SetAnisotropy(int Samples) { Anisotropy = Samples; }
	void RequestReadback() { ReadbackRequested = true; ReadbackReady = false; }
	void SetDefaultTextureLodBias(float Bias) { DefaultLightmapBias = Bias; }
	bool ReadPixels(std::vector<uint8_t>& Output);
	bool ReadTargetPixels(const FVulkanTexture* Target, std::vector<uint8_t>& Output);
	bool ReadSceneSnapshot(std::vector<uint8_t>& Output) { return ReadTargetPixels(SceneSnapshot, Output); }
	// The small copy of the last picture that SE_Levels was drawn over, four bytes for each pixel.
	const std::vector<uint8_t>& GetSceneSamples() const { return SceneSamples; }
	bool BeginOcclusionQuery(uint32_t Query);
	bool GetOcclusionQueryResults(uint32_t Query, uint64_t& Pixels);
	void Shutdown();

	const FVulkanTexture* CreateTexture(int Width, int Height, const void* Pixels, size_t Size, int Revision, const FVulkanSamplerState& SamplerState = FVulkanSamplerState());
	const FVulkanTexture* CreateCompressedTexture(int Width, int Height, VkFormat Format, const void* Pixels, size_t Size, int Revision, const FVulkanSamplerState& SamplerState = FVulkanSamplerState());
	const FVulkanTexture* CreateCubeTexture(int Width, const std::array<std::vector<std::vector<uint8_t>>, 6>& FaceMips, int Revision,
		const FVulkanSamplerState& SamplerState = FVulkanSamplerState());
	bool AddTextureMips(const FVulkanTexture* Texture, const std::vector<std::vector<uint8_t>>& Mips);
	bool UpdateTexture(const FVulkanTexture* Texture, int Width, int Height, const void* Pixels, size_t Size, int Revision);
	void ReleaseTexture(const FVulkanTexture* Texture);
	size_t GetTextureCount() const { return Textures.size(); }
	size_t GetPendingTextureCount() const { return PendingTextures.size(); }
	size_t GetDeferredTextureCount() const { return DeferredTextures.size(); }
	VkDescriptorSet GetDescriptor(const FVulkanTexture* Texture, const FVulkanTexture* Texture2, const FVulkanTexture* MaskTexture, const FVulkanTexture* LightmapTexture = nullptr, const FVulkanTexture* SpecularTexture = nullptr, const FVulkanTexture* SelfIlluminationTexture = nullptr, const FVulkanTexture* SpecularMaskTexture = nullptr, const FVulkanTexture* OpacityTexture = nullptr, bool UseLightmapSampler = true,
		const FVulkanTexture* ReflectionCubeTexture = nullptr, const FVulkanTexture* CombinerTexture = nullptr);

	bool IsValid() const { return Device != nullptr; }
	const char* GetError() const { return Error.c_str(); }
	const char* GetDeviceName() const { return DeviceName.c_str(); }
	uint64_t GetFrameCount() const { return FrameCount; }
	uint32_t GetWidth() const { return Extent.width; }
	uint32_t GetHeight() const { return Extent.height; }

private:
	bool Check(VkResult Result, const char* Stage);
	bool CreateInstance();
	bool SelectDevice();
	bool SupportsDeviceFeature(std::initializer_list<const char*> Names, void* Feature) const;
	VkPresentModeKHR GetReplacingPresentMode() const;
	void LimitPresentQueue();
	bool CreateSwapchain();
	bool CreateDepthResources();
	bool CreateRenderPass();
	bool CreateFramebuffers();
	bool CreateGraphicsResources();
	bool CreateSceneResources();
	bool CreatePipelines();
	enum EPass
	{
		PASS_Direct,	// Into the window or a texture.
		PASS_Scene,
		PASS_Overlay,	// Into the window over the resolved scene.
		PASS_Depth,		// What the scene writes to depth, without color.
		PASS_Reactive,	// How transparent the scene is where.
	};
	bool RecordDrawCalls(const std::vector<FVulkanDrawCall>& Calls, EPass Pass, VkBuffer VertexBuffer, VkBuffer IndexBuffer);
	bool RenderDepth(VkBuffer VertexBuffer, VkBuffer IndexBuffer);
	int GetReactive(const FVulkanDrawCall& Call) const;
	bool RenderReactive(VkBuffer VertexBuffer, VkBuffer IndexBuffer);
	VkDescriptorSet GetOcclusionDescriptor(bool Rendered);
	void ResetPendingQueries();
	bool CaptureScene(int ShaderType);
	void ReduceSnapshot();
	bool RecordSceneSamples();
	bool ResumeRenderPass();
	const FVulkanTexture* GetSceneSnapshot(int Width, int Height, int MipCount);
	void DestroyPipelines();
	void DestroyGraphicsResources();
	void DestroySwapchain();
	void DestroyDeferredBuffers();
	void DestroyDeferredTextures(bool Force = false);
	void DestroyTextureResources(FVulkanTexture& Texture);
	bool FrameUsesTexture(const FVulkanTexture* Texture) const;
	bool CreateTextureResources(FVulkanTexture& Texture);
	struct FTargetPass
	{
		const FVulkanTexture* Target;
		FVulkanFrame Frame;
	};
	struct FTargetGeometry
	{
		FVulkanGeometryBuffer Vertices;
		FVulkanGeometryBuffer Indices;
	};
	bool RecordTargetPass(const FVulkanTexture* Target, const FVulkanFrame& TargetFrame, FTargetGeometry& Geometry);
	bool RecordTargetPasses();
	void SetHit(int Hit);
	bool UploadTextures();
	bool CreateBuffer(VkDeviceSize Size, VkBufferUsageFlags Usage, VkBuffer& Buffer, VkDeviceMemory& Memory, const void* Data);
	bool UploadFrameBuffer(FVulkanGeometryBuffer& Target, VkDeviceSize Size, VkBufferUsageFlags Usage, const void* Data);
	void DestroyFrameBuffer(FVulkanGeometryBuffer& Target);
	VkPipeline GetPipeline(int BlendMode, int Topology, int ColorWriteEnable, int DepthTest = 1, int DepthWrite = 1, EPass Pass = PASS_Direct, const FVulkanDrawCall* Stencil = nullptr, int CullMode = 2, int DepthBias = 0, int TextureFilter = 0, int OcclusionStep = 0, int Reactive = 0);

	SDL_Window* Window = nullptr;
	VkInstance Instance = VK_NULL_HANDLE;
	VkSurfaceKHR Surface = VK_NULL_HANDLE;
	VkPhysicalDevice PhysicalDevice = VK_NULL_HANDLE;
	VkDevice Device = VK_NULL_HANDLE;
	VkQueue Queue = VK_NULL_HANDLE;
	uint32_t QueueFamily = 0;
	VkSwapchainKHR Swapchain = VK_NULL_HANDLE;
	VkRenderPass RenderPass = VK_NULL_HANDLE;
	VkRenderPass ContinueRenderPass = VK_NULL_HANDLE;
	VkCommandPool CommandPool = VK_NULL_HANDLE;
	VkCommandBuffer CommandBuffer = VK_NULL_HANDLE;
	VkSemaphore AcquireSemaphore = VK_NULL_HANDLE;
	VkFence FrameFence = VK_NULL_HANDLE;
	std::vector<VkImage> Images;
	std::vector<VkImageLayout> ImageLayouts;
	std::vector<VkSemaphore> RenderSemaphores;
	std::vector<VkImageView> ImageViews;
	std::vector<VkImage> DepthImages;
	std::vector<VkDeviceMemory> DepthMemories;
	std::vector<VkImageView> DepthViews;
	std::vector<VkFramebuffer> Framebuffers;
	VkFormat Format = VK_FORMAT_UNDEFINED;
	VkFormat DepthFormat = VK_FORMAT_D24_UNORM_S8_UINT;
	VkExtent2D Extent{};
	VkExtent2D ActiveExtent{};
	uint64_t FrameCount = 0;
	PFN_vkWaitForPresentKHR WaitForPresent = nullptr;
	uint64_t PresentId = 0;
	uint64_t SwapchainFirstPresentId = 1;
	bool PhysicalDeviceProperties2 = false;
	bool LatestReady = false;
	bool PacePresents = false;
	uint64_t NextPresentTime = 0;
	std::string Error;
	std::string DeviceName;

	VkDescriptorSetLayout DescriptorLayout = VK_NULL_HANDLE;
	VkDescriptorPool DescriptorPool = VK_NULL_HANDLE;
	VkQueryPool OcclusionPool = VK_NULL_HANDLE;
	std::array<bool, 4096> OcclusionNeedsReset{};
	std::vector<uint32_t> PendingQueryResets;
	// Until its submission completes, a reused slot still reports its previous result.
	std::array<uint64_t, 4096> OcclusionQuerySerial{};
	uint64_t CompletedSubmitSerial = 0;
	bool IsSubmitComplete(uint64_t Serial);
	VkPipelineLayout PipelineLayout = VK_NULL_HANDLE;
	std::map<std::pair<uint64_t, int>, VkPipeline> Pipelines;
	std::map<std::pair<std::array<const FVulkanTexture*, 10>, VkSampler>, VkDescriptorSet> MaterialDescriptors;
	std::vector<std::unique_ptr<FVulkanTexture>> Textures;
	std::vector<FVulkanTexture*> PendingTextures;
	std::vector<std::pair<VkBuffer, VkDeviceMemory>> DeferredBuffers;
	std::vector<VkDeviceMemory> DeferredMemory;
	FVulkanGeometryBuffer FrameVertexBuffer;
	FVulkanGeometryBuffer FrameIndexBuffer;
	FVulkanGeometryBuffer PreviousVertexBuffer;	// Of the last frame, for the motion since then.
	std::vector<FTargetGeometry> TargetGeometryBuffers;
	std::vector<std::unique_ptr<FVulkanTexture>> DeferredTextures;
	const FVulkanTexture* WhiteTexture = nullptr;
	const FVulkanTexture* BlackTexture = nullptr;
	VkSampler GetLightmapSampler();
	std::map<float, VkSampler> LightmapSamplers;	// By bias. A frame in progress may still use an earlier one.
	float DefaultLightmapBias = 0.f;
	const FVulkanFrame* Frame = nullptr;
	std::map<const FVulkanFrame*, std::map<const FVulkanTexture*, uint32_t>> PendingFrames;
	std::map<const FVulkanTexture*, uint32_t> PreservedTextures;
	const FVulkanTexture* ActiveTarget = nullptr;
	const FVulkanTexture* SceneSnapshot = nullptr;
	std::vector<FVulkanTexture*> SceneSnapshots;
	FVulkanGeometryBuffer SampleBuffer;
	size_t RecordedSamples = 0;	// Bytes that the frame in progress writes to it.
	std::vector<uint8_t> SceneSamples;
	uint32_t ActiveImageIndex = 0;
	EPass ActivePass = PASS_Direct;
	std::list<FTargetPass> TargetPasses;
	bool TargetBatchActive = false;
	// While looking for hits: one query for each row of draw calls that show the same object.
	bool FindingHits = false;
	const FVulkanTexture* HitTarget = nullptr;	// What is drawn at the cursor.
	FTargetGeometry HitGeometry;
	int HitOrigin[2] = {};
	VkQueryPool HitPool = VK_NULL_HANDLE;
	std::vector<int> HitQueries;
	int OpenHit = -1;
	uint64_t GraphicsSubmitCount = 0;
	VkBuffer ReadbackBuffer = VK_NULL_HANDLE;
	VkDeviceMemory ReadbackMemory = VK_NULL_HANDLE;
	VkDeviceSize ReadbackBytes = 0;
	bool ReadbackRequested = false;
	bool ReadbackReady = false;
	FVulkanScene Scene;
	FVulkanSceneSettings SceneSettings;
	bool TemporalUpscaling = false;
	std::vector<FVulkanView> MainViews;	// Of the frame that is recorded, one for each part of the window.
	bool OcclusionRendered = false;
	VkDescriptorSetLayout OcclusionLayout = VK_NULL_HANDLE;
	VkDescriptorSet OcclusionDescriptors[2] = {};	// White and the rendered one.
	int WorldFilter = 0;
	int OverlayFilter = 0;
	int Anisotropy = 0;
	float MaxAnisotropy = 1.f;
};
