#pragma once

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
#include "FrameContext.h"
#include "VulkanAntiAliasing.h"

struct SDL_Window;

struct FVulkanGeometryBuffer
{
	VkBuffer Buffer = VK_NULL_HANDLE;
	VkDeviceMemory Memory = VK_NULL_HANDLE;
	VkDeviceSize Capacity = 0;
	void* Mapped = nullptr;
};

class FVulkanContext : public FFrameContext
{
public:
	FVulkanContext() = default;
	~FVulkanContext();
	FVulkanContext(const FVulkanContext&) = delete;
	FVulkanContext& operator=(const FVulkanContext&) = delete;

	bool Initialize(SDL_Window* Window);
	bool Resize(int Width, int Height);
	bool Present(const FVulkanFrame* Frame = nullptr);
	bool Render(const FVulkanFrame& Frame);
	void PreserveFrame(const FVulkanFrame& Frame, const FVulkanTexture* Target = nullptr) override;
	void ReleaseFrame(const FVulkanFrame& Frame) override;
	void BeginTargetBatch() override
	{
		for (const FTargetPass& Pass : TargetPasses)
			ReleaseFrame(Pass.Frame);
		TargetPasses.clear();
		TargetBatchActive = true;
	}
	uint64_t GetGraphicsSubmitCount() const { return GraphicsSubmitCount; }
	bool RenderToTexture(const FVulkanTexture* Target, const FVulkanFrame& Frame) override;
	bool SetAntiAliasingMode(int Mode);
	int GetAntiAliasingMode() const { return AntiAliasingMode; }
	void RequestReadback() { ReadbackRequested = true; ReadbackReady = false; }
	void SetDefaultTextureLodBias(float Bias) { DefaultLightmapBias = Bias; }
	bool ReadPixels(std::vector<uint8_t>& Output);
	bool ReadTargetPixels(const FVulkanTexture* Target, std::vector<uint8_t>& Output);
	bool ReadSceneSnapshot(std::vector<uint8_t>& Output) { return ReadTargetPixels(SceneSnapshot, Output); }
	bool BeginOcclusionQuery(uint32_t Query) override;
	bool GetOcclusionQueryResults(uint32_t Query, uint64_t& Pixels) override;
	void Shutdown();

	void ReleaseTexture(const FVulkanTexture* Texture) override;
	size_t GetTextureCount() const { return Textures.size(); }
	size_t GetPendingTextureCount() const { return PendingTextures.size(); }
	size_t GetDeferredTextureCount() const { return DeferredTextures.size(); }
	VkDescriptorSet GetDescriptor(const FVulkanTexture* Texture, const FVulkanTexture* Texture2, const FVulkanTexture* MaskTexture, const FVulkanTexture* LightmapTexture = nullptr, const FVulkanTexture* SpecularTexture = nullptr, const FVulkanTexture* SelfIlluminationTexture = nullptr, const FVulkanTexture* SpecularMaskTexture = nullptr, const FVulkanTexture* OpacityTexture = nullptr, bool UseLightmapSampler = true,
		const FVulkanTexture* ReflectionCubeTexture = nullptr);

	bool IsValid() const { return Device != nullptr; }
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
	bool RecordDrawCalls(const std::vector<FVulkanDrawCall>& Calls, bool Scene, VkBuffer VertexBuffer, VkBuffer IndexBuffer);
	void ResetPendingQueries();
	bool CaptureScene();
	bool ResumeRenderPass();
	const FVulkanTexture* GetSceneSnapshot(int Width, int Height);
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
	bool RecordTargetPass(const FTargetPass& Pass, FTargetGeometry& Geometry);
	bool UploadTextures();
	bool CreateBuffer(VkDeviceSize Size, VkBufferUsageFlags Usage, VkBuffer& Buffer, VkDeviceMemory& Memory, const void* Data);
	bool UploadFrameBuffer(FVulkanGeometryBuffer& Target, VkDeviceSize Size, VkBufferUsageFlags Usage, const void* Data);
	void DestroyFrameBuffer(FVulkanGeometryBuffer& Target);
	VkPipeline GetPipeline(int BlendMode, int Topology, int ColorWriteEnable, int DepthTest = 1, int DepthWrite = 1, bool Scene = false, const FVulkanDrawCall* Stencil = nullptr, int CullMode = 2, int DepthBias = 0);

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
	std::map<std::pair<std::array<const FVulkanTexture*, 9>, bool>, VkDescriptorSet> MaterialDescriptors;
	std::vector<std::pair<VkBuffer, VkDeviceMemory>> DeferredBuffers;
	std::vector<VkDeviceMemory> DeferredMemory;
	FVulkanGeometryBuffer FrameVertexBuffer;
	FVulkanGeometryBuffer FrameIndexBuffer;
	std::vector<FTargetGeometry> TargetGeometryBuffers;
	std::vector<std::unique_ptr<FVulkanTexture>> DeferredTextures;
	const FVulkanTexture* WhiteTexture = nullptr;
	VkSampler LightmapSampler = VK_NULL_HANDLE;
	float DefaultLightmapBias = 0.f;
	const FVulkanFrame* Frame = nullptr;
	std::map<const FVulkanFrame*, std::map<const FVulkanTexture*, uint32_t>> PendingFrames;
	std::map<const FVulkanTexture*, uint32_t> PreservedTextures;
	const FVulkanTexture* ActiveTarget = nullptr;
	const FVulkanTexture* SceneSnapshot = nullptr;
	std::vector<FVulkanTexture*> SceneSnapshots;
	uint32_t ActiveImageIndex = 0;
	int ActivePass = 0;
	std::deque<FTargetPass> TargetPasses;
	bool TargetBatchActive = false;
	uint64_t GraphicsSubmitCount = 0;
	VkBuffer ReadbackBuffer = VK_NULL_HANDLE;
	VkDeviceMemory ReadbackMemory = VK_NULL_HANDLE;
	VkDeviceSize ReadbackBytes = 0;
	bool ReadbackRequested = false;
	bool ReadbackReady = false;
	std::unique_ptr<FVulkanAntiAliasing> AntiAliasing;
	int AntiAliasingMode = 1;
};
