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
	bool Present() { return Render(FVulkanFrame()); }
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

#define FVulkanContext FGLESTestContext
#undef SDL_WINDOW_VULKAN
// The context attributes have to be set before the window exists.
#define SDL_WINDOW_VULKAN (FOpenGLContext::SetWindowAttributes(), SDL_WINDOW_OPENGL)
