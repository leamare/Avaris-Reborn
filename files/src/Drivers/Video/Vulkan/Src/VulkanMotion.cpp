#include "VulkanMotion.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "MotionFrag.h"
#include "MotionVert.h"
#include "VulkanContext.h"

// A camera that gets further than this within a frame, or turns by more than a right angle, starts a new picture.
static constexpr double CutDistance = 512.;

struct FMotionConstants
{
	float Jitter[2];
	float PreviousJitter[2];
	float Scale[2];
};

struct FMatrix4
{
	double M[4][4];
};

static FMatrix4 ToDouble(const float (&Matrix)[4][4])
{
	FMatrix4 Result;
	for (int Row = 0; Row < 4; ++Row)
		std::copy(Matrix[Row], Matrix[Row] + 4, Result.M[Row]);
	return Result;
}

static FMatrix4 Multiply(const FMatrix4& A, const FMatrix4& B)
{
	FMatrix4 Result{};
	for (int Row = 0; Row < 4; ++Row)
		for (int Column = 0; Column < 4; ++Column)
			for (int Index = 0; Index < 4; ++Index)
				Result.M[Row][Column] += A.M[Row][Index] * B.M[Index][Column];
	return Result;
}

// False for one that has no inverse.
static bool Invert(const FMatrix4& Matrix, FMatrix4& Result)
{
	double Rows[4][8] = {};
	for (int Row = 0; Row < 4; ++Row)
	{
		std::copy(Matrix.M[Row], Matrix.M[Row] + 4, Rows[Row]);
		Rows[Row][4 + Row] = 1.;
	}
	for (int Column = 0; Column < 4; ++Column)
	{
		int Pivot = Column;
		for (int Row = Column + 1; Row < 4; ++Row)
			if (std::fabs(Rows[Row][Column]) > std::fabs(Rows[Pivot][Column]))
				Pivot = Row;
		if (std::fabs(Rows[Pivot][Column]) < 1e-12)
			return false;
		std::swap_ranges(Rows[Pivot], Rows[Pivot] + 8, Rows[Column]);
		const double Scale = 1. / Rows[Column][Column];
		for (double& Value : Rows[Column])
			Value *= Scale;
		for (int Row = 0; Row < 4; ++Row)
		{
			const double Factor = Rows[Row][Column];
			if (Row != Column)
				for (int Index = 0; Index < 8; ++Index)
					Rows[Row][Index] -= Factor * Rows[Column][Index];
		}
	}
	for (int Row = 0; Row < 4; ++Row)
		std::copy(Rows[Row] + 4, Rows[Row] + 8, Result.M[Row]);
	return true;
}

bool FVulkanMotion::Initialize(VkDevice InDevice, VkRenderPass InRenderPass)
{
	Shutdown();
	Device = InDevice;
	RenderPass = InRenderPass;
	VkPushConstantRange Range{};
	Range.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
	Range.size = sizeof(FMotionConstants);
	VkPipelineLayoutCreateInfo Info{};
	Info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
	Info.pushConstantRangeCount = 1;
	Info.pPushConstantRanges = &Range;
	const VkResult Result = vkCreatePipelineLayout(Device, &Info, nullptr, &Layout);
	if (Result != VK_SUCCESS)
		Error = "vkCreatePipelineLayout motion failed with VkResult " + std::to_string(Result);
	return Result == VK_SUCCESS;
}

void FVulkanMotion::Shutdown()
{
	if (Device == VK_NULL_HANDLE)
		return;
	for (const auto& Entry : Pipelines)
		vkDestroyPipeline(Device, Entry.second, nullptr);
	Pipelines.clear();
	if (Layout != VK_NULL_HANDLE)
		vkDestroyPipelineLayout(Device, Layout, nullptr);
	Layout = VK_NULL_HANDLE;
	RenderPass = VK_NULL_HANDLE;
	Device = VK_NULL_HANDLE;
	Draws.clear();
	LastViews.clear();
	Cameras.clear();
	Moving.clear();
	Cut = true;
}

void FVulkanMotion::Update(const FVulkanFrame& Frame, const std::vector<FVulkanView>& Views, bool PreviousVertices)
{
	Cameras.clear();
	Moving.clear();
	Cut = Views.size() != LastViews.size();
	for (size_t Index = 0; Index < Views.size() && !Cut; ++Index)
	{
		const FVulkanView& View = Views[Index];
		const FVulkanView& Last = LastViews[Index];
		FMatrix4 Camera = ToDouble(View.WorldToCamera), LastCamera = ToDouble(Last.WorldToCamera), CameraToWorld, FromClip;
		if (!std::equal(View.Viewport, View.Viewport + 4, Last.Viewport) || !Invert(Camera, CameraToWorld) ||
			!Invert(Multiply(Camera, ToDouble(View.Projection)), FromClip))
		{
			Cut = true;
			break;
		}
		// The place and the direction of this camera as the last one saw them.
		const FMatrix4 Move = Multiply(CameraToWorld, LastCamera);
		const double Distance = std::sqrt(Move.M[3][0] * Move.M[3][0] + Move.M[3][1] * Move.M[3][1] + Move.M[3][2] * Move.M[3][2]);
		if (Distance > CutDistance || Move.M[2][2] < 0.)
			Cut = true;
		const FMatrix4 ToPrevious = Multiply(FromClip, Multiply(LastCamera, ToDouble(Last.Projection)));
		FCamera Entry;
		for (int Row = 0; Row < 4; ++Row)
			for (int Column = 0; Column < 4; ++Column)
				Entry.ToPrevious[Row][Column] = float(ToPrevious.M[Row][Column]);
		Cameras.push_back(Entry);
	}
	if (Cut)
		Cameras.clear();

	const auto IsMain = [&](const FVulkanDrawCall& Call)
	{
		const FVulkanView& View = Frame.Views[Call.View];
		return std::any_of(Views.begin(), Views.end(), [&View](const FVulkanView& Main)
			{ return !memcmp(&View.Projection, &Main.Projection, sizeof(View.Projection)) && !memcmp(&View.WorldToCamera, &Main.WorldToCamera, sizeof(View.WorldToCamera)); });
	};
	std::map<uint64_t, std::vector<FDraw>> Current;
	for (size_t Index = 0; Index < Frame.DrawCalls.size(); ++Index)
	{
		const FVulkanDrawCall& Call = Frame.DrawCalls[Index];
		if (!Call.MotionKey || Call.Layer != 0 || Call.View < 0 || !Call.DepthWrite || !Call.IndexCount)
			continue;
		FDraw Draw{Call.MotionRevision, {}, Call.StreamStart, Call.VertexCount};
		memcpy(Draw.Local, Call.Local, sizeof(Draw.Local));
		Current[Call.MotionKey].push_back(Draw);
		const auto Found = Draws.find(Call.MotionKey);
		if (Cut || !PreviousVertices || Found == Draws.end())
			continue;
		// Of several with the same mesh the nearest one, if none stayed where it is.
		const FDraw* Best = nullptr;
		double BestDistance = 0.;
		bool Still = false;
		for (const FDraw& Last : Found->second)
		{
			if (Last.VertexCount != Draw.VertexCount)
				continue;
			double Distance = 0.;
			for (int Axis = 0; Axis < 3; ++Axis)
				Distance += std::pow(double(Last.Local[3][Axis]) - Draw.Local[3][Axis], 2.);
			if (Best && Distance > BestDistance)
				continue;
			const bool Same = !memcmp(Last.Local, Draw.Local, sizeof(Draw.Local));
			if (Best && Distance == BestDistance && !Same)
				continue;
			Best = &Last;
			BestDistance = Distance;
			Still = Same && Last.Revision == Draw.Revision;
		}
		if (Best && BestDistance < CutDistance * CutDistance && (!Still || !IsMain(Call)))
			Moving.push_back({Index, Best->FirstVertex});
	}
	Draws = std::move(Current);
	LastViews = Views;
	std::copy(LastJitter, LastJitter + 2, PreviousJitter);
	std::copy(Frame.Jitter, Frame.Jitter + 2, LastJitter);
}

VkPipeline FVulkanMotion::GetPipeline(const FVulkanDrawCall& Call)
{
	VkPipeline& Pipeline = Pipelines[std::make_tuple(Call.Topology, Call.CullMode, Call.DepthBias)];
	if (Pipeline != VK_NULL_HANDLE)
		return Pipeline;
	VkShaderModule Modules[2] = {};
	VkResult Result = VK_SUCCESS;
	for (int Index = 0; Index < 2 && Result == VK_SUCCESS; ++Index)
	{
		VkShaderModuleCreateInfo ShaderInfo{};
		ShaderInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
		ShaderInfo.codeSize = Index ? MotionFragSpv_len : MotionVertSpv_len;
		ShaderInfo.pCode = (const uint32_t*)(Index ? MotionFragSpv : MotionVertSpv);
		Result = vkCreateShaderModule(Device, &ShaderInfo, nullptr, &Modules[Index]);
	}
	VkPipelineShaderStageCreateInfo Stages[2]{};
	for (int Index = 0; Index < 2; ++Index)
	{
		Stages[Index].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
		Stages[Index].stage = Index ? VK_SHADER_STAGE_FRAGMENT_BIT : VK_SHADER_STAGE_VERTEX_BIT;
		Stages[Index].module = Modules[Index];
		Stages[Index].pName = "main";
	}
	const VkVertexInputBindingDescription Bindings[] = {{0, sizeof(FVulkanVertex), VK_VERTEX_INPUT_RATE_VERTEX}, {1, sizeof(FVulkanVertex), VK_VERTEX_INPUT_RATE_VERTEX}};
	const VkVertexInputAttributeDescription Attributes[] = {{0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 0}, {1, 1, VK_FORMAT_R32G32B32A32_SFLOAT, 0}};
	VkPipelineVertexInputStateCreateInfo VertexInput{};
	VertexInput.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
	VertexInput.vertexBindingDescriptionCount = 2;
	VertexInput.pVertexBindingDescriptions = Bindings;
	VertexInput.vertexAttributeDescriptionCount = 2;
	VertexInput.pVertexAttributeDescriptions = Attributes;
	VkPipelineInputAssemblyStateCreateInfo Assembly{};
	Assembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
	Assembly.topology = Call.Topology ? VK_PRIMITIVE_TOPOLOGY_LINE_LIST : VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
	VkPipelineViewportStateCreateInfo Viewport{};
	Viewport.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
	Viewport.viewportCount = 1;
	Viewport.scissorCount = 1;
	const VkPipelineRasterizationStateCreateInfo Raster = VulkanRasterState(Call.CullMode, Call.DepthBias);
	VkPipelineMultisampleStateCreateInfo Multisample{};
	Multisample.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
	Multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
	// Only where it is what the picture shows.
	VkPipelineDepthStencilStateCreateInfo DepthState{};
	DepthState.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
	DepthState.depthTestEnable = VK_TRUE;
	DepthState.depthCompareOp = VK_COMPARE_OP_EQUAL;
	VkPipelineColorBlendAttachmentState Blend{};
	Blend.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT;
	VkPipelineColorBlendStateCreateInfo BlendState{};
	BlendState.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
	BlendState.attachmentCount = 1;
	BlendState.pAttachments = &Blend;
	const VkDynamicState DynamicStates[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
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
	Info.layout = Layout;
	Info.renderPass = RenderPass;
	if (Result == VK_SUCCESS)
		Result = vkCreateGraphicsPipelines(Device, VK_NULL_HANDLE, 1, &Info, nullptr, &Pipeline);
	for (VkShaderModule Module : Modules)
		if (Module != VK_NULL_HANDLE)
			vkDestroyShaderModule(Device, Module, nullptr);
	if (Result != VK_SUCCESS)
	{
		Pipeline = VK_NULL_HANDLE;
		Error = "Motion pipeline failed with VkResult " + std::to_string(Result);
	}
	return Pipeline;
}

bool FVulkanMotion::Draw(VkCommandBuffer CommandBuffer, const FVulkanFrame& Frame, VkBuffer Vertices, VkBuffer PreviousVertices, VkBuffer Indices,
	VkExtent2D Window, float ScaleX, float ScaleY)
{
	if (Moving.empty())
		return true;
	vkCmdBindIndexBuffer(CommandBuffer, Indices, 0, VK_INDEX_TYPE_UINT32);
	const VkRect2D Scissor{{0, 0}, {uint32_t(std::lround(Window.width * ScaleX)), uint32_t(std::lround(Window.height * ScaleY))}};
	vkCmdSetScissor(CommandBuffer, 0, 1, &Scissor);
	for (const FMovingDraw& Draw : Moving)
	{
		const FVulkanDrawCall& Call = Frame.DrawCalls[Draw.Call];
		const VkPipeline Pipeline = GetPipeline(Call);
		if (Pipeline == VK_NULL_HANDLE)
			return false;
		const float* Area = Call.Viewport;
		if (Area[2] <= 0.f || Area[3] <= 0.f)
			continue;
		vkCmdBindPipeline(CommandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, Pipeline);
		const VkViewport Viewport{Area[0] * ScaleX, Area[1] * ScaleY, Area[2] * ScaleX, Area[3] * ScaleY, 0.f, 1.f};
		vkCmdSetViewport(CommandBuffer, 0, 1, &Viewport);
		const FMotionConstants Constants{{2.f * Frame.Jitter[0] / Area[2], -2.f * Frame.Jitter[1] / Area[3]},
			{2.f * PreviousJitter[0] / Area[2], -2.f * PreviousJitter[1] / Area[3]},
			{0.5f * Area[2] / Window.width, -0.5f * Area[3] / Window.height}};
		vkCmdPushConstants(CommandBuffer, Layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(Constants), &Constants);
		// Both start at the first vertex of the mesh, which the indices count from as well.
		const VkBuffer Buffers[] = {Vertices, PreviousVertices};
		const VkDeviceSize Offsets[] = {VkDeviceSize(Call.StreamStart) * sizeof(FVulkanVertex), VkDeviceSize(Draw.PreviousVertex) * sizeof(FVulkanVertex)};
		vkCmdBindVertexBuffers(CommandBuffer, 0, 2, Buffers, Offsets);
		vkCmdDrawIndexed(CommandBuffer, Call.IndexCount, 1, Call.FirstIndex, Call.FirstVertex - int32_t(Call.StreamStart), 0);
	}
	return true;
}
