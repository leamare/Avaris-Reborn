#include "FrameContext.h"

#include <SDL3/SDL.h>
#include <algorithm>
#include <cstring>
#include <limits>

bool VulkanSaveBMP(const char* Filename, int Width, int Height, const void* Pixels)
{
	if (!Filename || Width <= 0 || Height <= 0 || !Pixels)
		return false;
	SDL_Surface* Surface = SDL_CreateSurfaceFrom(Width, Height, SDL_PIXELFORMAT_BGRA32, const_cast<void*>(Pixels), Width * 4);
	if (!Surface)
		return false;
	const bool Result = SDL_SaveBMP(Surface, Filename);
	SDL_DestroySurface(Surface);
	return Result;
}

const FVulkanTexture* FFrameContext::CreateCompressedTexture(int Width, int Height, VkFormat Format, const void* Pixels, size_t Size, int Revision, const FVulkanSamplerState& SamplerState)
{
	if (Format != VK_FORMAT_BC1_RGB_UNORM_BLOCK && Format != VK_FORMAT_BC1_RGBA_UNORM_BLOCK && Format != VK_FORMAT_BC2_UNORM_BLOCK && Format != VK_FORMAT_BC3_UNORM_BLOCK)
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

const FVulkanTexture* FFrameContext::CreateTexture(int Width, int Height, const void* Pixels, size_t Size, int Revision, const FVulkanSamplerState& SamplerState)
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

const FVulkanTexture* FFrameContext::CreateCubeTexture(int Width, const std::array<std::vector<std::vector<uint8_t>>, 6>& FaceMips, int Revision,
	const FVulkanSamplerState& SamplerState)
{
	if (Width <= 0 || size_t(Width) > std::numeric_limits<size_t>::max() / size_t(Width) / 4)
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
		if (MipWidth > std::numeric_limits<size_t>::max() / MipWidth / 4)
		{
			Error = "Cubemap mip dimensions overflow";
			return nullptr;
		}
		MipSizes[Level] = MipWidth * MipWidth * 4;
		if (FaceBytes > std::numeric_limits<size_t>::max() - MipSizes[Level])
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
	if (FaceBytes > std::numeric_limits<size_t>::max() / FaceMips.size())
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

bool FFrameContext::AddTextureMips(const FVulkanTexture* Texture, const std::vector<std::vector<uint8_t>>& Mips)
{
	if (!Texture || Texture->RenderTarget || Texture->Image != VK_NULL_HANDLE || Texture->GLTexture || Mips.empty() || Mips[0].size() != Texture->Pixels.size())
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

bool FFrameContext::UpdateTexture(const FVulkanTexture* Texture, int Width, int Height, const void* Pixels, size_t Size, int Revision)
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

const FVulkanTexture* FFrameContext::CreateRenderTarget(int Width, int Height)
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

void FFrameContext::PaceFrame(SDL_Window* Window)
{
	const SDL_DisplayMode* Mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(Window));
	const double Rate = Mode && Mode->refresh_rate > 0.f ? Mode->refresh_rate : 60.0;
	const uint64_t Interval = static_cast<uint64_t>(SDL_NS_PER_SECOND / Rate);
	const uint64_t Now = SDL_GetTicksNS();
	if (NextFrameTime + Interval < Now)
		NextFrameTime = Now;
	else if (NextFrameTime > Now)
		SDL_DelayPrecise(NextFrameTime - Now);
	NextFrameTime += Interval;
}
