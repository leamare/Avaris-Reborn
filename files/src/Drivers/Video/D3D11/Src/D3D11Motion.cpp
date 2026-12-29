#include "D3D11Motion.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "D3D11Frame.h"
#include "HLSLMotion.h"

// A camera that gets further than this within a frame, or turns by more than a right angle, starts a new picture.
static constexpr double CutDistance = 512.;

// DrawParameters in Motion.hlsl.
struct FMotionConstants
{
	float Jitter[2];
	float PreviousJitter[2];
	float Scale[2];
	float Padding[2];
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

FD3D11Motion::FD3D11Motion() = default;

FD3D11Motion::~FD3D11Motion() = default;

bool FD3D11Motion::Initialize(ID3D11Device* InDevice)
{
	InDevice->AddRef();
	*Device.Receive() = InDevice;
	ComPtr<ID3DBlob> Vertex, Pixel, Camera;
	const D3D11_INPUT_ELEMENT_DESC Elements[] = {{"POSITION", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
		{"POSITION", 1, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 0, D3D11_INPUT_PER_VERTEX_DATA, 0}};
	const CD3D11_BUFFER_DESC Buffer(sizeof(FMotionConstants), D3D11_BIND_CONSTANT_BUFFER, D3D11_USAGE_DYNAMIC, D3D11_CPU_ACCESS_WRITE);
	return FD3D11Compiler::Compile(HLSLMotion, HLSLMotion_len, "CameraMain", "ps_5_0", Camera, Error) &&
		FD3D11Compiler::Compile(HLSLMotion, HLSLMotion_len, "VertexMain", "vs_5_0", Vertex, Error) &&
		FD3D11Compiler::Compile(HLSLMotion, HLSLMotion_len, "PixelMain", "ps_5_0", Pixel, Error) &&
		D3D11Check(Device->CreatePixelShader(Camera->GetBufferPointer(), Camera->GetBufferSize(), nullptr, CameraShader.Receive()), "CreatePixelShader camera", Error) &&
		D3D11Check(Device->CreateVertexShader(Vertex->GetBufferPointer(), Vertex->GetBufferSize(), nullptr, VertexShader.Receive()), "CreateVertexShader motion", Error) &&
		D3D11Check(Device->CreatePixelShader(Pixel->GetBufferPointer(), Pixel->GetBufferSize(), nullptr, PixelShader.Receive()), "CreatePixelShader motion", Error) &&
		D3D11Check(Device->CreateInputLayout(Elements, 2, Vertex->GetBufferPointer(), Vertex->GetBufferSize(), InputLayout.Receive()), "CreateInputLayout motion", Error) &&
		D3D11Check(Device->CreateBuffer(&Buffer, nullptr, Constants.Receive()), "CreateBuffer motion", Error);
}

void FD3D11Motion::Update(const FD3D11Frame& Frame, const std::vector<FD3D11View>& Views, bool PreviousVertices)
{
	Cameras.clear();
	Moving.clear();
	Cut = Views.size() != LastViews.size();
	for (size_t Index = 0; Index < Views.size() && !Cut; ++Index)
	{
		const FD3D11View& View = Views[Index];
		const FD3D11View& Last = LastViews[Index];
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

	const auto IsMain = [&](const FD3D11DrawCall& Call)
	{
		const FD3D11View& View = Frame.Views[Call.View];
		return std::any_of(Views.begin(), Views.end(), [&View](const FD3D11View& Main)
			{ return !memcmp(&View.Projection, &Main.Projection, sizeof(View.Projection)) && !memcmp(&View.WorldToCamera, &Main.WorldToCamera, sizeof(View.WorldToCamera)); });
	};
	std::map<uint64_t, std::vector<FDraw>> Current;
	for (size_t Index = 0; Index < Frame.DrawCalls.size(); ++Index)
	{
		const FD3D11DrawCall& Call = Frame.DrawCalls[Index];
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

bool FD3D11Motion::Draw(ID3D11DeviceContext* Commands, const FD3D11Frame& Frame, ID3D11Buffer* Vertices, ID3D11Buffer* PreviousVertices,
	int WindowWidth, int WindowHeight, float ScaleX, float ScaleY)
{
	if (Moving.empty())
		return true;
	Commands->IASetInputLayout(InputLayout.Get());
	Commands->VSSetShader(VertexShader.Get(), nullptr, 0);
	Commands->PSSetShader(PixelShader.Get(), nullptr, 0);
	ID3D11Buffer* const ConstantBuffer = Constants.Get();
	Commands->VSSetConstantBuffers(1, 1, &ConstantBuffer);
	Commands->PSSetConstantBuffers(1, 1, &ConstantBuffer);
	for (const FMovingDraw& Draw : Moving)
	{
		const FD3D11DrawCall& Call = Frame.DrawCalls[Draw.Call];
		const float* Area = Call.Viewport;
		if (Area[2] <= 0.f || Area[3] <= 0.f)
			continue;
		ComPtr<ID3D11RasterizerState>& Raster = RasterStates[{Call.CullMode, Call.DepthBias}];
		if (!Raster)
		{
			const D3D11_RASTERIZER_DESC Info = D3D11RasterState(Call.CullMode, Call.DepthBias);
			if (!D3D11Check(Device->CreateRasterizerState(&Info, Raster.Receive()), "CreateRasterizerState motion", Error))
				return false;
		}
		D3D11_MAPPED_SUBRESOURCE Mapped{};
		if (!D3D11Check(Commands->Map(ConstantBuffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &Mapped), "Map motion", Error))
			return false;
		const FMotionConstants Values = {{2.f * Frame.Jitter[0] / Area[2], -2.f * Frame.Jitter[1] / Area[3]},
			{2.f * PreviousJitter[0] / Area[2], -2.f * PreviousJitter[1] / Area[3]},
			{0.5f * Area[2] / WindowWidth, -0.5f * Area[3] / WindowHeight}};
		memcpy(Mapped.pData, &Values, sizeof(Values));
		Commands->Unmap(ConstantBuffer, 0);
		const D3D11_VIEWPORT Viewport = {Area[0] * ScaleX, Area[1] * ScaleY, Area[2] * ScaleX, Area[3] * ScaleY, 0.f, 1.f};
		Commands->RSSetViewports(1, &Viewport);
		Commands->RSSetState(Raster.Get());
		Commands->IASetPrimitiveTopology(Call.Topology ? D3D11_PRIMITIVE_TOPOLOGY_LINELIST : D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
		// Both start at the first vertex of the mesh, which the indices count from as well.
		ID3D11Buffer* const Buffers[] = {Vertices, PreviousVertices};
		const UINT Strides[] = {sizeof(FD3D11Vertex), sizeof(FD3D11Vertex)};
		const UINT Offsets[] = {UINT(Call.StreamStart * sizeof(FD3D11Vertex)), UINT(Draw.PreviousVertex * sizeof(FD3D11Vertex))};
		Commands->IASetVertexBuffers(0, 2, Buffers, Strides, Offsets);
		Commands->DrawIndexed(Call.IndexCount, Call.FirstIndex, Call.FirstVertex - INT(Call.StreamStart));
	}
	ID3D11Buffer* const Nothing = nullptr;
	const UINT Zero = 0;
	Commands->IASetVertexBuffers(1, 1, &Nothing, &Zero, &Zero);
	return true;
}
