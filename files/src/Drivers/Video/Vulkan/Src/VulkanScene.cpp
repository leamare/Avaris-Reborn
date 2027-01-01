#include "VulkanScene.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "FXAAFrag.h"
#include "MSAAFrag.h"
#include "MotionCameraFrag.h"
#include "OcclusionBlurFrag.h"
#include "OcclusionFrag.h"
#include "PostVert.h"
#include "SSAAFrag.h"
#include "UpscaleFrag.h"
#include "UpscaleMSAAFrag.h"
#include "VulkanContext.h"
#include "VulkanFSR.h"
#include "VulkanMotion.h"

static constexpr VkFormat OcclusionDistanceFormat = VK_FORMAT_R16G16_SFLOAT;
static constexpr VkFormat OcclusionFormat = VK_FORMAT_R8_UNORM;
// In units of the world, where a character is about 90 high.
static constexpr float OcclusionRadius = 64.f;
static constexpr float OcclusionStrength = 6.f;
static constexpr VkFormat MotionFormat = VK_FORMAT_R16G16_SFLOAT;
static constexpr VkFormat ReactiveFormat = VK_FORMAT_R8_UNORM;

FVulkanScene::FVulkanScene() = default;

FVulkanScene::~FVulkanScene() = default;

bool FVulkanScene::Check(VkResult Result, const char* Stage)
{
	if (Result == VK_SUCCESS)
		return true;
	Error = std::string(Stage) + " failed with VkResult " + std::to_string(Result);
	return false;
}

bool FVulkanScene::CreateImage(FVulkanSceneImage& Image, VkFormat Format, VkExtent2D Size, VkImageUsageFlags Usage, VkFilter Filter,
	VkSampleCountFlagBits Samples)
{
	VkImageCreateInfo ImageInfo{};
	ImageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
	ImageInfo.imageType = VK_IMAGE_TYPE_2D;
	ImageInfo.format = Format;
	ImageInfo.extent = {Size.width, Size.height, 1};
	ImageInfo.mipLevels = 1;
	ImageInfo.arrayLayers = 1;
	ImageInfo.samples = Samples;
	ImageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
	ImageInfo.usage = Usage;
	ImageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
	if (!Check(vkCreateImage(Device, &ImageInfo, nullptr, &Image.Image), "vkCreateImage scene"))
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
		Error = "No device-local scene memory";
		return false;
	}
	VkMemoryAllocateInfo AllocateInfo{};
	AllocateInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
	AllocateInfo.allocationSize = Requirements.size;
	AllocateInfo.memoryTypeIndex = MemoryType;
	if (!Check(vkAllocateMemory(Device, &AllocateInfo, nullptr, &Image.Memory), "vkAllocateMemory scene") ||
		!Check(vkBindImageMemory(Device, Image.Image, Image.Memory, 0), "vkBindImageMemory scene"))
		return false;
	VkImageViewCreateInfo ViewInfo{};
	ViewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
	ViewInfo.image = Image.Image;
	ViewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
	ViewInfo.format = Format;
	ViewInfo.subresourceRange.aspectMask = (Usage & VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT) ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
	ViewInfo.subresourceRange.levelCount = 1;
	ViewInfo.subresourceRange.layerCount = 1;
	if (!Check(vkCreateImageView(Device, &ViewInfo, nullptr, &Image.View), "vkCreateImageView scene"))
		return false;
	VkSamplerCreateInfo SamplerInfo{};
	SamplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
	SamplerInfo.magFilter = Filter;
	SamplerInfo.minFilter = Filter;
	SamplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
	SamplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	SamplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	SamplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	return Check(vkCreateSampler(Device, &SamplerInfo, nullptr, &Image.Sampler), "vkCreateSampler scene");
}

static VkAttachmentDescription Attachment(VkFormat Format, VkAttachmentLoadOp Load, VkImageLayout Initial, VkImageLayout Final,
	VkSampleCountFlagBits Samples = VK_SAMPLE_COUNT_1_BIT)
{
	VkAttachmentDescription Description{};
	Description.format = Format;
	Description.samples = Samples;
	Description.loadOp = Load;
	Description.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
	Description.stencilLoadOp = Load;
	Description.stencilStoreOp = VK_ATTACHMENT_STORE_OP_STORE;
	Description.initialLayout = Initial;
	Description.finalLayout = Final;
	return Description;
}

// Waits for what was drawn before it and lets fragment shaders after it read the result. Into the window with the
// dependency of FVulkanContext::CreateRenderPass, which the framebuffers of the window were made for.
bool FVulkanScene::CreateRenderPass(VkRenderPass& Pass, const VkAttachmentDescription* Color, const VkAttachmentDescription* DepthStencil, bool IntoWindow)
{
	VkAttachmentDescription Attachments[2]{};
	VkAttachmentReference ColorReference{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
	VkAttachmentReference DepthReference{Color ? 1u : 0u, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
	uint32_t Count = 0;
	VkSubpassDescription Subpass{};
	Subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
	if (Color)
	{
		Attachments[Count++] = *Color;
		Subpass.colorAttachmentCount = 1;
		Subpass.pColorAttachments = &ColorReference;
	}
	if (DepthStencil)
	{
		// The passes after the depth pass only test against it.
		if (DepthStencil->initialLayout == VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL)
			DepthReference.layout = DepthStencil->initialLayout;
		Attachments[Count++] = *DepthStencil;
		Subpass.pDepthStencilAttachment = &DepthReference;
	}
	const VkPipelineStageFlags Stages = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
		VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
	const VkAccessFlags Writes = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
	VkSubpassDependency Dependencies[2]{};
	Dependencies[0].srcSubpass = VK_SUBPASS_EXTERNAL;
	Dependencies[0].srcStageMask = IntoWindow ? Stages : Stages | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
	Dependencies[0].dstStageMask = Stages;
	Dependencies[0].srcAccessMask = Writes;
	Dependencies[0].dstAccessMask = Writes | VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
	Dependencies[1].dstSubpass = VK_SUBPASS_EXTERNAL;
	Dependencies[1].srcStageMask = Stages;
	Dependencies[1].dstStageMask = Stages | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
	Dependencies[1].srcAccessMask = Writes;
	Dependencies[1].dstAccessMask = Dependencies[0].dstAccessMask | VK_ACCESS_SHADER_READ_BIT;
	VkRenderPassCreateInfo Info{};
	Info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
	Info.attachmentCount = Count;
	Info.pAttachments = Attachments;
	Info.subpassCount = 1;
	Info.pSubpasses = &Subpass;
	Info.dependencyCount = IntoWindow ? 1 : 2;
	Info.pDependencies = Dependencies;
	return Check(vkCreateRenderPass(Device, &Info, nullptr, &Pass), "vkCreateRenderPass scene");
}

bool FVulkanScene::CreateFramebuffer(VkFramebuffer& Framebuffer, VkRenderPass Pass, std::initializer_list<VkImageView> Views, VkExtent2D Size)
{
	VkFramebufferCreateInfo Info{};
	Info.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
	Info.renderPass = Pass;
	Info.attachmentCount = uint32_t(Views.size());
	Info.pAttachments = Views.begin();
	Info.width = Size.width;
	Info.height = Size.height;
	Info.layers = 1;
	return Check(vkCreateFramebuffer(Device, &Info, nullptr, &Framebuffer), "vkCreateFramebuffer scene");
}

bool FVulkanScene::AddPass(std::vector<FPass>& Passes, const unsigned char* Shader, unsigned ShaderSize, std::initializer_list<FInput> Inputs,
	const FVulkanSceneImage* Target, VkFormat TargetFormat, VkExtent2D TargetExtent, VkExtent2D SourceExtent, uint32_t ConstantsSize, int Stage)
{
	Passes.emplace_back();
	FPass& Pass = Passes.back();
	Pass.Extent = TargetExtent;
	Pass.Constants[0] = 1.f / TargetExtent.width;
	Pass.Constants[1] = 1.f / TargetExtent.height;
	Pass.Constants[2] = 1.f / SourceExtent.width;
	Pass.Constants[3] = 1.f / SourceExtent.height;
	if (Target)
	{
		const VkAttachmentDescription Color = Attachment(TargetFormat, VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
		if (!CreateRenderPass(Pass.RenderPass, &Color, nullptr) || !CreateFramebuffer(Pass.Framebuffer, Pass.RenderPass, {Target->View}, TargetExtent))
			return false;
	}
	std::vector<VkDescriptorSetLayoutBinding> Bindings(Inputs.size());
	for (size_t Index = 0; Index < Bindings.size(); ++Index)
	{
		Bindings[Index].binding = uint32_t(Index);
		Bindings[Index].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
		Bindings[Index].descriptorCount = 1;
		Bindings[Index].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
	}
	VkDescriptorSetLayoutCreateInfo LayoutInfo{};
	LayoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
	LayoutInfo.bindingCount = uint32_t(Bindings.size());
	LayoutInfo.pBindings = Bindings.data();
	if (!Check(vkCreateDescriptorSetLayout(Device, &LayoutInfo, nullptr, &Pass.DescriptorLayout), "vkCreateDescriptorSetLayout scene"))
		return false;
	VkDescriptorSetAllocateInfo AllocateInfo{};
	AllocateInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
	AllocateInfo.descriptorPool = DescriptorPool;
	AllocateInfo.descriptorSetCount = 1;
	AllocateInfo.pSetLayouts = &Pass.DescriptorLayout;
	if (!Check(vkAllocateDescriptorSets(Device, &AllocateInfo, &Pass.Descriptor), "vkAllocateDescriptorSets scene"))
		return false;
	uint32_t Binding = 0;
	for (const FInput& Input : Inputs)
	{
		VkDescriptorImageInfo ImageInfo{Input.Image->Sampler, Input.Image->View, Input.Layout};
		VkWriteDescriptorSet Write{};
		Write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
		Write.dstSet = Pass.Descriptor;
		Write.dstBinding = Binding++;
		Write.descriptorCount = 1;
		Write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
		Write.pImageInfo = &ImageInfo;
		vkUpdateDescriptorSets(Device, 1, &Write, 0, nullptr);
	}
	VkPushConstantRange Range{};
	Range.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
	Range.size = ConstantsSize;
	VkPipelineLayoutCreateInfo PipelineInfo{};
	PipelineInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
	PipelineInfo.setLayoutCount = 1;
	PipelineInfo.pSetLayouts = &Pass.DescriptorLayout;
	PipelineInfo.pushConstantRangeCount = ConstantsSize ? 1 : 0;
	PipelineInfo.pPushConstantRanges = &Range;
	if (!Check(vkCreatePipelineLayout(Device, &PipelineInfo, nullptr, &Pass.PipelineLayout), "vkCreatePipelineLayout scene"))
		return false;

	VkShaderModuleCreateInfo ShaderInfo{};
	ShaderInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
	ShaderInfo.codeSize = PostVertSpv_len;
	ShaderInfo.pCode = (const uint32_t*)PostVertSpv;
	VkShaderModule VertexShader = VK_NULL_HANDLE;
	if (!Check(vkCreateShaderModule(Device, &ShaderInfo, nullptr, &VertexShader), "vkCreateShaderModule post vertex"))
		return false;
	ShaderInfo.codeSize = ShaderSize;
	ShaderInfo.pCode = (const uint32_t*)Shader;
	VkShaderModule FragmentShader = VK_NULL_HANDLE;
	if (!Check(vkCreateShaderModule(Device, &ShaderInfo, nullptr, &FragmentShader), "vkCreateShaderModule post fragment"))
	{
		vkDestroyShaderModule(Device, VertexShader, nullptr);
		return false;
	}
	const VkSpecializationMapEntry StageConstant{0, 0, sizeof(int)};
	const VkSpecializationInfo Constants{1, &StageConstant, sizeof(int), &Stage};
	VkPipelineShaderStageCreateInfo Stages[2]{};
	Stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
	Stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
	Stages[0].module = VertexShader;
	Stages[0].pName = "main";
	Stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
	Stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
	Stages[1].module = FragmentShader;
	Stages[1].pName = "main";
	Stages[1].pSpecializationInfo = &Constants;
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
	// The overlay tests against the depth of the scene, so the shaders of the last pass copy it.
	VkPipelineDepthStencilStateCreateInfo DepthState{};
	DepthState.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
	DepthState.depthTestEnable = !Target;
	DepthState.depthWriteEnable = !Target;
	DepthState.depthCompareOp = VK_COMPARE_OP_ALWAYS;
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
	Info.layout = Pass.PipelineLayout;
	Info.renderPass = Target ? Pass.RenderPass : OverlayRenderPass;
	const bool Result = Check(vkCreateGraphicsPipelines(Device, VK_NULL_HANDLE, 1, &Info, nullptr, &Pass.Pipeline), "vkCreateGraphicsPipelines scene");
	vkDestroyShaderModule(Device, VertexShader, nullptr);
	vkDestroyShaderModule(Device, FragmentShader, nullptr);
	return Result;
}

bool FVulkanScene::CreateScene()
{
	const VkImageLayout ColorLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
	const VkImageLayout DepthLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
	const VkImageLayout Window = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
	const VkSampleCountFlagBits Samples = GetSceneSamples();
	const VkAttachmentDescription ClearColor = Attachment(ColorFormat, VK_ATTACHMENT_LOAD_OP_CLEAR, VK_IMAGE_LAYOUT_UNDEFINED, ColorLayout, Samples);
	const VkAttachmentDescription LoadColor = Attachment(ColorFormat, VK_ATTACHMENT_LOAD_OP_LOAD, ColorLayout, ColorLayout, Samples);
	const VkAttachmentDescription ClearSceneDepth = Attachment(DepthFormat, VK_ATTACHMENT_LOAD_OP_CLEAR, VK_IMAGE_LAYOUT_UNDEFINED, DepthLayout, Samples);
	const VkAttachmentDescription LoadSceneDepth = Attachment(DepthFormat, VK_ATTACHMENT_LOAD_OP_LOAD, DepthLayout, DepthLayout, Samples);
	const VkAttachmentDescription LoadWindow = Attachment(ColorFormat, VK_ATTACHMENT_LOAD_OP_LOAD, Window, Window);
	const VkAttachmentDescription ClearDepth = Attachment(DepthFormat, VK_ATTACHMENT_LOAD_OP_CLEAR, VK_IMAGE_LAYOUT_UNDEFINED, DepthLayout);
	const VkAttachmentDescription LoadDepth = Attachment(DepthFormat, VK_ATTACHMENT_LOAD_OP_LOAD, DepthLayout, DepthLayout);
	const VkImageUsageFlags Target = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
	if (!CreateRenderPass(SceneRenderPass, &ClearColor, &ClearSceneDepth) ||
		!CreateRenderPass(ContinueSceneRenderPass, &LoadColor, &LoadSceneDepth) ||
		!CreateRenderPass(OverlayRenderPass, &LoadWindow, &ClearDepth, true) ||
		!CreateRenderPass(ContinueOverlayRenderPass, &LoadWindow, &LoadDepth, true) ||
		!CreateImage(SceneColor, ColorFormat, SceneExtent, Target | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, VK_FILTER_LINEAR, Samples) ||
		!CreateImage(SceneDepth, DepthFormat, SceneExtent, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_FILTER_NEAREST, Samples) ||
		!CreateFramebuffer(SceneFramebuffer, SceneRenderPass, {SceneColor.View, SceneDepth.View}, SceneExtent))
		return false;

	const FInput Depths{&SceneDepth, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};
	FInput Source{&SceneColor, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
	if (IsTemporal())
	{
		FVulkanSceneImage Output;
		Output.View = Upscaler->GetOutput();
		Output.Sampler = Upscaler->GetSampler();
		return AddPass(ResolvePasses, UpscaleFragSpv, UpscaleFragSpv_len, {{&Output, VK_IMAGE_LAYOUT_GENERAL}, Depths}, nullptr, ColorFormat, Extent, Extent, 16, 0);
	}
	const bool Scaled = RenderExtent.width != Extent.width || RenderExtent.height != Extent.height;
	const unsigned char* Upscale = Samples > 1 ? UpscaleMSAAFragSpv : UpscaleFragSpv;
	const unsigned UpscaleSize = Samples > 1 ? UpscaleMSAAFragSpv_len : UpscaleFragSpv_len;
	if (Settings.AntiAliasing != AA_Off)
	{
		if (Scaled && !CreateImage(Resolved, ColorFormat, RenderExtent, Target, VK_FILTER_LINEAR))
			return false;
		const unsigned char* Shader = Samples > 1 ? MSAAFragSpv : Settings.AntiAliasing == AA_FXAA ? FXAAFragSpv : SSAAFragSpv;
		const unsigned ShaderSize = Samples > 1 ? MSAAFragSpv_len : Settings.AntiAliasing == AA_FXAA ? FXAAFragSpv_len : SSAAFragSpv_len;
		if (!AddPass(ResolvePasses, Shader, ShaderSize, {Source, Depths}, Scaled ? &Resolved : nullptr, ColorFormat, RenderExtent, SceneExtent, 16, int(Samples)))
			return false;
		if (!Scaled)
			return true;
		Source.Image = &Resolved;
	}
	if (Scaled && Settings.Upscaling == 1)
	{
		if (!CreateImage(Upscaled, ColorFormat, Extent, Target, VK_FILTER_LINEAR) ||
			!AddPass(ResolvePasses, Upscale, UpscaleSize, {Source, Depths}, &Upscaled, ColorFormat, Extent, RenderExtent, 16, 1))
			return false;
		Source.Image = &Upscaled;
		return AddPass(ResolvePasses, Upscale, UpscaleSize, {Source, Depths}, nullptr, ColorFormat, Extent, Extent, 16, 2);
	}
	return AddPass(ResolvePasses, Upscale, UpscaleSize, {Source, Depths}, nullptr, ColorFormat, Extent, RenderExtent, 16, 0);
}

bool FVulkanScene::CreateDepth()
{
	const VkAttachmentDescription DepthOnly = Attachment(DepthFormat, VK_ATTACHMENT_LOAD_OP_CLEAR, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL);
	return CreateRenderPass(DepthRenderPass, nullptr, &DepthOnly) &&
		CreateImage(Depth, DepthFormat, RenderExtent, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_FILTER_NEAREST) &&
		CreateFramebuffer(DepthFramebuffer, DepthRenderPass, {Depth.View}, RenderExtent);
}

bool FVulkanScene::CreateOcclusion()
{
	const VkImageUsageFlags Target = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
	return CreateImage(OcclusionDistance, OcclusionDistanceFormat, RenderExtent, Target, VK_FILTER_NEAREST) &&
		CreateImage(Occlusion, OcclusionFormat, RenderExtent, Target, VK_FILTER_NEAREST) &&
		AddPass(OcclusionPasses, OcclusionFragSpv, OcclusionFragSpv_len, {{&Depth, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL}},
			&OcclusionDistance, OcclusionDistanceFormat, RenderExtent, RenderExtent, 48) &&
		AddPass(OcclusionPasses, OcclusionBlurFragSpv, OcclusionBlurFragSpv_len, {{&OcclusionDistance, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}},
			&Occlusion, OcclusionFormat, RenderExtent, RenderExtent, 0);
}

bool FVulkanScene::CreateUpscaler()
{
	const VkImageUsageFlags Target = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
	const VkImageLayout Read = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
	const VkImageLayout ReadDepth = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
	const VkAttachmentDescription LoadMotion = Attachment(MotionFormat, VK_ATTACHMENT_LOAD_OP_LOAD, Read, Read);
	const VkAttachmentDescription ClearReactive = Attachment(ReactiveFormat, VK_ATTACHMENT_LOAD_OP_CLEAR, VK_IMAGE_LAYOUT_UNDEFINED, Read);
	const VkAttachmentDescription LoadDepth = Attachment(DepthFormat, VK_ATTACHMENT_LOAD_OP_LOAD, ReadDepth, ReadDepth);
	if (!CreateImage(MotionVectors, MotionFormat, RenderExtent, Target, VK_FILTER_NEAREST) ||
		!CreateImage(Reactive, ReactiveFormat, RenderExtent, Target, VK_FILTER_NEAREST) ||
		!AddPass(MotionPasses, MotionCameraFragSpv, MotionCameraFragSpv_len, {{&Depth, ReadDepth}}, &MotionVectors, MotionFormat, RenderExtent, RenderExtent, 96) ||
		!CreateRenderPass(MotionRenderPass, &LoadMotion, &LoadDepth) ||
		!CreateFramebuffer(MotionFramebuffer, MotionRenderPass, {MotionVectors.View, Depth.View}, RenderExtent) ||
		!CreateRenderPass(ReactiveRenderPass, &ClearReactive, &LoadDepth) ||
		!CreateFramebuffer(ReactiveFramebuffer, ReactiveRenderPass, {Reactive.View, Depth.View}, RenderExtent))
		return false;
	Motion = std::make_unique<FVulkanMotion>();
	Upscaler = std::make_unique<FVulkanUpscaler>();
	if (!Motion->Initialize(Device, MotionRenderPass))
		Error = Motion->GetError();
	else if (!Upscaler->Initialize(Device, PhysicalDevice, RenderExtent, Extent))
		Error = Upscaler->GetError();
	LastFrameTime = std::chrono::steady_clock::now();
	return Error.empty();
}

bool FVulkanScene::Create()
{
	return (!HasDepth() || CreateDepth()) && (!Settings.Occlusion || CreateOcclusion()) &&
		(!IsTemporal() || CreateUpscaler()) && (!Offscreen || CreateScene());
}

bool FVulkanScene::Initialize(VkDevice InDevice, VkPhysicalDevice InPhysicalDevice, VkDescriptorPool InDescriptorPool,
	VkFormat InColorFormat, VkFormat InDepthFormat, VkExtent2D InExtent,
	const std::vector<VkFramebuffer>& InFramebuffers, const FVulkanSceneSettings& InSettings)
{
	Shutdown();
	Error.clear();
	Device = InDevice;
	PhysicalDevice = InPhysicalDevice;
	DescriptorPool = InDescriptorPool;
	ColorFormat = InColorFormat;
	DepthFormat = InDepthFormat;
	Extent = InExtent;
	Framebuffers = InFramebuffers;
	Settings = InSettings;
	if (IsTemporal())
		Settings.AntiAliasing = AA_Off;
	VkPhysicalDeviceProperties Properties{};
	vkGetPhysicalDeviceProperties(PhysicalDevice, &Properties);
	const VkPhysicalDeviceLimits& Limits = Properties.limits;
	Settings.AntiAliasing = SupportedAntiAliasing(Settings.AntiAliasing, Limits.framebufferColorSampleCounts & Limits.framebufferDepthSampleCounts &
		Limits.framebufferStencilSampleCounts & Limits.sampledImageColorSampleCounts & Limits.sampledImageDepthSampleCounts);
	if (!Extent.width || !Extent.height || Framebuffers.empty())
	{
		Error = "Invalid scene viewport resources";
		return false;
	}
	RenderExtent.width = std::max(1u, uint32_t(std::lround(Extent.width * Settings.Scale)));
	RenderExtent.height = std::max(1u, uint32_t(std::lround(Extent.height * Settings.Scale)));
	Offscreen = Settings.AntiAliasing != 0 || IsTemporal() || RenderExtent.width != Extent.width || RenderExtent.height != Extent.height;
	const uint32_t Samples = Settings.AntiAliasing == AA_SSAA ? 2 : 1;
	SceneExtent = {RenderExtent.width * Samples, RenderExtent.height * Samples};
	if (Create())
		return true;
	Shutdown();
	return false;
}

void FVulkanScene::DestroyImage(FVulkanSceneImage& Image)
{
	if (Image.Sampler != VK_NULL_HANDLE)
		vkDestroySampler(Device, Image.Sampler, nullptr);
	if (Image.View != VK_NULL_HANDLE)
		vkDestroyImageView(Device, Image.View, nullptr);
	if (Image.Image != VK_NULL_HANDLE)
		vkDestroyImage(Device, Image.Image, nullptr);
	if (Image.Memory != VK_NULL_HANDLE)
		vkFreeMemory(Device, Image.Memory, nullptr);
	Image = FVulkanSceneImage();
}

void FVulkanScene::DestroyRenderPass(VkRenderPass& Pass)
{
	if (Pass != VK_NULL_HANDLE)
		vkDestroyRenderPass(Device, Pass, nullptr);
	Pass = VK_NULL_HANDLE;
}

void FVulkanScene::DestroyFramebuffer(VkFramebuffer& Framebuffer)
{
	if (Framebuffer != VK_NULL_HANDLE)
		vkDestroyFramebuffer(Device, Framebuffer, nullptr);
	Framebuffer = VK_NULL_HANDLE;
}

void FVulkanScene::DestroyPasses(std::vector<FPass>& Passes)
{
	for (FPass& Pass : Passes)
	{
		if (Pass.Pipeline != VK_NULL_HANDLE)
			vkDestroyPipeline(Device, Pass.Pipeline, nullptr);
		if (Pass.PipelineLayout != VK_NULL_HANDLE)
			vkDestroyPipelineLayout(Device, Pass.PipelineLayout, nullptr);
		if (Pass.Descriptor != VK_NULL_HANDLE)
			vkFreeDescriptorSets(Device, DescriptorPool, 1, &Pass.Descriptor);
		if (Pass.DescriptorLayout != VK_NULL_HANDLE)
			vkDestroyDescriptorSetLayout(Device, Pass.DescriptorLayout, nullptr);
		DestroyFramebuffer(Pass.Framebuffer);
		DestroyRenderPass(Pass.RenderPass);
	}
	Passes.clear();
}

void FVulkanScene::Shutdown()
{
	if (Device == VK_NULL_HANDLE)
		return;
	DestroyPasses(ResolvePasses);
	DestroyPasses(OcclusionPasses);
	DestroyPasses(MotionPasses);
	Motion.reset();
	Upscaler.reset();
	DestroyFramebuffer(MotionFramebuffer);
	DestroyFramebuffer(ReactiveFramebuffer);
	DestroyRenderPass(MotionRenderPass);
	DestroyRenderPass(ReactiveRenderPass);
	DestroyImage(MotionVectors);
	DestroyImage(Reactive);
	DestroyFramebuffer(SceneFramebuffer);
	DestroyFramebuffer(DepthFramebuffer);
	DestroyRenderPass(SceneRenderPass);
	DestroyRenderPass(ContinueSceneRenderPass);
	DestroyRenderPass(OverlayRenderPass);
	DestroyRenderPass(ContinueOverlayRenderPass);
	DestroyRenderPass(DepthRenderPass);
	DestroyImage(SceneColor);
	DestroyImage(SceneDepth);
	DestroyImage(Resolved);
	DestroyImage(Upscaled);
	DestroyImage(Depth);
	DestroyImage(OcclusionDistance);
	DestroyImage(Occlusion);
	Framebuffers.clear();
	SceneExtent = RenderExtent = {};
	Offscreen = false;
	Settings = FVulkanSceneSettings();
	Device = VK_NULL_HANDLE;
	PhysicalDevice = VK_NULL_HANDLE;
	DescriptorPool = VK_NULL_HANDLE;
}

static void BeginPass(VkCommandBuffer CommandBuffer, VkRenderPass Pass, VkFramebuffer Framebuffer, VkExtent2D Size, uint32_t ClearCount = 0, const VkClearValue* Clear = nullptr)
{
	VkRenderPassBeginInfo Info{};
	Info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
	Info.renderPass = Pass;
	Info.framebuffer = Framebuffer;
	Info.renderArea.extent = Size;
	Info.clearValueCount = ClearCount;
	Info.pClearValues = Clear;
	vkCmdBeginRenderPass(CommandBuffer, &Info, VK_SUBPASS_CONTENTS_INLINE);
}

void FVulkanScene::BeginScene(VkCommandBuffer CommandBuffer, const float ClearColor[4])
{
	VkClearValue Clear[2]{};
	std::copy(ClearColor, ClearColor + 4, Clear[0].color.float32);
	Clear[1].depthStencil.depth = 1.f;
	BeginPass(CommandBuffer, SceneRenderPass, SceneFramebuffer, SceneExtent, 2, Clear);
}

void FVulkanScene::ResumeScene(VkCommandBuffer CommandBuffer)
{
	BeginPass(CommandBuffer, ContinueSceneRenderPass, SceneFramebuffer, SceneExtent);
}

void FVulkanScene::ResumeOverlay(VkCommandBuffer CommandBuffer, uint32_t ImageIndex)
{
	BeginPass(CommandBuffer, ContinueOverlayRenderPass, Framebuffers[ImageIndex], Extent);
}

void FVulkanScene::BeginDepth(VkCommandBuffer CommandBuffer)
{
	VkClearValue Clear{};
	Clear.depthStencil.depth = 1.f;
	BeginPass(CommandBuffer, DepthRenderPass, DepthFramebuffer, RenderExtent, 1, &Clear);
}

void FVulkanScene::DrawPass(VkCommandBuffer CommandBuffer, const FPass& Pass, const VkRect2D& Area, const void* Constants, uint32_t ConstantsSize)
{
	vkCmdBindPipeline(CommandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, Pass.Pipeline);
	const VkViewport Viewport{0.f, 0.f, float(Pass.Extent.width), float(Pass.Extent.height), 0.f, 1.f};
	vkCmdSetViewport(CommandBuffer, 0, 1, &Viewport);
	vkCmdSetScissor(CommandBuffer, 0, 1, &Area);
	vkCmdBindDescriptorSets(CommandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, Pass.PipelineLayout, 0, 1, &Pass.Descriptor, 0, nullptr);
	if (ConstantsSize)
		vkCmdPushConstants(CommandBuffer, Pass.PipelineLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, ConstantsSize, Constants);
	vkCmdDraw(CommandBuffer, 3, 1, 0, 0);
}

void FVulkanScene::RenderOcclusion(VkCommandBuffer CommandBuffer, const std::vector<FVulkanView>& Views)
{
	const VkRect2D Everything{{0, 0}, RenderExtent};
	const FPass& Gather = OcclusionPasses[0];
	// Splitscreen views leave no gap, but what no view covers must not darken anything.
	const VkClearValue Lit{{{1.f, 65536.f, 0.f, 0.f}}};
	BeginPass(CommandBuffer, Gather.RenderPass, Gather.Framebuffer, RenderExtent);
	const VkClearAttachment ClearInfo{VK_IMAGE_ASPECT_COLOR_BIT, 0, Lit};
	const VkClearRect ClearArea{Everything, 0, 1};
	vkCmdClearAttachments(CommandBuffer, 1, &ClearInfo, 1, &ClearArea);
	const float ScaleX = float(RenderExtent.width) / Extent.width;
	const float ScaleY = float(RenderExtent.height) / Extent.height;
	for (const FVulkanView& View : Views)
	{
		const auto& Projection = View.Projection;
		const float W = Projection[2][3];
		const float X = std::round(View.Viewport[0] * ScaleX), Y = std::round(View.Viewport[1] * ScaleY);
		const float Width = std::min(std::round(View.Viewport[2] * ScaleX), RenderExtent.width - X);
		const float Height = std::min(std::round(View.Viewport[3] * ScaleY), RenderExtent.height - Y);
		if (W == 0.f || Projection[0][0] == 0.f || Projection[1][1] == 0.f || X < 0.f || Y < 0.f || Width < 1.f || Height < 1.f)
			continue;
		// Rows of the picture go down, Y of the camera goes up.
		const float Constants[12] = {X, Y, Width, Height,
			W / Projection[0][0], W / Projection[1][1], Projection[2][0] / W, -Projection[2][1] / W,
			Projection[3][2] / W, Projection[2][2] / W, OcclusionRadius, OcclusionStrength};
		DrawPass(CommandBuffer, Gather, {{int32_t(X), int32_t(Y)}, {uint32_t(Width), uint32_t(Height)}}, Constants, sizeof(Constants));
	}
	vkCmdEndRenderPass(CommandBuffer);
	const FPass& Blur = OcclusionPasses[1];
	BeginPass(CommandBuffer, Blur.RenderPass, Blur.Framebuffer, RenderExtent);
	DrawPass(CommandBuffer, Blur, Everything, nullptr, 0);
	vkCmdEndRenderPass(CommandBuffer);
}

bool FVulkanScene::RenderMotion(VkCommandBuffer CommandBuffer, const FVulkanFrame& Frame, const std::vector<FVulkanView>& Views,
	VkBuffer Vertices, VkBuffer PreviousVertices, VkBuffer Indices)
{
	Motion->Update(Frame, Views, PreviousVertices != VK_NULL_HANDLE);
	const float ScaleX = float(RenderExtent.width) / Extent.width;
	const float ScaleY = float(RenderExtent.height) / Extent.height;
	UpscalerView = FVulkanView();
	UpscalerJitter[0] = Frame.Jitter[0] * ScaleX;
	UpscalerJitter[1] = Frame.Jitter[1] * ScaleY;
	const FPass& Camera = MotionPasses[0];
	BeginPass(CommandBuffer, Camera.RenderPass, Camera.Framebuffer, RenderExtent);
	const VkClearAttachment Still{VK_IMAGE_ASPECT_COLOR_BIT, 0, {}};
	const VkClearRect Everything{{{0, 0}, RenderExtent}, 0, 1};
	vkCmdClearAttachments(CommandBuffer, 1, &Still, 1, &Everything);
	for (size_t Index = 0; Index < Views.size(); ++Index)
	{
		const float (&Area)[4] = Views[Index].Viewport;
		if (Area[2] * Area[3] > UpscalerView.Viewport[2] * UpscalerView.Viewport[3])
			UpscalerView = Views[Index];
		const int32_t X = std::clamp(int32_t(std::lround(Area[0] * ScaleX)), 0, int32_t(RenderExtent.width));
		const int32_t Y = std::clamp(int32_t(std::lround(Area[1] * ScaleY)), 0, int32_t(RenderExtent.height));
		const int32_t Right = std::clamp(int32_t(std::lround((Area[0] + Area[2]) * ScaleX)), X, int32_t(RenderExtent.width));
		const int32_t Bottom = std::clamp(int32_t(std::lround((Area[1] + Area[3]) * ScaleY)), Y, int32_t(RenderExtent.height));
		if (Index >= Motion->GetCameras().size() || Right == X || Bottom == Y)
			continue;
		float Constants[24] = {};
		memcpy(Constants, Motion->GetCameras()[Index].ToPrevious, 16 * sizeof(float));
		const float Rest[8] = {Area[0] * ScaleX, Area[1] * ScaleY, 1.f / (Area[2] * ScaleX), 1.f / (Area[3] * ScaleY),
			2.f * Frame.Jitter[0] / Area[2], -2.f * Frame.Jitter[1] / Area[3], 0.5f * Area[2] / Extent.width, -0.5f * Area[3] / Extent.height};
		std::copy(Rest, Rest + 8, Constants + 16);
		DrawPass(CommandBuffer, Camera, {{X, Y}, {uint32_t(Right - X), uint32_t(Bottom - Y)}}, Constants, sizeof(Constants));
	}
	vkCmdEndRenderPass(CommandBuffer);
	BeginPass(CommandBuffer, MotionRenderPass, MotionFramebuffer, RenderExtent);
	const bool Result = Motion->Draw(CommandBuffer, Frame, Vertices, PreviousVertices, Indices, Extent, ScaleX, ScaleY);
	vkCmdEndRenderPass(CommandBuffer);
	if (!Result)
		Error = Motion->GetError();
	return Result;
}

void FVulkanScene::BeginReactive(VkCommandBuffer CommandBuffer)
{
	const VkClearValue Clear{};
	BeginPass(CommandBuffer, ReactiveRenderPass, ReactiveFramebuffer, RenderExtent, 1, &Clear);
}

bool FVulkanScene::Upscale(VkCommandBuffer CommandBuffer)
{
	const VkImageLayout Read = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
	FVulkanUpscaler::FFrame Frame;
	Frame.Color = {SceneColor.View, Read};
	Frame.Depth = {Depth.View, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};
	Frame.Motion = {MotionVectors.View, Read};
	Frame.Reactive = {Reactive.View, Read};
	std::copy(UpscalerJitter, UpscalerJitter + 2, Frame.Jitter);
	const auto& Projection = UpscalerView.Projection;
	if (Projection[2][2] > 1.f && Projection[1][1] != 0.f)
	{
		Frame.Near = -Projection[3][2] / Projection[2][2];
		Frame.Far = Projection[3][2] / (1.f - Projection[2][2]);
		Frame.FieldOfView = 2.f * std::atan(std::fabs(Projection[2][3] / Projection[1][1]));
	}
	const std::chrono::steady_clock::time_point Now = std::chrono::steady_clock::now();
	Frame.Milliseconds = std::clamp(std::chrono::duration<float, std::milli>(Now - LastFrameTime).count(), 1.f, 200.f);
	LastFrameTime = Now;
	Frame.Reset = Motion->IsCut();
	if (Upscaler->Dispatch(CommandBuffer, Frame))
		return true;
	Error = Upscaler->GetError();
	return false;
}

bool FVulkanScene::Resolve(VkCommandBuffer CommandBuffer, uint32_t ImageIndex)
{
	vkCmdEndRenderPass(CommandBuffer);
	VkImageMemoryBarrier Barriers[2]{};
	for (VkImageMemoryBarrier& Barrier : Barriers)
	{
		Barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
		Barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
		Barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
		Barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
		Barrier.subresourceRange.levelCount = 1;
		Barrier.subresourceRange.layerCount = 1;
	}
	Barriers[0].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
	Barriers[0].oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
	Barriers[0].newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
	Barriers[0].image = SceneColor.Image;
	Barriers[0].subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	Barriers[1].srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
	Barriers[1].oldLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
	Barriers[1].newLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
	Barriers[1].image = SceneDepth.Image;
	Barriers[1].subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT | (VulkanDepthHasStencil(DepthFormat) ? VK_IMAGE_ASPECT_STENCIL_BIT : 0);
	vkCmdPipelineBarrier(CommandBuffer, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
		VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 2, Barriers);
	if (IsTemporal() && !Upscale(CommandBuffer))
		return false;
	for (const FPass& Pass : ResolvePasses)
	{
		if (Pass.Framebuffer != VK_NULL_HANDLE)
			BeginPass(CommandBuffer, Pass.RenderPass, Pass.Framebuffer, Pass.Extent);
		else
		{
			VkClearValue Clear[2]{};
			Clear[1].depthStencil.depth = 1.f;
			BeginPass(CommandBuffer, OverlayRenderPass, Framebuffers[ImageIndex], Extent, 2, Clear);
		}
		DrawPass(CommandBuffer, Pass, {{0, 0}, Pass.Extent}, Pass.Constants, sizeof(Pass.Constants));
		if (Pass.Framebuffer != VK_NULL_HANDLE)
			vkCmdEndRenderPass(CommandBuffer);
	}
	return true;
}
