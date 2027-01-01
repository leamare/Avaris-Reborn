#pragma once

#include <chrono>
#include <cstdint>
#include <initializer_list>
#include <memory>
#include <string>
#include <vector>
#include <vulkan/vulkan.h>

#include "AntiAliasing.h"

inline bool VulkanDepthHasStencil(VkFormat Format)
{
	return Format == VK_FORMAT_D24_UNORM_S8_UINT || Format == VK_FORMAT_D32_SFLOAT_S8_UINT;
}

struct FVulkanSceneSettings
{
	int AntiAliasing = AA_FXAA;
	float Scale = 1.f;			// Width and height of the scene in relation to the window.
	int Upscaling = 0;			// 0 bilinear, 1 FSR 1, 2 FSR 3 instead of the anti-aliasing
	bool Occlusion = false;

	bool operator==(const FVulkanSceneSettings& Other) const
	{
		return AntiAliasing == Other.AntiAliasing && Scale == Other.Scale && Upscaling == Other.Upscaling && Occlusion == Other.Occlusion;
	}
};

class FVulkanMotion;
class FVulkanUpscaler;
struct FVulkanFrame;

struct FVulkanSceneImage
{
	VkImage Image = VK_NULL_HANDLE;
	VkDeviceMemory Memory = VK_NULL_HANDLE;
	VkImageView View = VK_NULL_HANDLE;
	VkSampler Sampler = VK_NULL_HANDLE;
};

// The camera of a part of the frame, for passes that need positions back from depth. Matrices as the engine has them,
// for row vectors.
struct FVulkanView
{
	float Projection[4][4];
	float WorldToCamera[4][4];
	float Viewport[4];
	uint32_t Indices = 0;		// Drawn with it into depth.
};

// Everything between the draw calls of the world and the window: a target of its own for the scene when anti-aliasing
// or another resolution asks for one, and the ambient occlusion from a depth pass before the scene.
class FVulkanScene
{
public:
	FVulkanScene();
	~FVulkanScene();
	bool Initialize(VkDevice Device, VkPhysicalDevice PhysicalDevice, VkDescriptorPool DescriptorPool,
		VkFormat ColorFormat, VkFormat DepthFormat, VkExtent2D Extent,
		const std::vector<VkFramebuffer>& Framebuffers, const FVulkanSceneSettings& Settings);
	void Shutdown();
	// Otherwise the scene goes straight to the window.
	bool IsOffscreen() const { return Offscreen; }
	void BeginScene(VkCommandBuffer CommandBuffer, const float ClearColor[4]);
	void ResumeScene(VkCommandBuffer CommandBuffer);
	void ResumeOverlay(VkCommandBuffer CommandBuffer, uint32_t ImageIndex);
	bool Resolve(VkCommandBuffer CommandBuffer, uint32_t ImageIndex);
	void BeginDepth(VkCommandBuffer CommandBuffer);
	// After the end of the depth pass.
	void RenderOcclusion(VkCommandBuffer CommandBuffer, const std::vector<FVulkanView>& Views);
	bool HasOcclusion() const { return Settings.Occlusion; }
	bool HasDepth() const { return Settings.Occlusion || IsTemporal(); }
	// The picture is put together from several frames. Needs RenderMotion after the depth pass, then what BeginReactive
	// is for: how transparent the picture is where.
	bool IsTemporal() const { return Settings.Upscaling == 2; }
	bool RenderMotion(VkCommandBuffer CommandBuffer, const FVulkanFrame& Frame, const std::vector<FVulkanView>& Views,
		VkBuffer Vertices, VkBuffer PreviousVertices, VkBuffer Indices);
	void BeginReactive(VkCommandBuffer CommandBuffer);
	VkImageView GetOcclusionView() const { return Occlusion.View; }
	VkSampler GetOcclusionSampler() const { return Occlusion.Sampler; }
	int GetOcclusionStep() const { return Offscreen && Settings.AntiAliasing == AA_SSAA ? 2 : 1; }
	// More than one if the scene image has several for each pixel.
	VkSampleCountFlagBits GetSceneSamples() const { return VkSampleCountFlagBits(MultisampleCount(Settings.AntiAliasing)); }
	VkImage GetSceneImage() const { return SceneColor.Image; }
	VkRenderPass GetSceneRenderPass() const { return SceneRenderPass; }
	VkRenderPass GetOverlayRenderPass() const { return OverlayRenderPass; }
	VkRenderPass GetDepthRenderPass() const { return DepthRenderPass; }
	VkRenderPass GetReactiveRenderPass() const { return ReactiveRenderPass; }
	VkExtent2D GetSceneExtent() const { return SceneExtent; }
	VkExtent2D GetRenderExtent() const { return RenderExtent; }
	const char* GetError() const { return Error.c_str(); }

private:
	struct FInput
	{
		const FVulkanSceneImage* Image;
		VkImageLayout Layout;
	};
	struct FPass
	{
		VkDescriptorSetLayout DescriptorLayout = VK_NULL_HANDLE;
		VkPipelineLayout PipelineLayout = VK_NULL_HANDLE;
		VkDescriptorSet Descriptor = VK_NULL_HANDLE;
		VkPipeline Pipeline = VK_NULL_HANDLE;
		VkRenderPass RenderPass = VK_NULL_HANDLE;
		VkFramebuffer Framebuffer = VK_NULL_HANDLE;		// None for the pass into the window.
		VkExtent2D Extent{};
		float Constants[4] = {};
	};
	VkDevice Device = VK_NULL_HANDLE;
	VkPhysicalDevice PhysicalDevice = VK_NULL_HANDLE;
	VkDescriptorPool DescriptorPool = VK_NULL_HANDLE;
	VkFormat ColorFormat = VK_FORMAT_UNDEFINED;
	VkFormat DepthFormat = VK_FORMAT_UNDEFINED;
	VkExtent2D Extent{};
	VkExtent2D RenderExtent{};
	VkExtent2D SceneExtent{};		// Larger than RenderExtent with SSAA.
	FVulkanSceneSettings Settings;
	bool Offscreen = false;
	std::string Error;
	std::vector<VkFramebuffer> Framebuffers;
	FVulkanSceneImage SceneColor;
	FVulkanSceneImage SceneDepth;
	FVulkanSceneImage Resolved;		// Anti-aliased, where the upscaling reads it.
	FVulkanSceneImage Upscaled;
	FVulkanSceneImage Depth;		// Of the depth pass.
	FVulkanSceneImage OcclusionDistance;
	FVulkanSceneImage Occlusion;
	FVulkanSceneImage MotionVectors;
	FVulkanSceneImage Reactive;
	VkRenderPass SceneRenderPass = VK_NULL_HANDLE;
	VkRenderPass ContinueSceneRenderPass = VK_NULL_HANDLE;
	VkRenderPass OverlayRenderPass = VK_NULL_HANDLE;
	VkRenderPass ContinueOverlayRenderPass = VK_NULL_HANDLE;
	VkRenderPass DepthRenderPass = VK_NULL_HANDLE;
	VkRenderPass MotionRenderPass = VK_NULL_HANDLE;
	VkRenderPass ReactiveRenderPass = VK_NULL_HANDLE;
	VkFramebuffer SceneFramebuffer = VK_NULL_HANDLE;
	VkFramebuffer DepthFramebuffer = VK_NULL_HANDLE;
	VkFramebuffer MotionFramebuffer = VK_NULL_HANDLE;
	VkFramebuffer ReactiveFramebuffer = VK_NULL_HANDLE;
	std::unique_ptr<FVulkanMotion> Motion;
	std::unique_ptr<FVulkanUpscaler> Upscaler;
	FVulkanView UpscalerView{};		// The camera of the frame.
	float UpscalerJitter[2] = {};
	std::chrono::steady_clock::time_point LastFrameTime;
	std::vector<FPass> ResolvePasses;	// The last one draws into the window.
	std::vector<FPass> OcclusionPasses;
	std::vector<FPass> MotionPasses;

	bool Check(VkResult Result, const char* Stage);
	bool Create();
	bool CreateImage(FVulkanSceneImage& Image, VkFormat Format, VkExtent2D Size, VkImageUsageFlags Usage, VkFilter Filter,
		VkSampleCountFlagBits Samples = VK_SAMPLE_COUNT_1_BIT);
	bool CreateRenderPass(VkRenderPass& Pass, const VkAttachmentDescription* Color, const VkAttachmentDescription* Depth, bool IntoWindow = false);
	bool CreateFramebuffer(VkFramebuffer& Framebuffer, VkRenderPass Pass, std::initializer_list<VkImageView> Views, VkExtent2D Size);
	bool CreateScene();
	bool CreateDepth();
	bool CreateOcclusion();
	bool CreateUpscaler();
	bool Upscale(VkCommandBuffer CommandBuffer);
	// Target null draws into the window.
	bool AddPass(std::vector<FPass>& Passes, const unsigned char* Shader, unsigned ShaderSize, std::initializer_list<FInput> Inputs,
		const FVulkanSceneImage* Target, VkFormat TargetFormat, VkExtent2D TargetExtent, VkExtent2D SourceExtent, uint32_t ConstantsSize, int Stage = 0);
	void DrawPass(VkCommandBuffer CommandBuffer, const FPass& Pass, const VkRect2D& Area, const void* Constants, uint32_t ConstantsSize);
	void DestroyPasses(std::vector<FPass>& Passes);
	void DestroyImage(FVulkanSceneImage& Image);
	void DestroyRenderPass(VkRenderPass& Pass);
	void DestroyFramebuffer(VkFramebuffer& Framebuffer);
};
