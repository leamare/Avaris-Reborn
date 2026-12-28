// Runs the renderer tests written against FVulkanContext on the OpenGL ES executor.
#pragma once

#define private public
#include "OpenGLContext.h"
#undef private

class FGLESTestContext : public FOpenGLContext
{
public:
	bool Initialize(SDL_Window* InWindow)
	{
		Requested = false;
		return FOpenGLContext::Initialize(InWindow);
	}
	void RequestReadback() { Requested = true; }
	bool ReadPixels(std::vector<uint8_t>& Output)
	{
		return (Requested || Fail("Readback must be requested before rendering a frame")) && FOpenGLContext::ReadPixels(Output);
	}
	// Textures that are released stay for two frames anyway.
	void PreserveFrame(const FOpenGLFrame&) {}
	bool Present() { return Render(FOpenGLFrame()); }
	void BeginTargetBatch() {}
	bool ReadSceneSnapshot(std::vector<uint8_t>& Output)
	{
		GLuint Framebuffer = 0;
		glGenFramebuffers(1, &Framebuffer);
		glBindFramebuffer(GL_FRAMEBUFFER, Framebuffer);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, Snapshot, 0);
		Output.resize(size_t(SnapshotWidth) * SnapshotHeight * 4);
		glReadPixels(0, 0, SnapshotWidth, SnapshotHeight, GL_RGBA, GL_UNSIGNED_BYTE, Output.data());
		for (size_t Index = 0; Index < Output.size(); Index += 4)
			std::swap(Output[Index], Output[Index + 2]);
		glDeleteFramebuffers(1, &Framebuffer);
		return glGetError() == GL_NO_ERROR;
	}
	size_t GetTextureCount() const { return Textures.size(); }
	size_t GetPendingTextureCount() const { return PendingTextures.size(); }
	size_t GetDeferredTextureCount() const { return Released[0].size() + Released[1].size(); }

private:
	bool Requested = false;
};

// The tests name the Vulkan renderer's types and constants.
#define FVulkanContext FGLESTestContext
#define FVulkanSamplerState FOpenGLSamplerState
#define FVulkanTexture FOpenGLTexture
#define FVulkanVertex FOpenGLVertex
#define FVulkanDrawCall FOpenGLDrawCall
#define FVulkanFrame FOpenGLFrame
#define FVulkanView FOpenGLView
#define FVulkanSceneSettings FOpenGLSceneSettings
#define VulkanSaveBMP OpenGLSaveBMP
#define VulkanCombinerStep OpenGLCombinerStep
#define CubeCompatible Cube
#define VkFormat GLenum
#define VK_FORMAT_BC1_RGB_UNORM_BLOCK GL_COMPRESSED_RGB_S3TC_DXT1_EXT
#define VK_FORMAT_BC1_RGBA_UNORM_BLOCK GL_COMPRESSED_RGBA_S3TC_DXT1_EXT
#define VK_FORMAT_BC2_UNORM_BLOCK GL_COMPRESSED_RGBA_S3TC_DXT3_EXT
#define VK_FORMAT_BC3_UNORM_BLOCK GL_COMPRESSED_RGBA_S3TC_DXT5_EXT
#define VK_FILTER_NEAREST GL_NEAREST
#define VK_SAMPLER_MIPMAP_MODE_NEAREST GL_NEAREST
#define VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE GL_CLAMP_TO_EDGE
#define VK_COMPARE_OP_EQUAL GL_EQUAL
#define VK_STENCIL_OP_REPLACE GL_REPLACE
#define VMF_CubeSpecular OMF_CubeSpecular
#define VMF_DiffuseLighting2X OMF_DiffuseLighting2X
#define VMF_DynamicProjectorModulate OMF_DynamicProjectorModulate
#define VMF_MaskedAdd OMF_MaskedAdd
#define VMF_ParticleSubdivisionBlend OMF_ParticleSubdivisionBlend
#define VMF_ProjectorAlphaBlend OMF_ProjectorAlphaBlend
#define VMF_SelfIlluminationMask OMF_SelfIlluminationMask
#define VMF_Specular OMF_Specular
#define VMF_SpecularMaskDiffuse OMF_SpecularMaskDiffuse
#define VMF_StaticProjectorModulate OMF_StaticProjectorModulate
#define VMF_TerrainLayerTransparent OMF_TerrainLayerTransparent
// The context attributes have to be set before the window exists.
#undef SDL_WINDOW_VULKAN
#define SDL_WINDOW_VULKAN (FOpenGLContext::SetWindowAttributes(), SDL_WINDOW_OPENGL)
