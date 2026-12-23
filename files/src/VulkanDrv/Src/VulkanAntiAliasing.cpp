#include "VulkanAntiAliasing.h"

#include "FXAAFrag.h"
#include "PostVert.h"
#include "SSAAFrag.h"

bool FVulkanAntiAliasing::Check(VkResult Result, const char* Stage)
{
	if (Result == VK_SUCCESS)
		return true;
	Error = std::string(Stage) + " failed with VkResult " + std::to_string(Result);
	return false;
}

bool FVulkanAntiAliasing::CreateImage(FVulkanAntiAliasingImage& Image, VkFormat Format, VkImageUsageFlags Usage, VkFilter Filter)
{
	VkImageCreateInfo ImageInfo{};
	ImageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
	ImageInfo.imageType = VK_IMAGE_TYPE_2D;
	ImageInfo.format = Format;
	ImageInfo.extent = {SceneExtent.width, SceneExtent.height, 1};
	ImageInfo.mipLevels = 1;
	ImageInfo.arrayLayers = 1;
	ImageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
	ImageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
	ImageInfo.usage = Usage;
	ImageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
	if (!Check(vkCreateImage(Device, &ImageInfo, nullptr, &Image.Image), "vkCreateImage anti-aliasing"))
		return false;
	VkMemoryRequirements Requirements{};
	vkGetImageMemoryRequirements(Device, Image.Image, &Requirements);
	VkPhysicalDeviceMemoryProperties Properties{};
	vkGetPhysicalDeviceMemoryProperties(PhysicalDevice, &Properties);
	uint32_t MemoryType = UINT32_MAX;
	for (uint32_t Index = 0; Index < Properties.memoryTypeCount; ++Index)
		if ((Requirements.memoryTypeBits & (1u << Index)) && (Properties.memoryTypes[Index].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT))
		{
			MemoryType = Index;
			break;
		}
	if (MemoryType == UINT32_MAX)
	{
		Error = "No device-local anti-aliasing memory";
		return false;
	}
	VkMemoryAllocateInfo AllocateInfo{};
	AllocateInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
	AllocateInfo.allocationSize = Requirements.size;
	AllocateInfo.memoryTypeIndex = MemoryType;
	if (!Check(vkAllocateMemory(Device, &AllocateInfo, nullptr, &Image.Memory), "vkAllocateMemory anti-aliasing") ||
		!Check(vkBindImageMemory(Device, Image.Image, Image.Memory, 0), "vkBindImageMemory anti-aliasing"))
		return false;
	VkImageViewCreateInfo ViewInfo{};
	ViewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
	ViewInfo.image = Image.Image;
	ViewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
	ViewInfo.format = Format;
	ViewInfo.subresourceRange.aspectMask = (Usage & VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT) ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
	ViewInfo.subresourceRange.levelCount = 1;
	ViewInfo.subresourceRange.layerCount = 1;
	if (!Check(vkCreateImageView(Device, &ViewInfo, nullptr, &Image.View), "vkCreateImageView anti-aliasing"))
		return false;
	VkSamplerCreateInfo SamplerInfo{};
	SamplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
	SamplerInfo.magFilter = Filter;
	SamplerInfo.minFilter = Filter;
	SamplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
	SamplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	SamplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	SamplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	return Check(vkCreateSampler(Device, &SamplerInfo, nullptr, &Image.Sampler), "vkCreateSampler anti-aliasing");
}

void FVulkanAntiAliasing::DestroyImage(FVulkanAntiAliasingImage& Image)
{
	if (Image.Sampler != VK_NULL_HANDLE)
		vkDestroySampler(Device, Image.Sampler, nullptr);
	if (Image.View != VK_NULL_HANDLE)
		vkDestroyImageView(Device, Image.View, nullptr);
	if (Image.Image != VK_NULL_HANDLE)
		vkDestroyImage(Device, Image.Image, nullptr);
	if (Image.Memory != VK_NULL_HANDLE)
		vkFreeMemory(Device, Image.Memory, nullptr);
	Image = FVulkanAntiAliasingImage();
}

bool FVulkanAntiAliasing::CreateDescriptorLayouts()
{
	VkDescriptorSetLayoutBinding Binding{};
	Binding.binding = 0;
	Binding.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
	Binding.descriptorCount = 1;
	Binding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
	VkDescriptorSetLayoutCreateInfo LayoutInfo{};
	LayoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
	LayoutInfo.bindingCount = 1;
	LayoutInfo.pBindings = &Binding;
	if (Mode == 1 && !Check(vkCreateDescriptorSetLayout(Device, &LayoutInfo, nullptr, &ColorDescriptorLayout), "vkCreateDescriptorSetLayout FXAA"))
		return false;
	VkDescriptorSetLayoutBinding Bindings[2] = {Binding, Binding};
	Bindings[1].binding = 1;
	LayoutInfo.bindingCount = 2;
	LayoutInfo.pBindings = Bindings;
	if (Mode == 2 && !Check(vkCreateDescriptorSetLayout(Device, &LayoutInfo, nullptr, &ColorDepthDescriptorLayout), "vkCreateDescriptorSetLayout SSAA"))
		return false;
	VkPushConstantRange Range{};
	Range.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
	Range.size = 16;
	VkPipelineLayoutCreateInfo PipelineInfo{};
	PipelineInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
	PipelineInfo.setLayoutCount = 1;
	PipelineInfo.pushConstantRangeCount = 1;
	PipelineInfo.pPushConstantRanges = &Range;
	if (Mode == 1)
	{
		PipelineInfo.pSetLayouts = &ColorDescriptorLayout;
		return Check(vkCreatePipelineLayout(Device, &PipelineInfo, nullptr, &ColorPipelineLayout), "vkCreatePipelineLayout FXAA");
	}
	PipelineInfo.pSetLayouts = &ColorDepthDescriptorLayout;
	return Check(vkCreatePipelineLayout(Device, &PipelineInfo, nullptr, &ColorDepthPipelineLayout), "vkCreatePipelineLayout SSAA");
}

bool FVulkanAntiAliasing::CreateFramebuffers()
{
	SceneFramebuffers.resize(DepthViews.size());
	for (size_t Index = 0; Index < DepthViews.size(); ++Index)
	{
		VkImageView Attachments[] = {SceneColor.View, Mode == 2 ? SceneDepth.View : DepthViews[Index]};
		VkFramebufferCreateInfo CreateInfo{};
		CreateInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
		CreateInfo.renderPass = SceneRenderPass;
		CreateInfo.attachmentCount = 2;
		CreateInfo.pAttachments = Attachments;
		CreateInfo.width = SceneExtent.width;
		CreateInfo.height = SceneExtent.height;
		CreateInfo.layers = 1;
		if (!Check(vkCreateFramebuffer(Device, &CreateInfo, nullptr, &SceneFramebuffers[Index]), "vkCreateFramebuffer anti-aliasing"))
			return false;
	}
	return true;
}

bool FVulkanAntiAliasing::CreateDescriptors()
{
	VkDescriptorSetAllocateInfo AllocateInfo{};
	AllocateInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
	AllocateInfo.descriptorPool = DescriptorPool;
	AllocateInfo.descriptorSetCount = 1;
	VkDescriptorSetLayout Layout = Mode == 1 ? ColorDescriptorLayout : ColorDepthDescriptorLayout;
	AllocateInfo.pSetLayouts = &Layout;
	VkDescriptorSet* Set = Mode == 1 ? &ColorSet : &ColorDepthSet;
	if (!Check(vkAllocateDescriptorSets(Device, &AllocateInfo, Set), "vkAllocateDescriptorSets anti-aliasing"))
		return false;
	VkDescriptorImageInfo ColorInfo{};
	ColorInfo.sampler = SceneColor.Sampler;
	ColorInfo.imageView = SceneColor.View;
	ColorInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
	VkWriteDescriptorSet ColorWrite{};
	ColorWrite.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
	ColorWrite.dstSet = *Set;
	ColorWrite.dstBinding = 0;
	ColorWrite.descriptorCount = 1;
	ColorWrite.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
	ColorWrite.pImageInfo = &ColorInfo;
	vkUpdateDescriptorSets(Device, 1, &ColorWrite, 0, nullptr);
	if (Mode != 2)
		return true;
	VkDescriptorImageInfo DepthInfo{};
	DepthInfo.sampler = SceneDepth.Sampler;
	DepthInfo.imageView = SceneDepth.View;
	DepthInfo.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
	VkWriteDescriptorSet DepthWrite{};
	DepthWrite.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
	DepthWrite.dstSet = *Set;
	DepthWrite.dstBinding = 1;
	DepthWrite.descriptorCount = 1;
	DepthWrite.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
	DepthWrite.pImageInfo = &DepthInfo;
	vkUpdateDescriptorSets(Device, 1, &DepthWrite, 0, nullptr);
	return true;
}

bool FVulkanAntiAliasing::CreatePipeline()
{
	VkShaderModuleCreateInfo ShaderInfo{};
	ShaderInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
	ShaderInfo.codeSize = PostVertSpv_len;
	ShaderInfo.pCode = (const uint32_t*)PostVertSpv;
	VkShaderModule VertexShader = VK_NULL_HANDLE;
	if (!Check(vkCreateShaderModule(Device, &ShaderInfo, nullptr, &VertexShader), "vkCreateShaderModule post vertex"))
		return false;
	ShaderInfo.codeSize = Mode == 1 ? FXAAFragSpv_len : SSAAFragSpv_len;
	ShaderInfo.pCode = (const uint32_t*)(Mode == 1 ? FXAAFragSpv : SSAAFragSpv);
	VkShaderModule FragmentShader = VK_NULL_HANDLE;
	if (!Check(vkCreateShaderModule(Device, &ShaderInfo, nullptr, &FragmentShader), "vkCreateShaderModule post fragment"))
	{
		vkDestroyShaderModule(Device, VertexShader, nullptr);
		return false;
	}
	VkPipelineShaderStageCreateInfo Stages[2]{};
	Stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
	Stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
	Stages[0].module = VertexShader;
	Stages[0].pName = "main";
	Stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
	Stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
	Stages[1].module = FragmentShader;
	Stages[1].pName = "main";
	VkPipelineVertexInputStateCreateInfo VertexInput{};
	VertexInput.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
	VkPipelineInputAssemblyStateCreateInfo Assembly{};
	Assembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
	Assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
	VkPipelineViewportStateCreateInfo Viewport{};
	Viewport.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
	Viewport.viewportCount = 1;
	Viewport.scissorCount = 1;
	VkPipelineRasterizationStateCreateInfo Raster{};
	Raster.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
	Raster.polygonMode = VK_POLYGON_MODE_FILL;
	Raster.cullMode = VK_CULL_MODE_NONE;
	Raster.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
	Raster.lineWidth = 1.f;
	VkPipelineMultisampleStateCreateInfo Multisample{};
	Multisample.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
	Multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
	VkPipelineColorBlendAttachmentState Blend{};
	Blend.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
	VkPipelineColorBlendStateCreateInfo BlendState{};
	BlendState.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
	BlendState.attachmentCount = 1;
	BlendState.pAttachments = &Blend;
	VkPipelineDepthStencilStateCreateInfo DepthState{};
	DepthState.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
	DepthState.depthTestEnable = Mode == 2;
	DepthState.depthWriteEnable = Mode == 2;
	DepthState.depthCompareOp = Mode == 2 ? VK_COMPARE_OP_ALWAYS : VK_COMPARE_OP_LESS_OR_EQUAL;
	VkDynamicState DynamicStates[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
	VkPipelineDynamicStateCreateInfo Dynamic{};
	Dynamic.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
	Dynamic.dynamicStateCount = 2;
	Dynamic.pDynamicStates = DynamicStates;
	VkGraphicsPipelineCreateInfo Info{};
	Info.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
	Info.stageCount = 2;
	Info.pStages = Stages;
	Info.pVertexInputState = &VertexInput;
	Info.pInputAssemblyState = &Assembly;
	Info.pViewportState = &Viewport;
	Info.pRasterizationState = &Raster;
	Info.pMultisampleState = &Multisample;
	Info.pDepthStencilState = &DepthState;
	Info.pColorBlendState = &BlendState;
	Info.pDynamicState = &Dynamic;
	Info.layout = Mode == 1 ? ColorPipelineLayout : ColorDepthPipelineLayout;
	Info.renderPass = OverlayRenderPass;
	const bool Result = Check(vkCreateGraphicsPipelines(Device, VK_NULL_HANDLE, 1, &Info, nullptr, &ResolvePipeline), "vkCreateGraphicsPipelines anti-aliasing");
	vkDestroyShaderModule(Device, VertexShader, nullptr);
	vkDestroyShaderModule(Device, FragmentShader, nullptr);
	return Result;
}

bool FVulkanAntiAliasing::Initialize(VkDevice InDevice, VkPhysicalDevice InPhysicalDevice, VkDescriptorPool InDescriptorPool,
	VkFormat InColorFormat, VkFormat InDepthFormat, VkExtent2D InExtent,
	const std::vector<VkImageView>& InDepthViews, const std::vector<VkFramebuffer>& InFramebuffers, int InMode)
{
	Shutdown();
	Error.clear();
	Device = InDevice;
	PhysicalDevice = InPhysicalDevice;
	DescriptorPool = InDescriptorPool;
	ColorFormat = InColorFormat;
	DepthFormat = InDepthFormat;
	Extent = InExtent;
	DepthViews = InDepthViews;
	Framebuffers = InFramebuffers;
	Mode = InMode;
	if (Mode == 0)
		return true;
	if (!Extent.width || !Extent.height || DepthViews.size() != Framebuffers.size())
	{
		Error = "Invalid anti-aliasing viewport resources";
		return false;
	}
	SceneExtent = {Extent.width * (Mode == 2 ? 2u : 1u), Extent.height * (Mode == 2 ? 2u : 1u)};
	VkAttachmentDescription ColorAttachment{};
	ColorAttachment.format = ColorFormat;
	ColorAttachment.samples = VK_SAMPLE_COUNT_1_BIT;
	ColorAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
	ColorAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
	ColorAttachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
	ColorAttachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
	ColorAttachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
	ColorAttachment.finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
	VkAttachmentDescription DepthAttachment{};
	DepthAttachment.format = DepthFormat;
	DepthAttachment.samples = VK_SAMPLE_COUNT_1_BIT;
	DepthAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
	DepthAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
	DepthAttachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
	DepthAttachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_STORE;
	DepthAttachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
	DepthAttachment.finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
	VkAttachmentDescription Attachments[] = {ColorAttachment, DepthAttachment};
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
	VkRenderPassCreateInfo PassInfo{};
	PassInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
	PassInfo.attachmentCount = 2;
	PassInfo.pAttachments = Attachments;
	PassInfo.subpassCount = 1;
	PassInfo.pSubpasses = &Subpass;
	PassInfo.dependencyCount = 1;
	PassInfo.pDependencies = &Dependency;
	if (!Check(vkCreateRenderPass(Device, &PassInfo, nullptr, &SceneRenderPass), "vkCreateRenderPass scene"))
	{
		Shutdown();
		return false;
	}
	ColorAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
	ColorAttachment.initialLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
	ColorAttachment.finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
	DepthAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
	DepthAttachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
	DepthAttachment.initialLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
	Attachments[0] = ColorAttachment;
	Attachments[1] = DepthAttachment;
	PassInfo.pAttachments = Attachments;
	if (!Check(vkCreateRenderPass(Device, &PassInfo, nullptr, &ContinueSceneRenderPass), "vkCreateRenderPass scene continuation"))
	{
		Shutdown();
		return false;
	}
	ColorAttachment.initialLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
	ColorAttachment.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
	DepthAttachment.loadOp = Mode == 2 ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
	DepthAttachment.stencilLoadOp = Mode == 2 ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
	DepthAttachment.initialLayout = Mode == 2 ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
	Attachments[0] = ColorAttachment;
	Attachments[1] = DepthAttachment;
	PassInfo.pAttachments = Attachments;
	if (!Check(vkCreateRenderPass(Device, &PassInfo, nullptr, &OverlayRenderPass), "vkCreateRenderPass overlay"))
	{
		Shutdown();
		return false;
	}
	ColorAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
	DepthAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
	DepthAttachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
	DepthAttachment.initialLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
	Attachments[0] = ColorAttachment;
	Attachments[1] = DepthAttachment;
	if (!Check(vkCreateRenderPass(Device, &PassInfo, nullptr, &ContinueOverlayRenderPass), "vkCreateRenderPass overlay continuation") ||
		!CreateImage(SceneColor, ColorFormat, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, VK_FILTER_LINEAR) ||
		(Mode == 2 && !CreateImage(SceneDepth, DepthFormat, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_FILTER_NEAREST)) ||
		!CreateFramebuffers() || !CreateDescriptorLayouts() || !CreateDescriptors() || !CreatePipeline())
	{
		Shutdown();
		return false;
	}
	return true;
}

void FVulkanAntiAliasing::Shutdown()
{
	if (ResolvePipeline != VK_NULL_HANDLE)
		vkDestroyPipeline(Device, ResolvePipeline, nullptr);
	ResolvePipeline = VK_NULL_HANDLE;
	for (VkFramebuffer Framebuffer : SceneFramebuffers)
		vkDestroyFramebuffer(Device, Framebuffer, nullptr);
	SceneFramebuffers.clear();
	if (SceneRenderPass != VK_NULL_HANDLE)
		vkDestroyRenderPass(Device, SceneRenderPass, nullptr);
	SceneRenderPass = VK_NULL_HANDLE;
	if (ContinueSceneRenderPass != VK_NULL_HANDLE)
		vkDestroyRenderPass(Device, ContinueSceneRenderPass, nullptr);
	ContinueSceneRenderPass = VK_NULL_HANDLE;
	if (OverlayRenderPass != VK_NULL_HANDLE)
		vkDestroyRenderPass(Device, OverlayRenderPass, nullptr);
	OverlayRenderPass = VK_NULL_HANDLE;
	if (ContinueOverlayRenderPass != VK_NULL_HANDLE)
		vkDestroyRenderPass(Device, ContinueOverlayRenderPass, nullptr);
	ContinueOverlayRenderPass = VK_NULL_HANDLE;
	if (DescriptorPool != VK_NULL_HANDLE)
	{
		if (ColorSet != VK_NULL_HANDLE)
			vkFreeDescriptorSets(Device, DescriptorPool, 1, &ColorSet);
		if (ColorDepthSet != VK_NULL_HANDLE)
			vkFreeDescriptorSets(Device, DescriptorPool, 1, &ColorDepthSet);
	}
	ColorSet = VK_NULL_HANDLE;
	ColorDepthSet = VK_NULL_HANDLE;
	if (ColorPipelineLayout != VK_NULL_HANDLE)
		vkDestroyPipelineLayout(Device, ColorPipelineLayout, nullptr);
	ColorPipelineLayout = VK_NULL_HANDLE;
	if (ColorDepthPipelineLayout != VK_NULL_HANDLE)
		vkDestroyPipelineLayout(Device, ColorDepthPipelineLayout, nullptr);
	ColorDepthPipelineLayout = VK_NULL_HANDLE;
	if (ColorDescriptorLayout != VK_NULL_HANDLE)
		vkDestroyDescriptorSetLayout(Device, ColorDescriptorLayout, nullptr);
	ColorDescriptorLayout = VK_NULL_HANDLE;
	if (ColorDepthDescriptorLayout != VK_NULL_HANDLE)
		vkDestroyDescriptorSetLayout(Device, ColorDepthDescriptorLayout, nullptr);
	ColorDepthDescriptorLayout = VK_NULL_HANDLE;
	DestroyImage(SceneColor);
	DestroyImage(SceneDepth);
	DepthViews.clear();
	Framebuffers.clear();
	SceneExtent = {};
	Device = VK_NULL_HANDLE;
	PhysicalDevice = VK_NULL_HANDLE;
	DescriptorPool = VK_NULL_HANDLE;
}

void FVulkanAntiAliasing::BeginScene(VkCommandBuffer CommandBuffer, uint32_t ImageIndex, const float ClearColor[4])
{
	if (Mode == 0 || ImageIndex >= SceneFramebuffers.size())
		return;
	VkClearValue ClearValues[2]{};
	for (int Index = 0; Index < 4; ++Index)
		ClearValues[0].color.float32[Index] = ClearColor[Index];
	ClearValues[1].depthStencil.depth = 1.f;
	ClearValues[1].depthStencil.stencil = 0;
	VkRenderPassBeginInfo Info{};
	Info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
	Info.renderPass = SceneRenderPass;
	Info.framebuffer = SceneFramebuffers[ImageIndex];
	Info.renderArea.extent = SceneExtent;
	Info.clearValueCount = 2;
	Info.pClearValues = ClearValues;
	vkCmdBeginRenderPass(CommandBuffer, &Info, VK_SUBPASS_CONTENTS_INLINE);
}

void FVulkanAntiAliasing::ResumeScene(VkCommandBuffer CommandBuffer, uint32_t ImageIndex)
{
	if (Mode == 0 || ImageIndex >= SceneFramebuffers.size())
		return;
	VkRenderPassBeginInfo Info{};
	Info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
	Info.renderPass = ContinueSceneRenderPass;
	Info.framebuffer = SceneFramebuffers[ImageIndex];
	Info.renderArea.extent = SceneExtent;
	vkCmdBeginRenderPass(CommandBuffer, &Info, VK_SUBPASS_CONTENTS_INLINE);
}

void FVulkanAntiAliasing::ResumeOverlay(VkCommandBuffer CommandBuffer, uint32_t ImageIndex)
{
	if (Mode == 0 || ImageIndex >= Framebuffers.size())
		return;
	VkRenderPassBeginInfo Info{};
	Info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
	Info.renderPass = ContinueOverlayRenderPass;
	Info.framebuffer = Framebuffers[ImageIndex];
	Info.renderArea.extent = Extent;
	vkCmdBeginRenderPass(CommandBuffer, &Info, VK_SUBPASS_CONTENTS_INLINE);
}

void FVulkanAntiAliasing::Resolve(VkCommandBuffer CommandBuffer, uint32_t ImageIndex)
{
	if (Mode == 0 || ImageIndex >= Framebuffers.size())
		return;
	vkCmdEndRenderPass(CommandBuffer);
	VkImageMemoryBarrier ColorBarrier{};
	ColorBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
	ColorBarrier.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
	ColorBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
	ColorBarrier.oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
	ColorBarrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
	ColorBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	ColorBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	ColorBarrier.image = SceneColor.Image;
	ColorBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	ColorBarrier.subresourceRange.levelCount = 1;
	ColorBarrier.subresourceRange.layerCount = 1;
	VkImageMemoryBarrier DepthBarrier{};
	DepthBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
	DepthBarrier.srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
	DepthBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
	DepthBarrier.oldLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
	DepthBarrier.newLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
	DepthBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	DepthBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	DepthBarrier.image = SceneDepth.Image;
	DepthBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT | (VulkanDepthHasStencil(DepthFormat) ? VK_IMAGE_ASPECT_STENCIL_BIT : 0);
	DepthBarrier.subresourceRange.levelCount = 1;
	DepthBarrier.subresourceRange.layerCount = 1;
	VkImageMemoryBarrier Barriers[] = {ColorBarrier, DepthBarrier};
	vkCmdPipelineBarrier(CommandBuffer, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
		VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr, Mode == 2 ? 2 : 1, Barriers);
	SceneColor.Layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
	SceneDepth.Layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
	VkRenderPassBeginInfo Info{};
	Info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
	Info.renderPass = OverlayRenderPass;
	Info.framebuffer = Framebuffers[ImageIndex];
	Info.renderArea.extent = Extent;
	VkClearValue OverlayClearValues[2]{};
	OverlayClearValues[1].depthStencil.depth = 1.f;
	if (Mode == 2)
	{
		Info.clearValueCount = 2;
		Info.pClearValues = OverlayClearValues;
	}
	vkCmdBeginRenderPass(CommandBuffer, &Info, VK_SUBPASS_CONTENTS_INLINE);
	vkCmdBindPipeline(CommandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, ResolvePipeline);
	VkViewport Viewport{0.f, 0.f, float(Extent.width), float(Extent.height), 0.f, 1.f};
	vkCmdSetViewport(CommandBuffer, 0, 1, &Viewport);
	VkRect2D Scissor{};
	Scissor.extent = Extent;
	vkCmdSetScissor(CommandBuffer, 0, 1, &Scissor);
	VkDescriptorSet Set = Mode == 1 ? ColorSet : ColorDepthSet;
	vkCmdBindDescriptorSets(CommandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, Mode == 1 ? ColorPipelineLayout : ColorDepthPipelineLayout,
		0, 1, &Set, 0, nullptr);
	float Constants[4] = {1.f / Extent.width, 1.f / Extent.height, 1.f / SceneExtent.width, 1.f / SceneExtent.height};
	vkCmdPushConstants(CommandBuffer, Mode == 1 ? ColorPipelineLayout : ColorDepthPipelineLayout,
		VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(Constants), Constants);
	vkCmdDraw(CommandBuffer, 3, 1, 0, 0);
}
