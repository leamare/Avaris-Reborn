#include "VulkanContext.h"
#include "VulkanFSR.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

#include "PrimitiveVert.h"
#include "PrimitiveFrag.h"

bool VulkanSaveBMP(const char* Filename, int Width, int Height, const void* Pixels)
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

FVulkanContext::~FVulkanContext()
{
	Shutdown();
}

bool FVulkanContext::Check(VkResult Result, const char* Stage)
{
	if (Result == VK_SUCCESS)
		return true;
	Error = std::string(Stage) + " failed with VkResult " + std::to_string(Result);
	return false;
}

VkPipelineRasterizationStateCreateInfo VulkanRasterState(int CullMode, int DepthBias)
{
	VkPipelineRasterizationStateCreateInfo Raster{};
	Raster.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
	Raster.polygonMode = VK_POLYGON_MODE_FILL;
	Raster.cullMode = CullMode == 0 ? VK_CULL_MODE_BACK_BIT : CullMode == 1 ? VK_CULL_MODE_FRONT_BIT : VK_CULL_MODE_NONE;
	Raster.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
	Raster.depthBiasEnable = DepthBias != 0;
	Raster.depthBiasConstantFactor = -1280.f * DepthBias;
	Raster.depthBiasSlopeFactor = -5.f * DepthBias / 65536.f;
	Raster.depthBiasClamp = 0.f;
	Raster.lineWidth = 1.f;
	return Raster;
}

static bool HasExtension(const std::vector<VkExtensionProperties>& Extensions, const char* Name)
{
	for (const VkExtensionProperties& Extension : Extensions)
		if (!strcmp(Extension.extensionName, Name))
			return true;
	return false;
}

bool FVulkanContext::CreateInstance()
{
	uint32_t ExtensionCount = 0;
	const char* const* Extensions = SDL_Vulkan_GetInstanceExtensions(&ExtensionCount);
	if (!Extensions)
	{
		Error = SDL_GetError();
		return false;
	}
	VkApplicationInfo ApplicationInfo{};
	ApplicationInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
	ApplicationInfo.pApplicationName = "Avaris";
	ApplicationInfo.applicationVersion = 1;
	ApplicationInfo.pEngineName = "Avaris";
	ApplicationInfo.engineVersion = 1;
	ApplicationInfo.apiVersion = VK_API_VERSION_1_0;
	VkInstanceCreateInfo CreateInfo{};
	CreateInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
	CreateInfo.pApplicationInfo = &ApplicationInfo;
	std::vector<const char*> Enabled(Extensions, Extensions + ExtensionCount);
	uint32_t AvailableCount = 0;
	vkEnumerateInstanceExtensionProperties(nullptr, &AvailableCount, nullptr);
	std::vector<VkExtensionProperties> Available(AvailableCount);
	vkEnumerateInstanceExtensionProperties(nullptr, &AvailableCount, Available.data());
	PhysicalDeviceProperties2 = HasExtension(Available, VK_KHR_GET_PHYSICAL_DEVICE_PROPERTIES_2_EXTENSION_NAME);
	if (PhysicalDeviceProperties2)
		Enabled.push_back(VK_KHR_GET_PHYSICAL_DEVICE_PROPERTIES_2_EXTENSION_NAME);
	CreateInfo.enabledExtensionCount = static_cast<uint32_t>(Enabled.size());
	CreateInfo.ppEnabledExtensionNames = Enabled.data();
	return Check(vkCreateInstance(&CreateInfo, nullptr, &Instance), "vkCreateInstance");
}

// Feature is a chain of feature structures the driver fills in.
bool FVulkanContext::SupportsDeviceFeature(std::initializer_list<const char*> Names, void* Feature) const
{
	if (!PhysicalDeviceProperties2)
		return false;
	uint32_t Count = 0;
	vkEnumerateDeviceExtensionProperties(PhysicalDevice, nullptr, &Count, nullptr);
	std::vector<VkExtensionProperties> Extensions(Count);
	vkEnumerateDeviceExtensionProperties(PhysicalDevice, nullptr, &Count, Extensions.data());
	for (const char* Name : Names)
		if (!HasExtension(Extensions, Name))
			return false;
	const auto GetFeatures2 = reinterpret_cast<PFN_vkGetPhysicalDeviceFeatures2KHR>(vkGetInstanceProcAddr(Instance, "vkGetPhysicalDeviceFeatures2KHR"));
	if (!GetFeatures2)
		return false;
	VkPhysicalDeviceFeatures2KHR Features{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2_KHR, Feature};
	GetFeatures2(PhysicalDevice, &Features);
	return true;
}

bool FVulkanContext::SelectDevice()
{
	uint32_t DeviceCount = 0;
	if (!Check(vkEnumeratePhysicalDevices(Instance, &DeviceCount, nullptr), "vkEnumeratePhysicalDevices"))
		return false;
	if (!DeviceCount)
	{
		Error = "No Vulkan physical devices found";
		return false;
	}
	std::vector<VkPhysicalDevice> Devices(DeviceCount);
	if (!Check(vkEnumeratePhysicalDevices(Instance, &DeviceCount, Devices.data()), "vkEnumeratePhysicalDevices"))
		return false;
	int BestScore = -1;
	for (VkPhysicalDevice Candidate : Devices)
	{
		uint32_t FamilyCount = 0;
		vkGetPhysicalDeviceQueueFamilyProperties(Candidate, &FamilyCount, nullptr);
		std::vector<VkQueueFamilyProperties> Families(FamilyCount);
		vkGetPhysicalDeviceQueueFamilyProperties(Candidate, &FamilyCount, Families.data());
		for (uint32_t Family = 0; Family < FamilyCount; ++Family)
		{
			if (!(Families[Family].queueFlags & VK_QUEUE_GRAPHICS_BIT))
				continue;
			VkBool32 PresentSupport = VK_FALSE;
			if (!Check(vkGetPhysicalDeviceSurfaceSupportKHR(Candidate, Family, Surface, &PresentSupport),
				"vkGetPhysicalDeviceSurfaceSupportKHR"))
				return false;
			if (!PresentSupport)
				continue;
			VkPhysicalDeviceFeatures Features{};
			vkGetPhysicalDeviceFeatures(Candidate, &Features);
			if (!Features.textureCompressionBC)
				continue;
			VkPhysicalDeviceProperties Properties{};
			vkGetPhysicalDeviceProperties(Candidate, &Properties);
			int Score = Properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 100 : 1;
			if (Score > BestScore)
			{
				BestScore = Score;
				PhysicalDevice = Candidate;
				QueueFamily = Family;
				DeviceName = Properties.deviceName;
				MaxAnisotropy = Features.samplerAnisotropy ? Properties.limits.maxSamplerAnisotropy : 1.f;
			}
		}
	}
	if (PhysicalDevice == VK_NULL_HANDLE)
	{
		Error = "No graphics queue supports the SDL presentation surface";
		return false;
	}
	float Priority = 1.0f;
	VkDeviceQueueCreateInfo QueueInfo{};
	QueueInfo.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
	QueueInfo.queueFamilyIndex = QueueFamily;
	QueueInfo.queueCount = 1;
	QueueInfo.pQueuePriorities = &Priority;
	std::vector<const char*> Extensions = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
	void* FeatureChain = nullptr;
	VkPhysicalDevicePresentWaitFeaturesKHR WaitFeature{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PRESENT_WAIT_FEATURES_KHR};
	VkPhysicalDevicePresentIdFeaturesKHR IdFeature{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PRESENT_ID_FEATURES_KHR, &WaitFeature};
	const bool PresentWait = SupportsDeviceFeature({VK_KHR_PRESENT_ID_EXTENSION_NAME, VK_KHR_PRESENT_WAIT_EXTENSION_NAME}, &IdFeature) &&
		IdFeature.presentId && WaitFeature.presentWait;
	if (PresentWait)
	{
		Extensions.push_back(VK_KHR_PRESENT_ID_EXTENSION_NAME);
		Extensions.push_back(VK_KHR_PRESENT_WAIT_EXTENSION_NAME);
		FeatureChain = &IdFeature;
	}
	VkPhysicalDevicePresentModeFifoLatestReadyFeaturesEXT LatestFeature{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PRESENT_MODE_FIFO_LATEST_READY_FEATURES_EXT};
	LatestReady = SupportsDeviceFeature({VK_EXT_PRESENT_MODE_FIFO_LATEST_READY_EXTENSION_NAME}, &LatestFeature) && LatestFeature.presentModeFifoLatestReady;
	if (LatestReady)
	{
		Extensions.push_back(VK_EXT_PRESENT_MODE_FIFO_LATEST_READY_EXTENSION_NAME);
		LatestFeature.pNext = FeatureChain;
		FeatureChain = &LatestFeature;
	}
	VkDeviceCreateInfo CreateInfo{};
	CreateInfo.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
	CreateInfo.queueCreateInfoCount = 1;
	CreateInfo.pQueueCreateInfos = &QueueInfo;
	CreateInfo.pNext = FeatureChain;
	CreateInfo.enabledExtensionCount = static_cast<uint32_t>(Extensions.size());
	CreateInfo.ppEnabledExtensionNames = Extensions.data();
	VkPhysicalDeviceFeatures Enabled{};
	Enabled.textureCompressionBC = VK_TRUE;
	Enabled.samplerAnisotropy = MaxAnisotropy > 1.f;
	VkPhysicalDeviceFeatures Supported{};
	vkGetPhysicalDeviceFeatures(PhysicalDevice, &Supported);
	TemporalUpscaling = FVulkanUpscaler::GetFeatures(Supported, Enabled);
	CreateInfo.pEnabledFeatures = &Enabled;
	if (!Check(vkCreateDevice(PhysicalDevice, &CreateInfo, nullptr, &Device), "vkCreateDevice"))
		return false;
	vkGetDeviceQueue(Device, QueueFamily, 0, &Queue);
	WaitForPresent = PresentWait ? reinterpret_cast<PFN_vkWaitForPresentKHR>(vkGetDeviceProcAddr(Device, "vkWaitForPresentKHR")) : nullptr;
	return true;
}

// A tear-free mode where a new frame replaces the queued one, or FIFO without one.
VkPresentModeKHR FVulkanContext::GetReplacingPresentMode() const
{
	uint32_t Count = 0;
	vkGetPhysicalDeviceSurfacePresentModesKHR(PhysicalDevice, Surface, &Count, nullptr);
	std::vector<VkPresentModeKHR> Modes(Count);
	vkGetPhysicalDeviceSurfacePresentModesKHR(PhysicalDevice, Surface, &Count, Modes.data());
	if (std::find(Modes.begin(), Modes.end(), VK_PRESENT_MODE_MAILBOX_KHR) != Modes.end())
		return VK_PRESENT_MODE_MAILBOX_KHR;
	if (LatestReady && std::find(Modes.begin(), Modes.end(), VK_PRESENT_MODE_FIFO_LATEST_READY_EXT) != Modes.end())
		return VK_PRESENT_MODE_FIFO_LATEST_READY_EXT;
	return VK_PRESENT_MODE_FIFO_KHR;
}

// Called after each present, right before the engine samples input for the next frame.
void FVulkanContext::LimitPresentQueue()
{
	if (WaitForPresent)
	{
		// One frame may wait for the display. The timeout covers windows that are not shown.
		if (PresentId > SwapchainFirstPresentId)
			WaitForPresent(Device, Swapchain, PresentId - 1, 100000000);
	}
	else if (PacePresents)
	{
		const SDL_DisplayMode* Mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(Window));
		const double Rate = Mode && Mode->refresh_rate > 0.f ? Mode->refresh_rate : 60.0;
		const uint64_t Interval = static_cast<uint64_t>(SDL_NS_PER_SECOND / Rate);
		const uint64_t Now = SDL_GetTicksNS();
		if (NextPresentTime + Interval < Now)
			NextPresentTime = Now;
		else if (NextPresentTime > Now)
			SDL_DelayPrecise(NextPresentTime - Now);
		NextPresentTime += Interval;
	}
}

bool FVulkanContext::CreateSwapchain()
{
	VkSurfaceCapabilitiesKHR Capabilities{};
	if (!Check(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(PhysicalDevice, Surface, &Capabilities),
		"vkGetPhysicalDeviceSurfaceCapabilitiesKHR"))
		return false;
	uint32_t FormatCount = 0;
	if (!Check(vkGetPhysicalDeviceSurfaceFormatsKHR(PhysicalDevice, Surface, &FormatCount, nullptr),
		"vkGetPhysicalDeviceSurfaceFormatsKHR"))
		return false;
	if (!FormatCount)
	{
		Error = "The presentation surface has no supported formats";
		return false;
	}
	std::vector<VkSurfaceFormatKHR> Formats(FormatCount);
	if (!Check(vkGetPhysicalDeviceSurfaceFormatsKHR(PhysicalDevice, Surface, &FormatCount, Formats.data()),
		"vkGetPhysicalDeviceSurfaceFormatsKHR"))
		return false;
	VkSurfaceFormatKHR Selected = Formats[0];
	for (const VkSurfaceFormatKHR& Candidate : Formats)
		if (Candidate.format == VK_FORMAT_B8G8R8A8_UNORM)
		{
			Selected = Candidate;
			break;
		}
	Format = Selected.format;
	if (Capabilities.currentExtent.width != UINT32_MAX)
		Extent = Capabilities.currentExtent;
	else
	{
		int Width = 0, Height = 0;
		SDL_GetWindowSizeInPixels(Window, &Width, &Height);
		Extent.width = std::clamp(static_cast<uint32_t>(Width), Capabilities.minImageExtent.width, Capabilities.maxImageExtent.width);
		Extent.height = std::clamp(static_cast<uint32_t>(Height), Capabilities.minImageExtent.height, Capabilities.maxImageExtent.height);
	}
	// Frames queued by FIFO make the cursor and camera trail the mouse. Wayland says
	// when a frame is on screen, so Present can wait for it. X11 drivers report that
	// at once; there a new frame replaces the queued one and Present keeps the pace.
	const char* Driver = SDL_GetCurrentVideoDriver();
	const bool Wayland = Driver && !SDL_strcmp(Driver, "wayland");
	if (!Wayland)
		WaitForPresent = nullptr;
	const VkPresentModeKHR PresentMode = WaitForPresent ? VK_PRESENT_MODE_FIFO_KHR : GetReplacingPresentMode();
	PacePresents = PresentMode != VK_PRESENT_MODE_FIFO_KHR;
	NextPresentTime = 0;
	uint32_t ImageCount = Capabilities.minImageCount + (WaitForPresent || PacePresents ? 1 : 0);
	if (Capabilities.maxImageCount)
		ImageCount = std::min(ImageCount, Capabilities.maxImageCount);
	VkSwapchainCreateInfoKHR CreateInfo{};
	CreateInfo.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
	CreateInfo.surface = Surface;
	CreateInfo.minImageCount = ImageCount;
	CreateInfo.imageFormat = Format;
	CreateInfo.imageColorSpace = Selected.colorSpace;
	CreateInfo.imageExtent = Extent;
	CreateInfo.imageArrayLayers = 1;
	CreateInfo.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
	CreateInfo.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
	CreateInfo.preTransform = Capabilities.currentTransform;
	CreateInfo.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
	CreateInfo.presentMode = PresentMode;
	CreateInfo.clipped = VK_TRUE;
	if (!Check(vkCreateSwapchainKHR(Device, &CreateInfo, nullptr, &Swapchain), "vkCreateSwapchainKHR"))
		return false;
	uint32_t ActualImageCount = 0;
	if (!Check(vkGetSwapchainImagesKHR(Device, Swapchain, &ActualImageCount, nullptr), "vkGetSwapchainImagesKHR"))
		return false;
	Images.resize(ActualImageCount);
	if (!Check(vkGetSwapchainImagesKHR(Device, Swapchain, &ActualImageCount, Images.data()), "vkGetSwapchainImagesKHR"))
		return false;
	ImageLayouts.assign(Images.size(), VK_IMAGE_LAYOUT_UNDEFINED);
	VkSemaphoreCreateInfo SemaphoreInfo{};
	SemaphoreInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
	RenderSemaphores.resize(Images.size());
	for (VkSemaphore& Semaphore : RenderSemaphores)
		if (!Check(vkCreateSemaphore(Device, &SemaphoreInfo, nullptr, &Semaphore), "vkCreateSemaphore presentation"))
			return false;
	ImageViews.clear();
	ImageViews.reserve(Images.size());
	for (VkImage Image : Images)
	{
		VkImageViewCreateInfo ViewInfo{};
		ViewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
		ViewInfo.image = Image;
		ViewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
		ViewInfo.format = Format;
		ViewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
		ViewInfo.subresourceRange.levelCount = 1;
		ViewInfo.subresourceRange.layerCount = 1;
		VkImageView View = VK_NULL_HANDLE;
		if (!Check(vkCreateImageView(Device, &ViewInfo, nullptr, &View), "vkCreateImageView"))
			return false;
		ImageViews.push_back(View);
	}
	return CreateDepthResources();
}

bool FVulkanContext::CreateDepthResources()
{
	VkFormatProperties Properties{};
	vkGetPhysicalDeviceFormatProperties(PhysicalDevice, DepthFormat, &Properties);
	if (!(Properties.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT))
	{
		DepthFormat = VK_FORMAT_D32_SFLOAT_S8_UINT;
		vkGetPhysicalDeviceFormatProperties(PhysicalDevice, DepthFormat, &Properties);
		if (!(Properties.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT))
		{
			Error = "The Vulkan device has no depth/stencil format for sky masking";
			return false;
		}
	}
	DepthImages.resize(Images.size());
	DepthMemories.resize(Images.size());
	DepthViews.resize(Images.size());
	VkPhysicalDeviceMemoryProperties MemoryProperties{};
	vkGetPhysicalDeviceMemoryProperties(PhysicalDevice, &MemoryProperties);
	for (size_t Index = 0; Index < Images.size(); ++Index)
	{
		VkImageCreateInfo ImageInfo{};
		ImageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
		ImageInfo.imageType = VK_IMAGE_TYPE_2D;
		ImageInfo.format = DepthFormat;
		ImageInfo.extent = {Extent.width, Extent.height, 1};
		ImageInfo.mipLevels = 1;
		ImageInfo.arrayLayers = 1;
		ImageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
		ImageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
		ImageInfo.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
		ImageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
		if (!Check(vkCreateImage(Device, &ImageInfo, nullptr, &DepthImages[Index]), "vkCreateImage depth"))
			return false;
		VkMemoryRequirements Requirements{};
		vkGetImageMemoryRequirements(Device, DepthImages[Index], &Requirements);
		uint32_t MemoryType = UINT32_MAX;
		for (uint32_t Type = 0; Type < MemoryProperties.memoryTypeCount; ++Type)
			if ((Requirements.memoryTypeBits & (1u << Type)) && (MemoryProperties.memoryTypes[Type].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT))
			{
				MemoryType = Type;
				break;
			}
		if (MemoryType == UINT32_MAX)
		{
			Error = "No device-local depth memory";
			return false;
		}
		VkMemoryAllocateInfo AllocateInfo{};
		AllocateInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
		AllocateInfo.allocationSize = Requirements.size;
		AllocateInfo.memoryTypeIndex = MemoryType;
		if (!Check(vkAllocateMemory(Device, &AllocateInfo, nullptr, &DepthMemories[Index]), "vkAllocateMemory depth") ||
			!Check(vkBindImageMemory(Device, DepthImages[Index], DepthMemories[Index], 0), "vkBindImageMemory depth"))
			return false;
		VkImageViewCreateInfo ViewInfo{};
		ViewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
		ViewInfo.image = DepthImages[Index];
		ViewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
		ViewInfo.format = DepthFormat;
		ViewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT |
			(VulkanDepthHasStencil(DepthFormat) ? VK_IMAGE_ASPECT_STENCIL_BIT : 0);
		ViewInfo.subresourceRange.levelCount = 1;
		ViewInfo.subresourceRange.layerCount = 1;
		if (!Check(vkCreateImageView(Device, &ViewInfo, nullptr, &DepthViews[Index]), "vkCreateImageView depth"))
			return false;
	}
	return true;
}

bool FVulkanContext::CreateRenderPass()
{
	VkAttachmentDescription Attachment{};
	Attachment.format = Format;
	Attachment.samples = VK_SAMPLE_COUNT_1_BIT;
	Attachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
	Attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
	Attachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
	Attachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
	Attachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
	Attachment.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
	VkAttachmentDescription DepthAttachment{};
	DepthAttachment.format = DepthFormat;
	DepthAttachment.samples = VK_SAMPLE_COUNT_1_BIT;
	DepthAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
	DepthAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
	DepthAttachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
	DepthAttachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_STORE;
	DepthAttachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
	DepthAttachment.finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
	VkAttachmentDescription Attachments[2] = {Attachment, DepthAttachment};
	VkAttachmentReference ColorReference{};
	ColorReference.attachment = 0;
	ColorReference.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
	VkAttachmentReference DepthReference{};
	DepthReference.attachment = 1;
	DepthReference.layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
	VkSubpassDescription Subpass{};
	Subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
	Subpass.colorAttachmentCount = 1;
	Subpass.pColorAttachments = &ColorReference;
	Subpass.pDepthStencilAttachment = &DepthReference;
	VkSubpassDependency Dependency{};
	Dependency.srcSubpass = VK_SUBPASS_EXTERNAL;
	Dependency.dstSubpass = 0;
	Dependency.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
		VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
	Dependency.dstStageMask = Dependency.srcStageMask;
	Dependency.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
	Dependency.dstAccessMask = Dependency.srcAccessMask | VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
	VkRenderPassCreateInfo CreateInfo{};
	CreateInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
	CreateInfo.attachmentCount = 2;
	CreateInfo.pAttachments = Attachments;
	CreateInfo.subpassCount = 1;
	CreateInfo.pSubpasses = &Subpass;
	CreateInfo.dependencyCount = 1;
	CreateInfo.pDependencies = &Dependency;
	if (!Check(vkCreateRenderPass(Device, &CreateInfo, nullptr, &RenderPass), "vkCreateRenderPass"))
		return false;
	Attachment.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
	Attachment.initialLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
	DepthAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
	DepthAttachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
	DepthAttachment.initialLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
	Attachments[0] = Attachment;
	Attachments[1] = DepthAttachment;
	return Check(vkCreateRenderPass(Device, &CreateInfo, nullptr, &ContinueRenderPass), "vkCreateRenderPass continuation");
}

bool FVulkanContext::CreateFramebuffers()
{
	Framebuffers.clear();
	Framebuffers.reserve(ImageViews.size());
	for (size_t Index = 0; Index < ImageViews.size(); ++Index)
	{
		VkImageView Attachments[2] = {ImageViews[Index], DepthViews[Index]};
		VkFramebufferCreateInfo CreateInfo{};
		CreateInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
		CreateInfo.renderPass = RenderPass;
		CreateInfo.attachmentCount = 2;
		CreateInfo.pAttachments = Attachments;
		CreateInfo.width = Extent.width;
		CreateInfo.height = Extent.height;
		CreateInfo.layers = 1;
		VkFramebuffer Framebuffer = VK_NULL_HANDLE;
		if (!Check(vkCreateFramebuffer(Device, &CreateInfo, nullptr, &Framebuffer), "vkCreateFramebuffer"))
			return false;
		Framebuffers.push_back(Framebuffer);
	}
	return true;
}

bool FVulkanContext::CreateGraphicsResources()
{
	VkDescriptorSetLayoutBinding Binding{};
	Binding.binding = 0;
	Binding.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
	Binding.descriptorCount = 1;
	Binding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
	VkDescriptorSetLayoutBinding Bindings[10] = {Binding, Binding, Binding, Binding, Binding, Binding, Binding, Binding, Binding, Binding};
	for (int Index = 1; Index < 10; ++Index)
		Bindings[Index].binding = Index;
	VkDescriptorSetLayoutCreateInfo LayoutInfo{};
	LayoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
	LayoutInfo.bindingCount = 10;
	LayoutInfo.pBindings = Bindings;
	if (!Check(vkCreateDescriptorSetLayout(Device, &LayoutInfo, nullptr, &DescriptorLayout), "vkCreateDescriptorSetLayout"))
		return false;
	VkDescriptorPoolSize PoolSize{};
	PoolSize.type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
	PoolSize.descriptorCount = 4096 * 10;
	VkDescriptorPoolCreateInfo PoolInfo{};
	PoolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
	PoolInfo.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
	PoolInfo.maxSets = 4096;
	PoolInfo.poolSizeCount = 1;
	PoolInfo.pPoolSizes = &PoolSize;
	if (!Check(vkCreateDescriptorPool(Device, &PoolInfo, nullptr, &DescriptorPool), "vkCreateDescriptorPool"))
		return false;
	VkQueryPoolCreateInfo QueryInfo{};
	QueryInfo.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
	QueryInfo.queryType = VK_QUERY_TYPE_OCCLUSION;
	QueryInfo.queryCount = 4096;
	if (!Check(vkCreateQueryPool(Device, &QueryInfo, nullptr, &OcclusionPool), "vkCreateQueryPool occlusion"))
		return false;
	OcclusionNeedsReset.fill(true);
	PendingQueryResets.clear();
	VkPushConstantRange PushRange{};
	PushRange.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
	PushRange.size = 128;
	VkPipelineLayoutCreateInfo PipelineInfo{};
	PipelineInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
	LayoutInfo.bindingCount = 1;
	if (!Check(vkCreateDescriptorSetLayout(Device, &LayoutInfo, nullptr, &OcclusionLayout), "vkCreateDescriptorSetLayout occlusion"))
		return false;
	const VkDescriptorSetLayout SetLayouts[] = {DescriptorLayout, OcclusionLayout};
	PipelineInfo.setLayoutCount = 2;
	PipelineInfo.pSetLayouts = SetLayouts;
	PipelineInfo.pushConstantRangeCount = 1;
	PipelineInfo.pPushConstantRanges = &PushRange;
	if (!Check(vkCreatePipelineLayout(Device, &PipelineInfo, nullptr, &PipelineLayout), "vkCreatePipelineLayout"))
		return false;
	const uint8_t White[] = {255, 255, 255, 255};
	WhiteTexture = CreateTexture(1, 1, White, sizeof(White), 0);
	const uint8_t Black[] = {0, 0, 0, 255};
	BlackTexture = CreateTexture(1, 1, Black, sizeof(Black), 0);
	return WhiteTexture != nullptr && GetLightmapSampler() != VK_NULL_HANDLE;
}

VkSampler FVulkanContext::GetLightmapSampler()
{
	auto Existing = LightmapSamplers.find(DefaultLightmapBias);
	if (Existing != LightmapSamplers.end())
		return Existing->second;
	VkSamplerCreateInfo LightmapSamplerInfo{};
	LightmapSamplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
	LightmapSamplerInfo.magFilter = VK_FILTER_LINEAR;
	LightmapSamplerInfo.minFilter = VK_FILTER_LINEAR;
	LightmapSamplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
	LightmapSamplerInfo.mipLodBias = DefaultLightmapBias;
	LightmapSamplerInfo.maxLod = 1000.f;
	LightmapSamplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	LightmapSamplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	LightmapSamplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	VkSampler Sampler = VK_NULL_HANDLE;
	if (!Check(vkCreateSampler(Device, &LightmapSamplerInfo, nullptr, &Sampler), "vkCreateSampler lightmap"))
		return VK_NULL_HANDLE;
	LightmapSamplers[DefaultLightmapBias] = Sampler;
	return Sampler;
}

bool FVulkanContext::CreateSceneResources()
{
	if (OcclusionDescriptors[1] != VK_NULL_HANDLE)
		vkFreeDescriptorSets(Device, DescriptorPool, 1, &OcclusionDescriptors[1]);
	OcclusionDescriptors[1] = VK_NULL_HANDLE;
	DestroyFrameBuffer(PreviousVertexBuffer);
	for (int Attempt = 0; Attempt < 2; ++Attempt)
	{
		FVulkanSceneSettings Settings = SceneSettings;
		if (Settings.Upscaling == 2 && !TemporalUpscaling)
			Settings.Upscaling = 1;
		if (Scene.Initialize(Device, PhysicalDevice, DescriptorPool, Format, DepthFormat, Extent, Framebuffers, Settings))
			return true;
		if (Settings.Upscaling != 2)
			break;
		TemporalUpscaling = false;
	}
	Error = Scene.GetError();
	return false;
}

VkDescriptorSet FVulkanContext::GetOcclusionDescriptor(bool Rendered)
{
	VkDescriptorSet& Set = OcclusionDescriptors[Rendered];
	if (Set != VK_NULL_HANDLE)
		return Set;
	VkDescriptorSetAllocateInfo AllocateInfo{};
	AllocateInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
	AllocateInfo.descriptorPool = DescriptorPool;
	AllocateInfo.descriptorSetCount = 1;
	AllocateInfo.pSetLayouts = &OcclusionLayout;
	if (!Check(vkAllocateDescriptorSets(Device, &AllocateInfo, &Set), "vkAllocateDescriptorSets occlusion"))
		return VK_NULL_HANDLE;
	const VkDescriptorImageInfo ImageInfo{Rendered ? Scene.GetOcclusionSampler() : WhiteTexture->Sampler,
		Rendered ? Scene.GetOcclusionView() : WhiteTexture->View, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
	VkWriteDescriptorSet Write{};
	Write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
	Write.dstSet = Set;
	Write.descriptorCount = 1;
	Write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
	Write.pImageInfo = &ImageInfo;
	vkUpdateDescriptorSets(Device, 1, &Write, 0, nullptr);
	return Set;
}

bool FVulkanContext::CreatePipelines()
{
	return GetPipeline(0, 0, 1) != VK_NULL_HANDLE;
}

VkPipeline FVulkanContext::GetPipeline(int BlendMode, int Topology, int ColorWriteEnable, int DepthTest, int DepthWrite, EPass Pass, const FVulkanDrawCall* Stencil, int CullMode, int DepthBias, int TextureFilter, int OcclusionStep, int Reactive)
{
	const bool DepthOnly = Pass == PASS_Depth;
	// Without an alpha test the depth pass needs no color.
	const bool NeedsFragments = !DepthOnly || (Stencil && Stencil->AlphaTest);
	if (DepthOnly)
	{
		BlendMode = ColorWriteEnable = OcclusionStep = 0;
		if (!NeedsFragments)
			TextureFilter = 0;
	}
	const int StencilTest = Stencil && VulkanDepthHasStencil(DepthFormat) ? Stencil->StencilTest != 0 : 0;
	const VkCompareOp StencilCompare = Stencil ? Stencil->StencilCompare : VK_COMPARE_OP_ALWAYS;
	const VkStencilOp StencilFail = Stencil ? Stencil->StencilFail : VK_STENCIL_OP_KEEP;
	const VkStencilOp StencilDepthFail = Stencil ? Stencil->StencilDepthFail : VK_STENCIL_OP_KEEP;
	const VkStencilOp StencilPass = Stencil ? Stencil->StencilPass : VK_STENCIL_OP_KEEP;
	uint64_t Key = (uint64_t(BlendMode) << 48) | uint64_t(ColorWriteEnable) | ((Topology != 0) << 5) |
		((DepthTest != 0) << 6) | ((DepthWrite != 0) << 7) | (uint64_t(Pass) << 40) | (uint64_t(Reactive) << 43) |
		(uint64_t(StencilTest) << 10) | (uint64_t(StencilCompare) << 11) | (uint64_t(StencilFail) << 14) |
		(uint64_t(StencilDepthFail) << 17) | (uint64_t(StencilPass) << 20) | (uint64_t(CullMode) << 25) | (uint64_t(TextureFilter) << 32) |
		(uint64_t(OcclusionStep) << 34) | (uint64_t(NeedsFragments) << 36);
	const auto CacheKey = std::make_pair(Key, DepthBias);
	auto Existing = Pipelines.find(CacheKey);
	if (Existing != Pipelines.end())
		return Existing->second;
	VkShaderModuleCreateInfo ShaderInfo{};
	ShaderInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
	ShaderInfo.codeSize = PrimitiveVertSpv_len;
	ShaderInfo.pCode = (const uint32_t*)PrimitiveVertSpv;
	VkShaderModule VertexShader = VK_NULL_HANDLE;
	if (!Check(vkCreateShaderModule(Device, &ShaderInfo, nullptr, &VertexShader), "vkCreateShaderModule vertex"))
		return VK_NULL_HANDLE;
	ShaderInfo.codeSize = PrimitiveFragSpv_len;
	ShaderInfo.pCode = (const uint32_t*)PrimitiveFragSpv;
	VkShaderModule FragmentShader = VK_NULL_HANDLE;
	if (!Check(vkCreateShaderModule(Device, &ShaderInfo, nullptr, &FragmentShader), "vkCreateShaderModule fragment"))
		return VK_NULL_HANDLE;
	VkPipelineShaderStageCreateInfo Stages[2]{};
	Stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
	Stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
	Stages[0].module = VertexShader;
	Stages[0].pName = "main";
	Stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
	Stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
	Stages[1].module = FragmentShader;
	Stages[1].pName = "main";
	const int Values[] = {TextureFilter, OcclusionStep, Reactive};
	const VkSpecializationMapEntry Entries[] = {{0, 0, sizeof(int)}, {1, sizeof(int), sizeof(int)}, {2, 2 * sizeof(int), sizeof(int)}};
	const VkSpecializationInfo Constants{3, Entries, sizeof(Values), Values};
	Stages[1].pSpecializationInfo = &Constants;
	VkVertexInputBindingDescription Binding{};
	Binding.stride = sizeof(FVulkanVertex);
	Binding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
	VkVertexInputAttributeDescription Attributes[14]{};
	Attributes[0].location = 0;
	Attributes[0].format = VK_FORMAT_R32G32B32A32_SFLOAT;
	Attributes[1].location = 1;
	Attributes[1].format = VK_FORMAT_B8G8R8A8_UNORM;
	Attributes[1].offset = offsetof(FVulkanVertex, Color);
	Attributes[2].location = 2;
	Attributes[2].format = VK_FORMAT_R32G32_SFLOAT;
	Attributes[2].offset = offsetof(FVulkanVertex, UV);
	Attributes[3].location = 3;
	Attributes[3].format = VK_FORMAT_R32G32_SFLOAT;
	Attributes[3].offset = offsetof(FVulkanVertex, UV2);
	Attributes[4].location = 4;
	Attributes[4].format = VK_FORMAT_R32G32_SFLOAT;
	Attributes[4].offset = offsetof(FVulkanVertex, UV3);
	Attributes[5].location = 5;
	Attributes[5].format = VK_FORMAT_R32G32_SFLOAT;
	Attributes[5].offset = offsetof(FVulkanVertex, UV4);
	Attributes[6].location = 6;
	Attributes[6].format = VK_FORMAT_R32G32_SFLOAT;
	Attributes[6].offset = offsetof(FVulkanVertex, UV5);
	Attributes[7].location = 7;
	Attributes[7].format = VK_FORMAT_R32G32_SFLOAT;
	Attributes[7].offset = offsetof(FVulkanVertex, UV6);
	Attributes[8].location = 8;
	Attributes[8].format = VK_FORMAT_R32G32_SFLOAT;
	Attributes[8].offset = offsetof(FVulkanVertex, UV7);
	Attributes[9].location = 10;
	Attributes[9].format = VK_FORMAT_R32G32B32A32_SFLOAT;
	Attributes[9].offset = offsetof(FVulkanVertex, ProjectorAttenuation);
	Attributes[10].location = 9;
	Attributes[10].format = VK_FORMAT_R32G32_SFLOAT;
	Attributes[10].offset = offsetof(FVulkanVertex, UV8);
	Attributes[11].location = 11;
	Attributes[11].format = VK_FORMAT_R32_SFLOAT;
	Attributes[11].offset = offsetof(FVulkanVertex, FogDepth);
	Attributes[12].location = 12;
	Attributes[12].format = VK_FORMAT_R32G32B32_SFLOAT;
	Attributes[12].offset = offsetof(FVulkanVertex, ReflectionDirection);
	Attributes[13].location = 13;
	Attributes[13].format = VK_FORMAT_R32G32_SFLOAT;
	Attributes[13].offset = offsetof(FVulkanVertex, UV9);
	VkPipelineVertexInputStateCreateInfo VertexInput{};
	VertexInput.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
	VertexInput.vertexBindingDescriptionCount = 1;
	VertexInput.pVertexBindingDescriptions = &Binding;
	VertexInput.vertexAttributeDescriptionCount = 14;
	VertexInput.pVertexAttributeDescriptions = Attributes;
	VkPipelineInputAssemblyStateCreateInfo Assembly{};
	Assembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
	Assembly.topology = Topology ? VK_PRIMITIVE_TOPOLOGY_LINE_LIST : VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
	VkPipelineViewportStateCreateInfo Viewport{};
	Viewport.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
	Viewport.viewportCount = 1;
	Viewport.scissorCount = 1;
	const VkPipelineRasterizationStateCreateInfo Raster = VulkanRasterState(CullMode, DepthBias);
	VkPipelineMultisampleStateCreateInfo Multisample{};
	Multisample.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
	Multisample.rasterizationSamples = Pass == PASS_Scene ? Scene.GetSceneSamples() : VK_SAMPLE_COUNT_1_BIT;
	VkPipelineColorBlendAttachmentState Blend{};
	Blend.colorWriteMask = ColorWriteEnable == 1 || ColorWriteEnable == 2
		? VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT : 0;
	if (ColorWriteEnable == 1 || ColorWriteEnable == 3)
		Blend.colorWriteMask |= VK_COLOR_COMPONENT_A_BIT;
	Blend.blendEnable = BlendMode != 0;
	Blend.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
	Blend.dstColorBlendFactor = VK_BLEND_FACTOR_ZERO;
	Blend.colorBlendOp = VK_BLEND_OP_ADD;
	Blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
	Blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
	Blend.alphaBlendOp = VK_BLEND_OP_ADD;
	switch (BlendMode)
	{
	case 1:
		Blend.srcColorBlendFactor = VK_BLEND_FACTOR_DST_COLOR;
		Blend.dstColorBlendFactor = VK_BLEND_FACTOR_SRC_COLOR;
		break;
	case 2:
		Blend.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
		Blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
		break;
	case 3:
		Blend.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
		Blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
		break;
	case 4:
		Blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
		break;
	case 5:
		Blend.srcColorBlendFactor = VK_BLEND_FACTOR_ZERO;
		Blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR;
		break;
	case 6:
		Blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR;
		break;
	case 7:
		Blend.srcColorBlendFactor = VK_BLEND_FACTOR_ZERO;
		Blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
		break;
	case 9:
		Blend.srcColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR;
		Blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR;
		break;
	case 8:
		Blend.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
		Blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
		Blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
		Blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
		break;
	}
	if (Reactive)
	{
		Blend = VkPipelineColorBlendAttachmentState{};
		Blend.blendEnable = VK_TRUE;
		Blend.srcColorBlendFactor = Blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
		Blend.srcAlphaBlendFactor = Blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
		Blend.colorBlendOp = Blend.alphaBlendOp = VK_BLEND_OP_MAX;
		Blend.colorWriteMask = VK_COLOR_COMPONENT_R_BIT;
	}
	VkPipelineColorBlendStateCreateInfo BlendState{};
	BlendState.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
	BlendState.attachmentCount = DepthOnly ? 0 : 1;
	BlendState.pAttachments = &Blend;
	VkPipelineDepthStencilStateCreateInfo DepthState{};
	DepthState.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
	DepthState.depthTestEnable = DepthTest != 0 || DepthWrite != 0;
	DepthState.depthWriteEnable = DepthWrite != 0;
	// What lies on a surface moves with it and needs no mask.
	DepthState.depthCompareOp = !DepthTest ? VK_COMPARE_OP_ALWAYS : Reactive ? VK_COMPARE_OP_LESS : VK_COMPARE_OP_LESS_OR_EQUAL;
	DepthState.stencilTestEnable = StencilTest && !Reactive;
	VkStencilOpState StencilOperation{};
	StencilOperation.failOp = StencilFail;
	StencilOperation.passOp = StencilPass;
	StencilOperation.depthFailOp = StencilDepthFail;
	StencilOperation.compareOp = StencilCompare;
	DepthState.front = StencilOperation;
	DepthState.back = StencilOperation;
	VkDynamicState DynamicStates[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR,
		VK_DYNAMIC_STATE_STENCIL_REFERENCE, VK_DYNAMIC_STATE_STENCIL_COMPARE_MASK, VK_DYNAMIC_STATE_STENCIL_WRITE_MASK};
	VkPipelineDynamicStateCreateInfo Dynamic{};
	Dynamic.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
	Dynamic.dynamicStateCount = 5;
	Dynamic.pDynamicStates = DynamicStates;
	VkGraphicsPipelineCreateInfo Info{};
	Info.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
	Info.stageCount = NeedsFragments ? 2 : 1;
	Info.pStages = Stages;
	Info.pVertexInputState = &VertexInput;
	Info.pInputAssemblyState = &Assembly;
	Info.pViewportState = &Viewport;
	Info.pRasterizationState = &Raster;
	Info.pMultisampleState = &Multisample;
	Info.pDepthStencilState = &DepthState;
	Info.pColorBlendState = &BlendState;
	Info.pDynamicState = &Dynamic;
	Info.layout = PipelineLayout;
	Info.renderPass = Pass == PASS_Scene ? Scene.GetSceneRenderPass() : Pass == PASS_Overlay ? Scene.GetOverlayRenderPass() :
		DepthOnly ? Scene.GetDepthRenderPass() : Pass == PASS_Reactive ? Scene.GetReactiveRenderPass() : RenderPass;
	VkPipeline Pipeline = VK_NULL_HANDLE;
	Check(vkCreateGraphicsPipelines(Device, VK_NULL_HANDLE, 1, &Info, nullptr, &Pipeline), "vkCreateGraphicsPipelines");
	vkDestroyShaderModule(Device, VertexShader, nullptr);
	vkDestroyShaderModule(Device, FragmentShader, nullptr);
	if (Pipeline != VK_NULL_HANDLE)
		Pipelines[CacheKey] = Pipeline;
	return Pipeline;
}

const FVulkanTexture* FVulkanContext::CreateCompressedTexture(int Width, int Height, VkFormat Format, const void* Pixels, size_t Size, int Revision, const FVulkanSamplerState& SamplerState)
{
	if (Format != VK_FORMAT_BC1_RGB_UNORM_BLOCK && Format != VK_FORMAT_BC1_RGBA_UNORM_BLOCK && Format != VK_FORMAT_BC2_UNORM_BLOCK && Format != VK_FORMAT_BC3_UNORM_BLOCK &&
		Format != VK_FORMAT_BC7_UNORM_BLOCK)
	{
		Error = "Unsupported compressed texture format";
		return nullptr;
	}
	size_t Expected = size_t((Width + 3) / 4) * ((Height + 3) / 4) * ((Format == VK_FORMAT_BC1_RGB_UNORM_BLOCK || Format == VK_FORMAT_BC1_RGBA_UNORM_BLOCK) ? 8 : 16);
	if (Width <= 0 || Height <= 0 || !Pixels || Size != Expected)
	{
		Error = "Invalid compressed texture upload dimensions";
		return nullptr;
	}
	const FVulkanTexture* Result = CreateTexture(Width, Height, Pixels, Size, Revision, SamplerState);
	if (Result)
		const_cast<FVulkanTexture*>(Result)->Format = Format;
	return Result;
}

const FVulkanTexture* FVulkanContext::CreateTexture(int Width, int Height, const void* Pixels, size_t Size, int Revision, const FVulkanSamplerState& SamplerState)
{
	size_t Blocks = size_t((Width + 3) / 4) * ((Height + 3) / 4);
	if (Width <= 0 || Height <= 0 || !Pixels ||
		(Size != size_t(Width) * Height * 4 && Size != Blocks * 8 && Size != Blocks * 16))
	{
		Error = "Invalid texture upload dimensions";
		return nullptr;
	}
	std::unique_ptr<FVulkanTexture> Texture(new FVulkanTexture);
	Texture->Width = Width;
	Texture->Height = Height;
	Texture->Revision = Revision;
	Texture->SamplerState = SamplerState;
	Texture->Pixels.resize(Size);
	memcpy(Texture->Pixels.data(), Pixels, Size);
	FVulkanTexture* Result = Texture.get();
	Textures.push_back(std::move(Texture));
	PendingTextures.push_back(Result);
	return Result;
}

const FVulkanTexture* FVulkanContext::CreateCubeTexture(int Width, const std::array<std::vector<std::vector<uint8_t>>, 6>& FaceMips, int Revision,
	const FVulkanSamplerState& SamplerState)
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
	std::unique_ptr<FVulkanTexture> Texture(new FVulkanTexture);
	Texture->Width = Width;
	Texture->Height = Width;
	Texture->Revision = Revision;
	Texture->SamplerState = SamplerState;
	Texture->ArrayLayers = 6;
	Texture->MipCount = FaceCount;
	Texture->CubeCompatible = true;
	Texture->Pixels.reserve(MipSizes[0] * FaceMips.size());
	Texture->AdditionalMips.reserve((FaceBytes - MipSizes[0]) * FaceMips.size());
	for (const auto& Face : FaceMips)
	{
		Texture->Pixels.insert(Texture->Pixels.end(), Face[0].begin(), Face[0].end());
		for (size_t Level = 1; Level < FaceCount; ++Level)
			Texture->AdditionalMips.insert(Texture->AdditionalMips.end(), Face[Level].begin(), Face[Level].end());
	}
	FVulkanTexture* Result = Texture.get();
	Textures.push_back(std::move(Texture));
	PendingTextures.push_back(Result);
	return Result;
}

bool FVulkanContext::AddTextureMips(const FVulkanTexture* Texture, const std::vector<std::vector<uint8_t>>& Mips)
{
	if (!Texture || Texture->RenderTarget || Texture->Image != VK_NULL_HANDLE || Mips.empty() || Mips[0].size() != Texture->Pixels.size())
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
	std::vector<VkDeviceSize> Offsets;
	Offsets.reserve(Mips.size());
	VkDeviceSize Offset = 0;
	for (size_t Level = 0; Level < Mips.size(); ++Level)
	{
		const int Width = std::max(1, Texture->Width >> Level);
		const int Height = std::max(1, Texture->Height >> Level);
		const size_t BlockBytes = Texture->Format == VK_FORMAT_BC1_RGB_UNORM_BLOCK || Texture->Format == VK_FORMAT_BC1_RGBA_UNORM_BLOCK ? 8 : 16;
		const size_t Expected = Texture->Format == VK_FORMAT_B8G8R8A8_UNORM ? size_t(Width) * Height * 4
			: size_t((Width + 3) / 4) * ((Height + 3) / 4) * BlockBytes;
		if (Mips[Level].size() != Expected)
		{
			Error = "Invalid texture mip dimensions";
			return false;
		}
		Offsets.push_back(Offset);
		if (Level)
			Additional.insert(Additional.end(), Mips[Level].begin(), Mips[Level].end());
		Offset += Mips[Level].size();
	}
	FVulkanTexture* Updated = const_cast<FVulkanTexture*>(Texture);
	Updated->AdditionalMips = std::move(Additional);
	Updated->MipOffsets = std::move(Offsets);
	Updated->MipCount = Mips.size();
	return true;
}

bool FVulkanContext::UpdateTexture(const FVulkanTexture* Texture, int Width, int Height, const void* Pixels, size_t Size, int Revision)
{
	if (!Texture || Width <= 0 || Height <= 0 || !Pixels || Size != size_t(Width) * Height * 4 ||
		Texture->Width != Width || Texture->Height != Height || Texture->Format != VK_FORMAT_B8G8R8A8_UNORM || Texture->MipCount != 1)
	{
		Error = "Invalid streaming texture update";
		return false;
	}
	FVulkanTexture* Updated = const_cast<FVulkanTexture*>(Texture);
	Updated->Pixels.assign(static_cast<const uint8_t*>(Pixels), static_cast<const uint8_t*>(Pixels) + Size);
	Updated->Revision = Revision;
	if (std::find(PendingTextures.begin(), PendingTextures.end(), Updated) == PendingTextures.end())
		PendingTextures.push_back(Updated);
	return true;
}

void FVulkanContext::ReleaseTexture(const FVulkanTexture* Texture)
{
	if (!Texture)
		return;
	auto Existing = std::find_if(Textures.begin(), Textures.end(), [Texture](const std::unique_ptr<FVulkanTexture>& Candidate) { return Candidate.get() == Texture; });
	if (Existing == Textures.end())
		return;
	// The frame under construction may already reference it; keep the pending upload.
	if (Device == VK_NULL_HANDLE)
	{
		PendingTextures.erase(std::remove(PendingTextures.begin(), PendingTextures.end(), Texture), PendingTextures.end());
		Textures.erase(Existing);
	}
	else
	{
		DeferredTextures.push_back(std::move(*Existing));
		Textures.erase(Existing);
	}
}

bool FVulkanContext::FrameUsesTexture(const FVulkanTexture* Texture) const
{
	if (PreservedTextures.find(Texture) != PreservedTextures.end())
		return true;
	auto UsedByFrame = [Texture](const FVulkanFrame& Candidate)
	{
		for (const FVulkanDrawCall& Call : Candidate.DrawCalls)
			if (Call.Texture == Texture || Call.Texture2 == Texture || Call.MaskTexture == Texture || Call.LightmapTexture == Texture ||
				Call.SpecularTexture == Texture || Call.SelfIlluminationTexture == Texture || Call.SpecularMaskTexture == Texture || Call.OpacityTexture == Texture ||
				Call.ReflectionCubeTexture == Texture || Call.CombinerTexture == Texture)
				return true;
		return false;
	};
	if (Frame && UsedByFrame(*Frame))
		return true;
	for (const FTargetPass& Pass : TargetPasses)
		if (Pass.Target == Texture || UsedByFrame(Pass.Frame))
			return true;
	return false;
}

bool FVulkanContext::CreateTextureResources(FVulkanTexture& Texture)
{
	if (Texture.Image != VK_NULL_HANDLE)
		return true;
	VkImageCreateInfo ImageInfo{};
	ImageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
	ImageInfo.imageType = VK_IMAGE_TYPE_2D;
	ImageInfo.format = Texture.Format;
	ImageInfo.extent = {uint32_t(Texture.Width), uint32_t(Texture.Height), 1};
	ImageInfo.mipLevels = Texture.MipCount;
	ImageInfo.arrayLayers = Texture.ArrayLayers;
	ImageInfo.flags = Texture.CubeCompatible ? VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT : 0;
	ImageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
	ImageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
	ImageInfo.usage = (Texture.RenderTarget
		? VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT
		: VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT) |
		(Texture.TransferSource ? VK_IMAGE_USAGE_TRANSFER_SRC_BIT : 0);
	ImageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
	Texture.Usage = ImageInfo.usage;
	if (!Check(vkCreateImage(Device, &ImageInfo, nullptr, &Texture.Image), "vkCreateImage"))
		return false;
	VkMemoryRequirements Requirements{};
	vkGetImageMemoryRequirements(Device, Texture.Image, &Requirements);
	VkPhysicalDeviceMemoryProperties MemoryProperties{};
	vkGetPhysicalDeviceMemoryProperties(PhysicalDevice, &MemoryProperties);
	uint32_t MemoryType = UINT32_MAX;
	for (uint32_t Index = 0; Index < MemoryProperties.memoryTypeCount; ++Index)
		if ((Requirements.memoryTypeBits & (1u << Index)) && (MemoryProperties.memoryTypes[Index].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT))
		{
			MemoryType = Index;
			break;
		}
	if (MemoryType == UINT32_MAX)
	{
		Error = "No device-local texture memory";
		return false;
	}
	VkMemoryAllocateInfo AllocateInfo{};
	AllocateInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
	AllocateInfo.allocationSize = Requirements.size;
	AllocateInfo.memoryTypeIndex = MemoryType;
	if (!Check(vkAllocateMemory(Device, &AllocateInfo, nullptr, &Texture.Memory), "vkAllocateMemory texture") ||
		!Check(vkBindImageMemory(Device, Texture.Image, Texture.Memory, 0), "vkBindImageMemory"))
		return false;
	VkImageViewCreateInfo ViewInfo{};
	ViewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
	ViewInfo.image = Texture.Image;
	ViewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
	ViewInfo.format = Texture.Format;
	ViewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	ViewInfo.subresourceRange.levelCount = Texture.MipCount;
	ViewInfo.subresourceRange.layerCount = Texture.CubeCompatible ? 1 : Texture.ArrayLayers;
	if (!Check(vkCreateImageView(Device, &ViewInfo, nullptr, &Texture.View), "vkCreateImageView texture"))
		return false;
	if (Texture.CubeCompatible)
	{
		ViewInfo.viewType = VK_IMAGE_VIEW_TYPE_CUBE;
		ViewInfo.subresourceRange.layerCount = 6;
		if (!Check(vkCreateImageView(Device, &ViewInfo, nullptr, &Texture.CubeView), "vkCreateImageView cubemap"))
			return false;
	}
	VkSamplerCreateInfo SamplerInfo{};
	SamplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
	SamplerInfo.magFilter = Texture.SamplerState.Filter;
	SamplerInfo.minFilter = Texture.SamplerState.Filter;
	SamplerInfo.mipmapMode = Texture.SamplerState.MipmapMode;
	SamplerInfo.mipLodBias = Texture.SamplerState.LodBias;
	SamplerInfo.maxLod = Texture.SamplerState.MaxLod >= 0.f ? std::min(Texture.SamplerState.MaxLod, float(Texture.MipCount - 1)) : float(Texture.MipCount - 1);
	SamplerInfo.addressModeU = Texture.SamplerState.AddressU;
	SamplerInfo.addressModeV = Texture.SamplerState.AddressV;
	SamplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
	SamplerInfo.maxAnisotropy = std::min(float(Anisotropy), MaxAnisotropy);
	SamplerInfo.anisotropyEnable = SamplerInfo.maxAnisotropy > 1.f && Texture.SamplerState.Filter == VK_FILTER_LINEAR && Texture.MipCount > 1;
	if (!Check(vkCreateSampler(Device, &SamplerInfo, nullptr, &Texture.Sampler), "vkCreateSampler"))
		return false;
	if (Texture.CubeCompatible)
	{
		SamplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
		SamplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
		SamplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
		if (!Check(vkCreateSampler(Device, &SamplerInfo, nullptr, &Texture.CubeSampler), "vkCreateSampler cubemap"))
			return false;
	}
	VkDescriptorSetAllocateInfo SetInfo{};
	SetInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
	SetInfo.descriptorPool = DescriptorPool;
	SetInfo.descriptorSetCount = 1;
	SetInfo.pSetLayouts = &DescriptorLayout;
	if (!Check(vkAllocateDescriptorSets(Device, &SetInfo, &Texture.Descriptor), "vkAllocateDescriptorSets"))
		return false;
	VkDescriptorImageInfo ImageInfoDescriptor{};
	ImageInfoDescriptor.sampler = Texture.Sampler;
	ImageInfoDescriptor.imageView = Texture.View;
	ImageInfoDescriptor.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
	VkWriteDescriptorSet Write{};
	Write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
	Write.dstSet = Texture.Descriptor;
	Write.dstBinding = 0;
	Write.descriptorCount = 1;
	Write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
	Write.pImageInfo = &ImageInfoDescriptor;
	vkUpdateDescriptorSets(Device, 1, &Write, 0, nullptr);
	if (Texture.RenderTarget)
	{
		VkImageCreateInfo DepthInfo{};
		DepthInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
		DepthInfo.imageType = VK_IMAGE_TYPE_2D;
		DepthInfo.format = DepthFormat;
		DepthInfo.extent = {uint32_t(Texture.Width), uint32_t(Texture.Height), 1};
		DepthInfo.mipLevels = 1;
		DepthInfo.arrayLayers = 1;
		DepthInfo.samples = VK_SAMPLE_COUNT_1_BIT;
		DepthInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
		DepthInfo.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
		if (!Check(vkCreateImage(Device, &DepthInfo, nullptr, &Texture.DepthImage), "vkCreateImage render-target depth"))
			return false;
		VkMemoryRequirements DepthRequirements{};
		vkGetImageMemoryRequirements(Device, Texture.DepthImage, &DepthRequirements);
		VkMemoryAllocateInfo DepthAllocate{};
		DepthAllocate.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
		DepthAllocate.allocationSize = DepthRequirements.size;
		DepthAllocate.memoryTypeIndex = MemoryType;
		if (!Check(vkAllocateMemory(Device, &DepthAllocate, nullptr, &Texture.DepthMemory), "vkAllocateMemory render-target depth") ||
			!Check(vkBindImageMemory(Device, Texture.DepthImage, Texture.DepthMemory, 0), "vkBindImageMemory render-target depth"))
			return false;
		VkImageViewCreateInfo DepthViewInfo{};
		DepthViewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
		DepthViewInfo.image = Texture.DepthImage;
		DepthViewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
		DepthViewInfo.format = DepthFormat;
		DepthViewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT | (VulkanDepthHasStencil(DepthFormat) ? VK_IMAGE_ASPECT_STENCIL_BIT : 0);
		DepthViewInfo.subresourceRange.levelCount = 1;
		DepthViewInfo.subresourceRange.layerCount = 1;
		if (!Check(vkCreateImageView(Device, &DepthViewInfo, nullptr, &Texture.DepthView), "vkCreateImageView render-target depth"))
			return false;
		VkImageView Attachments[] = {Texture.View, Texture.DepthView};
		VkFramebufferCreateInfo FramebufferInfo{};
		FramebufferInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
		FramebufferInfo.renderPass = RenderPass;
		FramebufferInfo.attachmentCount = 2;
		FramebufferInfo.pAttachments = Attachments;
		FramebufferInfo.width = Texture.Width;
		FramebufferInfo.height = Texture.Height;
		FramebufferInfo.layers = 1;
		if (!Check(vkCreateFramebuffer(Device, &FramebufferInfo, nullptr, &Texture.Framebuffer), "vkCreateFramebuffer render target"))
			return false;
	}
	return true;
}

VkDescriptorSet FVulkanContext::GetDescriptor(const FVulkanTexture* Texture, const FVulkanTexture* Texture2, const FVulkanTexture* MaskTexture, const FVulkanTexture* LightmapTexture, const FVulkanTexture* SpecularTexture, const FVulkanTexture* SelfIlluminationTexture, const FVulkanTexture* SpecularMaskTexture, const FVulkanTexture* OpacityTexture, bool UseLightmapSampler,
	const FVulkanTexture* ReflectionCubeTexture, const FVulkanTexture* CombinerTexture)
{
	const VkSampler LightmapSampler = LightmapTexture && UseLightmapSampler ? GetLightmapSampler() : VK_NULL_HANDLE;
	auto Key = std::make_pair(std::array<const FVulkanTexture*, 10>{Texture, Texture2, MaskTexture, LightmapTexture, SpecularTexture,
		SelfIlluminationTexture, SpecularMaskTexture, OpacityTexture, ReflectionCubeTexture, CombinerTexture}, LightmapSampler);
	auto Existing = MaterialDescriptors.find(Key);
	if (Existing != MaterialDescriptors.end())
		return Existing->second;
	VkDescriptorSetAllocateInfo AllocateInfo{};
	AllocateInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
	AllocateInfo.descriptorPool = DescriptorPool;
	AllocateInfo.descriptorSetCount = 1;
	AllocateInfo.pSetLayouts = &DescriptorLayout;
	VkDescriptorSet Set = VK_NULL_HANDLE;
	if (!Check(vkAllocateDescriptorSets(Device, &AllocateInfo, &Set), "vkAllocateDescriptorSets material"))
		return VK_NULL_HANDLE;
	VkDescriptorImageInfo ImageInfo[10]{};
	const FVulkanTexture* Textures[8] = {Texture ? Texture : WhiteTexture, Texture2 ? Texture2 : WhiteTexture,
		MaskTexture ? MaskTexture : WhiteTexture, LightmapTexture ? LightmapTexture : WhiteTexture,
		SpecularTexture ? SpecularTexture : WhiteTexture, SelfIlluminationTexture ? SelfIlluminationTexture : WhiteTexture,
		SpecularMaskTexture ? SpecularMaskTexture : WhiteTexture, OpacityTexture ? OpacityTexture : WhiteTexture};
	VkWriteDescriptorSet Writes[10]{};
	for (int Index = 0; Index < 8; ++Index)
	{
		ImageInfo[Index].sampler = Index == 3 && LightmapSampler != VK_NULL_HANDLE ? LightmapSampler : Textures[Index]->Sampler;
		ImageInfo[Index].imageView = Textures[Index]->View;
		ImageInfo[Index].imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
		Writes[Index].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
		Writes[Index].dstSet = Set;
		Writes[Index].dstBinding = Index;
		Writes[Index].descriptorCount = 1;
		Writes[Index].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
		Writes[Index].pImageInfo = &ImageInfo[Index];
	}
	const FVulkanTexture* Cube = ReflectionCubeTexture && ReflectionCubeTexture->CubeCompatible ? ReflectionCubeTexture : nullptr;
	const FVulkanTexture* FallbackCube = Cube ? Cube : nullptr;
	ImageInfo[8].sampler = FallbackCube ? FallbackCube->CubeSampler : WhiteTexture->Sampler;
	ImageInfo[8].imageView = FallbackCube ? FallbackCube->CubeView : WhiteTexture->View;
	ImageInfo[8].imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
	Writes[8].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
	Writes[8].dstSet = Set;
	Writes[8].dstBinding = 8;
	Writes[8].descriptorCount = 1;
	Writes[8].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
	Writes[8].pImageInfo = &ImageInfo[8];
	const FVulkanTexture* Combiner = CombinerTexture ? CombinerTexture : WhiteTexture;
	ImageInfo[9].sampler = Combiner->Sampler;
	ImageInfo[9].imageView = Combiner->View;
	ImageInfo[9].imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
	Writes[9] = Writes[8];
	Writes[9].dstBinding = 9;
	Writes[9].pImageInfo = &ImageInfo[9];
	vkUpdateDescriptorSets(Device, 10, Writes, 0, nullptr);
	MaterialDescriptors[Key] = Set;
	return Set;
}

bool FVulkanContext::CreateBuffer(VkDeviceSize Size, VkBufferUsageFlags Usage, VkBuffer& Buffer, VkDeviceMemory& Memory, const void* Data)
{
	Buffer = VK_NULL_HANDLE;
	Memory = VK_NULL_HANDLE;
	auto Cleanup = [&]()
	{
		if (Buffer != VK_NULL_HANDLE)
			vkDestroyBuffer(Device, Buffer, nullptr);
		if (Memory != VK_NULL_HANDLE)
			vkFreeMemory(Device, Memory, nullptr);
		Buffer = VK_NULL_HANDLE;
		Memory = VK_NULL_HANDLE;
	};
	VkBufferCreateInfo BufferInfo{};
	BufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
	BufferInfo.size = Size;
	BufferInfo.usage = Usage;
	BufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
	if (!Check(vkCreateBuffer(Device, &BufferInfo, nullptr, &Buffer), "vkCreateBuffer"))
		return false;
	VkMemoryRequirements Requirements{};
	vkGetBufferMemoryRequirements(Device, Buffer, &Requirements);
	VkPhysicalDeviceMemoryProperties MemoryProperties{};
	vkGetPhysicalDeviceMemoryProperties(PhysicalDevice, &MemoryProperties);
	uint32_t MemoryType = UINT32_MAX;
	for (uint32_t Index = 0; Index < MemoryProperties.memoryTypeCount; ++Index)
		if ((Requirements.memoryTypeBits & (1u << Index)) &&
			(MemoryProperties.memoryTypes[Index].propertyFlags & (VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)) ==
			(VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT))
		{
			MemoryType = Index;
			break;
		}
	if (MemoryType == UINT32_MAX)
	{
		Error = "No host-visible coherent Vulkan memory type";
		Cleanup();
		return false;
	}
	VkMemoryAllocateInfo AllocateInfo{};
	AllocateInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
	AllocateInfo.allocationSize = Requirements.size;
	AllocateInfo.memoryTypeIndex = MemoryType;
	if (!Check(vkAllocateMemory(Device, &AllocateInfo, nullptr, &Memory), "vkAllocateMemory buffer"))
	{
		Cleanup();
		return false;
	}
	if (!Check(vkBindBufferMemory(Device, Buffer, Memory, 0), "vkBindBufferMemory"))
	{
		Cleanup();
		return false;
	}
	if (Data && Size)
	{
		void* Mapped = nullptr;
		if (!Check(vkMapMemory(Device, Memory, 0, Size, 0, &Mapped), "vkMapMemory"))
		{
			Cleanup();
			return false;
		}
		memcpy(Mapped, Data, Size);
		vkUnmapMemory(Device, Memory);
	}
	return true;
}

bool FVulkanContext::UploadFrameBuffer(FVulkanGeometryBuffer& Target, VkDeviceSize Size, VkBufferUsageFlags Usage, const void* Data)
{
	if (!Size)
		return true;
	if (!Data)
	{
		Error = "Missing frame geometry data";
		return false;
	}
	if (Size > Target.Capacity)
	{
		const VkDeviceSize NewCapacity = Size + Size / 2;
		VkBuffer Buffer = VK_NULL_HANDLE;
		VkDeviceMemory Memory = VK_NULL_HANDLE;
		if (!CreateBuffer(NewCapacity, Usage, Buffer, Memory, nullptr))
			return false;
		void* Mapped = nullptr;
		if (!Check(vkMapMemory(Device, Memory, 0, NewCapacity, 0, &Mapped), "vkMapMemory frame geometry"))
		{
			vkDestroyBuffer(Device, Buffer, nullptr);
			vkFreeMemory(Device, Memory, nullptr);
			return false;
		}
		DestroyFrameBuffer(Target);
		Target.Buffer = Buffer;
		Target.Memory = Memory;
		Target.Capacity = NewCapacity;
		Target.Mapped = Mapped;
	}
	memcpy(Target.Mapped, Data, Size);
	return true;
}

void FVulkanContext::DestroyFrameBuffer(FVulkanGeometryBuffer& Target)
{
	if (Target.Mapped)
		vkUnmapMemory(Device, Target.Memory);
	if (Target.Buffer != VK_NULL_HANDLE)
		vkDestroyBuffer(Device, Target.Buffer, nullptr);
	if (Target.Memory != VK_NULL_HANDLE)
		vkFreeMemory(Device, Target.Memory, nullptr);
	Target = FVulkanGeometryBuffer();
}

static VkDeviceSize VulkanMipSize(const FVulkanTexture& Texture, uint32_t Level)
{
	const uint32_t Width = std::max(1, Texture.Width >> Level);
	const uint32_t Height = std::max(1, Texture.Height >> Level);
	if (Texture.Format == VK_FORMAT_BC1_RGB_UNORM_BLOCK || Texture.Format == VK_FORMAT_BC1_RGBA_UNORM_BLOCK ||
		Texture.Format == VK_FORMAT_BC2_UNORM_BLOCK || Texture.Format == VK_FORMAT_BC3_UNORM_BLOCK || Texture.Format == VK_FORMAT_BC7_UNORM_BLOCK)
	{
		const uint32_t BlockBytes = Texture.Format == VK_FORMAT_BC1_RGB_UNORM_BLOCK || Texture.Format == VK_FORMAT_BC1_RGBA_UNORM_BLOCK ? 8 : 16;
		return VkDeviceSize((Width + 3) / 4) * ((Height + 3) / 4) * BlockBytes;
	}
	return VkDeviceSize(Width) * Height * 4;
}

bool FVulkanContext::UploadTextures()
{
	for (FVulkanTexture* Texture : PendingTextures)
	{
		if (!CreateTextureResources(*Texture))
			return false;
		if (Texture->RenderTarget)
			continue;
		VkBuffer Buffer = VK_NULL_HANDLE;
		VkDeviceMemory Memory = VK_NULL_HANDLE;
		std::vector<uint8_t> MipData;
		const uint8_t* UploadData = Texture->Pixels.data();
		if (!Texture->AdditionalMips.empty())
		{
			MipData = Texture->Pixels;
			MipData.insert(MipData.end(), Texture->AdditionalMips.begin(), Texture->AdditionalMips.end());
			UploadData = MipData.data();
		}
		const VkDeviceSize UploadSize = Texture->Pixels.size() + Texture->AdditionalMips.size();
		if (!CreateBuffer(UploadSize, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, Buffer, Memory, UploadData))
			return false;
		VkImageMemoryBarrier Barrier{};
		Barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
		Barrier.srcAccessMask = Texture->Layout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL ? VK_ACCESS_SHADER_READ_BIT : 0;
		Barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
		Barrier.oldLayout = Texture->Layout;
		Barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
		Barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
		Barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
		Barrier.image = Texture->Image;
		Barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
		Barrier.subresourceRange.levelCount = Texture->MipCount;
		Barrier.subresourceRange.layerCount = Texture->ArrayLayers;
		vkCmdPipelineBarrier(CommandBuffer, Texture->Layout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL ? VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT : VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
			0, 0, nullptr, 0, nullptr, 1, &Barrier);
		std::vector<VkBufferImageCopy> Copies(size_t(Texture->MipCount) * Texture->ArrayLayers);
		const VkDeviceSize BaseMipBytes = VulkanMipSize(*Texture, 0);
		VkDeviceSize ExtraMipBytes = 0;
		for (uint32_t Level = 1; Level < Texture->MipCount; ++Level)
			ExtraMipBytes += VulkanMipSize(*Texture, Level);
		for (uint32_t Layer = 0; Layer < Texture->ArrayLayers; ++Layer)
		{
			VkDeviceSize FaceMipOffset = 0;
			for (uint32_t Level = 0; Level < Texture->MipCount; ++Level)
			{
				VkBufferImageCopy& Copy = Copies[size_t(Layer) * Texture->MipCount + Level];
				Copy.bufferOffset = Level == 0 ? Layer * BaseMipBytes
					: BaseMipBytes * Texture->ArrayLayers + Layer * ExtraMipBytes + FaceMipOffset;
				Copy.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
				Copy.imageSubresource.mipLevel = Level;
				Copy.imageSubresource.baseArrayLayer = Layer;
				Copy.imageSubresource.layerCount = 1;
				Copy.imageExtent = {uint32_t(std::max(1, Texture->Width >> Level)), uint32_t(std::max(1, Texture->Height >> Level)), 1};
				if (Level > 0)
					FaceMipOffset += VulkanMipSize(*Texture, Level);
			}
		}
		vkCmdCopyBufferToImage(CommandBuffer, Buffer, Texture->Image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, Copies.size(), Copies.data());
		Barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
		Barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
		Barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
		Barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
		vkCmdPipelineBarrier(CommandBuffer, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
			0, 0, nullptr, 0, nullptr, 1, &Barrier);
		Texture->Layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
		Texture->Pixels.clear();
		Texture->AdditionalMips.clear();
		Texture->MipOffsets.clear();
		DeferredBuffers.push_back(std::make_pair(Buffer, Memory));
	}
	PendingTextures.clear();
	return true;
}

void FVulkanContext::DestroyPipelines()
{
	for (auto& Entry : Pipelines)
		vkDestroyPipeline(Device, Entry.second, nullptr);
	Pipelines.clear();
}

void FVulkanContext::DestroyTextureResources(FVulkanTexture& Texture)
{
	if (Texture.Framebuffer != VK_NULL_HANDLE)
		vkDestroyFramebuffer(Device, Texture.Framebuffer, nullptr);
	if (Texture.DepthView != VK_NULL_HANDLE)
		vkDestroyImageView(Device, Texture.DepthView, nullptr);
	if (Texture.DepthImage != VK_NULL_HANDLE)
		vkDestroyImage(Device, Texture.DepthImage, nullptr);
	if (Texture.DepthMemory != VK_NULL_HANDLE)
		vkFreeMemory(Device, Texture.DepthMemory, nullptr);
	Texture.Framebuffer = VK_NULL_HANDLE;
	Texture.DepthView = VK_NULL_HANDLE;
	Texture.DepthImage = VK_NULL_HANDLE;
	Texture.DepthMemory = VK_NULL_HANDLE;
	if (Texture.CubeSampler != VK_NULL_HANDLE)
		vkDestroySampler(Device, Texture.CubeSampler, nullptr);
	if (Texture.Sampler != VK_NULL_HANDLE)
		vkDestroySampler(Device, Texture.Sampler, nullptr);
	if (Texture.CubeView != VK_NULL_HANDLE)
		vkDestroyImageView(Device, Texture.CubeView, nullptr);
	if (Texture.View != VK_NULL_HANDLE)
		vkDestroyImageView(Device, Texture.View, nullptr);
	if (Texture.Image != VK_NULL_HANDLE)
		vkDestroyImage(Device, Texture.Image, nullptr);
	if (Texture.Memory != VK_NULL_HANDLE)
		vkFreeMemory(Device, Texture.Memory, nullptr);
	Texture.Sampler = VK_NULL_HANDLE;
	Texture.View = VK_NULL_HANDLE;
	Texture.Image = VK_NULL_HANDLE;
	Texture.Memory = VK_NULL_HANDLE;
}

void FVulkanContext::DestroyGraphicsResources()
{
	DestroyDeferredTextures(true);
	DestroyFrameBuffer(FrameVertexBuffer);
	DestroyFrameBuffer(PreviousVertexBuffer);
	DestroyFrameBuffer(FrameIndexBuffer);
	DestroyFrameBuffer(SampleBuffer);
	RecordedSamples = 0;
	for (FTargetGeometry& Geometry : TargetGeometryBuffers)
	{
		DestroyFrameBuffer(Geometry.Vertices);
		DestroyFrameBuffer(Geometry.Indices);
	}
	TargetGeometryBuffers.clear();
	Scene.Shutdown();
	OcclusionDescriptors[0] = OcclusionDescriptors[1] = VK_NULL_HANDLE;
	DestroyPipelines();
	for (auto& Texture : Textures)
		DestroyTextureResources(*Texture);
	Textures.clear();
	SceneSnapshots.clear();
	SceneSnapshot = nullptr;
	PendingTextures.clear();
	MaterialDescriptors.clear();
	WhiteTexture = BlackTexture = nullptr;
	for (const auto& Entry : LightmapSamplers)
		vkDestroySampler(Device, Entry.second, nullptr);
	LightmapSamplers.clear();
	DestroyFrameBuffer(HitGeometry.Vertices);
	DestroyFrameBuffer(HitGeometry.Indices);
	HitTarget = nullptr;
	if (HitPool != VK_NULL_HANDLE)
		vkDestroyQueryPool(Device, HitPool, nullptr);
	HitPool = VK_NULL_HANDLE;
	if (OcclusionPool != VK_NULL_HANDLE)
		vkDestroyQueryPool(Device, OcclusionPool, nullptr);
	OcclusionPool = VK_NULL_HANDLE;
	PendingQueryResets.clear();
	if (DescriptorPool != VK_NULL_HANDLE)
		vkDestroyDescriptorPool(Device, DescriptorPool, nullptr);
	DescriptorPool = VK_NULL_HANDLE;
	if (PipelineLayout != VK_NULL_HANDLE)
		vkDestroyPipelineLayout(Device, PipelineLayout, nullptr);
	PipelineLayout = VK_NULL_HANDLE;
	if (DescriptorLayout != VK_NULL_HANDLE)
		vkDestroyDescriptorSetLayout(Device, DescriptorLayout, nullptr);
	DescriptorLayout = VK_NULL_HANDLE;
	if (OcclusionLayout != VK_NULL_HANDLE)
		vkDestroyDescriptorSetLayout(Device, OcclusionLayout, nullptr);
	OcclusionLayout = VK_NULL_HANDLE;
}

void FVulkanContext::DestroySwapchain()
{
	ReadbackReady = false;
	ReadbackBytes = 0;
	if (ReadbackBuffer != VK_NULL_HANDLE)
		vkDestroyBuffer(Device, ReadbackBuffer, nullptr);
	if (ReadbackMemory != VK_NULL_HANDLE)
		vkFreeMemory(Device, ReadbackMemory, nullptr);
	ReadbackBuffer = VK_NULL_HANDLE;
	ReadbackMemory = VK_NULL_HANDLE;
	DestroyPipelines();
	Images.clear();
	for (VkFramebuffer Framebuffer : Framebuffers)
		vkDestroyFramebuffer(Device, Framebuffer, nullptr);
	Framebuffers.clear();
	for (VkImageView View : DepthViews)
		vkDestroyImageView(Device, View, nullptr);
	DepthViews.clear();
	for (VkImage Image : DepthImages)
		vkDestroyImage(Device, Image, nullptr);
	DepthImages.clear();
	for (VkDeviceMemory Memory : DepthMemories)
		vkFreeMemory(Device, Memory, nullptr);
	DepthMemories.clear();
	for (VkImageView View : ImageViews)
		vkDestroyImageView(Device, View, nullptr);
	ImageViews.clear();
	for (VkSemaphore Semaphore : RenderSemaphores)
		vkDestroySemaphore(Device, Semaphore, nullptr);
	RenderSemaphores.clear();
	ImageLayouts.clear();
	Images.clear();
	if (Swapchain != VK_NULL_HANDLE)
		vkDestroySwapchainKHR(Device, Swapchain, nullptr);
	Swapchain = VK_NULL_HANDLE;
	SwapchainFirstPresentId = PresentId + 1;
	if (RenderPass != VK_NULL_HANDLE)
		vkDestroyRenderPass(Device, RenderPass, nullptr);
	RenderPass = VK_NULL_HANDLE;
	if (ContinueRenderPass != VK_NULL_HANDLE)
		vkDestroyRenderPass(Device, ContinueRenderPass, nullptr);
	ContinueRenderPass = VK_NULL_HANDLE;
}

bool FVulkanContext::Initialize(SDL_Window* InWindow)
{
	Shutdown();
	Window = InWindow;
	if (!Window)
	{
		Error = "An SDL window is required";
		return false;
	}
	if (!CreateInstance())
		goto fail;
	if (!SDL_Vulkan_CreateSurface(Window, Instance, nullptr, &Surface))
	{
		Error = SDL_GetError();
		goto fail;
	}
	if (!SelectDevice() || !CreateSwapchain() || !CreateRenderPass() || !CreateFramebuffers() || !CreateGraphicsResources() || !CreateSceneResources())
		goto fail;
	{
		VkCommandPoolCreateInfo PoolInfo{};
		PoolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
		PoolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
		PoolInfo.queueFamilyIndex = QueueFamily;
		if (!Check(vkCreateCommandPool(Device, &PoolInfo, nullptr, &CommandPool), "vkCreateCommandPool"))
			goto fail;
		VkCommandBufferAllocateInfo AllocateInfo{};
		AllocateInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
		AllocateInfo.commandPool = CommandPool;
		AllocateInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
		AllocateInfo.commandBufferCount = 1;
		if (!Check(vkAllocateCommandBuffers(Device, &AllocateInfo, &CommandBuffer), "vkAllocateCommandBuffers"))
			goto fail;
		VkSemaphoreCreateInfo SemaphoreInfo{};
		SemaphoreInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
		if (!Check(vkCreateSemaphore(Device, &SemaphoreInfo, nullptr, &AcquireSemaphore), "vkCreateSemaphore"))
			goto fail;
		VkFenceCreateInfo FenceInfo{};
		FenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
		FenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;
		if (!Check(vkCreateFence(Device, &FenceInfo, nullptr, &FrameFence), "vkCreateFence"))
			goto fail;
	}
	return true;
fail:
	Shutdown();
	return false;
}

bool FVulkanContext::Resize(int Width, int Height)
{
	if (Device == VK_NULL_HANDLE)
	{
		Error = "Vulkan is not initialized";
		return false;
	}
	if (Width <= 0 || Height <= 0)
	{
		Error = "Invalid Vulkan viewport dimensions";
		return false;
	}
	if (Window && (Extent.width != uint32_t(Width) || Extent.height != uint32_t(Height)))
	{
		// SDL counts in desktop units, which are larger than pixels on a scaled Wayland desktop.
		const float PixelDensity = SDL_GetWindowPixelDensity(Window);
		const float Density = PixelDensity > 0.f ? PixelDensity : 1.f;
		if (!SDL_SetWindowSize(Window, static_cast<int>(std::lround(Width / Density)), static_cast<int>(std::lround(Height / Density))) || !SDL_SyncWindow(Window))
		{
			Error = SDL_GetError();
			return false;
		}
	}
	if (!Check(vkDeviceWaitIdle(Device), "vkDeviceWaitIdle"))
		return false;
	for (FVulkanTexture* Texture : SceneSnapshots)
		ReleaseTexture(Texture);
	SceneSnapshots.clear();
	SceneSnapshot = nullptr;
	DestroyDeferredTextures();
	DestroySwapchain();
	return CreateSwapchain() && CreateRenderPass() && CreateFramebuffers() && CreateSceneResources() && CreatePipelines();
}

bool FVulkanContext::SetAntiAliasingMode(int Mode)
{
	if (Mode < 0 || Mode >= AA_Count)
	{
		Error = "Unsupported anti-aliasing mode";
		return false;
	}
	FVulkanSceneSettings Settings = SceneSettings;
	Settings.AntiAliasing = Mode;
	return SetSceneSettings(Settings);
}

bool FVulkanContext::SetSceneSettings(const FVulkanSceneSettings& Settings)
{
	if (Settings == SceneSettings)
		return true;
	const FVulkanSceneSettings Previous = SceneSettings;
	SceneSettings = Settings;
	if (Device != VK_NULL_HANDLE && !Resize(static_cast<int>(Extent.width), static_cast<int>(Extent.height)))
	{
		SceneSettings = Previous;
		return false;
	}
	return true;
}

void FVulkanContext::GetJitter(float Jitter[2]) const
{
	Jitter[0] = Jitter[1] = 0.f;
	if (!Scene.IsTemporal())
		return;
	const VkExtent2D RenderExtent = Scene.GetRenderExtent();
	FVulkanUpscaler::GetJitter(uint32_t(FrameCount), RenderExtent, Extent, Jitter);
	Jitter[0] *= float(Extent.width) / RenderExtent.width;
	Jitter[1] *= float(Extent.height) / RenderExtent.height;
}

const FVulkanTexture* FVulkanContext::GetSceneSnapshot(int Width, int Height, int MipCount)
{
	for (FVulkanTexture* Texture : SceneSnapshots)
		if (Texture->Width == Width && Texture->Height == Height && int(Texture->MipCount) == MipCount)
			return Texture;
	if (Width <= 0 || Height <= 0)
	{
		Error = "Invalid scene snapshot dimensions";
		return nullptr;
	}
	std::unique_ptr<FVulkanTexture> Texture(new FVulkanTexture);
	Texture->Width = Width;
	Texture->Height = Height;
	Texture->Format = Format;
	Texture->MipCount = MipCount;
	Texture->SamplerState.Filter = MipCount > 1 ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
	Texture->SamplerState.AddressU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	Texture->SamplerState.AddressV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	Texture->TransferSource = true;
	Texture->DebugName = "scene distortion snapshot";
	FVulkanTexture* Result = Texture.get();
	Textures.push_back(std::move(Texture));
	SceneSnapshots.push_back(Result);
	if (!CreateTextureResources(*Result))
		return nullptr;
	return Result;
}

bool FVulkanContext::ResumeRenderPass()
{
	if (ActivePass == PASS_Scene)
		Scene.ResumeScene(CommandBuffer);
	else if (ActivePass == PASS_Overlay)
		Scene.ResumeOverlay(CommandBuffer, ActiveImageIndex);
	else
	{
		VkRenderPassBeginInfo Info{};
		Info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
		Info.renderPass = ContinueRenderPass;
		Info.framebuffer = ActiveTarget ? ActiveTarget->Framebuffer : Framebuffers[ActiveImageIndex];
		Info.renderArea.extent = ActiveExtent;
		vkCmdBeginRenderPass(CommandBuffer, &Info, VK_SUBPASS_CONTENTS_INLINE);
	}
	return true;
}

// Every further level of the snapshot is half the size of the one before.
void FVulkanContext::ReduceSnapshot()
{
	VkImageMemoryBarrier Barrier{};
	Barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
	Barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
	Barrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
	Barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	Barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	Barrier.image = SceneSnapshot->Image;
	Barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
	for (uint32_t Level = 1; Level < SceneSnapshot->MipCount; ++Level)
	{
		Barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
		Barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
		Barrier.subresourceRange.baseMipLevel = Level - 1;
		vkCmdPipelineBarrier(CommandBuffer, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &Barrier);
		VkImageBlit Blit{};
		Blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, Level - 1, 0, 1};
		Blit.srcOffsets[1] = {std::max(SceneSnapshot->Width >> (Level - 1), 1), std::max(SceneSnapshot->Height >> (Level - 1), 1), 1};
		Blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, Level, 0, 1};
		Blit.dstOffsets[1] = {std::max(SceneSnapshot->Width >> Level, 1), std::max(SceneSnapshot->Height >> Level, 1), 1};
		vkCmdBlitImage(CommandBuffer, SceneSnapshot->Image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
			SceneSnapshot->Image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &Blit, VK_FILTER_LINEAR);
	}
	// All in one layout again, like the last level.
	Barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
	Barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
	Barrier.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
	Barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
	Barrier.subresourceRange.baseMipLevel = 0;
	Barrier.subresourceRange.levelCount = SceneSnapshot->MipCount - 1;
	vkCmdPipelineBarrier(CommandBuffer, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &Barrier);
}

// Copies the smallest level of the snapshot to where the next frame can read it.
bool FVulkanContext::RecordSceneSamples()
{
	const uint32_t Level = SceneSnapshot->MipCount - 1;
	const VkExtent3D Size{uint32_t(std::max(SceneSnapshot->Width >> Level, 1)), uint32_t(std::max(SceneSnapshot->Height >> Level, 1)), 1};
	if (!SampleBuffer.Buffer)
	{
		SampleBuffer.Capacity = SCENE_SAMPLES * SCENE_SAMPLES * 4;
		if (!CreateBuffer(SampleBuffer.Capacity, VK_BUFFER_USAGE_TRANSFER_DST_BIT, SampleBuffer.Buffer, SampleBuffer.Memory, nullptr) ||
			!Check(vkMapMemory(Device, SampleBuffer.Memory, 0, SampleBuffer.Capacity, 0, &SampleBuffer.Mapped), "vkMapMemory scene samples"))
			return false;
	}
	VkImageMemoryBarrier Barrier{};
	Barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
	Barrier.srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
	Barrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
	Barrier.oldLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
	Barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
	Barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	Barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	Barrier.image = SceneSnapshot->Image;
	Barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, Level, 1, 0, 1};
	vkCmdPipelineBarrier(CommandBuffer, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &Barrier);
	VkBufferImageCopy Copy{};
	Copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, Level, 0, 1};
	Copy.imageExtent = Size;
	vkCmdCopyImageToBuffer(CommandBuffer, SceneSnapshot->Image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, SampleBuffer.Buffer, 1, &Copy);
	std::swap(Barrier.srcAccessMask, Barrier.dstAccessMask);
	std::swap(Barrier.oldLayout, Barrier.newLayout);
	VkBufferMemoryBarrier Written{};
	Written.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
	Written.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
	Written.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
	Written.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	Written.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	Written.buffer = SampleBuffer.Buffer;
	Written.size = VK_WHOLE_SIZE;
	vkCmdPipelineBarrier(CommandBuffer, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_HOST_BIT,
		0, 0, nullptr, 1, &Written, 1, &Barrier);
	RecordedSamples = size_t(Size.width) * Size.height * 4;
	return true;
}

bool FVulkanContext::CaptureScene(int ShaderType)
{
	const bool FromScene = ActivePass == PASS_Scene;
	SceneSnapshot = GetSceneSnapshot(ActiveExtent.width, ActiveExtent.height,
		IsScreenEffect(ShaderType) ? std::max(SceneSampleMip(ActiveExtent.width, ActiveExtent.height), 1) + 1 : 1);
	if (!SceneSnapshot)
		return false;
	vkCmdEndRenderPass(CommandBuffer);
	VkImage Source = ActiveTarget ? ActiveTarget->Image : FromScene ? Scene.GetSceneImage() : Images[ActiveImageIndex];
	const VkImageLayout SourceLayout = FromScene ? VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL : VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
	VkImageMemoryBarrier Barrier{};
	Barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
	Barrier.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
	Barrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
	Barrier.oldLayout = SourceLayout;
	Barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
	Barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	Barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	Barrier.image = Source;
	Barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	Barrier.subresourceRange.levelCount = 1;
	Barrier.subresourceRange.layerCount = 1;
	vkCmdPipelineBarrier(CommandBuffer, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
		0, 0, nullptr, 0, nullptr, 1, &Barrier);
	Barrier.srcAccessMask = SceneSnapshot->Layout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL ? VK_ACCESS_SHADER_READ_BIT : 0;
	Barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
	Barrier.oldLayout = SceneSnapshot->Layout;
	Barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
	Barrier.image = SceneSnapshot->Image;
	Barrier.subresourceRange.levelCount = SceneSnapshot->MipCount;
	vkCmdPipelineBarrier(CommandBuffer, SceneSnapshot->Layout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL ? VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT : VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
		VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &Barrier);
	VkImageCopy Copy{};
	Copy.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	Copy.srcSubresource.layerCount = 1;
	Copy.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	Copy.dstSubresource.layerCount = 1;
	Copy.extent = {ActiveExtent.width, ActiveExtent.height, 1};
	if (FromScene && Scene.GetSceneSamples() > VK_SAMPLE_COUNT_1_BIT)
	{
		const VkImageResolve Average{Copy.srcSubresource, {}, Copy.dstSubresource, {}, Copy.extent};
		vkCmdResolveImage(CommandBuffer, Source, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
			SceneSnapshot->Image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &Average);
	}
	else
		vkCmdCopyImage(CommandBuffer, Source, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
			SceneSnapshot->Image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &Copy);
	if (NeedsSceneMips(ShaderType))
		ReduceSnapshot();
	Barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
	Barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
	Barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
	Barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
	Barrier.image = SceneSnapshot->Image;
	vkCmdPipelineBarrier(CommandBuffer, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
		0, 0, nullptr, 0, nullptr, 1, &Barrier);
	const_cast<FVulkanTexture*>(SceneSnapshot)->Layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
	if (ShaderType == FIRST_SCREEN_EFFECT + SE_Levels && !RecordedSamples && !RecordSceneSamples())
		return false;
	Barrier.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
	Barrier.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
	Barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
	Barrier.newLayout = SourceLayout;
	Barrier.image = Source;
	Barrier.subresourceRange.levelCount = 1;
	vkCmdPipelineBarrier(CommandBuffer, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
		0, 0, nullptr, 0, nullptr, 1, &Barrier);
	return ResumeRenderPass();
}

bool FVulkanContext::RecordDrawCalls(const std::vector<FVulkanDrawCall>& Calls, EPass Pass, VkBuffer VertexBuffer, VkBuffer IndexBuffer)
{
	ActivePass = Pass;
	ActiveExtent = Pass == PASS_Scene ? Scene.GetSceneExtent() : Pass == PASS_Depth || Pass == PASS_Reactive ? Scene.GetRenderExtent() :
		ActiveTarget ? VkExtent2D{uint32_t(ActiveTarget->Width), uint32_t(ActiveTarget->Height)} : Extent;
	const bool Scaled = Pass == PASS_Scene || Pass == PASS_Depth || Pass == PASS_Reactive;
	const float ScaleX = Scaled ? float(ActiveExtent.width) / Extent.width : 1.f;
	const float ScaleY = Scaled ? float(ActiveExtent.height) / Extent.height : 1.f;
	const bool Occlude = OcclusionRendered && !ActiveTarget && (Pass == PASS_Scene || Pass == PASS_Direct);
	if (!Frame || Frame->Vertices.empty())
		return true;
	VkDeviceSize Offset = 0;
	vkCmdBindVertexBuffers(CommandBuffer, 0, 1, &VertexBuffer, &Offset);
	if (IndexBuffer != VK_NULL_HANDLE)
		vkCmdBindIndexBuffer(CommandBuffer, IndexBuffer, 0, VK_INDEX_TYPE_UINT32);
	const VkDescriptorSet OcclusionDescriptor = GetOcclusionDescriptor(Occlude);
	if (OcclusionDescriptor == VK_NULL_HANDLE)
		return false;
	vkCmdBindDescriptorSets(CommandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, PipelineLayout, 1, 1, &OcclusionDescriptor, 0, nullptr);
	// The window is moved so that the place looked at lies in the small picture.
	const bool Hits = FindingHits && ActiveTarget == HitTarget;
	const VkExtent2D Whole = Hits ? Extent : ActiveExtent;
	const int OriginX = Hits ? HitOrigin[0] : 0, OriginY = Hits ? HitOrigin[1] : 0;
	int ActiveQuery = -1;
	for (const FVulkanDrawCall& Call : Calls)
	{
		int Reactive = 0;
		if (Pass == PASS_Depth)
		{
			// Everything that changes depth, and the stencil marks other draw calls of the scene are cut with.
			const bool Marks = Call.StencilTest && (Call.StencilPass != VK_STENCIL_OP_KEEP || Call.StencilDepthFail != VK_STENCIL_OP_KEEP || Call.StencilFail != VK_STENCIL_OP_KEEP);
			if (!Call.DepthWrite && !Marks)
				continue;
		}
		else if (Pass == PASS_Reactive)
		{
			Reactive = GetReactive(Call);
			if (!Reactive)
				continue;
		}
		else if (Hits)
			SetHit(Call.ColorWriteEnable ? Call.Hit : -1);
		else
		{
			if (ReadsScene(Call.ShaderType) && !CaptureScene(Call.ShaderType))
				return false;
			if (Call.OcclusionQueryStart >= 0)
			{
				ActiveQuery = Call.OcclusionQueryStart;
				OcclusionQuerySerial[ActiveQuery] = GraphicsSubmitCount + 1;
				vkCmdBeginQuery(CommandBuffer, OcclusionPool, ActiveQuery, 0);
			}
			else if (Call.OcclusionQuery >= 0 && ActiveQuery < 0)
			{
				ActiveQuery = Call.OcclusionQuery;
				OcclusionQuerySerial[ActiveQuery] = GraphicsSubmitCount + 1;
				vkCmdBeginQuery(CommandBuffer, OcclusionPool, ActiveQuery, 0);
			}
		}
		if (Call.ClearDepth || Call.ClearStencil)
		{
			VkClearAttachment Attachment{};
			Attachment.aspectMask = (Call.ClearDepth ? VK_IMAGE_ASPECT_DEPTH_BIT : 0) |
				(Call.ClearStencil && VulkanDepthHasStencil(DepthFormat) ? VK_IMAGE_ASPECT_STENCIL_BIT : 0);
			Attachment.clearValue.depthStencil.depth = Call.ClearDepthValue;
			Attachment.clearValue.depthStencil.stencil = Call.ClearStencilValue;
			VkClearRect Rect{};
			const int Left = int(Call.Viewport[0] * ScaleX) - OriginX, Top = int(Call.Viewport[1] * ScaleY) - OriginY;
			const int Right = Left + int(Call.Viewport[2] > 0.f ? uint32_t(Call.Viewport[2] * ScaleX) : Whole.width);
			const int Bottom = Top + int(Call.Viewport[3] > 0.f ? uint32_t(Call.Viewport[3] * ScaleY) : Whole.height);
			Rect.rect.offset = {std::max(Left, 0), std::max(Top, 0)};
			Rect.rect.extent.width = uint32_t(std::max(std::min(Right, int(ActiveExtent.width)) - Rect.rect.offset.x, 0));
			Rect.rect.extent.height = uint32_t(std::max(std::min(Bottom, int(ActiveExtent.height)) - Rect.rect.offset.y, 0));
			Rect.baseArrayLayer = 0;
			Rect.layerCount = 1;
			if (Rect.rect.extent.width && Rect.rect.extent.height)
				vkCmdClearAttachments(CommandBuffer, 1, &Attachment, 1, &Rect);
			if (Call.OcclusionQuery >= 0 && ActiveQuery == Call.OcclusionQuery)
			{
				vkCmdEndQuery(CommandBuffer, OcclusionPool, ActiveQuery);
				ActiveQuery = -1;
			}
			continue;
		}
		VkPipeline Pipeline = GetPipeline(Call.BlendMode, Call.Topology, Call.ColorWriteEnable, Call.DepthTest, Call.DepthWrite, Pass, &Call, Call.CullMode, Call.DepthBias,
			!Call.Texture || Call.Texture->SamplerState.Filter == VK_FILTER_NEAREST ? 0 : Call.Movie ? 2 : Call.Layer == 0 ? (ReadsScene(Call.ShaderType) ? 0 : WorldFilter) : OverlayFilter,
			Occlude && Call.Occluded ? Scene.GetOcclusionStep() : 0, Reactive);
		if (Pipeline == VK_NULL_HANDLE)
			return false;
		vkCmdBindPipeline(CommandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, Pipeline);
		vkCmdSetStencilReference(CommandBuffer, VK_STENCIL_FACE_FRONT_AND_BACK, Call.StencilReference);
		vkCmdSetStencilCompareMask(CommandBuffer, VK_STENCIL_FACE_FRONT_AND_BACK, Call.StencilCompareMask);
		vkCmdSetStencilWriteMask(CommandBuffer, VK_STENCIL_FACE_FRONT_AND_BACK, Call.StencilWriteMask);
		const VkExtent2D TargetExtent = ActiveExtent;
		VkViewport Viewport{};
		if (Call.Viewport[2] > 0.f && Call.Viewport[3] > 0.f)
		{
			Viewport.x = Call.Viewport[0] * ScaleX;
			Viewport.y = Call.Viewport[1] * ScaleY;
			Viewport.width = Call.Viewport[2] * ScaleX;
			Viewport.height = Call.Viewport[3] * ScaleY;
		}
		else
		{
			Viewport.width = float(Whole.width);
			Viewport.height = float(Whole.height);
		}
		Viewport.x -= OriginX;
		Viewport.y -= OriginY;
		Viewport.minDepth = 0.f;
		Viewport.maxDepth = 1.f;
		vkCmdSetViewport(CommandBuffer, 0, 1, &Viewport);
		VkRect2D Scissor{};
		Scissor.extent = TargetExtent;
		vkCmdSetScissor(CommandBuffer, 0, 1, &Scissor);
		VkDescriptorSet Descriptor = GetDescriptor(Call.Texture, ReadsScene(Call.ShaderType) ? (Hits ? nullptr : SceneSnapshot) : Call.Texture2, Call.MaskTexture, Call.LightmapTexture, Call.SpecularTexture, Call.SelfIlluminationTexture, Call.SpecularMaskTexture, Call.OpacityTexture, Call.ShaderType != 1 && Call.ShaderType != 2 && Call.ShaderType != 100 && Call.ShaderType != 101,
			Call.ReflectionCubeTexture, Call.CombinerTexture);
		vkCmdBindDescriptorSets(CommandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, PipelineLayout, 0, 1, &Descriptor, 0, nullptr);
		float Constants[32] = {Call.Tint[0], Call.Tint[1], Call.Tint[2], Call.Tint[3], Call.AlphaTest ? Call.AlphaRef : -1.f, Call.Texture ? 1.f : 0.f,
			float(Call.CombineOperation), Call.ModulateScale, float(Call.AlphaOperation), 0.f, Call.MaskTexture ? 1.f : 0.f, Call.InvertMask ? 1.f : 0.f,
			Call.LightmapTexture ? 1.f : 0.f, Call.LightmapScale, Call.LightingOnly ? 1.f : 0.f, float(Call.ShaderType),
			Call.ShaderColor[0], Call.ShaderColor[1], Call.ShaderColor[2], Call.ShaderColor[3],
			float(Call.MaterialFlags), Call.Specularity, float(Call.ProjectionCount), float(Call.ProjectorMode),
			Call.OpacityShifted ? 3.f : Call.OpacityTexture ? 1.f : Call.OpacityScale != 1.f ? 2.f : 0.f, Call.OpacityScale, float(Call.DetailEnabled), 0.f,
			0.f, 1.f / TargetExtent.width, 1.f / TargetExtent.height, float(Call.TerrainLayerCount)};
		const bool ApplyFog = Call.FogEnabled && !ReadsScene(Call.ShaderType);
		memcpy(&Constants[9], &Call.FogColor, sizeof(Constants[9]));
		if (Call.MaterialFlags & VMF_Combiner)
			std::copy(Call.CombinerSteps, Call.CombinerSteps + MAX_COMBINER_STEPS, &Constants[16]);
		Constants[27] = ApplyFog ? Call.FogStart : 0.f;
		Constants[28] = ApplyFog ? Call.FogEnd : ReadsScene(Call.ShaderType) ? Call.DistortionAmount * TargetExtent.height / DISTORTION_HEIGHT : 0.f;
		vkCmdPushConstants(CommandBuffer, PipelineLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(Constants), Constants);
		if (Call.IndexCount)
			vkCmdDrawIndexed(CommandBuffer, Call.IndexCount, 1, Call.FirstIndex, Call.FirstVertex, 0);
		else if (Call.VertexCount)
			vkCmdDraw(CommandBuffer, Call.VertexCount, 1, Call.FirstVertex, 0);
		if (Call.OcclusionQuery >= 0 && ActiveQuery == Call.OcclusionQuery)
		{
			vkCmdEndQuery(CommandBuffer, OcclusionPool, ActiveQuery);
			ActiveQuery = -1;
		}
	}
	if (Hits)
		SetHit(-1);
	return true;
}

// The levels are for the scene with the weapon in the hands, which is drawn between parts of the HUD.
static std::vector<FVulkanDrawCall> SceneFirst(const std::vector<FVulkanDrawCall>& Calls)
{
	std::vector<FVulkanDrawCall> Result = Calls;
	const auto Last = std::find_if(Result.rbegin(), Result.rend(), [](const FVulkanDrawCall& Call)
		{ return Call.ShaderType == FIRST_SCREEN_EFFECT + SE_Levels; });
	std::stable_partition(Result.begin(), Last.base(), [](const FVulkanDrawCall& Call) { return Call.Layer == 0; });
	return Result;
}

static std::vector<FVulkanDrawCall> GetWorld(const FVulkanFrame& Frame)
{
	std::vector<FVulkanDrawCall> World;
	for (const FVulkanDrawCall& Call : Frame.DrawCalls)
		if (Call.Layer == 0)
			World.push_back(Call);
	return World;
}

// The depth pass and what comes from it. A frame without a world, of menus for example, has nothing to occlude.
bool FVulkanContext::RenderDepth(VkBuffer VertexBuffer, VkBuffer IndexBuffer)
{
	// Sky and first person weapon may have cameras of their own. The one most of the picture is drawn with counts.
	OcclusionRendered = false;
	MainViews.clear();
	for (const FVulkanView& View : Frame->Views)
	{
		if (!View.Indices)
			continue;
		auto Same = std::find_if(MainViews.begin(), MainViews.end(), [&View](const FVulkanView& Other)
			{ return std::equal(View.Viewport, View.Viewport + 4, Other.Viewport); });
		if (Same == MainViews.end())
			MainViews.push_back(View);
		else if (Same->Indices < View.Indices)
			*Same = View;
	}
	if (MainViews.empty() && !Scene.IsTemporal())
		return true;
	Scene.BeginDepth(CommandBuffer);
	const bool Result = RecordDrawCalls(GetWorld(*Frame), PASS_Depth, VertexBuffer, IndexBuffer);
	vkCmdEndRenderPass(CommandBuffer);
	if (Result && Scene.HasOcclusion() && !MainViews.empty())
	{
		Scene.RenderOcclusion(CommandBuffer, MainViews);
		OcclusionRendered = true;
	}
	return Result;
}

// How to tell the transparency of a draw call: 1 from its alpha, 2 from its brightness, 3 from how far it is from the
// gray that changes nothing, 4 from both alpha and brightness. 0 for what the depth pass has.
int FVulkanContext::GetReactive(const FVulkanDrawCall& Call) const
{
	if (Call.DepthWrite || Call.DepthBias || Call.ClearDepth || Call.ClearStencil || ReadsScene(Call.ShaderType) || Call.View < 0 ||
		(Call.ColorWriteEnable != 1 && Call.ColorWriteEnable != 2))
		return 0;
	const FVulkanView& View = Frame->Views[Call.View];
	if (std::none_of(MainViews.begin(), MainViews.end(), [&View](const FVulkanView& Main)
		{ return !memcmp(View.Projection, Main.Projection, sizeof(View.Projection)) && !memcmp(View.WorldToCamera, Main.WorldToCamera, sizeof(View.WorldToCamera)); }))
		return 0;
	switch (Call.BlendMode)
	{
	case 1: return 3;
	case 2:
	case 3: return 1;
	case 4:
	case 5:
	case 6:
	case 9: return 2;
	case 8: return 4;
	}
	return 0;
}

bool FVulkanContext::RenderReactive(VkBuffer VertexBuffer, VkBuffer IndexBuffer)
{
	Scene.BeginReactive(CommandBuffer);
	const bool Result = RecordDrawCalls(GetWorld(*Frame), PASS_Reactive, VertexBuffer, IndexBuffer);
	vkCmdEndRenderPass(CommandBuffer);
	return Result;
}

const FVulkanTexture* FVulkanContext::CreateRenderTarget(int Width, int Height)
{
	if (Width <= 0 || Height <= 0)
	{
		Error = "Invalid render-target dimensions";
		return nullptr;
	}
	std::unique_ptr<FVulkanTexture> Texture(new FVulkanTexture);
	Texture->Width = Width;
	Texture->Height = Height;
	Texture->RenderTarget = true;
	Texture->SamplerState.AddressU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	Texture->SamplerState.AddressV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	FVulkanTexture* Result = Texture.get();
	Textures.push_back(std::move(Texture));
	PendingTextures.push_back(Result);
	return Result;
}

bool FVulkanContext::RecordTargetPass(const FVulkanTexture* Target, const FVulkanFrame& TargetFrame, FTargetGeometry& Geometry)
{
	ActiveExtent = {uint32_t(Target->Width), uint32_t(Target->Height)};
	if (!UploadFrameBuffer(Geometry.Vertices, TargetFrame.Vertices.size() * sizeof(FVulkanVertex),
		VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, TargetFrame.Vertices.data()) ||
		!UploadFrameBuffer(Geometry.Indices, TargetFrame.Indices.size() * sizeof(uint32_t),
			VK_BUFFER_USAGE_INDEX_BUFFER_BIT, TargetFrame.Indices.data()))
		return false;
	const VkBuffer VertexBuffer = TargetFrame.Vertices.empty() ? VK_NULL_HANDLE : Geometry.Vertices.Buffer;
	const VkBuffer IndexBuffer = TargetFrame.Indices.empty() ? VK_NULL_HANDLE : Geometry.Indices.Buffer;
	VkClearValue ClearValues[2]{};
	memcpy(ClearValues[0].color.float32, TargetFrame.ClearColor, sizeof(TargetFrame.ClearColor));
	ClearValues[1].depthStencil.depth = 1.f;
	ClearValues[1].depthStencil.stencil = 0;
	VkRenderPassBeginInfo RenderPassInfo{};
	RenderPassInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
	RenderPassInfo.renderPass = RenderPass;
	RenderPassInfo.framebuffer = Target->Framebuffer;
	RenderPassInfo.renderArea.extent = ActiveExtent;
	RenderPassInfo.clearValueCount = 2;
	RenderPassInfo.pClearValues = ClearValues;
	vkCmdBeginRenderPass(CommandBuffer, &RenderPassInfo, VK_SUBPASS_CONTENTS_INLINE);
	ActiveTarget = Target;
	if (!RecordDrawCalls(TargetFrame.DrawCalls, PASS_Direct, VertexBuffer, IndexBuffer))
		return false;
	vkCmdEndRenderPass(CommandBuffer);
	ActiveTarget = nullptr;
	VkImageMemoryBarrier Barrier{};
	Barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
	Barrier.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
	Barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
	Barrier.oldLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
	Barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
	Barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	Barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	Barrier.image = Target->Image;
	Barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	Barrier.subresourceRange.levelCount = 1;
	Barrier.subresourceRange.layerCount = 1;
	vkCmdPipelineBarrier(CommandBuffer, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
		0, 0, nullptr, 0, nullptr, 1, &Barrier);
	const_cast<FVulkanTexture*>(Target)->Layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
	return true;
}

bool FVulkanContext::RecordTargetPasses()
{
	if (TargetGeometryBuffers.size() < TargetPasses.size())
		TargetGeometryBuffers.resize(TargetPasses.size());
	for (size_t Index = 0; Index < TargetPasses.size(); ++Index)
		if (!RecordTargetPass(TargetPasses[Index].Target, TargetPasses[Index].Frame, TargetGeometryBuffers[Index]))
			return false;
	return true;
}

// Ends the query of the object drawn so far and starts the one of this, -1 for none.
void FVulkanContext::SetHit(int Hit)
{
	if (Hit == OpenHit)
		return;
	if (OpenHit >= 0)
		vkCmdEndQuery(CommandBuffer, HitPool, uint32_t(HitQueries.size()) - 1);
	OpenHit = Hit;
	if (Hit < 0)
		return;
	vkCmdBeginQuery(CommandBuffer, HitPool, uint32_t(HitQueries.size()), 0);
	HitQueries.push_back(Hit);
}

bool FVulkanContext::FindVisibleHits(const FVulkanFrame& InFrame, int X, int Y, int Width, int Height, std::vector<uint8_t>& Visible)
{
	Visible.clear();
	if (Device == VK_NULL_HANDLE || Width <= 0 || Height <= 0)
	{
		Error = "Nothing to look for hits in";
		return false;
	}
	uint32_t Rows = 0;
	int Last = -1;
	for (const FVulkanDrawCall& Call : InFrame.DrawCalls)
	{
		const int Hit = Call.ColorWriteEnable ? Call.Hit : -1;
		Rows += Hit >= 0 && Hit != Last;
		Last = Hit;
	}
	if (!Rows)
		return true;
	if (!HitTarget || HitTarget->Width != Width || HitTarget->Height != Height)
	{
		if (HitTarget)
			ReleaseTexture(HitTarget);
		HitTarget = CreateRenderTarget(Width, Height);
	}
	if (!Check(vkWaitForFences(Device, 1, &FrameFence, VK_TRUE, UINT64_MAX), "vkWaitForFences hits"))
		return false;
	vkDestroyQueryPool(Device, HitPool, nullptr);
	HitPool = VK_NULL_HANDLE;
	VkQueryPoolCreateInfo PoolInfo{};
	PoolInfo.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
	PoolInfo.queryType = VK_QUERY_TYPE_OCCLUSION;
	PoolInfo.queryCount = Rows;
	if (!Check(vkCreateQueryPool(Device, &PoolInfo, nullptr, &HitPool), "vkCreateQueryPool hits"))
		return false;
	VkCommandBufferBeginInfo BeginInfo{};
	BeginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
	BeginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
	if (!Check(vkBeginCommandBuffer(CommandBuffer, &BeginInfo), "vkBeginCommandBuffer hits"))
		return false;
	ResetPendingQueries();
	vkCmdResetQueryPool(CommandBuffer, HitPool, 0, Rows);
	if (!UploadTextures())
		return false;
	Frame = &InFrame;
	// Textures drawn for this frame are shown by it.
	if (!RecordTargetPasses())
		return false;
	HitOrigin[0] = X;
	HitOrigin[1] = Y;
	HitQueries.clear();
	FindingHits = true;
	const bool Recorded = RecordTargetPass(HitTarget, InFrame, HitGeometry);
	FindingHits = false;
	Frame = nullptr;
	ActiveExtent = Extent;
	if (!Recorded || !Check(vkEndCommandBuffer(CommandBuffer), "vkEndCommandBuffer hits") ||
		!Check(vkResetFences(Device, 1, &FrameFence), "vkResetFences hits"))
		return false;
	VkSubmitInfo SubmitInfo{};
	SubmitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
	SubmitInfo.commandBufferCount = 1;
	SubmitInfo.pCommandBuffers = &CommandBuffer;
	if (!Check(vkQueueSubmit(Queue, 1, &SubmitInfo, FrameFence), "vkQueueSubmit hits"))
		return false;
	++GraphicsSubmitCount;
	for (const FTargetPass& Pass : TargetPasses)
		ReleaseFrame(Pass.Frame);
	TargetPasses.clear();
	std::vector<uint64_t> Pixels(HitQueries.size());
	if (!Pixels.empty() && !Check(vkGetQueryPoolResults(Device, HitPool, 0, uint32_t(Pixels.size()), Pixels.size() * sizeof(Pixels[0]), Pixels.data(), sizeof(Pixels[0]),
		VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT), "vkGetQueryPoolResults hits"))
		return false;
	for (size_t Index = 0; Index < Pixels.size(); ++Index)
	{
		const int Hit = HitQueries[Index];
		if (!Pixels[Index])
			continue;
		if (size_t(Hit) >= Visible.size())
			Visible.resize(Hit + 1);
		Visible[Hit] = 1;
	}
	return true;
}

bool FVulkanContext::RenderToTexture(const FVulkanTexture* Target, const FVulkanFrame& InFrame)
{
	if (!Target || !Target->RenderTarget)
	{
		Error = "Invalid offscreen render target";
		return false;
	}
	if (TargetBatchActive)
	{
		TargetPasses.push_back({Target, InFrame});
		PreserveFrame(TargetPasses.back().Frame, Target);
		return true;
	}
	Frame = &InFrame;
	PreserveFrame(InFrame, Target);
	ActiveExtent = {uint32_t(Target->Width), uint32_t(Target->Height)};
	if (!Check(vkWaitForFences(Device, 1, &FrameFence, VK_TRUE, UINT64_MAX), "vkWaitForFences offscreen"))
		return false;
	VkCommandBufferBeginInfo BeginInfo{};
	BeginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
	BeginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
	if (!Check(vkBeginCommandBuffer(CommandBuffer, &BeginInfo), "vkBeginCommandBuffer offscreen"))
		return false;
	ResetPendingQueries();
	if (!UploadTextures())
		return false;
	VkBuffer VertexBuffer = VK_NULL_HANDLE, IndexBuffer = VK_NULL_HANDLE;
	VkDeviceMemory VertexMemory = VK_NULL_HANDLE, IndexMemory = VK_NULL_HANDLE;
	if (!InFrame.Vertices.empty())
	{
		if (!CreateBuffer(InFrame.Vertices.size() * sizeof(FVulkanVertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, VertexBuffer, VertexMemory, InFrame.Vertices.data()))
			return false;
		DeferredBuffers.push_back({VertexBuffer, VkDeviceMemory(VK_NULL_HANDLE)});
		DeferredMemory.push_back(VertexMemory);
	}
	if (!InFrame.Indices.empty())
	{
		if (!CreateBuffer(InFrame.Indices.size() * sizeof(uint32_t), VK_BUFFER_USAGE_INDEX_BUFFER_BIT, IndexBuffer, IndexMemory, InFrame.Indices.data()))
			return false;
		DeferredBuffers.push_back({IndexBuffer, VkDeviceMemory(VK_NULL_HANDLE)});
		DeferredMemory.push_back(IndexMemory);
	}
	VkClearValue ClearValues[2]{};
	memcpy(ClearValues[0].color.float32, InFrame.ClearColor, sizeof(InFrame.ClearColor));
	ClearValues[1].depthStencil.depth = 1.f;
	ClearValues[1].depthStencil.stencil = 0;
	VkRenderPassBeginInfo RenderPassInfo{};
	RenderPassInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
	RenderPassInfo.renderPass = RenderPass;
	RenderPassInfo.framebuffer = Target->Framebuffer;
	RenderPassInfo.renderArea.extent = ActiveExtent;
	RenderPassInfo.clearValueCount = 2;
	RenderPassInfo.pClearValues = ClearValues;
	vkCmdBeginRenderPass(CommandBuffer, &RenderPassInfo, VK_SUBPASS_CONTENTS_INLINE);
	ActiveTarget = Target;
	if (!RecordDrawCalls(InFrame.DrawCalls, PASS_Direct, VertexBuffer, IndexBuffer))
		return false;
	vkCmdEndRenderPass(CommandBuffer);
	ActiveTarget = nullptr;
	VkImageMemoryBarrier Barrier{};
	Barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
	Barrier.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
	Barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
	Barrier.oldLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
	Barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
	Barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	Barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	Barrier.image = Target->Image;
	Barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	Barrier.subresourceRange.levelCount = 1;
	Barrier.subresourceRange.layerCount = 1;
	vkCmdPipelineBarrier(CommandBuffer, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
		0, 0, nullptr, 0, nullptr, 1, &Barrier);
	const_cast<FVulkanTexture*>(Target)->Layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
	if (!Check(vkEndCommandBuffer(CommandBuffer), "vkEndCommandBuffer offscreen") ||
		!Check(vkResetFences(Device, 1, &FrameFence), "vkResetFences offscreen"))
		return false;
	VkSubmitInfo SubmitInfo{};
	SubmitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
	SubmitInfo.commandBufferCount = 1;
	SubmitInfo.pCommandBuffers = &CommandBuffer;
	if (!Check(vkQueueSubmit(Queue, 1, &SubmitInfo, FrameFence), "vkQueueSubmit offscreen"))
		return false;
	++GraphicsSubmitCount;
	ReleaseFrame(InFrame);
	ActiveExtent = Extent;
	return true;
}

void FVulkanContext::PreserveFrame(const FVulkanFrame& InFrame, const FVulkanTexture* Target)
{
	ReleaseFrame(InFrame);
	auto& Retained = PendingFrames[&InFrame];
	if (Target)
		++Retained[Target];
	for (const FVulkanDrawCall& Call : InFrame.DrawCalls)
	{
		const FVulkanTexture* TexturesToRetain[] = {Call.Texture, Call.Texture2, Call.MaskTexture, Call.LightmapTexture,
			Call.SpecularTexture, Call.SelfIlluminationTexture, Call.SpecularMaskTexture, Call.OpacityTexture, Call.ReflectionCubeTexture, Call.CombinerTexture};
		for (const FVulkanTexture* Texture : TexturesToRetain)
			if (Texture)
				++Retained[Texture];
	}
	for (const auto& Entry : Retained)
		PreservedTextures[Entry.first] += Entry.second;
}

void FVulkanContext::ReleaseFrame(const FVulkanFrame& InFrame)
{
	auto Existing = PendingFrames.find(&InFrame);
	if (Existing == PendingFrames.end())
		return;
	for (const auto& Entry : Existing->second)
	{
		auto Count = PreservedTextures.find(Entry.first);
		if (Count != PreservedTextures.end() && (Count->second -= Entry.second) <= 0)
			PreservedTextures.erase(Count);
	}
	PendingFrames.erase(Existing);
	if (Frame == &InFrame)
		Frame = nullptr;
}

bool FVulkanContext::Render(const FVulkanFrame& InFrame)
{
	return Present(&InFrame);
}

bool FVulkanContext::Present(const FVulkanFrame* InFrame)
{
	if (InFrame)
		PreserveFrame(*InFrame);
	Frame = InFrame;
	if (Device == VK_NULL_HANDLE)
	{
		Error = "Vulkan is not initialized";
		return false;
	}
	ActiveExtent = Extent;
	if (!Check(vkWaitForFences(Device, 1, &FrameFence, VK_TRUE, UINT64_MAX), "vkWaitForFences"))
		return false;
	if (RecordedSamples)
	{
		const uint8_t* Samples = static_cast<const uint8_t*>(SampleBuffer.Mapped);
		SceneSamples.assign(Samples, Samples + RecordedSamples);
		RecordedSamples = 0;
		if (Format == VK_FORMAT_B8G8R8A8_UNORM || Format == VK_FORMAT_B8G8R8A8_SRGB)
			for (size_t Index = 0; Index < SceneSamples.size(); Index += 4)
				std::swap(SceneSamples[Index], SceneSamples[Index + 2]);
	}
	DestroyDeferredBuffers();
	DestroyDeferredTextures();
	uint32_t ImageIndex = 0;
	VkResult AcquireResult = vkAcquireNextImageKHR(Device, Swapchain, UINT64_MAX, AcquireSemaphore, VK_NULL_HANDLE, &ImageIndex);
	if (AcquireResult == VK_ERROR_OUT_OF_DATE_KHR)
	{
		if (!Resize(static_cast<int>(Extent.width), static_cast<int>(Extent.height)))
			return false;
		return Present(InFrame);
	}
	if (AcquireResult != VK_SUCCESS && AcquireResult != VK_SUBOPTIMAL_KHR)
		return Check(AcquireResult, "vkAcquireNextImageKHR");
	ActiveImageIndex = ImageIndex;
	if (ImageIndex >= RenderSemaphores.size() || ImageIndex >= ImageLayouts.size())
	{
		Error = "Invalid swapchain image synchronization state";
		return false;
	}
	VkSemaphore& RenderSemaphore = RenderSemaphores[ImageIndex];
	VkCommandBufferBeginInfo BeginInfo{};
	BeginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
	BeginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
	if (!Check(vkBeginCommandBuffer(CommandBuffer, &BeginInfo), "vkBeginCommandBuffer"))
		return false;
	ResetPendingQueries();
	if (Scene.IsOffscreen() && ImageLayouts[ImageIndex] != VK_IMAGE_LAYOUT_PRESENT_SRC_KHR)
	{
		VkImageMemoryBarrier Barrier{};
		Barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
		Barrier.srcAccessMask = 0;
		Barrier.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
		Barrier.oldLayout = ImageLayouts[ImageIndex];
		Barrier.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
		Barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
		Barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
		Barrier.image = Images[ImageIndex];
		Barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
		Barrier.subresourceRange.levelCount = 1;
		Barrier.subresourceRange.layerCount = 1;
		vkCmdPipelineBarrier(CommandBuffer, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
			0, 0, nullptr, 0, nullptr, 1, &Barrier);
	}
	if (!UploadTextures())
		return false;
	const FVulkanFrame* DefaultFrame = InFrame;
	if (!RecordTargetPasses())
		return false;
	ActiveExtent = Extent;
	VkBuffer VertexBuffer = VK_NULL_HANDLE;
	VkBuffer IndexBuffer = VK_NULL_HANDLE;
	// The scene passes of an upscaling from several frames go on without a frame.
	static const FVulkanFrame Nothing;
	if (!Frame && Scene.IsTemporal())
		Frame = &Nothing;
	if (Scene.IsTemporal())
		std::swap(FrameVertexBuffer, PreviousVertexBuffer);
	if (Frame && !Frame->Vertices.empty())
	{
		if (!UploadFrameBuffer(FrameVertexBuffer, Frame->Vertices.size() * sizeof(FVulkanVertex),
			VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, Frame->Vertices.data()))
			return false;
		VertexBuffer = FrameVertexBuffer.Buffer;
	}
	if (Frame && !Frame->Indices.empty())
	{
		if (!UploadFrameBuffer(FrameIndexBuffer, Frame->Indices.size() * sizeof(uint32_t),
			VK_BUFFER_USAGE_INDEX_BUFFER_BIT, Frame->Indices.data()))
			return false;
		IndexBuffer = FrameIndexBuffer.Buffer;
	}
	float ClearColor[4] = {0.025f, 0.035f, 0.065f, 1.f};
	if (Frame)
		memcpy(ClearColor, Frame->ClearColor, sizeof(ClearColor));
	VkClearValue ClearValues[2]{};
	memcpy(ClearValues[0].color.float32, ClearColor, sizeof(ClearColor));
	ClearValues[1].depthStencil.depth = 1.f;
	ClearValues[1].depthStencil.stencil = 0;
	OcclusionRendered = false;
	if (Frame && Scene.HasDepth() && !RenderDepth(VertexBuffer, IndexBuffer))
		return false;
	if (Scene.IsTemporal())
	{
		if (!Scene.RenderMotion(CommandBuffer, *Frame, MainViews, VertexBuffer, PreviousVertexBuffer.Buffer, IndexBuffer))
		{
			Error = Scene.GetError();
			return false;
		}
		if (!RenderReactive(VertexBuffer, IndexBuffer))
			return false;
	}
	if (Scene.IsOffscreen())
	{
		std::vector<FVulkanDrawCall> World, Overlay;
		if (Frame)
			for (const FVulkanDrawCall& Call : Frame->DrawCalls)
				(Call.Layer == 0 ? World : Overlay).push_back(Call);
		Scene.BeginScene(CommandBuffer, ClearColor);
		if (!RecordDrawCalls(World, PASS_Scene, VertexBuffer, IndexBuffer))
			return false;
		if (!Scene.Resolve(CommandBuffer, ImageIndex))
		{
			Error = Scene.GetError();
			return false;
		}
		if (!RecordDrawCalls(Overlay, PASS_Overlay, VertexBuffer, IndexBuffer))
			return false;
	}
	else
	{
		VkRenderPassBeginInfo RenderPassInfo{};
		RenderPassInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
		RenderPassInfo.renderPass = RenderPass;
		RenderPassInfo.framebuffer = Framebuffers[ImageIndex];
		RenderPassInfo.renderArea.extent = Extent;
		RenderPassInfo.clearValueCount = 2;
		RenderPassInfo.pClearValues = ClearValues;
		vkCmdBeginRenderPass(CommandBuffer, &RenderPassInfo, VK_SUBPASS_CONTENTS_INLINE);
		if (Frame && !RecordDrawCalls(SceneFirst(Frame->DrawCalls), PASS_Direct, VertexBuffer, IndexBuffer))
			return false;
	}
	vkCmdEndRenderPass(CommandBuffer);
	if (ReadbackRequested)
	{
		ReadbackRequested = false;
		ReadbackReady = false;
		ReadbackBytes = VkDeviceSize(Extent.width) * Extent.height * 4;
		if (ReadbackBuffer != VK_NULL_HANDLE)
			vkDestroyBuffer(Device, ReadbackBuffer, nullptr);
		if (ReadbackMemory != VK_NULL_HANDLE)
			vkFreeMemory(Device, ReadbackMemory, nullptr);
		ReadbackBuffer = VK_NULL_HANDLE;
		ReadbackMemory = VK_NULL_HANDLE;
		if (!CreateBuffer(ReadbackBytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, ReadbackBuffer, ReadbackMemory, nullptr))
			return false;
		VkImageMemoryBarrier Barrier{};
		Barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
		Barrier.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
		Barrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
		Barrier.oldLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
		Barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
		Barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
		Barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
		Barrier.image = Images[ImageIndex];
		Barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
		Barrier.subresourceRange.levelCount = 1;
		Barrier.subresourceRange.layerCount = 1;
		vkCmdPipelineBarrier(CommandBuffer, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
			0, 0, nullptr, 0, nullptr, 1, &Barrier);
		VkBufferImageCopy Copy{};
		Copy.bufferRowLength = Extent.width;
		Copy.bufferImageHeight = Extent.height;
		Copy.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
		Copy.imageSubresource.layerCount = 1;
		Copy.imageExtent = {Extent.width, Extent.height, 1};
		vkCmdCopyImageToBuffer(CommandBuffer, Images[ImageIndex], VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, ReadbackBuffer, 1, &Copy);
		Barrier.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
		Barrier.dstAccessMask = 0;
		Barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
		Barrier.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
		vkCmdPipelineBarrier(CommandBuffer, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
			0, 0, nullptr, 0, nullptr, 1, &Barrier);
		ReadbackReady = true;
	}
	if (!Check(vkEndCommandBuffer(CommandBuffer), "vkEndCommandBuffer") ||
		!Check(vkResetFences(Device, 1, &FrameFence), "vkResetFences"))
		return false;
	VkPipelineStageFlags WaitStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
	VkSubmitInfo SubmitInfo{};
	SubmitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
	SubmitInfo.waitSemaphoreCount = 1;
	SubmitInfo.pWaitSemaphores = &AcquireSemaphore;
	SubmitInfo.pWaitDstStageMask = &WaitStage;
	SubmitInfo.commandBufferCount = 1;
	SubmitInfo.pCommandBuffers = &CommandBuffer;
	SubmitInfo.signalSemaphoreCount = 1;
	SubmitInfo.pSignalSemaphores = &RenderSemaphore;
	if (!Check(vkQueueSubmit(Queue, 1, &SubmitInfo, FrameFence), "vkQueueSubmit"))
		return false;
	ImageLayouts[ImageIndex] = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
	++GraphicsSubmitCount;
	Frame = DefaultFrame;
	for (const FTargetPass& Pass : TargetPasses)
		ReleaseFrame(Pass.Frame);
	if (InFrame)
		ReleaseFrame(*InFrame);
	TargetPasses.clear();
	TargetBatchActive = false;
	VkPresentInfoKHR PresentInfo{};
	PresentInfo.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
	PresentInfo.waitSemaphoreCount = 1;
	PresentInfo.pWaitSemaphores = &RenderSemaphore;
	PresentInfo.swapchainCount = 1;
	PresentInfo.pSwapchains = &Swapchain;
	PresentInfo.pImageIndices = &ImageIndex;
	VkPresentIdKHR PresentIdInfo{VK_STRUCTURE_TYPE_PRESENT_ID_KHR, nullptr, 1, &PresentId};
	if (WaitForPresent)
	{
		++PresentId;
		PresentInfo.pNext = &PresentIdInfo;
	}
	VkResult PresentResult = vkQueuePresentKHR(Queue, &PresentInfo);
	if (PresentResult == VK_ERROR_OUT_OF_DATE_KHR)
		return Resize(static_cast<int>(Extent.width), static_cast<int>(Extent.height));
	if (PresentResult != VK_SUCCESS && PresentResult != VK_SUBOPTIMAL_KHR)
		return Check(PresentResult, "vkQueuePresentKHR");
	LimitPresentQueue();
	++FrameCount;
	return true;
}

void FVulkanContext::ResetPendingQueries()
{
	for (uint32_t Query : PendingQueryResets)
		vkCmdResetQueryPool(CommandBuffer, OcclusionPool, Query, 1);
	PendingQueryResets.clear();
}

bool FVulkanContext::BeginOcclusionQuery(uint32_t Query)
{
	if (Query >= OcclusionNeedsReset.size() || OcclusionPool == VK_NULL_HANDLE)
		return false;
	PendingQueryResets.push_back(Query);
	OcclusionNeedsReset[Query] = false;
	OcclusionQuerySerial[Query] = UINT64_MAX;
	return true;
}

bool FVulkanContext::IsSubmitComplete(uint64_t Serial)
{
	if (Serial <= CompletedSubmitSerial)
		return true;
	if (Serial > GraphicsSubmitCount || vkGetFenceStatus(Device, FrameFence) != VK_SUCCESS)
		return false;
	// One submission in flight: a signalled fence means every submit so far finished.
	CompletedSubmitSerial = GraphicsSubmitCount;
	return Serial <= CompletedSubmitSerial;
}

bool FVulkanContext::GetOcclusionQueryResults(uint32_t Query, uint64_t& Pixels)
{
	if (Query >= OcclusionNeedsReset.size() || OcclusionPool == VK_NULL_HANDLE || OcclusionNeedsReset[Query])
		return false;
	if (!IsSubmitComplete(OcclusionQuerySerial[Query]))
		return false;
	const VkResult Result = vkGetQueryPoolResults(Device, OcclusionPool, Query, 1, sizeof(Pixels), &Pixels, sizeof(Pixels), VK_QUERY_RESULT_64_BIT);
	if (Result == VK_NOT_READY)
		return false;
	if (!Check(Result, "vkGetQueryPoolResults occlusion"))
		return false;
	OcclusionNeedsReset[Query] = true;
	return true;
}

bool FVulkanContext::ReadTargetPixels(const FVulkanTexture* Target, std::vector<uint8_t>& Output)
{
	Output.clear();
	if (!Target || (!Target->RenderTarget && Target != SceneSnapshot) || (Target == SceneSnapshot && !Target->TransferSource))
	{
		Error = "Invalid target readback";
		return false;
	}
	if (!Check(vkWaitForFences(Device, 1, &FrameFence, VK_TRUE, UINT64_MAX), "vkWaitForFences target readback") ||
		!Check(vkResetFences(Device, 1, &FrameFence), "vkResetFences target readback"))
		return false;
	ReadbackBytes = VkDeviceSize(Target->Width) * Target->Height * 4;
	if (ReadbackBuffer != VK_NULL_HANDLE)
		vkDestroyBuffer(Device, ReadbackBuffer, nullptr);
	if (ReadbackMemory != VK_NULL_HANDLE)
		vkFreeMemory(Device, ReadbackMemory, nullptr);
	ReadbackBuffer = VK_NULL_HANDLE;
	ReadbackMemory = VK_NULL_HANDLE;
	if (!CreateBuffer(ReadbackBytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, ReadbackBuffer, ReadbackMemory, nullptr))
		return false;
	VkCommandBufferBeginInfo BeginInfo{};
	BeginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
	BeginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
	if (!Check(vkBeginCommandBuffer(CommandBuffer, &BeginInfo), "vkBeginCommandBuffer target readback"))
		return false;
	VkImageMemoryBarrier Barrier{};
	Barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
	Barrier.srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
	Barrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
	Barrier.oldLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
	Barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
	Barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	Barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	Barrier.image = Target->Image;
	Barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	Barrier.subresourceRange.levelCount = 1;
	Barrier.subresourceRange.layerCount = 1;
	vkCmdPipelineBarrier(CommandBuffer, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
		0, 0, nullptr, 0, nullptr, 1, &Barrier);
	VkBufferImageCopy Copy{};
	Copy.bufferRowLength = Target->Width;
	Copy.bufferImageHeight = Target->Height;
	Copy.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	Copy.imageSubresource.layerCount = 1;
	Copy.imageExtent = {uint32_t(Target->Width), uint32_t(Target->Height), 1};
	vkCmdCopyImageToBuffer(CommandBuffer, Target->Image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, ReadbackBuffer, 1, &Copy);
	Barrier.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
	Barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
	Barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
	Barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
	vkCmdPipelineBarrier(CommandBuffer, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
		0, 0, nullptr, 0, nullptr, 1, &Barrier);
	if (!Check(vkEndCommandBuffer(CommandBuffer), "vkEndCommandBuffer target readback"))
		return false;
	VkSubmitInfo SubmitInfo{};
	SubmitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
	SubmitInfo.commandBufferCount = 1;
	SubmitInfo.pCommandBuffers = &CommandBuffer;
	if (!Check(vkQueueSubmit(Queue, 1, &SubmitInfo, FrameFence), "vkQueueSubmit target readback") ||
		!Check(vkWaitForFences(Device, 1, &FrameFence, VK_TRUE, UINT64_MAX), "vkWaitForFences target pixels"))
		return false;
	void* Mapped = nullptr;
	if (!Check(vkMapMemory(Device, ReadbackMemory, 0, ReadbackBytes, 0, &Mapped), "vkMapMemory target pixels"))
		return false;
	Output.resize(ReadbackBytes);
	memcpy(Output.data(), Mapped, ReadbackBytes);
	vkUnmapMemory(Device, ReadbackMemory);
	return true;
}

bool FVulkanContext::ReadPixels(std::vector<uint8_t>& Output)
{
	Output.clear();
	if (!ReadbackReady || ReadbackBuffer == VK_NULL_HANDLE || ReadbackMemory == VK_NULL_HANDLE)
	{
		Error = "Readback must be requested before rendering a frame";
		return false;
	}
	if (!Check(vkWaitForFences(Device, 1, &FrameFence, VK_TRUE, UINT64_MAX), "vkWaitForFences readback"))
		return false;
	void* Mapped = nullptr;
	if (!Check(vkMapMemory(Device, ReadbackMemory, 0, ReadbackBytes, 0, &Mapped), "vkMapMemory readback"))
		return false;
	Output.resize(ReadbackBytes);
	memcpy(Output.data(), Mapped, ReadbackBytes);
	vkUnmapMemory(Device, ReadbackMemory);
	return true;
}

void FVulkanContext::DestroyDeferredTextures(bool Force)
{
	std::vector<FVulkanTexture*> Retired;
	for (const auto& Texture : DeferredTextures)
	{
		if (!Force && FrameUsesTexture(Texture.get()))
			continue;
		PendingTextures.erase(std::remove(PendingTextures.begin(), PendingTextures.end(), Texture.get()), PendingTextures.end());
		Retired.push_back(Texture.get());
	}
	for (auto It = MaterialDescriptors.begin(); It != MaterialDescriptors.end();)
	{
		bool Removed = false;
		for (const FVulkanTexture* Texture : Retired)
			for (const FVulkanTexture* Candidate : It->first.first)
				if (Candidate == Texture)
					Removed = true;
		if (Removed)
		{
			if (Device != VK_NULL_HANDLE && DescriptorPool != VK_NULL_HANDLE && It->second != VK_NULL_HANDLE)
				Check(vkFreeDescriptorSets(Device, DescriptorPool, 1, &It->second), "vkFreeDescriptorSets material");
			It = MaterialDescriptors.erase(It);
		}
		else
		{
			++It;
		}
	}
	for (auto It = DeferredTextures.begin(); It != DeferredTextures.end();)
	{
		if (std::find(Retired.begin(), Retired.end(), It->get()) == Retired.end())
		{
			++It;
			continue;
		}
		FVulkanTexture& Texture = **It;
		if (Device != VK_NULL_HANDLE && DescriptorPool != VK_NULL_HANDLE && Texture.Descriptor != VK_NULL_HANDLE)
			Check(vkFreeDescriptorSets(Device, DescriptorPool, 1, &Texture.Descriptor), "vkFreeDescriptorSets texture");
		Texture.Descriptor = VK_NULL_HANDLE;
		DestroyTextureResources(Texture);
		It = DeferredTextures.erase(It);
	}
}

void FVulkanContext::DestroyDeferredBuffers()
{
	for (const auto& Entry : DeferredBuffers)
	{
		vkDestroyBuffer(Device, Entry.first, nullptr);
		if (Entry.second != VK_NULL_HANDLE)
			vkFreeMemory(Device, Entry.second, nullptr);
	}
	DeferredBuffers.clear();
	for (VkDeviceMemory Memory : DeferredMemory)
		vkFreeMemory(Device, Memory, nullptr);
	DeferredMemory.clear();
}

void FVulkanContext::Shutdown()
{
	TargetPasses.clear();
	PendingFrames.clear();
	PreservedTextures.clear();
	Frame = nullptr;
	TargetBatchActive = false;
	ReadbackRequested = false;
	if (Device != VK_NULL_HANDLE)
	{
		vkDeviceWaitIdle(Device);
		DestroyDeferredBuffers();
		DestroyGraphicsResources();
		DestroySwapchain();
		if (CommandPool != VK_NULL_HANDLE)
			vkDestroyCommandPool(Device, CommandPool, nullptr);
		if (AcquireSemaphore != VK_NULL_HANDLE)
			vkDestroySemaphore(Device, AcquireSemaphore, nullptr);
		if (FrameFence != VK_NULL_HANDLE)
			vkDestroyFence(Device, FrameFence, nullptr);
		vkDestroyDevice(Device, nullptr);
	}
	CommandPool = VK_NULL_HANDLE;
	CommandBuffer = VK_NULL_HANDLE;
	AcquireSemaphore = VK_NULL_HANDLE;
	FrameFence = VK_NULL_HANDLE;
	Device = VK_NULL_HANDLE;
	PhysicalDevice = VK_NULL_HANDLE;
	Queue = VK_NULL_HANDLE;
	if (Surface != VK_NULL_HANDLE)
		SDL_Vulkan_DestroySurface(Instance, Surface, nullptr);
	Surface = VK_NULL_HANDLE;
	if (Instance != VK_NULL_HANDLE)
		vkDestroyInstance(Instance, nullptr);
	Instance = VK_NULL_HANDLE;
	Window = nullptr;
	Extent = {};
	FrameCount = 0;
	GraphicsSubmitCount = 0;
	CompletedSubmitSerial = 0;
	OcclusionQuerySerial.fill(0);
	Format = VK_FORMAT_UNDEFINED;
}
