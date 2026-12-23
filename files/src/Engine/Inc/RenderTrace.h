#pragma once

#include "Core.h"
#include <cstddef>
#include <cstdint>

struct FRenderTraceDraw
{
	const ANSICHAR* Material = nullptr;
	const ANSICHAR* Texture = nullptr;
	const ANSICHAR* Textures[8] = {};
	const FLOAT* Transform = nullptr;
	INT Primitive = 0;
	INT Pass = 0;
	INT Shader = -1;
	uint64_t VertexShader = 0;
	INT MaterialFlags = 0;
	INT Blend = 0;
	INT SourceBlend = -1;
	INT DestinationBlend = -1;
	INT BlendOperation = -1;
	INT DepthTest = 1;
	INT DepthWrite = 1;
	INT AlphaTest = 0;
	FLOAT AlphaRef = 0.f;
	INT ColorWrite = 1;
	INT CullMode = 0;
	INT StencilTest = 0;
	INT StencilCompare = 0;
	INT StencilReference = 0;
	INT Layer = 0;
	INT CombineOperation = -1;
	INT AlphaOperation = 0;
	INT ProjectionCount = 0;
	INT ProjectorMode = 0;
	FLOAT LightmapScale = 1.f;
	FLOAT OpacityScale = 1.f;
	FLOAT DistortionAmount = 0.f;
	FLOAT ShaderColor[4] = {1.f, 1.f, 1.f, 1.f};
	INT Viewport[4] = {};
	FLOAT Tint[4] = {1.f, 1.f, 1.f, 1.f};
	INT FirstIndex = 0;
	INT PrimitiveCount = 0;
	INT IndexCount = 0;
	INT SourceFirstIndex = 0;
	INT SourceIndexCount = 0;
	INT SourceFirstVertex = 0;
	INT SourceVertexCount = 0;
	INT FirstVertex = 0;
	INT VertexCount = 0;
	uint64_t VerticesHash = 0;
	uint64_t IndicesHash = 0;
	uint64_t SourceIndicesHash = 0;
	INT IndexMin = -1;
	INT IndexMax = -1;
	INT IndexOutOfRange = 0;
};

struct FRenderTraceDeviceState
{
	DWORD VertexShader = 0;
	DWORD TextureFactor = 0;
	DWORD Lighting = 0;
	DWORD ColorVertex = 0;
	DWORD DiffuseSource = 0;
	const FLOAT* World = nullptr;
	const FLOAT* View = nullptr;
	const FLOAT* Projection = nullptr;
};

namespace RenderTrace
{
	ENGINE_API bool Active();
	ENGINE_API void Start(const ANSICHAR* Filename);
	ENGINE_API void Shutdown();
	ENGINE_API uint64_t Hash(const void* Data, SIZE_T Bytes);
	ENGINE_API const ANSICHAR* NativeTexture(const void* Resource, INT Width, INT Height, INT Format);
	ENGINE_API void SourceRange(FRenderTraceDraw& Draw, UBOOL Indexed, INT FirstIndex, INT FirstVertex,
		INT IndexCount, INT VertexCount, INT VertexPoolOffset, INT IndexPoolOffset);
	ENGINE_API void BeginFrame(const ANSICHAR* Backend, INT ViewportFrame);
	ENGINE_API void EndFrame();
	ENGINE_API INT Draw(const FRenderTraceDraw& Draw);
	ENGINE_API void MaterialStage(INT Draw, INT Pass, INT Stage, const ANSICHAR* Texture,
		INT ColorOp, INT ColorArg0, INT ColorArg1, INT ColorArg2,
		INT AlphaOp, INT AlphaArg0, INT AlphaArg1, INT AlphaArg2,
		INT CoordinateIndex, INT CoordinateCount, const FLOAT* Transform);
	ENGINE_API void DeviceState(INT Draw, const FRenderTraceDeviceState& State);
	ENGINE_API void Stream(INT Draw, INT Stream, INT Stride, const ANSICHAR* Layout, const void* Data, SIZE_T Bytes);
}
