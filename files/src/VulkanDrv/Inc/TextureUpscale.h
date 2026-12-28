// Doubles the resolution of textures with the edge adaptive filter of AMD FidelityFX Super Resolution 1
// (see TextureFilter.glsl). Used by the Vulkan, OpenGL and Direct3D 11 renderers.
#pragma once

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>

enum class ETextureEncoding { RGBA8, BC1, BC1Alpha, BC2, BC3, BC7 };

struct FTextureUpscaleJob
{
	int Width = 0;
	int Height = 0;
	ETextureEncoding Encoding = ETextureEncoding::RGBA8;
	ETextureEncoding Result = ETextureEncoding::BC7; // Or RGBA8.
	bool WrapU = true;
	bool WrapV = true;
	// Largest level first. The upscaled level is put in front.
	std::vector<std::vector<uint8_t>> Mips;
	// For the owner, to find out what the result belongs to.
	void* Source = nullptr;
	unsigned Id = 0;
	int Revision = 0;
};

void UpscaleTexture(FTextureUpscaleJob& Job);
// To RGBA8, blue first.
std::vector<uint8_t> DecodeTexture(const std::vector<uint8_t>& Data, int Width, int Height, ETextureEncoding Encoding);

// Upscales on threads of its own, so that a texture that turns up during a game costs no frame time.
class FTextureUpscaler
{
public:
	~FTextureUpscaler();
	void Add(FTextureUpscaleJob&& Job);
	bool Take(FTextureUpscaleJob& Job);
	// Forgets all jobs, those in progress included.
	void Clear();

private:
	void Work();

	std::mutex Mutex;
	std::condition_variable Wake;
	std::deque<FTextureUpscaleJob> Waiting;
	std::deque<FTextureUpscaleJob> Finished;
	std::vector<std::thread> Workers;
	size_t FinishedBytes = 0;
	unsigned Generation = 0;
	bool Stopping = false;
};
