#include "VulkanFSR.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <vector>

#include <FidelityFX/host/ffx_fsr3upscaler.h>

#include "FSRAccumulate.h"
#include "FSRLumaInstability.h"
#include "FSRLumaPyramid.h"
#include "FSRPrepareInputs.h"
#include "FSRPrepareReactivity.h"
#include "FSRRCAS.h"
#include "FSRShadingChange.h"
#include "FSRShadingChangePyramid.h"

static constexpr VkDeviceSize ConstantsSize = 32 * 1024;
static constexpr VkDeviceSize InitialDataSize = 4 * 1024;
static constexpr float UnitsToMeters = 0.02f;
static constexpr float Sharpness = 0.4f;

struct FVulkanUpscaler::FBackend
{
	struct FTexture
	{
		VkImage Image = VK_NULL_HANDLE;		// None for the pictures of the scene.
		VkDeviceMemory Memory = VK_NULL_HANDLE;
		VkImageView View = VK_NULL_HANDLE;
		std::vector<VkImageView> Mips;
		VkImageLayout Layout = VK_IMAGE_LAYOUT_GENERAL;
		FfxResourceDescription Description{};
		std::vector<uint8_t> InitialData;
	};
	struct FBinding
	{
		uint32_t Slot;
		std::string Name;
	};
	struct FPipeline
	{
		VkDescriptorSetLayout DescriptorLayout = VK_NULL_HANDLE;
		VkPipelineLayout Layout = VK_NULL_HANDLE;
		VkPipeline Pipeline = VK_NULL_HANDLE;
		std::vector<FBinding> Sampled;
		std::vector<FBinding> Storage;
		std::vector<FBinding> Constants;
	};
	struct FJob
	{
		FfxGpuJobType Type;
		int Target = 0;
		float Color[4] = {};
		const FPipeline* Pipeline = nullptr;
		uint32_t Groups[3] = {};
		std::vector<int> Sampled;
		std::vector<std::pair<int, uint32_t>> Storage;
		std::vector<std::pair<VkDeviceSize, VkDeviceSize>> Constants;
	};

	VkDevice Device = VK_NULL_HANDLE;
	VkPhysicalDevice PhysicalDevice = VK_NULL_HANDLE;
	VkExtent2D RenderExtent{};
	VkExtent2D OutputExtent{};
	FfxFsr3UpscalerContext Context;
	bool ContextCreated = false;
	bool Started = false;		// The images have their layout and initial content.
	std::vector<std::unique_ptr<FTexture>> Textures;	// By the index the SDK has for them, 0 is none.
	std::vector<std::unique_ptr<FPipeline>> Pipelines;
	std::vector<FJob> Jobs;
	int Color = 0, Depth = 0, Motion = 0, Reactive = 0;
	int DilatedDepth = 0, DilatedMotion = 0, NearestDepth = 0, Output = 0;
	VkSampler Samplers[2] = {};		// Point and linear.
	VkDescriptorPool DescriptorPool = VK_NULL_HANDLE;
	VkBuffer Buffer = VK_NULL_HANDLE;	// Constants of the frame, then the initial data.
	VkDeviceMemory BufferMemory = VK_NULL_HANDLE;
	uint8_t* Mapped = nullptr;
	VkDeviceSize ConstantsUsed = 0;
	VkDeviceSize ConstantsAlignment = 256;
	std::string Error;

	bool Check(VkResult Result, const char* Stage)
	{
		if (Result == VK_SUCCESS)
			return true;
		Error = std::string(Stage) + " failed with VkResult " + std::to_string(Result);
		return false;
	}

	~FBackend();
	bool Create();
	bool Allocate(const VkMemoryRequirements& Requirements, VkMemoryPropertyFlags Flags, VkDeviceMemory& Memory);
	int CreateTexture(const FfxCreateResourceDescription& Description);
	int AddPicture(FfxSurfaceFormat Format);
	void DestroyTexture(FTexture& Texture);
	FPipeline* CreatePipeline(const unsigned char* Shader, size_t Size);
	void Start(VkCommandBuffer CommandBuffer);
	bool Execute(VkCommandBuffer CommandBuffer);
	FfxResource GetResource(int Index) const;
	FfxInterface GetInterface();
};

static VkFormat GetFormat(FfxSurfaceFormat Format)
{
	switch (Format)
	{
	case FFX_SURFACE_FORMAT_R32G32B32A32_FLOAT: return VK_FORMAT_R32G32B32A32_SFLOAT;
	case FFX_SURFACE_FORMAT_R16G16B16A16_FLOAT: return VK_FORMAT_R16G16B16A16_SFLOAT;
	case FFX_SURFACE_FORMAT_R32G32_FLOAT: return VK_FORMAT_R32G32_SFLOAT;
	case FFX_SURFACE_FORMAT_R16G16_FLOAT: return VK_FORMAT_R16G16_SFLOAT;
	case FFX_SURFACE_FORMAT_R8G8B8A8_UNORM: return VK_FORMAT_R8G8B8A8_UNORM;
	case FFX_SURFACE_FORMAT_R32_FLOAT: return VK_FORMAT_R32_SFLOAT;
	case FFX_SURFACE_FORMAT_R32_UINT: return VK_FORMAT_R32_UINT;
	case FFX_SURFACE_FORMAT_R16_FLOAT: return VK_FORMAT_R16_SFLOAT;
	case FFX_SURFACE_FORMAT_R16_SNORM: return VK_FORMAT_R16_SNORM;
	case FFX_SURFACE_FORMAT_R8_UNORM: return VK_FORMAT_R8_UNORM;
	default: return VK_FORMAT_UNDEFINED;
	}
}

bool FVulkanUpscaler::FBackend::Allocate(const VkMemoryRequirements& Requirements, VkMemoryPropertyFlags Flags, VkDeviceMemory& Memory)
{
	VkPhysicalDeviceMemoryProperties Properties{};
	vkGetPhysicalDeviceMemoryProperties(PhysicalDevice, &Properties);
	for (uint32_t Index = 0; Index < Properties.memoryTypeCount; ++Index)
	{
		if (!(Requirements.memoryTypeBits & (1u << Index)) || (Properties.memoryTypes[Index].propertyFlags & Flags) != Flags)
			continue;
		VkMemoryAllocateInfo Info{};
		Info.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
		Info.allocationSize = Requirements.size;
		Info.memoryTypeIndex = Index;
		return Check(vkAllocateMemory(Device, &Info, nullptr, &Memory), "vkAllocateMemory FSR");
	}
	Error = "No memory for FSR";
	return false;
}

// 0 without success.
int FVulkanUpscaler::FBackend::CreateTexture(const FfxCreateResourceDescription& Description)
{
	Textures.push_back(std::make_unique<FTexture>());
	FTexture& Texture = *Textures.back();
	Texture.Description = Description.resourceDescription;
	uint32_t& Width = Texture.Description.width;
	uint32_t& Height = Texture.Description.height;
	Width = std::max(Width, 1u);
	Height = std::max(Height, 1u);
	if (Texture.Description.mipCount == 0)
		Texture.Description.mipCount = 1 + uint32_t(std::floor(std::log2(float(std::max(Width, Height)))));
	const bool Storage = (Texture.Description.usage & FFX_RESOURCE_USAGE_UAV) != 0;
	const VkFormat Format = GetFormat(Texture.Description.format);
	VkImageCreateInfo Info{};
	Info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
	Info.imageType = VK_IMAGE_TYPE_2D;
	Info.format = Format;
	Info.extent = {Width, Height, 1};
	Info.mipLevels = Texture.Description.mipCount;
	Info.arrayLayers = 1;
	Info.samples = VK_SAMPLE_COUNT_1_BIT;
	Info.tiling = VK_IMAGE_TILING_OPTIMAL;
	Info.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | (Storage ? VK_IMAGE_USAGE_STORAGE_BIT : 0);
	if (!Check(vkCreateImage(Device, &Info, nullptr, &Texture.Image), "vkCreateImage FSR"))
		return 0;
	VkMemoryRequirements Requirements{};
	vkGetImageMemoryRequirements(Device, Texture.Image, &Requirements);
	if (!Allocate(Requirements, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, Texture.Memory) ||
		!Check(vkBindImageMemory(Device, Texture.Image, Texture.Memory, 0), "vkBindImageMemory FSR"))
		return 0;
	VkImageViewCreateInfo ViewInfo{};
	ViewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
	ViewInfo.image = Texture.Image;
	ViewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
	ViewInfo.format = Format;
	ViewInfo.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, Info.mipLevels, 0, 1};
	if (!Check(vkCreateImageView(Device, &ViewInfo, nullptr, &Texture.View), "vkCreateImageView FSR"))
		return 0;
	ViewInfo.subresourceRange.levelCount = 1;
	for (uint32_t Mip = 0; Storage && Mip < Info.mipLevels; ++Mip)
	{
		ViewInfo.subresourceRange.baseMipLevel = Mip;
		VkImageView View = VK_NULL_HANDLE;
		if (!Check(vkCreateImageView(Device, &ViewInfo, nullptr, &View), "vkCreateImageView FSR"))
			return 0;
		Texture.Mips.push_back(View);
	}
	const FfxResourceInitData& Data = Description.initData;
	if (Data.type == FFX_RESOURCE_INIT_DATA_TYPE_BUFFER)
		Texture.InitialData.assign((const uint8_t*)Data.buffer, (const uint8_t*)Data.buffer + Data.size);
	else if (Data.type == FFX_RESOURCE_INIT_DATA_TYPE_VALUE)
		Texture.InitialData.assign(Data.size, Data.value);
	return int(Textures.size()) - 1;
}

// One that the scene renders into. The view comes with each frame.
int FVulkanUpscaler::FBackend::AddPicture(FfxSurfaceFormat Format)
{
	Textures.push_back(std::make_unique<FTexture>());
	FfxResourceDescription& Description = Textures.back()->Description;
	Description.type = FFX_RESOURCE_TYPE_TEXTURE2D;
	Description.format = Format;
	Description.width = RenderExtent.width;
	Description.height = RenderExtent.height;
	Description.depth = 1;
	Description.mipCount = 1;
	return int(Textures.size()) - 1;
}

void FVulkanUpscaler::FBackend::DestroyTexture(FTexture& Texture)
{
	if (Texture.Image != VK_NULL_HANDLE)
	{
		for (VkImageView View : Texture.Mips)
			vkDestroyImageView(Device, View, nullptr);
		if (Texture.View != VK_NULL_HANDLE)
			vkDestroyImageView(Device, Texture.View, nullptr);
		vkDestroyImage(Device, Texture.Image, nullptr);
	}
	if (Texture.Memory != VK_NULL_HANDLE)
		vkFreeMemory(Device, Texture.Memory, nullptr);
	Texture = FTexture();
}

// The SDK finds its resources by the names in the shaders, so those come from the debug information of SPIR-V.
FVulkanUpscaler::FBackend::FPipeline* FVulkanUpscaler::FBackend::CreatePipeline(const unsigned char* Shader, size_t Size)
{
	Pipelines.push_back(std::make_unique<FPipeline>());
	FPipeline& Result = *Pipelines.back();
	const uint32_t* Code = (const uint32_t*)Shader;
	const size_t Words = Size / 4;
	enum { OpName = 5, OpTypeImage = 25, OpTypeSampler = 26, OpTypeStruct = 30, OpTypePointer = 32, OpVariable = 59, OpDecorate = 71 };
	enum { DecorationBinding = 33 };
	std::map<uint32_t, std::string> Names;
	std::map<uint32_t, uint32_t> Slots, Pointers;
	std::map<uint32_t, VkDescriptorType> Types;
	std::vector<VkDescriptorSetLayoutBinding> Bindings;
	for (size_t Word = 5; Word < Words && (Code[Word] >> 16) != 0; Word += Code[Word] >> 16)
	{
		const uint32_t* Operands = Code + Word + 1;
		switch (Code[Word] & 0xffff)
		{
		case OpName:
			Names[Operands[0]] = (const char*)(Operands + 1);
			break;
		case OpDecorate:
			if (Operands[1] == DecorationBinding)
				Slots[Operands[0]] = Operands[2];
			break;
		case OpTypeImage:
			Types[Operands[0]] = Operands[6] == 2 ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE : VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
			break;
		case OpTypeSampler:
			Types[Operands[0]] = VK_DESCRIPTOR_TYPE_SAMPLER;
			break;
		case OpTypeStruct:
			Types[Operands[0]] = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
			break;
		case OpTypePointer:
			Pointers[Operands[0]] = Operands[2];
			break;
		case OpVariable:
		{
			const auto Slot = Slots.find(Operands[1]);
			const auto Type = Types.find(Pointers[Operands[0]]);
			if (Slot == Slots.end() || Type == Types.end())
				break;
			VkDescriptorSetLayoutBinding Binding{};
			Binding.binding = Slot->second;
			Binding.descriptorType = Type->second;
			Binding.descriptorCount = 1;
			Binding.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
			const FBinding Named{Slot->second, Names[Operands[1]]};
			if (Type->second == VK_DESCRIPTOR_TYPE_SAMPLER)
				Binding.pImmutableSamplers = &Samplers[Named.Name == "s_LinearClamp"];
			else if (Type->second == VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE)
				Result.Sampled.push_back(Named);
			else if (Type->second == VK_DESCRIPTOR_TYPE_STORAGE_IMAGE)
				Result.Storage.push_back(Named);
			else
				Result.Constants.push_back(Named);
			Bindings.push_back(Binding);
			break;
		}
		}
	}
	VkDescriptorSetLayoutCreateInfo SetInfo{};
	SetInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
	SetInfo.bindingCount = uint32_t(Bindings.size());
	SetInfo.pBindings = Bindings.data();
	VkPipelineLayoutCreateInfo LayoutInfo{};
	LayoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
	LayoutInfo.setLayoutCount = 1;
	LayoutInfo.pSetLayouts = &Result.DescriptorLayout;
	VkShaderModuleCreateInfo ShaderInfo{};
	ShaderInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
	ShaderInfo.codeSize = Size;
	ShaderInfo.pCode = Code;
	VkShaderModule Module = VK_NULL_HANDLE;
	if (!Check(vkCreateDescriptorSetLayout(Device, &SetInfo, nullptr, &Result.DescriptorLayout), "vkCreateDescriptorSetLayout FSR") ||
		!Check(vkCreatePipelineLayout(Device, &LayoutInfo, nullptr, &Result.Layout), "vkCreatePipelineLayout FSR") ||
		!Check(vkCreateShaderModule(Device, &ShaderInfo, nullptr, &Module), "vkCreateShaderModule FSR"))
		return nullptr;
	VkComputePipelineCreateInfo Info{};
	Info.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
	Info.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
	Info.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
	Info.stage.module = Module;
	Info.stage.pName = "main";
	Info.layout = Result.Layout;
	const bool Created = Check(vkCreateComputePipelines(Device, VK_NULL_HANDLE, 1, &Info, nullptr, &Result.Pipeline), "vkCreateComputePipelines FSR");
	vkDestroyShaderModule(Device, Module, nullptr);
	return Created ? &Result : nullptr;
}

FfxResource FVulkanUpscaler::FBackend::GetResource(int Index) const
{
	FfxResource Resource{};
	Resource.resource = Textures[Index].get();
	Resource.description = Textures[Index]->Description;
	Resource.state = FFX_RESOURCE_STATE_COMPUTE_READ;
	return Resource;
}

static void Barrier(VkCommandBuffer CommandBuffer, VkPipelineStageFlags Before, VkAccessFlags Writes, VkPipelineStageFlags After, VkAccessFlags Accesses)
{
	VkMemoryBarrier Memory{};
	Memory.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
	Memory.srcAccessMask = Writes;
	Memory.dstAccessMask = Accesses;
	vkCmdPipelineBarrier(CommandBuffer, Before, After, 0, 1, &Memory, 0, nullptr, 0, nullptr);
}

// Before the first frame.
void FVulkanUpscaler::FBackend::Start(VkCommandBuffer CommandBuffer)
{
	std::vector<VkImageMemoryBarrier> Barriers;
	for (const std::unique_ptr<FTexture>& Texture : Textures)
	{
		if (!Texture || Texture->Image == VK_NULL_HANDLE)
			continue;
		VkImageMemoryBarrier Info{};
		Info.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
		Info.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
		Info.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
		Info.newLayout = VK_IMAGE_LAYOUT_GENERAL;
		Info.srcQueueFamilyIndex = Info.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
		Info.image = Texture->Image;
		Info.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, Texture->Description.mipCount, 0, 1};
		Barriers.push_back(Info);
	}
	vkCmdPipelineBarrier(CommandBuffer, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr,
		uint32_t(Barriers.size()), Barriers.data());
	VkDeviceSize Offset = ConstantsSize;
	for (const std::unique_ptr<FTexture>& Texture : Textures)
	{
		if (!Texture || Texture->Image == VK_NULL_HANDLE)
			continue;
		if (Texture->InitialData.empty() || Offset + Texture->InitialData.size() > ConstantsSize + InitialDataSize)
		{
			// The last frame that these are supposed to hold.
			const VkClearColorValue Nothing{};
			const VkImageSubresourceRange Range{VK_IMAGE_ASPECT_COLOR_BIT, 0, Texture->Description.mipCount, 0, 1};
			vkCmdClearColorImage(CommandBuffer, Texture->Image, VK_IMAGE_LAYOUT_GENERAL, &Nothing, 1, &Range);
			continue;
		}
		memcpy(Mapped + Offset, Texture->InitialData.data(), Texture->InitialData.size());
		VkBufferImageCopy Copy{};
		Copy.bufferOffset = Offset;
		Copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
		Copy.imageExtent = {Texture->Description.width, Texture->Description.height, 1};
		vkCmdCopyBufferToImage(CommandBuffer, Buffer, Texture->Image, VK_IMAGE_LAYOUT_GENERAL, 1, &Copy);
		Offset += (Texture->InitialData.size() + 15) & ~size_t(15);
	}
	Started = true;
}

bool FVulkanUpscaler::FBackend::Execute(VkCommandBuffer CommandBuffer)
{
	const VkPipelineStageFlags Stages = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT;
	const VkAccessFlags Writes = VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT;
	bool Result = true;
	for (const FJob& Job : Jobs)
	{
		Barrier(CommandBuffer, Stages, Writes, Stages, Writes | VK_ACCESS_SHADER_READ_BIT);
		if (Job.Type == FFX_GPU_JOB_CLEAR_FLOAT)
		{
			const FTexture& Texture = *Textures[Job.Target];
			VkClearColorValue Color;
			memcpy(Color.float32, Job.Color, sizeof(Job.Color));
			const VkImageSubresourceRange Range{VK_IMAGE_ASPECT_COLOR_BIT, 0, Texture.Description.mipCount, 0, 1};
			vkCmdClearColorImage(CommandBuffer, Texture.Image, VK_IMAGE_LAYOUT_GENERAL, &Color, 1, &Range);
			continue;
		}
		const FPipeline& Pipeline = *Job.Pipeline;
		VkDescriptorSetAllocateInfo AllocateInfo{};
		AllocateInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
		AllocateInfo.descriptorPool = DescriptorPool;
		AllocateInfo.descriptorSetCount = 1;
		AllocateInfo.pSetLayouts = &Pipeline.DescriptorLayout;
		VkDescriptorSet Set = VK_NULL_HANDLE;
		if (!Check(vkAllocateDescriptorSets(Device, &AllocateInfo, &Set), "vkAllocateDescriptorSets FSR"))
		{
			Result = false;
			break;
		}
		std::vector<VkDescriptorImageInfo> Images;
		std::vector<VkDescriptorBufferInfo> Buffers;
		std::vector<VkWriteDescriptorSet> Updates;
		Images.reserve(Job.Sampled.size() + Job.Storage.size());
		Buffers.reserve(Job.Constants.size());
		const auto Update = [&](uint32_t Slot, VkDescriptorType Type)
		{
			VkWriteDescriptorSet Write{};
			Write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
			Write.dstSet = Set;
			Write.dstBinding = Slot;
			Write.descriptorCount = 1;
			Write.descriptorType = Type;
			if (Type == VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER)
				Write.pBufferInfo = &Buffers.back();
			else
				Write.pImageInfo = &Images.back();
			Updates.push_back(Write);
		};
		for (size_t Index = 0; Index < Job.Sampled.size(); ++Index)
		{
			const FTexture& Texture = *Textures[Job.Sampled[Index]];
			Images.push_back({VK_NULL_HANDLE, Texture.View, Texture.Layout});
			Update(Pipeline.Sampled[Index].Slot, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE);
		}
		for (size_t Index = 0; Index < Job.Storage.size(); ++Index)
		{
			// Of a small picture there are fewer mips than the shaders have places for, and those are not written.
			const FTexture& Texture = *Textures[Job.Storage[Index].first];
			Images.push_back({VK_NULL_HANDLE, Texture.Mips[std::min<size_t>(Job.Storage[Index].second, Texture.Mips.size() - 1)], VK_IMAGE_LAYOUT_GENERAL});
			Update(Pipeline.Storage[Index].Slot, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE);
		}
		for (size_t Index = 0; Index < Job.Constants.size(); ++Index)
		{
			Buffers.push_back({Buffer, Job.Constants[Index].first, Job.Constants[Index].second});
			Update(Pipeline.Constants[Index].Slot, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER);
		}
		vkUpdateDescriptorSets(Device, uint32_t(Updates.size()), Updates.data(), 0, nullptr);
		vkCmdBindPipeline(CommandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, Pipeline.Pipeline);
		vkCmdBindDescriptorSets(CommandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, Pipeline.Layout, 0, 1, &Set, 0, nullptr);
		vkCmdDispatch(CommandBuffer, Job.Groups[0], Job.Groups[1], Job.Groups[2]);
	}
	Jobs.clear();
	return Result;
}

FfxInterface FVulkanUpscaler::FBackend::GetInterface()
{
	FfxInterface Interface{};
	Interface.scratchBuffer = this;
	Interface.scratchBufferSize = sizeof(*this);
	Interface.device = Device;
	Interface.fpGetSDKVersion = [](FfxInterface*) -> FfxVersionNumber
	{
		return FFX_SDK_MAKE_VERSION(FFX_SDK_VERSION_MAJOR, FFX_SDK_VERSION_MINOR, FFX_SDK_VERSION_PATCH);
	};
	Interface.fpCreateBackendContext = [](FfxInterface*, FfxEffect, FfxEffectBindlessConfig*, FfxUInt32* Id) -> FfxErrorCode
	{
		*Id = 0;
		return FFX_OK;
	};
	Interface.fpDestroyBackendContext = [](FfxInterface*, FfxUInt32) -> FfxErrorCode { return FFX_OK; };
	Interface.fpGetDeviceCapabilities = [](FfxInterface*, FfxDeviceCapabilities* Capabilities) -> FfxErrorCode
	{
		*Capabilities = FfxDeviceCapabilities();
		return FFX_OK;
	};
	Interface.fpCreateResource = [](FfxInterface* Self, const FfxCreateResourceDescription* Description, FfxUInt32, FfxResourceInternal* Resource) -> FfxErrorCode
	{
		Resource->internalIndex = ((FBackend*)Self->scratchBuffer)->CreateTexture(*Description);
		return Resource->internalIndex ? FFX_OK : FFX_ERROR_BACKEND_API_ERROR;
	};
	Interface.fpRegisterResource = [](FfxInterface* Self, const FfxResource* Resource, FfxUInt32, FfxResourceInternal* Internal) -> FfxErrorCode
	{
		const auto& Textures = ((FBackend*)Self->scratchBuffer)->Textures;
		for (size_t Index = 1; Index < Textures.size(); ++Index)
			if (Textures[Index].get() == Resource->resource)
			{
				Internal->internalIndex = int(Index);
				return FFX_OK;
			}
		Internal->internalIndex = 0;
		return FFX_ERROR_INVALID_POINTER;
	};
	Interface.fpUnregisterResources = [](FfxInterface*, FfxCommandList, FfxUInt32) -> FfxErrorCode { return FFX_OK; };
	Interface.fpGetResourceDescription = [](FfxInterface* Self, FfxResourceInternal Resource) -> FfxResourceDescription
	{
		return ((FBackend*)Self->scratchBuffer)->Textures[Resource.internalIndex]->Description;
	};
	// All of them go with the backend.
	Interface.fpDestroyResource = [](FfxInterface*, FfxResourceInternal, FfxUInt32) -> FfxErrorCode { return FFX_OK; };
	Interface.fpStageConstantBufferDataFunc = [](FfxInterface* Self, void* Data, FfxUInt32 Size, FfxConstantBuffer* Constants) -> FfxErrorCode
	{
		FBackend& Backend = *(FBackend*)Self->scratchBuffer;
		if (Backend.ConstantsUsed + Size > ConstantsSize)
			return FFX_ERROR_OUT_OF_MEMORY;
		Constants->data = (uint32_t*)(Backend.Mapped + Backend.ConstantsUsed);
		Constants->num32BitEntries = Size / 4;
		memcpy(Constants->data, Data, Size);
		Backend.ConstantsUsed = (Backend.ConstantsUsed + Size + Backend.ConstantsAlignment - 1) / Backend.ConstantsAlignment * Backend.ConstantsAlignment;
		return FFX_OK;
	};
	Interface.fpCreatePipeline = [](FfxInterface* Self, FfxEffect, FfxPass Pass, uint32_t, const FfxPipelineDescription* Description, FfxUInt32,
		FfxPipelineState* State) -> FfxErrorCode
	{
		*State = FfxPipelineState();
		State->passId = Pass;
		const unsigned char* Shader = nullptr;
		size_t Size = 0;
		switch (Pass)
		{
		case FFX_FSR3UPSCALER_PASS_PREPARE_INPUTS: Shader = FSRPrepareInputsSpv; Size = FSRPrepareInputsSpv_len; break;
		case FFX_FSR3UPSCALER_PASS_LUMA_PYRAMID: Shader = FSRLumaPyramidSpv; Size = FSRLumaPyramidSpv_len; break;
		case FFX_FSR3UPSCALER_PASS_SHADING_CHANGE_PYRAMID: Shader = FSRShadingChangePyramidSpv; Size = FSRShadingChangePyramidSpv_len; break;
		case FFX_FSR3UPSCALER_PASS_SHADING_CHANGE: Shader = FSRShadingChangeSpv; Size = FSRShadingChangeSpv_len; break;
		case FFX_FSR3UPSCALER_PASS_PREPARE_REACTIVITY: Shader = FSRPrepareReactivitySpv; Size = FSRPrepareReactivitySpv_len; break;
		case FFX_FSR3UPSCALER_PASS_LUMA_INSTABILITY: Shader = FSRLumaInstabilitySpv; Size = FSRLumaInstabilitySpv_len; break;
		case FFX_FSR3UPSCALER_PASS_ACCUMULATE_SHARPEN: Shader = FSRAccumulateSpv; Size = FSRAccumulateSpv_len; break;
		case FFX_FSR3UPSCALER_PASS_RCAS: Shader = FSRRCASSpv; Size = FSRRCASSpv_len; break;
		// The others are not used here.
		default: return FFX_OK;
		}
		const FPipeline* Pipeline = ((FBackend*)Self->scratchBuffer)->CreatePipeline(Shader, Size);
		if (!Pipeline)
			return FFX_ERROR_BACKEND_API_ERROR;
		State->pipeline = (FfxPipeline)Pipeline;
		const auto Bind = [](const std::vector<FBinding>& Bindings, FfxResourceBinding* Target, uint32_t& Count)
		{
			for (const FBinding& Binding : Bindings)
			{
				Target[Count].slotIndex = Binding.Slot;
				for (size_t Index = 0; Index < Binding.Name.size() && Index + 1 < FFX_RESOURCE_NAME_SIZE; ++Index)
					Target[Count].name[Index] = wchar_t(Binding.Name[Index]);
				++Count;
			}
		};
		Bind(Pipeline->Sampled, State->srvTextureBindings, State->srvTextureCount);
		Bind(Pipeline->Storage, State->uavTextureBindings, State->uavTextureCount);
		Bind(Pipeline->Constants, State->constantBufferBindings, State->constCount);
		return FFX_OK;
	};
	Interface.fpDestroyPipeline = [](FfxInterface*, FfxPipelineState*, FfxUInt32) -> FfxErrorCode { return FFX_OK; };
	Interface.fpScheduleGpuJob = [](FfxInterface* Self, const FfxGpuJobDescription* Description) -> FfxErrorCode
	{
		FBackend& Backend = *(FBackend*)Self->scratchBuffer;
		FJob Job;
		Job.Type = Description->jobType;
		if (Job.Type == FFX_GPU_JOB_CLEAR_FLOAT)
		{
			Job.Target = Description->clearJobDescriptor.target.internalIndex;
			memcpy(Job.Color, Description->clearJobDescriptor.color, sizeof(Job.Color));
		}
		else if (Job.Type == FFX_GPU_JOB_COMPUTE)
		{
			const FfxComputeJobDescription& Compute = Description->computeJobDescriptor;
			Job.Pipeline = (const FPipeline*)Compute.pipeline.pipeline;
			if (!Job.Pipeline)
				return FFX_ERROR_INVALID_ARGUMENT;
			std::copy(Compute.dimensions, Compute.dimensions + 3, Job.Groups);
			for (size_t Index = 0; Index < Job.Pipeline->Sampled.size(); ++Index)
				Job.Sampled.push_back(Compute.srvTextures[Index].resource.internalIndex);
			for (size_t Index = 0; Index < Job.Pipeline->Storage.size(); ++Index)
				Job.Storage.push_back({Compute.uavTextures[Index].resource.internalIndex, Compute.uavTextures[Index].mip});
			for (size_t Index = 0; Index < Job.Pipeline->Constants.size(); ++Index)
				Job.Constants.push_back({VkDeviceSize((uint8_t*)Compute.cbs[Index].data - Backend.Mapped), Compute.cbs[Index].num32BitEntries * 4});
		}
		else if (Job.Type == FFX_GPU_JOB_DISCARD)
			return FFX_OK;
		else
			return FFX_ERROR_INVALID_ARGUMENT;
		Backend.Jobs.push_back(std::move(Job));
		return FFX_OK;
	};
	Interface.fpExecuteGpuJobs = [](FfxInterface* Self, FfxCommandList CommandList, FfxUInt32) -> FfxErrorCode
	{
		return ((FBackend*)Self->scratchBuffer)->Execute((VkCommandBuffer)CommandList) ? FFX_OK : FFX_ERROR_BACKEND_API_ERROR;
	};
	return Interface;
}

bool FVulkanUpscaler::FBackend::Create()
{
	VkPhysicalDeviceProperties Properties{};
	vkGetPhysicalDeviceProperties(PhysicalDevice, &Properties);
	ConstantsAlignment = std::max<VkDeviceSize>(Properties.limits.minUniformBufferOffsetAlignment, 16);
	for (int Index = 0; Index < 2; ++Index)
	{
		VkSamplerCreateInfo Info{};
		Info.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
		Info.magFilter = Info.minFilter = Index ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
		Info.mipmapMode = Index ? VK_SAMPLER_MIPMAP_MODE_LINEAR : VK_SAMPLER_MIPMAP_MODE_NEAREST;
		Info.addressModeU = Info.addressModeV = Info.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
		Info.maxLod = 1000.f;
		if (!Check(vkCreateSampler(Device, &Info, nullptr, &Samplers[Index]), "vkCreateSampler FSR"))
			return false;
	}
	const uint32_t MaxSets = 16;
	const VkDescriptorPoolSize Sizes[] = {{VK_DESCRIPTOR_TYPE_SAMPLER, MaxSets * 2}, {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, MaxSets * 12},
		{VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, MaxSets * 12}, {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, MaxSets * 3}};
	VkDescriptorPoolCreateInfo PoolInfo{};
	PoolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
	PoolInfo.maxSets = MaxSets;
	PoolInfo.poolSizeCount = 4;
	PoolInfo.pPoolSizes = Sizes;
	VkBufferCreateInfo BufferInfo{};
	BufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
	BufferInfo.size = ConstantsSize + InitialDataSize;
	BufferInfo.usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
	if (!Check(vkCreateDescriptorPool(Device, &PoolInfo, nullptr, &DescriptorPool), "vkCreateDescriptorPool FSR") ||
		!Check(vkCreateBuffer(Device, &BufferInfo, nullptr, &Buffer), "vkCreateBuffer FSR"))
		return false;
	VkMemoryRequirements Requirements{};
	vkGetBufferMemoryRequirements(Device, Buffer, &Requirements);
	if (!Allocate(Requirements, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, BufferMemory) ||
		!Check(vkBindBufferMemory(Device, Buffer, BufferMemory, 0), "vkBindBufferMemory FSR") ||
		!Check(vkMapMemory(Device, BufferMemory, 0, VK_WHOLE_SIZE, 0, (void**)&Mapped), "vkMapMemory FSR"))
		return false;

	Textures.push_back(nullptr);
	Color = AddPicture(FFX_SURFACE_FORMAT_R8G8B8A8_UNORM);
	Depth = AddPicture(FFX_SURFACE_FORMAT_R32_FLOAT);
	Motion = AddPicture(FFX_SURFACE_FORMAT_R16G16_FLOAT);
	Reactive = AddPicture(FFX_SURFACE_FORMAT_R8_UNORM);
	FfxFsr3UpscalerContextDescription Description{};
	Description.maxRenderSize = {RenderExtent.width, RenderExtent.height};
	Description.maxUpscaleSize = {OutputExtent.width, OutputExtent.height};
	Description.backendInterface = GetInterface();
	const FfxErrorCode Result = ffxFsr3UpscalerContextCreate(&Context, &Description);
	if (Result != FFX_OK)
	{
		if (Error.empty())
			Error = "ffxFsr3UpscalerContextCreate failed with " + std::to_string(unsigned(Result));
		return false;
	}
	ContextCreated = true;
	FfxFsr3UpscalerSharedResourceDescriptions Shared{};
	ffxFsr3UpscalerGetSharedResourceDescriptions(&Context, &Shared);
	FfxCreateResourceDescription OutputDescription = Shared.dilatedDepth;
	OutputDescription.resourceDescription.format = FFX_SURFACE_FORMAT_R8G8B8A8_UNORM;
	OutputDescription.resourceDescription.width = OutputExtent.width;
	OutputDescription.resourceDescription.height = OutputExtent.height;
	return (DilatedDepth = CreateTexture(Shared.dilatedDepth)) != 0 && (DilatedMotion = CreateTexture(Shared.dilatedMotionVectors)) != 0 &&
		(NearestDepth = CreateTexture(Shared.reconstructedPrevNearestDepth)) != 0 && (Output = CreateTexture(OutputDescription)) != 0;
}

FVulkanUpscaler::FBackend::~FBackend()
{
	if (ContextCreated)
		ffxFsr3UpscalerContextDestroy(&Context);
	for (const std::unique_ptr<FTexture>& Texture : Textures)
		if (Texture)
			DestroyTexture(*Texture);
	for (const std::unique_ptr<FPipeline>& Pipeline : Pipelines)
	{
		if (Pipeline->Pipeline != VK_NULL_HANDLE)
			vkDestroyPipeline(Device, Pipeline->Pipeline, nullptr);
		if (Pipeline->Layout != VK_NULL_HANDLE)
			vkDestroyPipelineLayout(Device, Pipeline->Layout, nullptr);
		if (Pipeline->DescriptorLayout != VK_NULL_HANDLE)
			vkDestroyDescriptorSetLayout(Device, Pipeline->DescriptorLayout, nullptr);
	}
	if (DescriptorPool != VK_NULL_HANDLE)
		vkDestroyDescriptorPool(Device, DescriptorPool, nullptr);
	if (Buffer != VK_NULL_HANDLE)
		vkDestroyBuffer(Device, Buffer, nullptr);
	if (BufferMemory != VK_NULL_HANDLE)
		vkFreeMemory(Device, BufferMemory, nullptr);
	for (VkSampler Sampler : Samplers)
		if (Sampler != VK_NULL_HANDLE)
			vkDestroySampler(Device, Sampler, nullptr);
}

FVulkanUpscaler::FVulkanUpscaler() = default;

FVulkanUpscaler::~FVulkanUpscaler() = default;

bool FVulkanUpscaler::GetFeatures(const VkPhysicalDeviceFeatures& Supported, VkPhysicalDeviceFeatures& Features)
{
	if (!Supported.shaderStorageImageExtendedFormats || !Supported.shaderStorageImageWriteWithoutFormat)
		return false;
	Features.shaderStorageImageExtendedFormats = VK_TRUE;
	Features.shaderStorageImageWriteWithoutFormat = VK_TRUE;
	return true;
}

bool FVulkanUpscaler::Initialize(VkDevice Device, VkPhysicalDevice PhysicalDevice, VkExtent2D RenderExtent, VkExtent2D OutputExtent)
{
	Shutdown();
	Error.clear();
	Backend = std::make_unique<FBackend>();
	Backend->Device = Device;
	Backend->PhysicalDevice = PhysicalDevice;
	Backend->RenderExtent = RenderExtent;
	Backend->OutputExtent = OutputExtent;
	if (Backend->Create())
		return true;
	Error = Backend->Error;
	Shutdown();
	return false;
}

void FVulkanUpscaler::Shutdown()
{
	Backend.reset();
}

bool FVulkanUpscaler::Dispatch(VkCommandBuffer CommandBuffer, const FFrame& Frame)
{
	FBackend& Data = *Backend;
	const auto SetPicture = [&Data](int Index, const FImage& Image)
	{
		Data.Textures[Index]->View = Image.View;
		Data.Textures[Index]->Layout = Image.Layout;
	};
	SetPicture(Data.Color, Frame.Color);
	SetPicture(Data.Depth, Frame.Depth);
	SetPicture(Data.Motion, Frame.Motion);
	SetPicture(Data.Reactive, Frame.Reactive);
	Data.ConstantsUsed = 0;
	if (!Data.Check(vkResetDescriptorPool(Data.Device, Data.DescriptorPool, 0), "vkResetDescriptorPool FSR"))
	{
		Error = Data.Error;
		return false;
	}
	Barrier(CommandBuffer, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
		VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
		VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT);
	if (!Data.Started)
		Data.Start(CommandBuffer);
	FfxFsr3UpscalerDispatchDescription Description{};
	Description.commandList = CommandBuffer;
	Description.color = Data.GetResource(Data.Color);
	Description.depth = Data.GetResource(Data.Depth);
	Description.motionVectors = Data.GetResource(Data.Motion);
	Description.reactive = Data.GetResource(Data.Reactive);
	Description.dilatedDepth = Data.GetResource(Data.DilatedDepth);
	Description.dilatedMotionVectors = Data.GetResource(Data.DilatedMotion);
	Description.reconstructedPrevNearestDepth = Data.GetResource(Data.NearestDepth);
	Description.output = Data.GetResource(Data.Output);
	Description.jitterOffset = {Frame.Jitter[0], Frame.Jitter[1]};
	Description.motionVectorScale = {float(Data.RenderExtent.width), float(Data.RenderExtent.height)};
	Description.renderSize = {Data.RenderExtent.width, Data.RenderExtent.height};
	Description.upscaleSize = {Data.OutputExtent.width, Data.OutputExtent.height};
	Description.enableSharpening = true;
	Description.sharpness = Sharpness;
	Description.frameTimeDelta = Frame.Milliseconds;
	Description.preExposure = 1.f;
	Description.reset = Frame.Reset;
	Description.cameraNear = Frame.Near;
	Description.cameraFar = Frame.Far;
	Description.cameraFovAngleVertical = Frame.FieldOfView;
	Description.viewSpaceToMetersFactor = UnitsToMeters;
	const FfxErrorCode Result = ffxFsr3UpscalerContextDispatch(&Data.Context, &Description);
	Barrier(CommandBuffer, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT);
	if (Result == FFX_OK && Data.Error.empty())
		return true;
	Error = Data.Error.empty() ? "ffxFsr3UpscalerContextDispatch failed with " + std::to_string(unsigned(Result)) : Data.Error;
	return false;
}

VkImageView FVulkanUpscaler::GetOutput() const
{
	return Backend->Textures[Backend->Output]->View;
}

VkSampler FVulkanUpscaler::GetSampler() const
{
	return Backend->Samplers[1];
}

const char* FVulkanUpscaler::GetError() const
{
	return Error.c_str();
}

void FVulkanUpscaler::GetJitter(uint32_t FrameIndex, VkExtent2D RenderExtent, VkExtent2D OutputExtent, float Jitter[2])
{
	const int32_t Phases = std::max(ffxFsr3UpscalerGetJitterPhaseCount(RenderExtent.width, OutputExtent.width), 1);
	ffxFsr3UpscalerGetJitterOffset(&Jitter[0], &Jitter[1], int32_t(FrameIndex % uint32_t(Phases)), Phases);
}
