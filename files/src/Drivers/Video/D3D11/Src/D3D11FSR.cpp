#include "D3D11FSR.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iterator>
#include <thread>
#include <vector>

#include <d3d11_3.h>
#include <FidelityFX/host/ffx_fsr3upscaler.h>

#include "HLSLFSRAccumulate.h"
#include "HLSLFSRLumaInstability.h"
#include "HLSLFSRLumaPyramid.h"
#include "HLSLFSRPrepareInputs.h"
#include "HLSLFSRPrepareReactivity.h"
#include "HLSLFSRRCAS.h"
#include "HLSLFSRShadingChange.h"
#include "HLSLFSRShadingChangePyramid.h"

static constexpr size_t MaxConstants = 1024;	// Bytes in one buffer.
static constexpr size_t MaxConstantBuffers = 32;	// In a frame.
static constexpr float UnitsToMeters = 0.02f;
static constexpr float Sharpness = 0.4f;

struct FBinding
{
	UINT Slot;
	std::string Name;
};

struct FPipeline
{
	ComPtr<ID3D11ComputeShader> Shader;
	std::vector<FBinding> Sampled;
	std::vector<FBinding> Storage;
	std::vector<FBinding> Constants;
	std::string Error;
};

struct FD3D11Upscaler::FShaders
{
	FPipeline Pipelines[FFX_FSR3UPSCALER_PASS_COUNT];	// Those that are not used here have no shader.

	bool Compile(ID3D11Device* Device, std::string& Error);
};

static const struct
{
	FfxFsr3UpscalerPass Pass;
	const unsigned char* Source;
	unsigned int Size;
	UINT Flags;
} Passes[] =
{
	{FFX_FSR3UPSCALER_PASS_PREPARE_INPUTS, HLSLFSRPrepareInputs, HLSLFSRPrepareInputs_len, D3DCOMPILE_OPTIMIZATION_LEVEL3},
	{FFX_FSR3UPSCALER_PASS_LUMA_PYRAMID, HLSLFSRLumaPyramid, HLSLFSRLumaPyramid_len, D3DCOMPILE_OPTIMIZATION_LEVEL3},
	{FFX_FSR3UPSCALER_PASS_SHADING_CHANGE_PYRAMID, HLSLFSRShadingChangePyramid, HLSLFSRShadingChangePyramid_len, D3DCOMPILE_OPTIMIZATION_LEVEL3},
	{FFX_FSR3UPSCALER_PASS_SHADING_CHANGE, HLSLFSRShadingChange, HLSLFSRShadingChange_len, D3DCOMPILE_OPTIMIZATION_LEVEL3},
	{FFX_FSR3UPSCALER_PASS_PREPARE_REACTIVITY, HLSLFSRPrepareReactivity, HLSLFSRPrepareReactivity_len, D3DCOMPILE_OPTIMIZATION_LEVEL3},
	{FFX_FSR3UPSCALER_PASS_LUMA_INSTABILITY, HLSLFSRLumaInstability, HLSLFSRLumaInstability_len, D3DCOMPILE_OPTIMIZATION_LEVEL3},
	{FFX_FSR3UPSCALER_PASS_ACCUMULATE_SHARPEN, HLSLFSRAccumulate, HLSLFSRAccumulate_len, D3DCOMPILE_OPTIMIZATION_LEVEL3},
	{FFX_FSR3UPSCALER_PASS_RCAS, HLSLFSRRCAS, HLSLFSRRCAS_len, D3DCOMPILE_OPTIMIZATION_LEVEL3},
};

// The SDK finds its resources by the names in the shaders.
static bool CompilePipeline(ID3D11Device* Device, const unsigned char* Source, size_t Size, UINT Flags, FPipeline& Result)
{
	ComPtr<ID3DBlob> Code;
	ComPtr<ID3D11ShaderReflection> Reflection;
	D3D11_SHADER_DESC Description{};
	if (!FD3D11Compiler::Compile(Source, Size, "CS", "cs_5_0", Code, Result.Error, nullptr, Flags) ||
		!D3D11Check(Device->CreateComputeShader(Code->GetBufferPointer(), Code->GetBufferSize(), nullptr, Result.Shader.Receive()),
			"CreateComputeShader FSR", Result.Error) ||
		!D3D11Check(FD3D11Compiler::Reflect(Code.Get(), __uuidof(ID3D11ShaderReflection), (void**)Reflection.Receive()), "D3DReflect FSR", Result.Error) ||
		!D3D11Check(Reflection->GetDesc(&Description), "ID3D11ShaderReflection::GetDesc", Result.Error))
		return false;
	for (UINT Index = 0; Index < Description.BoundResources; ++Index)
	{
		D3D11_SHADER_INPUT_BIND_DESC Binding{};
		if (!D3D11Check(Reflection->GetResourceBindingDesc(Index, &Binding), "GetResourceBindingDesc FSR", Result.Error))
			return false;
		const FBinding Named{Binding.BindPoint, Binding.Name};
		if (Binding.Type == D3D_SIT_CBUFFER)
			Result.Constants.push_back(Named);
		else if (Binding.Type == D3D_SIT_TEXTURE)
			Result.Sampled.push_back(Named);
		else if (Binding.Type == D3D_SIT_UAV_RWTYPED)
			Result.Storage.push_back(Named);
	}
	return true;
}

bool FD3D11Upscaler::FShaders::Compile(ID3D11Device* Device, std::string& Error)
{
	// All at once, the longest takes about a second.
	std::vector<std::thread> Threads;
	for (const auto& Pass : Passes)
		Threads.emplace_back([&] { CompilePipeline(Device, Pass.Source, Pass.Size, Pass.Flags, Pipelines[Pass.Pass]); });
	for (std::thread& Thread : Threads)
		Thread.join();
	for (const auto& Pass : Passes)
		if (!Pipelines[Pass.Pass].Error.empty())
		{
			Error = Pipelines[Pass.Pass].Error;
			return false;
		}
	return true;
}

struct FD3D11Upscaler::FBackend
{
	struct FTexture
	{
		ComPtr<ID3D11Texture2D> Texture;	// None for the pictures of the scene.
		ComPtr<ID3D11ShaderResourceView> View;
		std::vector<ComPtr<ID3D11UnorderedAccessView>> Mips;
		FfxResourceDescription Description{};
	};

	ComPtr<ID3D11Device> Device;
	ComPtr<ID3D11DeviceContext> Commands;
	const FShaders* Shaders = nullptr;
	FSize Size;
	FfxFsr3UpscalerContext Context;
	bool ContextCreated = false;
	std::vector<std::unique_ptr<FTexture>> Textures;	// By the index the SDK has for them, 0 is none.
	std::vector<FfxGpuJobDescription> Jobs;
	int Color = 0, Depth = 0, Motion = 0, Reactive = 0;
	int DilatedDepth = 0, DilatedMotion = 0, NearestDepth = 0, Output = 0;
	ComPtr<ID3D11SamplerState> Samplers[2];		// Point and linear, as in s0 and s1 of the shaders.
	ComPtr<ID3D11Buffer> Constants[2];
	alignas(16) uint8_t ConstantData[MaxConstantBuffers][MaxConstants];
	size_t ConstantsUsed = 0;
	std::string Error;

	bool Check(HRESULT Result, const char* Stage) { return D3D11Check(Result, Stage, Error); }
	~FBackend();
	bool Create();
	int CreateTexture(const FfxCreateResourceDescription& Description);
	int AddPicture(FfxSurfaceFormat Format);
	void Clear(const FTexture& Texture, const float Color[4]);
	void Execute();
	FfxResource GetResource(int Index) const;
	FfxInterface GetInterface();
};

static DXGI_FORMAT GetFormat(FfxSurfaceFormat Format)
{
	switch (Format)
	{
	case FFX_SURFACE_FORMAT_R32G32B32A32_FLOAT: return DXGI_FORMAT_R32G32B32A32_FLOAT;
	case FFX_SURFACE_FORMAT_R16G16B16A16_FLOAT: return DXGI_FORMAT_R16G16B16A16_FLOAT;
	case FFX_SURFACE_FORMAT_R32G32_FLOAT: return DXGI_FORMAT_R32G32_FLOAT;
	case FFX_SURFACE_FORMAT_R16G16_FLOAT: return DXGI_FORMAT_R16G16_FLOAT;
	case FFX_SURFACE_FORMAT_R8G8B8A8_UNORM: return DXGI_FORMAT_R8G8B8A8_UNORM;
	case FFX_SURFACE_FORMAT_R32_FLOAT: return DXGI_FORMAT_R32_FLOAT;
	case FFX_SURFACE_FORMAT_R32_UINT: return DXGI_FORMAT_R32_UINT;
	case FFX_SURFACE_FORMAT_R16_FLOAT: return DXGI_FORMAT_R16_FLOAT;
	case FFX_SURFACE_FORMAT_R16_SNORM: return DXGI_FORMAT_R16_SNORM;
	case FFX_SURFACE_FORMAT_R8_UNORM: return DXGI_FORMAT_R8_UNORM;
	default: return DXGI_FORMAT_UNKNOWN;
	}
}

// 0 without success.
int FD3D11Upscaler::FBackend::CreateTexture(const FfxCreateResourceDescription& Description)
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
	D3D11_TEXTURE2D_DESC Info{};
	Info.Width = Width;
	Info.Height = Height;
	Info.MipLevels = Texture.Description.mipCount;
	Info.ArraySize = 1;
	Info.Format = GetFormat(Texture.Description.format);
	Info.SampleDesc.Count = 1;
	Info.BindFlags = D3D11_BIND_SHADER_RESOURCE | (Storage ? D3D11_BIND_UNORDERED_ACCESS : 0);
	const FfxResourceInitData& Data = Description.initData;
	std::vector<uint8_t> Value;
	D3D11_SUBRESOURCE_DATA Content{};
	if (Data.type == FFX_RESOURCE_INIT_DATA_TYPE_BUFFER)
		Content.pSysMem = Data.buffer;
	else if (Data.type == FFX_RESOURCE_INIT_DATA_TYPE_VALUE)
	{
		Value.assign(Data.size, Data.value);
		Content.pSysMem = Value.data();
	}
	Content.SysMemPitch = UINT(Data.size / Height);
	const bool HasContent = Content.pSysMem && Info.MipLevels == 1;
	if (!Check(Device->CreateTexture2D(&Info, HasContent ? &Content : nullptr, Texture.Texture.Receive()), "CreateTexture2D FSR") ||
		!Check(Device->CreateShaderResourceView(Texture.Texture.Get(), nullptr, Texture.View.Receive()), "CreateShaderResourceView FSR"))
		return 0;
	for (UINT Mip = 0; Storage && Mip < Info.MipLevels; ++Mip)
	{
		D3D11_UNORDERED_ACCESS_VIEW_DESC View{};
		View.Format = Info.Format;
		View.ViewDimension = D3D11_UAV_DIMENSION_TEXTURE2D;
		View.Texture2D.MipSlice = Mip;
		Texture.Mips.emplace_back();
		if (!Check(Device->CreateUnorderedAccessView(Texture.Texture.Get(), &View, Texture.Mips.back().Receive()), "CreateUnorderedAccessView FSR"))
			return 0;
	}
	if (!HasContent)
	{
		// The last frame that these are supposed to hold.
		const float Nothing[4] = {};
		Clear(Texture, Nothing);
	}
	return int(Textures.size()) - 1;
}

// One that the scene renders into. The view comes with each frame.
int FD3D11Upscaler::FBackend::AddPicture(FfxSurfaceFormat Format)
{
	Textures.push_back(std::make_unique<FTexture>());
	FfxResourceDescription& Description = Textures.back()->Description;
	Description.type = FFX_RESOURCE_TYPE_TEXTURE2D;
	Description.format = Format;
	Description.width = Size.RenderWidth;
	Description.height = Size.RenderHeight;
	Description.depth = 1;
	Description.mipCount = 1;
	return int(Textures.size()) - 1;
}

void FD3D11Upscaler::FBackend::Clear(const FTexture& Texture, const float Color[4])
{
	UINT Bits[4];
	memcpy(Bits, Color, sizeof(Bits));
	for (const ComPtr<ID3D11UnorderedAccessView>& Mip : Texture.Mips)
		if (Texture.Description.format == FFX_SURFACE_FORMAT_R32_UINT)
			Commands->ClearUnorderedAccessViewUint(Mip.Get(), Bits);
		else
			Commands->ClearUnorderedAccessViewFloat(Mip.Get(), Color);
}

FfxResource FD3D11Upscaler::FBackend::GetResource(int Index) const
{
	FfxResource Resource{};
	Resource.resource = Textures[Index].get();
	Resource.description = Textures[Index]->Description;
	Resource.state = FFX_RESOURCE_STATE_COMPUTE_READ;
	return Resource;
}

void FD3D11Upscaler::FBackend::Execute()
{
	ID3D11SamplerState* const States[] = {Samplers[0].Get(), Samplers[1].Get()};
	Commands->CSSetSamplers(0, 2, States);
	for (const FfxGpuJobDescription& Job : Jobs)
	{
		if (Job.jobType == FFX_GPU_JOB_CLEAR_FLOAT)
		{
			Clear(*Textures[Job.clearJobDescriptor.target.internalIndex], Job.clearJobDescriptor.color);
			continue;
		}
		const FfxComputeJobDescription& Compute = Job.computeJobDescriptor;
		const FPipeline& Pipeline = *(const FPipeline*)Compute.pipeline.pipeline;
		for (size_t Index = 0; Index < Pipeline.Constants.size(); ++Index)
		{
			ID3D11Buffer* const Buffer = Constants[Index].Get();
			Commands->UpdateSubresource(Buffer, 0, nullptr, Compute.cbs[Index].data, 0, 0);
			Commands->CSSetConstantBuffers(Pipeline.Constants[Index].Slot, 1, &Buffer);
		}
		ID3D11ShaderResourceView* Views[D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT] = {};
		ID3D11UnorderedAccessView* Targets[D3D11_1_UAV_SLOT_COUNT] = {};
		UINT ViewCount = 0, TargetCount = 0;
		for (size_t Index = 0; Index < Pipeline.Sampled.size(); ++Index)
		{
			Views[Pipeline.Sampled[Index].Slot] = Textures[Compute.srvTextures[Index].resource.internalIndex]->View.Get();
			ViewCount = std::max(ViewCount, Pipeline.Sampled[Index].Slot + 1);
		}
		for (size_t Index = 0; Index < Pipeline.Storage.size(); ++Index)
		{
			// Of a small picture there are fewer mips than the shaders have places for, and those are not written.
			const FTexture& Texture = *Textures[Compute.uavTextures[Index].resource.internalIndex];
			const size_t Mip = Compute.uavTextures[Index].mip;
			Targets[Pipeline.Storage[Index].Slot] = Mip < Texture.Mips.size() ? Texture.Mips[Mip].Get() : nullptr;
			TargetCount = std::max(TargetCount, Pipeline.Storage[Index].Slot + 1);
		}
		Commands->CSSetShader(Pipeline.Shader.Get(), nullptr, 0);
		Commands->CSSetUnorderedAccessViews(0, TargetCount, Targets, nullptr);
		Commands->CSSetShaderResources(0, ViewCount, Views);
		Commands->Dispatch(Compute.dimensions[0], Compute.dimensions[1], Compute.dimensions[2]);
		// What one writes the next one reads.
		std::fill(std::begin(Views), std::end(Views), nullptr);
		std::fill(std::begin(Targets), std::end(Targets), nullptr);
		Commands->CSSetShaderResources(0, ViewCount, Views);
		Commands->CSSetUnorderedAccessViews(0, TargetCount, Targets, nullptr);
	}
	Jobs.clear();
}

FfxInterface FD3D11Upscaler::FBackend::GetInterface()
{
	FfxInterface Interface{};
	Interface.scratchBuffer = this;
	Interface.scratchBufferSize = sizeof(*this);
	Interface.device = Device.Get();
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
		if (Size > MaxConstants || Backend.ConstantsUsed == MaxConstantBuffers)
			return FFX_ERROR_OUT_OF_MEMORY;
		uint8_t* const Target = Backend.ConstantData[Backend.ConstantsUsed++];
		memcpy(Target, Data, Size);
		Constants->data = (uint32_t*)Target;
		Constants->num32BitEntries = Size / 4;
		return FFX_OK;
	};
	Interface.fpCreatePipeline = [](FfxInterface* Self, FfxEffect, FfxPass Pass, uint32_t, const FfxPipelineDescription*, FfxUInt32,
		FfxPipelineState* State) -> FfxErrorCode
	{
		*State = FfxPipelineState();
		State->passId = Pass;
		const FPipeline& Pipeline = ((FBackend*)Self->scratchBuffer)->Shaders->Pipelines[Pass];
		if (!Pipeline.Shader)
			return FFX_OK;
		State->pipeline = (FfxPipeline)&Pipeline;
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
		Bind(Pipeline.Sampled, State->srvTextureBindings, State->srvTextureCount);
		Bind(Pipeline.Storage, State->uavTextureBindings, State->uavTextureCount);
		Bind(Pipeline.Constants, State->constantBufferBindings, State->constCount);
		return FFX_OK;
	};
	Interface.fpDestroyPipeline = [](FfxInterface*, FfxPipelineState*, FfxUInt32) -> FfxErrorCode { return FFX_OK; };
	Interface.fpScheduleGpuJob = [](FfxInterface* Self, const FfxGpuJobDescription* Description) -> FfxErrorCode
	{
		if (Description->jobType == FFX_GPU_JOB_DISCARD)
			return FFX_OK;
		if (Description->jobType != FFX_GPU_JOB_CLEAR_FLOAT &&
			(Description->jobType != FFX_GPU_JOB_COMPUTE || !Description->computeJobDescriptor.pipeline.pipeline))
			return FFX_ERROR_INVALID_ARGUMENT;
		((FBackend*)Self->scratchBuffer)->Jobs.push_back(*Description);
		return FFX_OK;
	};
	Interface.fpExecuteGpuJobs = [](FfxInterface* Self, FfxCommandList, FfxUInt32) -> FfxErrorCode
	{
		((FBackend*)Self->scratchBuffer)->Execute();
		return FFX_OK;
	};
	return Interface;
}

bool FD3D11Upscaler::FBackend::Create()
{
	for (int Index = 0; Index < 2; ++Index)
	{
		D3D11_SAMPLER_DESC Info{};
		Info.Filter = Index ? D3D11_FILTER_MIN_MAG_MIP_LINEAR : D3D11_FILTER_MIN_MAG_MIP_POINT;
		Info.AddressU = Info.AddressV = Info.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
		Info.ComparisonFunc = D3D11_COMPARISON_NEVER;
		Info.MaxLOD = D3D11_FLOAT32_MAX;
		if (!Check(Device->CreateSamplerState(&Info, Samplers[Index].Receive()), "CreateSamplerState FSR"))
			return false;
	}
	for (ComPtr<ID3D11Buffer>& Buffer : Constants)
	{
		const D3D11_BUFFER_DESC Info{MaxConstants, D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0};
		if (!Check(Device->CreateBuffer(&Info, nullptr, Buffer.Receive()), "CreateBuffer FSR"))
			return false;
	}

	Textures.push_back(nullptr);
	Color = AddPicture(FFX_SURFACE_FORMAT_R8G8B8A8_UNORM);
	Depth = AddPicture(FFX_SURFACE_FORMAT_R32_FLOAT);
	Motion = AddPicture(FFX_SURFACE_FORMAT_R16G16_FLOAT);
	Reactive = AddPicture(FFX_SURFACE_FORMAT_R8_UNORM);
	FfxFsr3UpscalerContextDescription Description{};
	Description.maxRenderSize = {uint32_t(Size.RenderWidth), uint32_t(Size.RenderHeight)};
	Description.maxUpscaleSize = {uint32_t(Size.OutputWidth), uint32_t(Size.OutputHeight)};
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
	OutputDescription.resourceDescription.width = Size.OutputWidth;
	OutputDescription.resourceDescription.height = Size.OutputHeight;
	return (DilatedDepth = CreateTexture(Shared.dilatedDepth)) != 0 && (DilatedMotion = CreateTexture(Shared.dilatedMotionVectors)) != 0 &&
		(NearestDepth = CreateTexture(Shared.reconstructedPrevNearestDepth)) != 0 && (Output = CreateTexture(OutputDescription)) != 0;
}

FD3D11Upscaler::FBackend::~FBackend()
{
	if (ContextCreated)
		ffxFsr3UpscalerContextDestroy(&Context);
}

FD3D11Upscaler::FD3D11Upscaler() = default;

FD3D11Upscaler::~FD3D11Upscaler() = default;

bool FD3D11Upscaler::IsSupported(ID3D11Device* Device, std::string& Error)
{
	D3D11_FEATURE_DATA_D3D11_OPTIONS2 Options{};
	if (Device->GetFeatureLevel() < D3D_FEATURE_LEVEL_11_1)
		Error = "it needs feature level 11_1";
	else if (FAILED(Device->CheckFeatureSupport(D3D11_FEATURE_D3D11_OPTIONS2, &Options, sizeof(Options))) || !Options.TypedUAVLoadAdditionalFormats)
		Error = "the driver does not read all formats in compute shaders";
	else
		return true;
	return false;
}

bool FD3D11Upscaler::Initialize(ID3D11Device* Device, ID3D11DeviceContext* Commands, const FSize& Size)
{
	Shutdown();
	Error.clear();
	if (!Shaders)
	{
		Shaders = std::make_unique<FShaders>();
		if (!Shaders->Compile(Device, Error))
		{
			Shaders.reset();
			return false;
		}
	}
	Backend = std::make_unique<FBackend>();
	Device->AddRef();
	*Backend->Device.Receive() = Device;
	Commands->AddRef();
	*Backend->Commands.Receive() = Commands;
	Backend->Shaders = Shaders.get();
	Backend->Size = Size;
	if (Backend->Create())
		return true;
	Error = Backend->Error;
	Shutdown();
	return false;
}

void FD3D11Upscaler::Shutdown()
{
	Backend.reset();
}

bool FD3D11Upscaler::Dispatch(const FFrame& Frame)
{
	FBackend& Data = *Backend;
	const auto SetPicture = [&Data](int Index, ID3D11ShaderResourceView* View)
	{
		View->AddRef();
		*Data.Textures[Index]->View.Receive() = View;
	};
	SetPicture(Data.Color, Frame.Color);
	SetPicture(Data.Depth, Frame.Depth);
	SetPicture(Data.Motion, Frame.Motion);
	SetPicture(Data.Reactive, Frame.Reactive);
	Data.ConstantsUsed = 0;
	const FSize& Size = Data.Size;
	FfxFsr3UpscalerDispatchDescription Description{};
	Description.commandList = Data.Commands.Get();
	Description.color = Data.GetResource(Data.Color);
	Description.depth = Data.GetResource(Data.Depth);
	Description.motionVectors = Data.GetResource(Data.Motion);
	Description.reactive = Data.GetResource(Data.Reactive);
	Description.dilatedDepth = Data.GetResource(Data.DilatedDepth);
	Description.dilatedMotionVectors = Data.GetResource(Data.DilatedMotion);
	Description.reconstructedPrevNearestDepth = Data.GetResource(Data.NearestDepth);
	Description.output = Data.GetResource(Data.Output);
	Description.jitterOffset = {Frame.Jitter[0], Frame.Jitter[1]};
	Description.motionVectorScale = {float(Size.RenderWidth), float(Size.RenderHeight)};
	Description.renderSize = {uint32_t(Size.RenderWidth), uint32_t(Size.RenderHeight)};
	Description.upscaleSize = {uint32_t(Size.OutputWidth), uint32_t(Size.OutputHeight)};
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
	if (Result == FFX_OK)
		return true;
	Error = "ffxFsr3UpscalerContextDispatch failed with " + std::to_string(unsigned(Result));
	return false;
}

ID3D11ShaderResourceView* FD3D11Upscaler::GetOutput() const
{
	return Backend->Textures[Backend->Output]->View.Get();
}

const char* FD3D11Upscaler::GetError() const
{
	return Error.c_str();
}

void FD3D11Upscaler::GetJitter(uint32_t FrameIndex, int RenderWidth, int OutputWidth, float Jitter[2])
{
	const int32_t Phases = std::max(ffxFsr3UpscalerGetJitterPhaseCount(RenderWidth, OutputWidth), 1);
	ffxFsr3UpscalerGetJitterOffset(&Jitter[0], &Jitter[1], int32_t(FrameIndex % uint32_t(Phases)), Phases);
}
