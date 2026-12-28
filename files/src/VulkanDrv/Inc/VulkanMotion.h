#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <tuple>
#include <vector>
#include <vulkan/vulkan.h>
#include "VulkanScene.h"

struct FVulkanDrawCall;
struct FVulkanFrame;

// Remembers the last frame to tell where everything in this one was, for the upscaling from several frames.
class FVulkanMotion
{
public:
	FVulkanMotion() = default;
	~FVulkanMotion() { Shutdown(); }
	FVulkanMotion(const FVulkanMotion&) = delete;
	FVulkanMotion& operator=(const FVulkanMotion&) = delete;

	bool Initialize(VkDevice Device, VkRenderPass RenderPass);
	void Shutdown();
	// Finds the draw calls of Frame in the last one and keeps this one for the next. Views are the cameras of the
	// parts of the window. PreviousVertices tells that the vertices of the last frame are still there.
	void Update(const FVulkanFrame& Frame, const std::vector<FVulkanView>& Views, bool PreviousVertices);
	// The last frame showed another place, so nothing of it can be used.
	bool IsCut() const { return Cut; }
	struct FCamera
	{
		float ToPrevious[4][4];
	};
	// For each view.
	const std::vector<FCamera>& GetCameras() const { return Cameras; }
	// Draws what moved by itself. Scale is the relation of the scene to the window.
	bool Draw(VkCommandBuffer CommandBuffer, const FVulkanFrame& Frame, VkBuffer Vertices, VkBuffer PreviousVertices, VkBuffer Indices,
		VkExtent2D Window, float ScaleX, float ScaleY);
	const char* GetError() const { return Error.c_str(); }

private:
	struct FDraw
	{
		uint64_t Revision;
		float Local[4][4];
		uint32_t FirstVertex;
		uint32_t VertexCount;
	};
	struct FMovingDraw
	{
		size_t Call;
		uint32_t PreviousVertex;
	};
	VkDevice Device = VK_NULL_HANDLE;
	VkRenderPass RenderPass = VK_NULL_HANDLE;
	VkPipelineLayout Layout = VK_NULL_HANDLE;
	std::map<std::tuple<int, int, int>, VkPipeline> Pipelines;	// By topology, cull mode and depth bias.
	std::map<uint64_t, std::vector<FDraw>> Draws;
	std::vector<FVulkanView> LastViews;
	float LastJitter[2] = {};
	float PreviousJitter[2] = {};
	std::vector<FCamera> Cameras;
	std::vector<FMovingDraw> Moving;
	bool Cut = true;
	std::string Error;

	VkPipeline GetPipeline(const FVulkanDrawCall& Call);
};
