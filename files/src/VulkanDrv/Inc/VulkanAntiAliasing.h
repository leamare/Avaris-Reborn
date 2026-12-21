#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include <vulkan/vulkan.h>

inline bool VulkanDepthHasStencil(VkFormat Format)
{
	return Format == VK_FORMAT_D24_UNORM_S8_UINT || Format == VK_FORMAT_D32_SFLOAT_S8_UINT;
}

struct FVulkanAntiAliasingImage
{
	VkImage Image = VK_NULL_HANDLE;
	VkDeviceMemory Memory = VK_NULL_HANDLE;
	VkImageView View = VK_NULL_HANDLE;
	VkSampler Sampler = VK_NULL_HANDLE;
	VkImageLayout Layout = VK_IMAGE_LAYOUT_UNDEFINED;
};

class FVulkanAntiAliasing
{
public:
	bool Initialize(VkDevice Device, VkPhysicalDevice PhysicalDevice, VkDescriptorPool DescriptorPool,
		VkFormat ColorFormat, VkFormat DepthFormat, VkExtent2D Extent,
		const std::vector<VkImageView>& DepthViews, const std::vector<VkFramebuffer>& Framebuffers, int Mode);
	void Shutdown();
	void BeginScene(VkCommandBuffer CommandBuffer, uint32_t ImageIndex, const float ClearColor[4]);
	void ResumeScene(VkCommandBuffer CommandBuffer, uint32_t ImageIndex);
	void ResumeOverlay(VkCommandBuffer CommandBuffer, uint32_t ImageIndex);
	VkImage GetSceneImage() const { return SceneColor.Image; }
	void Resolve(VkCommandBuffer CommandBuffer, uint32_t ImageIndex);
	VkRenderPass GetSceneRenderPass() const { return SceneRenderPass; }
	VkRenderPass GetOverlayRenderPass() const { return OverlayRenderPass; }
	VkExtent2D GetSceneExtent() const { return SceneExtent; }
	int GetSceneScale() const { return Mode == 2 ? 2 : 1; }
	const char* GetError() const { return Error.c_str(); }

private:
	VkDevice Device = VK_NULL_HANDLE;
	VkPhysicalDevice PhysicalDevice = VK_NULL_HANDLE;
	VkDescriptorPool DescriptorPool = VK_NULL_HANDLE;
	VkFormat ColorFormat = VK_FORMAT_UNDEFINED;
	VkFormat DepthFormat = VK_FORMAT_UNDEFINED;
	VkExtent2D Extent{};
	VkExtent2D SceneExtent{};
	int Mode = 0;
	std::string Error;
	FVulkanAntiAliasingImage SceneColor;
	FVulkanAntiAliasingImage SceneDepth;
	std::vector<VkImageView> DepthViews;
	std::vector<VkFramebuffer> Framebuffers;
	std::vector<VkFramebuffer> SceneFramebuffers;
	VkRenderPass SceneRenderPass = VK_NULL_HANDLE;
	VkRenderPass ContinueSceneRenderPass = VK_NULL_HANDLE;
	VkRenderPass OverlayRenderPass = VK_NULL_HANDLE;
	VkRenderPass ContinueOverlayRenderPass = VK_NULL_HANDLE;
	VkDescriptorSetLayout ColorDescriptorLayout = VK_NULL_HANDLE;
	VkDescriptorSetLayout ColorDepthDescriptorLayout = VK_NULL_HANDLE;
	VkPipelineLayout ColorPipelineLayout = VK_NULL_HANDLE;
	VkPipelineLayout ColorDepthPipelineLayout = VK_NULL_HANDLE;
	VkDescriptorSet ColorSet = VK_NULL_HANDLE;
	VkDescriptorSet ColorDepthSet = VK_NULL_HANDLE;
	VkPipeline ResolvePipeline = VK_NULL_HANDLE;

	bool Check(VkResult Result, const char* Stage);
	bool CreateImage(FVulkanAntiAliasingImage& Image, VkFormat Format, VkImageUsageFlags Usage, VkFilter Filter);
	bool CreateDescriptorLayouts();
	bool CreateFramebuffers();
	bool CreateDescriptors();
	bool CreatePipeline();
	void DestroyImage(FVulkanAntiAliasingImage& Image);
};
