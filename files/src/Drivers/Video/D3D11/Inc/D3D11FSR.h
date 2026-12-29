#pragma once

#include "D3D11Library.h"

#include <cstdint>
#include <memory>

// FSR 3 (src/ThirdParty/FidelityFX) on Direct3D 11: puts the picture together from this frame and the ones before it, which smooths
// edges and brings back detail that a lower resolution lost.
class FD3D11Upscaler
{
public:
	struct FSize
	{
		int RenderWidth = 0, RenderHeight = 0;
		int OutputWidth = 0, OutputHeight = 0;
	};
	struct FFrame
	{
		ID3D11ShaderResourceView* Color = nullptr;
		ID3D11ShaderResourceView* Depth = nullptr;
		ID3D11ShaderResourceView* Motion = nullptr;		// To the place in the last frame, in parts of the picture.
		ID3D11ShaderResourceView* Reactive = nullptr;	// How much of a pixel is transparent and has no depth or motion of its own.
		float Jitter[2] = {};
		float Near = 1.f;
		float Far = 1000.f;
		float FieldOfView = 1.f;	// Vertical, in radians.
		float Milliseconds = 16.f;	// Since the last frame.
		bool Reset = false;			// The last frame showed something else.
	};

	FD3D11Upscaler();
	~FD3D11Upscaler();
	static bool IsSupported(ID3D11Device* Device, std::string& Error);
	// Compiles the shaders the first time, which takes a while.
	bool Initialize(ID3D11Device* Device, ID3D11DeviceContext* Commands, const FSize& Size);
	// Keeps the shaders.
	void Shutdown();
	// Leaves no compute shader resources bound.
	bool Dispatch(const FFrame& Frame);
	ID3D11ShaderResourceView* GetOutput() const;
	const char* GetError() const;
	// Where the camera has to point in the frame, in pixels of the scene.
	static void GetJitter(uint32_t FrameIndex, int RenderWidth, int OutputWidth, float Jitter[2]);

private:
	struct FShaders;
	struct FBackend;
	std::unique_ptr<FShaders> Shaders;
	std::unique_ptr<FBackend> Backend;
	std::string Error;
};
