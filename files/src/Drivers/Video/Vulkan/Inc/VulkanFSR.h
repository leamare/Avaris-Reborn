#pragma once

#include <memory>
#include <string>
#include <vulkan/vulkan.h>

// FSR 3 (src/ThirdParty/FidelityFX) on Vulkan: puts the picture together from this frame and the ones before it, which smooths
// edges and brings back detail that a lower resolution lost.
class FVulkanUpscaler
{
public:
	struct FImage
	{
		VkImageView View = VK_NULL_HANDLE;
		VkImageLayout Layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
	};
	struct FFrame
	{
		FImage Color;
		FImage Depth;
		FImage Motion;		// To the place in the last frame, in parts of the picture.
		FImage Reactive;	// How much of a pixel is transparent and has no depth or motion of its own.
		float Jitter[2] = {};
		float Near = 1.f;
		float Far = 1000.f;
		float FieldOfView = 1.f;	// Vertical, in radians.
		float Milliseconds = 16.f;	// Since the last frame.
		bool Reset = false;			// The last frame showed something else.
	};

	FVulkanUpscaler();
	~FVulkanUpscaler();
	// Turns on what the shaders need in Features, false without it.
	static bool GetFeatures(const VkPhysicalDeviceFeatures& Supported, VkPhysicalDeviceFeatures& Features);
	bool Initialize(VkDevice Device, VkPhysicalDevice PhysicalDevice, VkExtent2D RenderExtent, VkExtent2D OutputExtent);
	void Shutdown();
	// Once for each submission of the command buffer, which has to be complete before the next one is recorded.
	bool Dispatch(VkCommandBuffer CommandBuffer, const FFrame& Frame);
	// In VK_IMAGE_LAYOUT_GENERAL.
	VkImageView GetOutput() const;
	VkSampler GetSampler() const;
	const char* GetError() const;
	// Where the camera has to point in the frame, in pixels of the scene.
	static void GetJitter(uint32_t FrameIndex, VkExtent2D RenderExtent, VkExtent2D OutputExtent, float Jitter[2]);

private:
	struct FBackend;
	std::unique_ptr<FBackend> Backend;
	std::string Error;
};
