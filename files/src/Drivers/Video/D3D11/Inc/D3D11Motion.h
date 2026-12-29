#pragma once

#include "D3D11Library.h"

#include <cstdint>
#include <map>
#include <vector>

struct FD3D11DrawCall;
struct FD3D11Frame;
struct FD3D11View;

// Depth bias and culling have to be the same in every pass that compares with the depth of another.
D3D11_RASTERIZER_DESC D3D11RasterState(int CullMode, int DepthBias);

// Remembers the last frame to tell where everything in this one was, for the upscaling from several frames.
class FD3D11Motion
{
public:
	FD3D11Motion();
	~FD3D11Motion();
	FD3D11Motion(const FD3D11Motion&) = delete;
	FD3D11Motion& operator=(const FD3D11Motion&) = delete;

	bool Initialize(ID3D11Device* Device);
	// Finds the draw calls of Frame in the last one and keeps this one for the next. Views are the cameras of the
	// parts of the window. PreviousVertices tells that the vertices of the last frame are still there.
	void Update(const FD3D11Frame& Frame, const std::vector<FD3D11View>& Views, bool PreviousVertices);
	// The last frame showed another place, so nothing of it can be used.
	bool IsCut() const { return Cut; }
	struct FCamera
	{
		float ToPrevious[4][4];
	};
	// For each view.
	const std::vector<FCamera>& GetCameras() const { return Cameras; }
	// For everything that did not move by itself.
	ID3D11PixelShader* GetCameraShader() const { return CameraShader.Get(); }
	// Draws what did. Scale is the relation of the scene to the window. Leaves shaders and input layout behind.
	bool Draw(ID3D11DeviceContext* Commands, const FD3D11Frame& Frame, ID3D11Buffer* Vertices, ID3D11Buffer* PreviousVertices,
		int WindowWidth, int WindowHeight, float ScaleX, float ScaleY);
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
	ComPtr<ID3D11Device> Device;
	ComPtr<ID3D11PixelShader> CameraShader;
	ComPtr<ID3D11VertexShader> VertexShader;
	ComPtr<ID3D11PixelShader> PixelShader;
	ComPtr<ID3D11InputLayout> InputLayout;
	ComPtr<ID3D11Buffer> Constants;
	std::map<std::pair<int, int>, ComPtr<ID3D11RasterizerState>> RasterStates;	// By cull mode and depth bias.
	std::map<uint64_t, std::vector<FDraw>> Draws;
	std::vector<FD3D11View> LastViews;
	float LastJitter[2] = {};
	float PreviousJitter[2] = {};
	std::vector<FCamera> Cameras;
	std::vector<FMovingDraw> Moving;
	bool Cut = true;
	std::string Error;
};
