#include "EnginePrivate.h"
#include "RenderTrace.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace
{
	struct FTraceState
	{
		FILE* File;
		INT NextFrame;
		INT Frame;
		INT Draw;
		INT EmittedDraws;
		INT FrameFilter;
		INT FrameEnabled;
		INT NativeCount;
		const void* NativeResources[256];
		ANSICHAR NativeNames[256][80];
		ANSICHAR MaterialFilter[160];
	};
	FTraceState* State = nullptr;
	INT Initialized = 0;

	void WriteString(FILE* File, const ANSICHAR* Value)
	{
		if (!Value)
			Value = "";
		std::fputc('"', File);
		for (const BYTE* Cursor = (const BYTE*)Value; *Cursor; ++Cursor)
		{
			switch (*Cursor)
			{
			case '"': std::fputs("\\\"", File); break;
			case '\\': std::fputs("\\\\", File); break;
			case '\n': std::fputs("\\n", File); break;
			case '\r': std::fputs("\\r", File); break;
			case '\t': std::fputs("\\t", File); break;
			default:
				if (*Cursor < 32)
					std::fprintf(File, "\\u%04x", *Cursor);
				else
					std::fputc(*Cursor, File);
			}
		}
		std::fputc('"', File);
	}

	void WriteFloat(FILE* File, FLOAT Value)
	{
		if (std::isfinite(Value))
			std::fprintf(File, "%.9g", Value);
		else
			std::fputs("null", File);
	}

	void EnsureStarted()
	{
		if (Initialized)
			return;
		Initialized = 1;
		FString Filename;
		if (Parse(appCmdLine(), TEXT("RENDERTRACE="), Filename) && Filename.Len())
			RenderTrace::Start(TCHAR_TO_ANSI(*Filename));
	}
}

bool RenderTrace::Active()
{
	EnsureStarted();
	return State && State->File;
}

void RenderTrace::Start(const ANSICHAR* Filename)
{
	Shutdown();
	Initialized = 1;
	if (!Filename || !*Filename)
		return;
	FILE* File = std::fopen(Filename, "wb");
	if (!File)
	{
		std::fprintf(stderr, "RenderTrace: cannot open '%s'\n", Filename);
		return;
	}
	State = (FTraceState*)std::calloc(1, sizeof(FTraceState));
	State->File = File;
	State->FrameFilter = -1;
	Parse(appCmdLine(), TEXT("TRACEFRAME="), State->FrameFilter);
	FString MaterialFilter;
	if (Parse(appCmdLine(), TEXT("TRACEMATERIAL="), MaterialFilter))
		std::strncpy(State->MaterialFilter, TCHAR_TO_ANSI(*MaterialFilter), sizeof(State->MaterialFilter) - 1);
}

void RenderTrace::Shutdown()
{
	if (State)
	{
		if (State->File)
			std::fclose(State->File);
		std::free(State);
		State = nullptr;
	}
}

uint64_t RenderTrace::Hash(const void* Data, SIZE_T Bytes)
{
	const BYTE* BytesData = (const BYTE*)Data;
	uint64_t Result = 14695981039346656037ull;
	for (SIZE_T Index = 0; Index < Bytes; ++Index)
	{
		Result ^= BytesData[Index];
		Result *= 1099511628211ull;
	}
	return Result;
}

const ANSICHAR* RenderTrace::NativeTexture(const void* Resource, INT Width, INT Height, INT Format)
{
	if (!Active() || !Resource)
		return "";
	for (INT Index = 0; Index < State->NativeCount; ++Index)
		if (State->NativeResources[Index] == Resource)
			return State->NativeNames[Index];
	if (State->NativeCount == 256)
		return "native/overflow";
	const INT Id = State->NativeCount++;
	State->NativeResources[Id] = Resource;
	std::snprintf(State->NativeNames[Id], sizeof(State->NativeNames[Id]), "native/%d/%dx%d/%d", Id, Width, Height, Format);
	return State->NativeNames[Id];
}

void RenderTrace::SourceRange(FRenderTraceDraw& Draw, UBOOL Indexed, INT FirstIndex, INT FirstVertex,
	INT IndexCount, INT VertexCount, INT VertexPoolOffset, INT IndexPoolOffset)
{
	Draw.SourceFirstIndex = FirstIndex - (Indexed ? IndexPoolOffset : VertexPoolOffset);
	Draw.SourceFirstVertex = FirstVertex - VertexPoolOffset;
	Draw.SourceIndexCount = Indexed ? IndexCount : 0;
	Draw.SourceVertexCount = VertexCount;
}

void RenderTrace::BeginFrame(const ANSICHAR* Backend, INT ViewportFrame)
{
	if (!Active())
		return;
	State->Frame = State->NextFrame++;
	State->Draw = 0;
	State->EmittedDraws = 0;
	State->FrameEnabled = State->FrameFilter < 0 || State->FrameFilter == State->Frame;
	if (!State->FrameEnabled)
		return;
	std::fprintf(State->File, "{\"event\":\"frame\",\"backend\":");
	WriteString(State->File, Backend);
	std::fprintf(State->File, ",\"frame\":%d,\"viewportFrame\":%d}\n", State->Frame, ViewportFrame);
}

void RenderTrace::EndFrame()
{
	if (!Active())
		return;
	if (!State->FrameEnabled)
		return;
	std::fprintf(State->File, "{\"event\":\"endFrame\",\"frame\":%d,\"draws\":%d}\n", State->Frame, State->EmittedDraws);
	std::fflush(State->File);
}

INT RenderTrace::Draw(const FRenderTraceDraw& Draw)
{
	if (!Active())
		return INDEX_NONE;
	const INT Id = State->Draw++;
	if (!State->FrameEnabled || (State->MaterialFilter[0] && (!Draw.Material || !std::strstr(Draw.Material, State->MaterialFilter))))
		return INDEX_NONE;
	++State->EmittedDraws;
	std::fprintf(State->File, "{\"event\":\"draw\",\"frame\":%d,\"draw\":%d,\"material\":", State->Frame, Id);
	WriteString(State->File, Draw.Material);
	std::fputs(",\"texture\":", State->File);
	WriteString(State->File, Draw.Texture);
	const ANSICHAR* TextureNames[8] = {"texture2", "maskTexture", "lightmapTexture", "specularTexture", "selfIlluminationTexture", "specularMaskTexture", "opacityTexture", "reflectionCubeTexture"};
	for (INT Index = 0; Index < 8; ++Index)
	{
		std::fprintf(State->File, ",\"%s\":", TextureNames[Index]);
		WriteString(State->File, Draw.Textures[Index]);
	}
	std::fprintf(State->File,
		",\"primitive\":%d,\"pass\":%d,\"shader\":%d,\"vertexShader\":\"%016llx\",\"materialFlags\":%d,\"blend\":%d,"
		"\"sourceBlend\":%d,\"destinationBlend\":%d,\"blendOperation\":%d,\"depthTest\":%d,\"depthWrite\":%d,"
		"\"alphaTest\":%d,\"alphaRef\":",
		Draw.Primitive, Draw.Pass, Draw.Shader, (unsigned long long)Draw.VertexShader, Draw.MaterialFlags, Draw.Blend,
		Draw.SourceBlend, Draw.DestinationBlend, Draw.BlendOperation, Draw.DepthTest, Draw.DepthWrite, Draw.AlphaTest);
	WriteFloat(State->File, Draw.AlphaRef);
	std::fprintf(State->File,
		",\"colorWrite\":%d,\"cullMode\":%d,\"stencilTest\":%d,\"stencilCompare\":%d,\"stencilReference\":%d,"
		"\"layer\":%d,\"combine\":%d,\"alphaOperation\":%d,\"projectionCount\":%d,\"projectorMode\":%d,"
		"\"lightmapScale\":",
		Draw.ColorWrite, Draw.CullMode, Draw.StencilTest, Draw.StencilCompare, Draw.StencilReference,
		Draw.Layer, Draw.CombineOperation, Draw.AlphaOperation, Draw.ProjectionCount, Draw.ProjectorMode);
	WriteFloat(State->File, Draw.LightmapScale);
	std::fputs(",\"opacityScale\":", State->File);
	WriteFloat(State->File, Draw.OpacityScale);
	std::fputs(",\"distortionAmount\":", State->File);
	WriteFloat(State->File, Draw.DistortionAmount);
	std::fputs(",\"shaderColor\":[", State->File);
	for (INT Index = 0; Index < 4; ++Index)
	{
		if (Index)
			std::fputc(',', State->File);
		WriteFloat(State->File, Draw.ShaderColor[Index]);
	}
	std::fputc(']', State->File);
	std::fprintf(State->File, ",\"viewport\":[%d,%d,%d,%d],\"tint\":[", Draw.Viewport[0], Draw.Viewport[1], Draw.Viewport[2], Draw.Viewport[3]);
	for (INT Index = 0; Index < 4; ++Index)
	{
		if (Index)
			std::fputc(',', State->File);
		WriteFloat(State->File, Draw.Tint[Index]);
	}
	std::fputs("],\"transform\":[", State->File);
	for (INT Index = 0; Index < 16; ++Index)
	{
		if (Index)
			std::fputc(',', State->File);
		WriteFloat(State->File, Draw.Transform ? Draw.Transform[Index] : Index % 5 == 0 ? 1.f : 0.f);
	}
	std::fprintf(State->File,
		"],\"firstIndex\":%d,\"primitiveCount\":%d,\"indexCount\":%d,\"sourceFirstIndex\":%d,\"sourceIndexCount\":%d,"
		"\"sourceFirstVertex\":%d,\"sourceVertexCount\":%d,\"firstVertex\":%d,\"vertexCount\":%d,"
		"\"verticesHash\":\"%016llx\",\"indicesHash\":\"%016llx\",\"sourceIndicesHash\":\"%016llx\","
		"\"indexMin\":%d,\"indexMax\":%d,\"indexOutOfRange\":%d}\n",
		Draw.FirstIndex, Draw.PrimitiveCount, Draw.IndexCount, Draw.SourceFirstIndex, Draw.SourceIndexCount,
		Draw.SourceFirstVertex, Draw.SourceVertexCount, Draw.FirstVertex, Draw.VertexCount,
		(unsigned long long)Draw.VerticesHash, (unsigned long long)Draw.IndicesHash,
		(unsigned long long)Draw.SourceIndicesHash, Draw.IndexMin, Draw.IndexMax, Draw.IndexOutOfRange);
	return Id;
}

void RenderTrace::MaterialStage(INT Draw, INT Pass, INT Stage, const ANSICHAR* Texture,
	INT ColorOp, INT ColorArg0, INT ColorArg1, INT ColorArg2,
	INT AlphaOp, INT AlphaArg0, INT AlphaArg1, INT AlphaArg2,
	INT CoordinateIndex, INT CoordinateCount, const FLOAT* Transform)
{
	if (!Active() || Draw == INDEX_NONE)
		return;
	std::fprintf(State->File, "{\"event\":\"materialStage\",\"frame\":%d,\"draw\":%d,\"pass\":%d,\"stage\":%d,\"texture\":",
		State->Frame, Draw, Pass, Stage);
	WriteString(State->File, Texture);
	std::fprintf(State->File,
		",\"colorOp\":%d,\"colorArgs\":[%d,%d,%d],\"alphaOp\":%d,\"alphaArgs\":[%d,%d,%d],"
		"\"coordinateIndex\":%d,\"coordinateCount\":%d,\"transform\":[",
		ColorOp, ColorArg0, ColorArg1, ColorArg2, AlphaOp, AlphaArg0, AlphaArg1, AlphaArg2,
		CoordinateIndex, CoordinateCount);
	for (INT Index = 0; Index < 16; ++Index)
	{
		if (Index)
			std::fputc(',', State->File);
		WriteFloat(State->File, Transform ? Transform[Index] : Index % 5 == 0 ? 1.f : 0.f);
	}
	std::fputs("]}\n", State->File);
}

void RenderTrace::DeviceState(INT Draw, const FRenderTraceDeviceState& Device)
{
	if (!Active() || Draw == INDEX_NONE)
		return;
	std::fprintf(State->File, "{\"event\":\"deviceState\",\"frame\":%d,\"draw\":%d,\"vertexShader\":\"%08x\","
		"\"textureFactor\":\"%08x\",\"lighting\":%u,\"colorVertex\":%u,\"diffuseSource\":%u",
		State->Frame, Draw, (unsigned)Device.VertexShader, (unsigned)Device.TextureFactor,
		(unsigned)Device.Lighting, (unsigned)Device.ColorVertex, (unsigned)Device.DiffuseSource);
	const ANSICHAR* Names[3] = {"world", "view", "projection"};
	const FLOAT* Matrices[3] = {Device.World, Device.View, Device.Projection};
	for (INT Matrix = 0; Matrix < 3; ++Matrix)
	{
		std::fprintf(State->File, ",\"%s\":[", Names[Matrix]);
		for (INT Index = 0; Index < 16; ++Index)
		{
			if (Index)
				std::fputc(',', State->File);
			WriteFloat(State->File, Matrices[Matrix] ? Matrices[Matrix][Index] : Index % 5 == 0 ? 1.f : 0.f);
		}
		std::fputc(']', State->File);
	}
	std::fputs("}\n", State->File);
}

void RenderTrace::Stream(INT Draw, INT Stream, INT Stride, const ANSICHAR* Layout, const void* Data, SIZE_T Bytes)
{
	if (!Active() || Draw == INDEX_NONE)
		return;
	std::fprintf(State->File, "{\"event\":\"stream\",\"frame\":%d,\"draw\":%d,\"stream\":%d,\"stride\":%d,\"layout\":", State->Frame, Draw, Stream, Stride);
	WriteString(State->File, Layout);
	std::fprintf(State->File, ",\"bytes\":%llu,\"hash\":\"%016llx\"}\n",
		(unsigned long long)Bytes, (unsigned long long)Hash(Data, Bytes));
}
