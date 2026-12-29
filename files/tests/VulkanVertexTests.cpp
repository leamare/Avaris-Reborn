#include "EnginePrivate.h"
#define private public
#include "VulkanRenderInterface.h"
#undef private
#include "VulkanDrv.h"
#include "FMallocAnsi.h"
#include "FConfigCacheIni.h"

#include <cmath>
#include <cstdio>
#include <cstring>

static FMallocAnsi Malloc;

class FTestCanvasStream : public FVertexStream
{
public:
	FCanvasVertex Vertices[3];

	FTestCanvasStream()
	{
		for (INT Index = 0; Index < 3; ++Index)
			Vertices[Index] = FCanvasVertex(FVector(Index, 0.f, 0.f), FColor(255, 255, 255, 255), 0.5f, 0.25f);
	}

	INT GetRevision() override { return 1; }
	INT GetSize() override { return sizeof(Vertices); }
	INT GetStride() override { return sizeof(FCanvasVertex); }
	INT GetComponents(FVertexComponent* Components) override
	{
		Components[0] = FVertexComponent(CT_Float3, FVF_Position);
		Components[1] = FVertexComponent(CT_Color, FVF_Diffuse);
		Components[2] = FVertexComponent(CT_Float2, FVF_TexCoord0);
		return 3;
	}
	void GetStreamData(void* Dest) override { appMemcpy(Dest, Vertices, sizeof(Vertices)); }
	void GetRawStreamData(void** Dest, INT FirstVertex) override { *Dest = &Vertices[FirstVertex]; }
};

class FTestVertexStream : public FVertexStream
{
public:
	std::vector<BYTE> Bytes;
	INT Stride;
	INT ComponentCount;
	FVertexComponent Layout[MAX_VERTEX_COMPONENTS];

	FTestVertexStream(const void* Data, INT Size, INT InStride, const FVertexComponent* Components, INT NumComponents)
		: Bytes((const BYTE*)Data, (const BYTE*)Data + Size), Stride(InStride), ComponentCount(NumComponents)
	{
		for (INT Index = 0; Index < NumComponents; ++Index)
			Layout[Index] = Components[Index];
	}

	INT Revision = 1;
	INT StreamReads = 0;

	INT GetRevision() override { return Revision; }
	INT GetSize() override { return Bytes.size(); }
	INT GetStride() override { return Stride; }
	INT GetComponents(FVertexComponent* Components) override
	{
		for (INT Index = 0; Index < ComponentCount; ++Index)
			Components[Index] = Layout[Index];
		return ComponentCount;
	}
	void GetStreamData(void* Dest) override { ++StreamReads; appMemcpy(Dest, Bytes.data(), Bytes.size()); }
	void GetRawStreamData(void** Dest, INT FirstVertex) override { *Dest = Bytes.data() + FirstVertex * Stride; }
};

class FTestIndexBuffer : public FIndexBuffer
{
public:
	INT Revision = 1;
	INT IndexReads = 0;
	_WORD Values[3] = {0, 1, 2};
	INT GetRevision() override { return Revision; }
	INT GetSize() override { return 3 * sizeof(_WORD); }
	INT GetIndexSize() override { return sizeof(_WORD); }
	void GetContents(void* Data) override
	{
		++IndexReads;
		for (INT Index = 0; Index < 3; ++Index)
			((_WORD*)Data)[Index] = Values[Index];
	}
};

int RunTests(int argc, char** argv)
{
	if (argc > 1 && std::strcmp(argv[1], "--force-failure") == 0)
		return 1;

	UVulkanRenderDevice* BumpDevice = new UVulkanRenderDevice;
	FVulkanRenderInterface Interface(BumpDevice);
	UTexture* BumpTexture = ConstructObject<UTexture>(UTexture::StaticClass());
	BumpTexture->Format = TEXF_V8U8;
	BumpTexture->USize = 2;
	BumpTexture->VSize = 1;
	BumpTexture->UBits = 1;
	BumpTexture->VBits = 0;
	BumpTexture->bParametric = 1;
	new(BumpTexture->Mips)FMipmap(1, 0, 4);
	BumpTexture->Mips(0).DataArray.Load();
	const BYTE BumpBytes[] = {64, 192, 128, 255};
	appMemcpy(&BumpTexture->Mips(0).DataArray(0), BumpBytes, sizeof(BumpBytes));
	FStaticTexture StaticBump(BumpTexture);
	const FVulkanTexture* UploadedBump = Interface.GetTexture(&StaticBump);
	if (!UploadedBump || UploadedBump->Pixels.size() != 8 || UploadedBump->Pixels[0] != 64 || UploadedBump->Pixels[1] != 192 ||
		UploadedBump->Pixels[4] != 128 || UploadedBump->Pixels[5] != 255)
	{
		std::fprintf(stderr, "FAIL: V8U8 distortion bytes were not retained during texture upload: pointer=%p size=%llu bytes=%u,%u,%u,%u %u,%u,%u,%u sourceFormat=%d\n",
			UploadedBump, (unsigned long long)(UploadedBump ? UploadedBump->Pixels.size() : 0),
			UploadedBump && UploadedBump->Pixels.size() >= 8 ? UploadedBump->Pixels[0] : 0,
			UploadedBump && UploadedBump->Pixels.size() >= 8 ? UploadedBump->Pixels[1] : 0,
			UploadedBump && UploadedBump->Pixels.size() >= 8 ? UploadedBump->Pixels[2] : 0,
			UploadedBump && UploadedBump->Pixels.size() >= 8 ? UploadedBump->Pixels[3] : 0,
			UploadedBump && UploadedBump->Pixels.size() >= 8 ? UploadedBump->Pixels[4] : 0,
			UploadedBump && UploadedBump->Pixels.size() >= 8 ? UploadedBump->Pixels[5] : 0,
			UploadedBump && UploadedBump->Pixels.size() >= 8 ? UploadedBump->Pixels[6] : 0,
			UploadedBump && UploadedBump->Pixels.size() >= 8 ? UploadedBump->Pixels[7] : 0,
			StaticBump.GetFormat());
		return 1;
	}
	BumpDevice->RenderInterface.FlushResources();
	BumpDevice->Destroy();
	FTestCanvasStream Stream;
	Interface.SetDynamicStream(VS_FixedFunction, &Stream);
	Interface.SetIndexBuffer(nullptr, 0);
	Interface.DrawPrimitive(PT_TriangleList, 0, 1);

	const std::vector<FVulkanVertex> Vertices = Interface.GetFrame().Vertices;
	const size_t InitialVertexCapacity = Interface.Frame.Vertices.capacity();
	const size_t InitialIndexCapacity = Interface.Frame.Indices.capacity();
	Interface.Locked(nullptr, nullptr, nullptr);
	if (Interface.Frame.Vertices.capacity() != InitialVertexCapacity || Interface.Frame.Indices.capacity() != InitialIndexCapacity)
	{
		std::fprintf(stderr, "FAIL: frame assembly discarded retained vertex/index capacity\n");
		return 1;
	}
	if (Vertices.size() != 3)
	{
		std::fprintf(stderr, "FAIL: expected three decoded vertices, got %llu\n", (unsigned long long)Vertices.size());
		return 1;
	}
	for (size_t Index = 0; Index < Vertices.size(); ++Index)
	{
		const FVulkanVertex& Vertex = Vertices[Index];
		if (!std::isfinite(Vertex.UV[0]) || !std::isfinite(Vertex.UV[1]) ||
			Vertex.UV[0] != 0.5f || Vertex.UV[1] != 0.25f || Vertex.Color != 0xffffffffU)
		{
			std::fprintf(stderr, "FAIL: vertex %llu decoded as UV=%f,%f color=%08x; expected 0.5,0.25,ffffffff\n",
				(unsigned long long)Index, Vertex.UV[0], Vertex.UV[1], Vertex.Color);
			return 1;
		}
	}
	FTestIndexBuffer Indices;
	Interface.SetDynamicStream(VS_FixedFunction, &Stream);
	Interface.DrawPrimitive(PT_TriangleList, 0, 1);
	Interface.SetIndexBuffer(&Indices, 0);
	for (INT Index = 0; Index < 3; ++Index)
		Stream.Vertices[Index].Position.X += 10.f;
	Interface.SetDynamicStream(VS_FixedFunction, &Stream);
	Interface.DrawPrimitive(PT_TriangleList, 0, 1);
	const FVulkanFrame& IndexedFrame = Interface.GetFrame();
	if (IndexedFrame.DrawCalls.size() != 2 || IndexedFrame.DrawCalls.back().FirstVertex != 0)
	{
		std::fprintf(stderr, "FAIL: indexed draw state is calls=%llu FirstVertex=%d indices=%llu\n",
			(unsigned long long)IndexedFrame.DrawCalls.size(), IndexedFrame.DrawCalls.back().FirstVertex,
			(unsigned long long)IndexedFrame.Indices.size());
		return 1;
	}
	if (IndexedFrame.Indices.size() != 6 || IndexedFrame.Indices[3] != 3 || IndexedFrame.Indices[4] != 4 || IndexedFrame.Indices[5] != 5 ||
		IndexedFrame.Vertices[IndexedFrame.Indices[3]].Position[0] != 10.f)
	{
		std::fprintf(stderr, "FAIL: second indexed draw references stale vertices; got %u,%u,%u and position %f; expected indices 3,4,5 and position 10\n",
			IndexedFrame.Indices.size() > 3 ? IndexedFrame.Indices[3] : 0,
			IndexedFrame.Indices.size() > 4 ? IndexedFrame.Indices[4] : 0,
			IndexedFrame.Indices.size() > 5 ? IndexedFrame.Indices[5] : 0,
			IndexedFrame.Indices.size() > 3 ? IndexedFrame.Vertices[IndexedFrame.Indices[3]].Position[0] : -1.f);
		return 1;
	}
	Interface.SetIndexBuffer(nullptr, 0);
	for (INT Index = 0; Index < 3; ++Index)
		Stream.Vertices[Index].Position.X += 10.f;
	Interface.SetDynamicStream(VS_FixedFunction, &Stream);
	Interface.DrawPrimitive(PT_TriangleList, 0, 1);
	const FVulkanFrame& NonindexedFrame = Interface.GetFrame();
	if (NonindexedFrame.DrawCalls.size() != 3 || NonindexedFrame.DrawCalls.back().FirstVertex != 0 ||
		NonindexedFrame.Indices.size() != 9 || NonindexedFrame.Indices[6] != 6 || NonindexedFrame.Indices[7] != 7 || NonindexedFrame.Indices[8] != 8 ||
		NonindexedFrame.Vertices[NonindexedFrame.Indices[6]].Position[0] != 20.f)
	{
		std::fprintf(stderr, "FAIL: nonindexed draw did not retain its appended stream base\n");
		return 1;
	}

	class FTestQuadIndexBuffer : public FIndexBuffer
	{
	public:
		_WORD Values[4] = {0, 1, 2, 3};
		INT GetRevision() override { return 1; }
		INT GetSize() override { return sizeof(Values); }
		INT GetIndexSize() override { return sizeof(_WORD); }
		void GetContents(void* Data) override { appMemcpy(Data, Values, sizeof(Values)); }
	};
	FTestQuadIndexBuffer QuadIndices;
	FVulkanRenderInterface PrimitiveInterface(nullptr);
	PrimitiveInterface.SetDynamicStream(VS_FixedFunction, &Stream);
	PrimitiveInterface.SetIndexBuffer(&QuadIndices, 0);
	PrimitiveInterface.DrawPrimitive(PT_QuadList, 0, 1);
	const uint32_t ExpectedQuad[] = {0, 1, 2, 0, 2, 3};
	const FVulkanFrame& QuadFrame = PrimitiveInterface.GetFrame();
	if (QuadFrame.Indices.size() != 6 || QuadFrame.DrawCalls.back().IndexCount != 6 || QuadFrame.DrawCalls.back().FirstVertex != 0 ||
		std::memcmp(QuadFrame.Indices.data(), ExpectedQuad, sizeof(ExpectedQuad)) != 0)
	{
		std::fprintf(stderr, "FAIL: quad index generation changed its sequence or vertex base\n");
		return 1;
	}
	PrimitiveInterface.DrawPrimitive(PT_TriangleStrip, 0, 2);
	const uint32_t ExpectedStrip[] = {3, 4, 5, 4, 6, 5};
	const FVulkanFrame& StripFrame = PrimitiveInterface.GetFrame();
	if (StripFrame.Indices.size() != 12 || StripFrame.DrawCalls.back().IndexCount != 6 ||
		std::memcmp(StripFrame.Indices.data() + 6, ExpectedStrip, sizeof(ExpectedStrip)) != 0)
	{
		std::fprintf(stderr, "FAIL: triangle-strip index generation changed winding or source indices: count=%llu drawcount=%d\n",
			(unsigned long long)StripFrame.Indices.size(), StripFrame.DrawCalls.back().IndexCount);
		for (uint32_t Value : StripFrame.Indices)
			std::fprintf(stderr, "%u ", Value);
		std::fprintf(stderr, "\n");
		return 1;
	}
	PrimitiveInterface.DrawPrimitive(PT_TriangleFan, 0, 2);
	const uint32_t ExpectedFan[] = {6, 7, 8, 6, 8, 9};
	const FVulkanFrame& FanFrame = PrimitiveInterface.GetFrame();
	if (FanFrame.Indices.size() != 18 || FanFrame.DrawCalls.back().IndexCount != 6 ||
		std::memcmp(FanFrame.Indices.data() + 12, ExpectedFan, sizeof(ExpectedFan)) != 0)
	{
		std::fprintf(stderr, "FAIL: triangle-fan index generation changed its sequence\n");
		return 1;
	}
	PrimitiveInterface.SetIndexBuffer(nullptr, 0);
	PrimitiveInterface.DrawPrimitive(PT_QuadList, 0, 1);
	const uint32_t ExpectedNonindexedQuad[] = {9, 10, 11, 9, 11, 12};
	const FVulkanFrame& NonindexedQuadFrame = PrimitiveInterface.GetFrame();
	if (NonindexedQuadFrame.Indices.size() != 24 || NonindexedQuadFrame.DrawCalls.back().IndexCount != 6 ||
		std::memcmp(NonindexedQuadFrame.Indices.data() + 18, ExpectedNonindexedQuad, sizeof(ExpectedNonindexedQuad)) != 0)
	{
		std::fprintf(stderr, "FAIL: nonindexed quad generation changed source indices\n");
		return 1;
	}

	UVulkanRenderDevice* QueryDevice = new UVulkanRenderDevice;
	FVulkanRenderInterface& QueryInterface = QueryDevice->RenderInterface;
	QueryInterface.SetDynamicStream(VS_FixedFunction, &Stream);
	if (!QueryInterface.BeginOcclusionQuery())
	{
		std::fprintf(stderr, "FAIL: actor query could not begin\n");
		return 1;
	}
	QueryInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	QueryInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (!QueryInterface.EndOcclusionQuery(7))
	{
		std::fprintf(stderr, "FAIL: active Vulkan query did not start\n");
		return 1;
	}
	DWORD ActorQueryPixels = 0;
	const FVulkanFrame& ActorQueryFrame = QueryInterface.GetFrame();
	if (!QueryInterface.GetOcclusionQueryResults(7, ActorQueryPixels) || ActorQueryPixels != 1 ||
		ActorQueryFrame.DrawCalls.size() != 2 || ActorQueryFrame.DrawCalls[0].OcclusionQueryStart != -1 ||
		ActorQueryFrame.DrawCalls[0].OcclusionQuery != -1 || ActorQueryFrame.DrawCalls[1].OcclusionQueryStart != -1 ||
		ActorQueryFrame.DrawCalls[1].OcclusionQuery != -1)
	{
		std::fprintf(stderr, "FAIL: unavailable engine query did not keep actor visible without GPU markers\n");
		return 1;
	}

	QueryInterface.BeginOcclusionQuery();
	if (!QueryInterface.EndOcclusionQuery(9))
	{
		std::fprintf(stderr, "FAIL: empty deferred actor query did not return a visible fallback\n");
		return 1;
	}
	DWORD EmptyQueryPixels = 0;
	if (!QueryInterface.GetOcclusionQueryResults(9, EmptyQueryPixels) || EmptyQueryPixels != 1)
	{
		std::fprintf(stderr, "FAIL: empty actor query did not fall back to visible\n");
		return 1;
	}
	FVulkanRenderInterface UnavailableQueryInterface(nullptr);
	UnavailableQueryInterface.SetDynamicStream(VS_FixedFunction, &Stream);
	UnavailableQueryInterface.BeginOcclusionQuery();
	UnavailableQueryInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (!UnavailableQueryInterface.EndOcclusionQuery(10))
	{
		std::fprintf(stderr, "FAIL: unavailable Vulkan query did not fall back to visible\n");
		return 1;
	}
	DWORD UnavailableQueryPixels = 0;
	if (!UnavailableQueryInterface.GetOcclusionQueryResults(10, UnavailableQueryPixels) || UnavailableQueryPixels != 1)
	{
		std::fprintf(stderr, "FAIL: unavailable Vulkan query result did not fall back to visible\n");
		return 1;
	}
	QueryInterface.BeginOcclusionQuery();
	QueryInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	QueryInterface.State.Projection.M[2][3] = 1.f;
	QueryInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	const UBOOL MixedLayerResult = QueryInterface.EndOcclusionQuery(8);
	DWORD MixedLayerPixels = 0;
	const UBOOL MixedLayerComplete = QueryInterface.GetOcclusionQueryResults(8, MixedLayerPixels);
	const FVulkanFrame& MixedLayerFrame = QueryInterface.GetFrame();
	if (!MixedLayerResult || !MixedLayerComplete || MixedLayerPixels != 1 ||
		QueryInterface.ActiveOcclusionFirst != -1 || MixedLayerFrame.DrawCalls.size() != 4 ||
		MixedLayerFrame.DrawCalls[2].OcclusionQueryStart != -1 || MixedLayerFrame.DrawCalls[2].OcclusionQuery != -1 ||
		MixedLayerFrame.DrawCalls[3].OcclusionQueryStart != -1 || MixedLayerFrame.DrawCalls[3].OcclusionQuery != -1)
	{
		std::fprintf(stderr, "FAIL: mixed-layer actor query emitted an invalid split range\n");
		return 1;
	}

	UVulkanRenderDevice* BiasDevice = new UVulkanRenderDevice;
	FVulkanRenderInterface& BiasInterface = BiasDevice->RenderInterface;
	BiasInterface.SetDynamicStream(VS_FixedFunction, &Stream);
	BiasInterface.SetZBias(1);
	BiasInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (BiasInterface.GetFrame().DrawCalls.back().DepthBias != 1)
	{
		std::fprintf(stderr, "FAIL: Vulkan draw discarded the requested depth bias\n");
		return 1;
	}
	BiasInterface.SetZBias(0);
	BiasInterface.PushState();
	BiasInterface.SetZBias(1);
	BiasInterface.PopState();
	if (BiasInterface.State.ZBias != 0)
	{
		std::fprintf(stderr, "FAIL: depth bias did not restore through push/pop\n");
		return 1;
	}

	struct FPositionNormal
	{
		FLOAT Position[3];
		FLOAT Normal[3];
	};
	const FPositionNormal Positions[3] = {
		{{0.f, 0.f, 0.f}, {0.f, 0.f, 1.f}},
		{{1.f, 0.f, 0.f}, {0.f, 0.f, 1.f}},
		{{0.f, 1.f, 0.f}, {0.f, 0.f, 1.f}},
	};
	const DWORD Specular[3] = {0, 0, 0};
	const DWORD Diffuse[3] = {0x11223344, 0x55667788, 0x99aabbcc};
	const FLOAT UVs[3][2] = {{0.25f, 0.5f}, {0.5f, 0.75f}, {0.75f, 1.f}};
	const FVertexComponent PositionLayout[] = {
		FVertexComponent(CT_Float3, FVF_Position), FVertexComponent(CT_Float3, FVF_Normal)};
	const FVertexComponent SpecularLayout[] = {FVertexComponent(CT_Color, FVF_Specular)};
	const FVertexComponent DiffuseLayout[] = {FVertexComponent(CT_Color, FVF_Diffuse)};
	const FVertexComponent UVLayout[] = {FVertexComponent(CT_Float2, FVF_TexCoord0)};
	FTestVertexStream PositionStream(Positions, sizeof(Positions), sizeof(FPositionNormal), PositionLayout, 2);
	FTestVertexStream SpecularStream(Specular, sizeof(Specular), sizeof(DWORD), SpecularLayout, 1);
	FTestVertexStream DiffuseStream(Diffuse, sizeof(Diffuse), sizeof(DWORD), DiffuseLayout, 1);
	FTestVertexStream UVStream(UVs, sizeof(UVs), sizeof(UVs[0]), UVLayout, 1);
	FVertexStream* SplitStreams[] = {&PositionStream, &SpecularStream, &DiffuseStream, &UVStream};
	FVulkanRenderInterface SplitInterface(nullptr);
	SplitInterface.SetVertexStreams(VS_FixedFunction, SplitStreams, 4);
	SplitInterface.SetIndexBuffer(nullptr, 0);
	SplitInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	const std::vector<FVulkanVertex>& SplitVertices = SplitInterface.GetFrame().Vertices;
	if (SplitVertices.size() != 3)
	{
		std::fprintf(stderr, "FAIL: expected three merged vertices, got %llu\n", (unsigned long long)SplitVertices.size());
		return 1;
	}
	for (size_t Index = 0; Index < SplitVertices.size(); ++Index)
	{
		const FVulkanVertex& Vertex = SplitVertices[Index];
		if (Vertex.Position[0] != Positions[Index].Position[0] || Vertex.Position[1] != Positions[Index].Position[1] ||
			Vertex.Color != Diffuse[Index] || Vertex.UV[0] != UVs[Index][0] || Vertex.UV[1] != UVs[Index][1])
		{
			std::fprintf(stderr, "FAIL: split vertex %llu has mismatched position, diffuse color, or UV\n", (unsigned long long)Index);
			return 1;
		}
	}

	SplitInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (SplitInterface.DecodedStreamRebuilds != 1)
	{
		std::fprintf(stderr, "FAIL: unchanged stream attributes were decoded again: rebuilds=%llu expected=1\n",
			(unsigned long long)SplitInterface.DecodedStreamRebuilds);
		return 1;
	}
	if (SplitInterface.GetFrame().Vertices.size() != 6 ||
		SplitInterface.GetFrame().Vertices[3].Position[0] != Positions[0].Position[0] ||
		SplitInterface.GetFrame().Vertices[3].Color != Diffuse[0] ||
		SplitInterface.GetFrame().Vertices[3].UV[0] != UVs[0][0] || SplitInterface.GetFrame().Vertices[3].UV[1] != UVs[0][1])
	{
		std::fprintf(stderr, "FAIL: decoded-attribute reuse changed stream output\n");
		return 1;
	}

	PositionStream.StreamReads = 0;
	FVulkanRenderInterface CachedInterface(nullptr);
	FVertexStream* CachedStreams[] = {&PositionStream};
	CachedInterface.Locked(nullptr, nullptr, nullptr);
	CachedInterface.SetVertexStreams(VS_FixedFunction, CachedStreams, 1);
	CachedInterface.SetVertexStreams(VS_FixedFunction, CachedStreams, 1);
	if (PositionStream.StreamReads != 1 || CachedInterface.ReusedStreamCopies != 1)
	{
		std::fprintf(stderr, "FAIL: unchanged static stream was not reused exactly once: reads=%d reuse=%llu\n",
			PositionStream.StreamReads, (unsigned long long)CachedInterface.ReusedStreamCopies);
		return 1;
	}
	PositionStream.Revision++;
	CachedInterface.SetVertexStreams(VS_FixedFunction, CachedStreams, 1);
	if (PositionStream.StreamReads != 2)
	{
		std::fprintf(stderr, "FAIL: stream revision did not invalidate cached data\n");
		return 1;
	}
	CachedInterface.SetDynamicStream(VS_FixedFunction, &PositionStream);
	const FLOAT UpdatedX = 9.5f;
	appMemcpy(PositionStream.Bytes.data(), &UpdatedX, sizeof(UpdatedX));
	CachedInterface.SetDynamicStream(VS_FixedFunction, &PositionStream);
	CachedInterface.SetIndexBuffer(nullptr, 0);
	CachedInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (PositionStream.StreamReads != 4 || CachedInterface.GetFrame().Vertices.front().Position[0] != UpdatedX)
	{
		std::fprintf(stderr, "FAIL: dynamic stream retained stale data: reads=%d position=%f\n",
			PositionStream.StreamReads, CachedInterface.GetFrame().Vertices.front().Position[0]);
		return 1;
	}
	FTestIndexBuffer CachedIndices;
	CachedInterface.SetIndexBuffer(&CachedIndices, 0);
	CachedInterface.SetIndexBuffer(&CachedIndices, 0);
	if (CachedIndices.IndexReads != 1 || CachedInterface.ReusedIndexCopies != 1)
	{
		std::fprintf(stderr, "FAIL: unchanged static index buffer was not reused\n");
		return 1;
	}
	CachedInterface.SetDynamicIndexBuffer(&CachedIndices, 0);
	CachedInterface.SetDynamicIndexBuffer(&CachedIndices, 0);
	CachedIndices.Revision++;
	CachedInterface.SetIndexBuffer(&CachedIndices, 0);
	if (CachedIndices.IndexReads != 4)
	{
		std::fprintf(stderr, "FAIL: dynamic/revised index buffer was not refreshed: reads=%d\n", CachedIndices.IndexReads);
		return 1;
	}
	CachedInterface.GetFrame();
	CachedInterface.Locked(nullptr, nullptr, nullptr);
	CachedInterface.SetVertexStreams(VS_FixedFunction, CachedStreams, 1);
	if (PositionStream.StreamReads != 5)
	{
		std::fprintf(stderr, "FAIL: stream cache survived a new frame: reads=%d\n", PositionStream.StreamReads);
		return 1;
	}

	const FPositionNormal LifetimeA[3] = {{{1.f, 0.f, 0.f}, {0.f, 0.f, 1.f}}, {{1.f, 0.f, 0.f}, {0.f, 0.f, 1.f}}, {{1.f, 0.f, 0.f}, {0.f, 0.f, 1.f}}};
	const FPositionNormal LifetimeB[3] = {{{7.f, 0.f, 0.f}, {0.f, 0.f, 1.f}}, {{7.f, 0.f, 0.f}, {0.f, 0.f, 1.f}}, {{7.f, 0.f, 0.f}, {0.f, 0.f, 1.f}}};
	{
		FVulkanRenderInterface Reuse(nullptr);
		FTestVertexStream A(LifetimeA, sizeof(LifetimeA), sizeof(FPositionNormal), PositionLayout, 2);
		FTestVertexStream B(LifetimeB, sizeof(LifetimeB), sizeof(FPositionNormal), PositionLayout, 2);
		auto DrawStatic = [&](FVertexStream& Stream, QWORD Shader = VS_FixedFunction)
		{
			FVertexStream* Binding = &Stream;
			Reuse.SetVertexStreams(Shader, &Binding, 1);
			const size_t First = Reuse.Frame.Vertices.size();
			Reuse.DrawPrimitive(PT_TriangleList, 0, 1);
			return Reuse.Frame.Vertices[First];
		};
		Reuse.Locked(nullptr, nullptr, nullptr);
		const FVulkanVertex Original = DrawStatic(A);
		Reuse.PushState();
		const FVulkanVertex Other = DrawStatic(B);
		const FVulkanVertex Cached = DrawStatic(A);
		if (Reuse.DecodedStreamRebuilds != 2 || Other.Position[0] != 7.f || memcmp(&Original, &Cached, sizeof(Original)))
		{
			std::fprintf(stderr, "FAIL: nonconsecutive static rebind decoded again or changed vertex output: rebuilds=%llu\n",
				(unsigned long long)Reuse.DecodedStreamRebuilds);
			return 1;
		}
		Reuse.SetDynamicStream(VS_FixedFunction, &B);
		Reuse.DrawPrimitive(PT_TriangleList, 0, 1);
		Reuse.PopState();
		const size_t Parent = Reuse.Frame.Vertices.size();
		Reuse.DrawPrimitive(PT_TriangleList, 0, 1);
		if (Reuse.DecodedStreamRebuilds != 3 || memcmp(&Original, &Reuse.Frame.Vertices[Parent], sizeof(Original)))
		{
			std::fprintf(stderr, "FAIL: dynamic decode or nested parent restore lost decoded state\n");
			return 1;
		}
		const FLOAT Changed = 12.f;
		memcpy(A.Bytes.data(), &Changed, sizeof(Changed));
		++A.Revision;
		const FVulkanVertex Revised = DrawStatic(A);
		DrawStatic(A, VS_StaticMeshVertexColor);
		Reuse.GetFrame();
		Reuse.Locked(nullptr, nullptr, nullptr);
		const FVulkanVertex Rebound = DrawStatic(A);
		if (Reuse.DecodedStreamRebuilds != 5 || Revised.Position[0] != Changed || memcmp(&Revised, &Rebound, sizeof(Revised)))
		{
			std::fprintf(stderr, "FAIL: revised/shader-switched static bindings used stale data or lost valid cross-frame reuse\n");
			return 1;
		}
		Reuse.FlushResources();
		DrawStatic(A);
		if (Reuse.DecodedStreamRebuilds != 6 || Reuse.DecodedStreamCache.size() != 1)
		{
			std::fprintf(stderr, "FAIL: resource flush retained a decoded cache hit or stale entry\n");
			return 1;
		}
		DrawStatic(B);
		const FLOAT Recycled = 17.f;
		memcpy(A.Bytes.data(), &Recycled, sizeof(Recycled));
		if (DrawStatic(A).Position[0] != Recycled)
		{
			std::fprintf(stderr, "FAIL: matching revision retained mismatched bytes after rebinding\n");
			return 1;
		}
		DrawStatic(B);
		std::swap(A.Layout[0], A.Layout[1]);
		if (DrawStatic(A).Position[0] != 0.f)
		{
			std::fprintf(stderr, "FAIL: matching bytes retained an incompatible stream layout\n");
			return 1;
		}
		Reuse.PushState();
		for (size_t Slot = 0; Slot <= Reuse.MaxDecodedStreamEntries; ++Slot)
		{
			++B.Revision;
			DrawStatic(B);
		}
		Reuse.PopState();
		const size_t AfterEviction = Reuse.Frame.Vertices.size();
		Reuse.DrawPrimitive(PT_TriangleList, 0, 1);
		if (Reuse.DecodedStreamCache.size() != Reuse.MaxDecodedStreamEntries || Reuse.DecodedStreamBytes > Reuse.MaxDecodedStreamBytes ||
			Reuse.Frame.Vertices[AfterEviction].Position[0] != 0.f)
		{
			std::fprintf(stderr, "FAIL: decoded cache exceeded its capacity or evicted the saved parent binding\n");
			return 1;
		}
		Reuse.PushState();
		DrawStatic(B);
		Reuse.FlushResources();
		Reuse.PopState();
		const size_t AfterFlush = Reuse.Frame.Vertices.size();
		Reuse.DrawPrimitive(PT_TriangleList, 0, 1);
		if (!Reuse.DecodedStreamCache.empty() || Reuse.DecodedStreamBytes || Reuse.Frame.Vertices[AfterFlush].Position[0] != 0.f)
		{
			std::fprintf(stderr, "FAIL: nested flush retained cache ownership or lost the parent raw binding\n");
			return 1;
		}
		std::vector<FPositionNormal> BudgetData(45000, LifetimeB[0]);
		FTestVertexStream BudgetStream(BudgetData.data(), BudgetData.size() * sizeof(FPositionNormal), sizeof(FPositionNormal), PositionLayout, 2);
		DrawStatic(BudgetStream);
		Reuse.PushState();
		++BudgetStream.Revision;
		DrawStatic(BudgetStream);
		Reuse.PushState();
		++BudgetStream.Revision;
		DrawStatic(BudgetStream);
		if (Reuse.DecodedStreamCache.size() != 2 || Reuse.DecodedStreamBytes > Reuse.MaxDecodedStreamBytes || Reuse.SharedDecodedVertices)
		{
			std::fprintf(stderr, "FAIL: cumulative byte limit evicted a borrowed entry or admitted a third large stream\n");
			return 1;
		}
		Reuse.PopState();
		Reuse.PopState();
		++BudgetStream.Revision;
		DrawStatic(BudgetStream);
		if (!Reuse.SharedDecodedVertices || Reuse.DecodedStreamCache.size() != 2 || Reuse.DecodedStreamBytes > Reuse.MaxDecodedStreamBytes)
		{
			std::fprintf(stderr, "FAIL: cumulative byte limit failed to replace an unborrowed entry\n");
			return 1;
		}
		Reuse.FlushResources();
		std::vector<FPositionNormal> Oversized(120000, LifetimeB[0]);
		FTestVertexStream Big(Oversized.data(), Oversized.size() * sizeof(FPositionNormal), sizeof(FPositionNormal), PositionLayout, 2);
		if (DrawStatic(Big).Position[0] != 7.f || !Reuse.DecodedStreamCache.empty())
		{
			std::fprintf(stderr, "FAIL: stream larger than the decoded cache budget was retained or decoded incorrectly\n");
			return 1;
		}
	}
	UVulkanRenderDevice* LifetimeDevice = new UVulkanRenderDevice;
	FVulkanRenderInterface& LifetimeInterface = *(FVulkanRenderInterface*)LifetimeDevice->Lock(nullptr, nullptr, nullptr);
	FTestVertexStream* FirstStream = new FTestVertexStream(LifetimeA, sizeof(LifetimeA), sizeof(FPositionNormal), PositionLayout, 2);
	FVertexStream* LifetimeStreams[] = {FirstStream};
	LifetimeInterface.SetVertexStreams(VS_FixedFunction, LifetimeStreams, 1);
	LifetimeInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	LifetimeInterface.PushState();
	FTestCanvasStream TemporaryStream;
	LifetimeInterface.SetDynamicStream(VS_FixedFunction, &TemporaryStream);
	const size_t SavedBytes = LifetimeInterface.DecodedStreamBytes;
	FirstStream->~FTestVertexStream();
	if (!SavedBytes || LifetimeInterface.DecodedStreamBytes != SavedBytes || LifetimeInterface.DecodedStreamCache.size() != 1 ||
		!LifetimeInterface.DecodedStreamCache.front().Sources.empty())
	{
		std::fprintf(stderr, "FAIL: resource destruction left a borrowed cache entry searchable or dropped it from the budget\n");
		return 1;
	}
	FTestVertexStream* SecondStream = new(FirstStream) FTestVertexStream(LifetimeB, sizeof(LifetimeB), sizeof(FPositionNormal), PositionLayout, 2);
	LifetimeStreams[0] = SecondStream;
	LifetimeInterface.SetVertexStreams(VS_FixedFunction, LifetimeStreams, 1);
	LifetimeInterface.SetIndexBuffer(nullptr, 0);
	LifetimeInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (SecondStream->StreamReads != 1 || LifetimeInterface.Frame.Vertices[3].Position[0] != 7.f)
	{
		std::fprintf(stderr, "FAIL: same-address stream replacement reused stale bytes: reads=%d position=%f expected=7\n",
			SecondStream->StreamReads, LifetimeInterface.Frame.Vertices[3].Position[0]);
		return 1;
	}
	LifetimeInterface.PopState();
	LifetimeInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (LifetimeInterface.Frame.Vertices[6].Position[0] != 1.f)
	{
		std::fprintf(stderr, "FAIL: destroying a saved stream changed the parent's already bound snapshot\n");
		return 1;
	}
	SecondStream->~FTestVertexStream();
	FTestIndexBuffer* FirstIndices = new FTestIndexBuffer;
	LifetimeInterface.SetIndexBuffer(FirstIndices, 0);
	FirstIndices->~FTestIndexBuffer();
	FTestIndexBuffer* SecondIndices = new(FirstIndices) FTestIndexBuffer;
	SecondIndices->Values[0] = 2;
	SecondIndices->Values[1] = 1;
	SecondIndices->Values[2] = 0;
	LifetimeInterface.SetIndexBuffer(SecondIndices, 0);
	const _WORD* ActualLifetimeIndices = (const _WORD*)LifetimeInterface.Indices.data();
	if (SecondIndices->IndexReads != 1 || ActualLifetimeIndices[0] != 2 || ActualLifetimeIndices[1] != 1 || ActualLifetimeIndices[2] != 0)
	{
		std::fprintf(stderr, "FAIL: same-address index replacement reused stale bytes: reads=%d indices=%u,%u,%u\n",
			SecondIndices->IndexReads, ActualLifetimeIndices[0], ActualLifetimeIndices[1], ActualLifetimeIndices[2]);
		return 1;
	}
	SecondIndices->~FTestIndexBuffer();
	LifetimeDevice->Destroy();

	const ETextureFormat CompressedFormats[] = {TEXF_DXT1, TEXF_DXT3, TEXF_DXT5};
	for (ETextureFormat Format : CompressedFormats)
	{
		UTexture* Texture = new UTexture;
		Texture->Format = Format;
		Texture->USize = Texture->VSize = 8;
		Texture->UBits = Texture->VBits = 3;
		Texture->LODSet = LODSET_Interface;
		Texture->MinLOD = 0;
		Texture->bParametric = 0;
		Texture->AnimCur = nullptr;
		Texture->AnimNext = nullptr;
		Texture->bMasked = 0;
		Texture->bAlphaTexture = 0;
		new(Texture->Mips)FMipmap;
		new(Texture->Mips)FMipmap;
		FMipmap& Mipmap = Texture->Mips(0);
		Mipmap.USize = Mipmap.VSize = 8;
		const INT DataSize = GetBytesPerPixel(Format, 64);
		Mipmap.DataArray.Add(DataSize);
		for (INT Index = 0; Index < DataSize; ++Index)
			Mipmap.DataArray(Index) = BYTE(Index);
		FMipmap& SmallMipmap = Texture->Mips(1);
		SmallMipmap.USize = SmallMipmap.VSize = 4;
		const INT SmallSize = GetBytesPerPixel(Format, 16);
		SmallMipmap.DataArray.Add(SmallSize);
		for (INT Index = 0; Index < SmallSize; ++Index)
			SmallMipmap.DataArray(Index) = BYTE(255 - Index);

		UVulkanRenderDevice* Device = new UVulkanRenderDevice;
		FVulkanRenderInterface TextureInterface(Device);
		TextureInterface.SetMaterial(Texture, nullptr, nullptr, nullptr);
		FTestCanvasStream TextureStream;
		TextureInterface.SetDynamicStream(VS_FixedFunction, &TextureStream);
		TextureInterface.SetIndexBuffer(nullptr, 0);
		TextureInterface.DrawPrimitive(PT_TriangleList, 0, 1);
		const FVulkanTexture* Uploaded = TextureInterface.GetFrame().DrawCalls.back().Texture;
		if (!Uploaded || Uploaded->Pixels.size() != size_t(DataSize))
		{
			std::fprintf(stderr, "FAIL: format %d uploaded %llu bytes; expected %d compressed bytes\n",
				Format, Uploaded ? (unsigned long long)Uploaded->Pixels.size() : 0, DataSize);
			return 1;
		}
		for (INT Index = 0; Index < DataSize; ++Index)
			if (Uploaded->Pixels[Index] != BYTE(Index))
			{
				std::fprintf(stderr, "FAIL: format %d compressed byte %d is %u; expected %u\n",
					Format, Index, Uploaded->Pixels[Index], BYTE(Index));
				return 1;
			}
		if (Uploaded->MipCount != 2 || Uploaded->AdditionalMips.size() != size_t(SmallSize))
		{
			std::fprintf(stderr, "FAIL: format %d lost its second mip: count=%d bytes=%llu expected=%d\n",
				Format, Uploaded->MipCount, (unsigned long long)Uploaded->AdditionalMips.size(), SmallSize);
			return 1;
		}
		for (INT Index = 0; Index < SmallSize; ++Index)
			if (Uploaded->AdditionalMips[Index] != BYTE(255 - Index))
			{
				std::fprintf(stderr, "FAIL: format %d second mip byte %d was not retained\n", Format, Index);
				return 1;
			}
	}

	FSolidColorTexture HitAlphaColor(FColor(255, 255, 255, 255));
	UProxyBitmapMaterial* HitAlphaBitmap = new UProxyBitmapMaterial;
	HitAlphaBitmap->SetTextureInterface(&HitAlphaColor);
	UColorModifier* HitAlphaModifier = ConstructObject<UColorModifier>(UColorModifier::StaticClass());
	HitAlphaModifier->Material = HitAlphaBitmap;
	HitAlphaModifier->AlphaBlend = 1;
	HitAlphaModifier->Color = FColor(255, 255, 255, 128);
	UVulkanRenderDevice* HitAlphaDevice = new UVulkanRenderDevice;
	FVulkanRenderInterface HitAlphaInterface(HitAlphaDevice);
	FTestCanvasStream HitAlphaStream;
	HitAlphaInterface.SetDynamicStream(VS_FixedFunction, &HitAlphaStream);
	HitAlphaInterface.SetIndexBuffer(nullptr, 0);
	const size_t HitAlphaDrawCount = HitAlphaInterface.GetFrame().DrawCalls.size();
	if (HitAlphaInterface.SetMaterial(HitAlphaModifier, nullptr, nullptr, nullptr) != 1)
	{
		std::fprintf(stderr, "FAIL: direct alpha color modifier was not a material\n");
		return 1;
	}
	HitAlphaInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (HitAlphaInterface.GetFrame().DrawCalls.size() != HitAlphaDrawCount + 1 || HitAlphaInterface.GetFrame().DrawCalls.back().BlendMode != FB_AlphaBlend || HitAlphaInterface.GetFrame().DrawCalls.back().Tint[3] != 128.f / 255.f)
	{
		std::fprintf(stderr, "FAIL: alpha-enabled ColorModifier did not select source-alpha blending: blend=%d alpha=%f\n",
			HitAlphaInterface.GetFrame().DrawCalls.back().BlendMode, HitAlphaInterface.GetFrame().DrawCalls.back().Tint[3]);
		return 1;
	}
	UFinalBlend* HitAlphaFinalBlend = ConstructObject<UFinalBlend>(UFinalBlend::StaticClass());
	HitAlphaFinalBlend->Material = HitAlphaModifier;
	HitAlphaFinalBlend->FrameBufferBlending = FB_Overwrite;
	const size_t HitAlphaFinalBlendDrawCount = HitAlphaInterface.GetFrame().DrawCalls.size();
	if (HitAlphaInterface.SetMaterial(HitAlphaFinalBlend, nullptr, nullptr, nullptr) != 1)
		return 1;
	HitAlphaInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (HitAlphaInterface.GetFrame().DrawCalls.size() != HitAlphaFinalBlendDrawCount + 1 || HitAlphaInterface.GetFrame().DrawCalls.back().BlendMode != FB_AlphaBlend)
	{
		std::fprintf(stderr, "FAIL: alpha-enabled ColorModifier did not upgrade outer overwrite FinalBlend\n");
		return 1;
	}
	HitAlphaFinalBlend->FrameBufferBlending = FB_Modulate;
	const size_t HitAlphaModulateDrawCount = HitAlphaInterface.GetFrame().DrawCalls.size();
	if (HitAlphaInterface.SetMaterial(HitAlphaFinalBlend, nullptr, nullptr, nullptr) != 1)
		return 1;
	HitAlphaInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (HitAlphaInterface.GetFrame().DrawCalls.size() != HitAlphaModulateDrawCount + 1 || HitAlphaInterface.GetFrame().DrawCalls.back().BlendMode != FB_Modulate)
	{
		std::fprintf(stderr, "FAIL: alpha-enabled ColorModifier replaced explicit outer non-overwrite blending\n");
		return 1;
	}

	UTexture* HitMaskedTexture = new UTexture;
	HitMaskedTexture->Format = TEXF_RGBA8;
	HitMaskedTexture->USize = HitMaskedTexture->VSize = 2;
	HitMaskedTexture->UBits = HitMaskedTexture->VBits = 1;
	HitMaskedTexture->LODSet = LODSET_Interface;
	HitMaskedTexture->MinLOD = 0;
	HitMaskedTexture->bParametric = 0;
	HitMaskedTexture->AnimCur = nullptr;
	HitMaskedTexture->AnimNext = nullptr;
	HitMaskedTexture->bMasked = 1;
	HitMaskedTexture->bAlphaTexture = 0;
	new(HitMaskedTexture->Mips) FMipmap;
	HitMaskedTexture->Mips(0).USize = HitMaskedTexture->Mips(0).VSize = 2;
	HitMaskedTexture->Mips(0).DataArray.Add(16);
	for (INT Index = 0; Index < 16; ++Index)
		HitMaskedTexture->Mips(0).DataArray(Index) = 255;
	UColorModifier* HitMaskedModifier = ConstructObject<UColorModifier>(UColorModifier::StaticClass());
	HitMaskedModifier->Material = HitMaskedTexture;
	HitMaskedModifier->AlphaBlend = 1;
	FVulkanRenderInterface HitMaskedInterface(HitAlphaDevice);
	HitMaskedInterface.SetDynamicStream(VS_FixedFunction, &HitAlphaStream);
	HitMaskedInterface.SetIndexBuffer(nullptr, 0);
	const size_t HitMaskedDrawCount = HitMaskedInterface.GetFrame().DrawCalls.size();
	if (HitMaskedInterface.SetMaterial(HitMaskedModifier, nullptr, nullptr, nullptr) != 1)
		return 1;
	HitMaskedInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (HitMaskedInterface.GetFrame().DrawCalls.size() != HitMaskedDrawCount + 1)
		return 1;
	const FVulkanDrawCall& HitMaskedCall = HitMaskedInterface.GetFrame().DrawCalls.back();
	if (HitMaskedCall.BlendMode != FB_AlphaBlend || !HitMaskedCall.AlphaTest || HitMaskedCall.AlphaRef != 127.f / 255.f || !HitMaskedCall.DepthWrite)
	{
		std::fprintf(stderr, "FAIL: outer ColorModifier lost inner masked texture state: blend=%d alphaTest=%d alphaRef=%f zWrite=%d\n",
			HitMaskedCall.BlendMode, HitMaskedCall.AlphaTest, HitMaskedCall.AlphaRef, HitMaskedCall.DepthWrite);
		return 1;
	}

	UTexture* HitAlphaTexture = new UTexture;
	HitAlphaTexture->Format = TEXF_RGBA8;
	HitAlphaTexture->USize = HitAlphaTexture->VSize = 2;
	HitAlphaTexture->UBits = HitAlphaTexture->VBits = 1;
	HitAlphaTexture->LODSet = LODSET_Interface;
	HitAlphaTexture->MinLOD = 0;
	HitAlphaTexture->bParametric = 0;
	HitAlphaTexture->AnimCur = nullptr;
	HitAlphaTexture->AnimNext = nullptr;
	HitAlphaTexture->bMasked = 0;
	HitAlphaTexture->bAlphaTexture = 1;
	new(HitAlphaTexture->Mips) FMipmap;
	HitAlphaTexture->Mips(0).USize = HitAlphaTexture->Mips(0).VSize = 2;
	HitAlphaTexture->Mips(0).DataArray.Add(16);
	for (INT Index = 0; Index < 16; ++Index)
		HitAlphaTexture->Mips(0).DataArray(Index) = 255;
	UColorModifier* HitAlphaTextureModifier = ConstructObject<UColorModifier>(UColorModifier::StaticClass());
	HitAlphaTextureModifier->Material = HitAlphaTexture;
	HitAlphaTextureModifier->AlphaBlend = 1;
	FVulkanRenderInterface HitAlphaTextureInterface(HitAlphaDevice);
	HitAlphaTextureInterface.SetDynamicStream(VS_FixedFunction, &HitAlphaStream);
	HitAlphaTextureInterface.SetIndexBuffer(nullptr, 0);
	const size_t HitAlphaTextureDrawCount = HitAlphaTextureInterface.GetFrame().DrawCalls.size();
	if (HitAlphaTextureInterface.SetMaterial(HitAlphaTextureModifier, nullptr, nullptr, nullptr) != 1)
		return 1;
	HitAlphaTextureInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (HitAlphaTextureInterface.GetFrame().DrawCalls.size() != HitAlphaTextureDrawCount + 1)
		return 1;
	const FVulkanDrawCall& HitAlphaTextureCall = HitAlphaTextureInterface.GetFrame().DrawCalls.back();
	if (HitAlphaTextureCall.BlendMode != FB_AlphaBlend || !HitAlphaTextureCall.AlphaTest || HitAlphaTextureCall.AlphaRef != 0.f || !HitAlphaTextureCall.DepthWrite)
	{
		std::fprintf(stderr, "FAIL: outer ColorModifier lost inner alpha-texture state: blend=%d alphaTest=%d alphaRef=%f zWrite=%d\n",
			HitAlphaTextureCall.BlendMode, HitAlphaTextureCall.AlphaTest, HitAlphaTextureCall.AlphaRef, HitAlphaTextureCall.DepthWrite);
		return 1;
	}

	UShader* HitOpacityShader = new UShader;
	HitOpacityShader->Diffuse = HitAlphaBitmap;
	HitOpacityShader->Opacity = HitAlphaBitmap;
	HitOpacityShader->OutputBlending = OB_Normal;
	UColorModifier* HitOpacityModifier = ConstructObject<UColorModifier>(UColorModifier::StaticClass());
	HitOpacityModifier->Material = HitOpacityShader;
	HitOpacityModifier->AlphaBlend = 1;
	FVulkanRenderInterface HitOpacityInterface(HitAlphaDevice);
	HitOpacityInterface.SetDynamicStream(VS_FixedFunction, &HitAlphaStream);
	HitOpacityInterface.SetIndexBuffer(nullptr, 0);
	const size_t HitOpacityDrawCount = HitOpacityInterface.GetFrame().DrawCalls.size();
	if (HitOpacityInterface.SetMaterial(HitOpacityModifier, nullptr, nullptr, nullptr) != 1)
		return 1;
	HitOpacityInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (HitOpacityInterface.GetFrame().DrawCalls.size() != HitOpacityDrawCount + 1)
		return 1;
	const FVulkanDrawCall& HitOpacityCall = HitOpacityInterface.GetFrame().DrawCalls.back();
	if (HitOpacityCall.BlendMode != FB_AlphaBlend || !HitOpacityCall.AlphaTest || HitOpacityCall.DepthWrite)
	{
		std::fprintf(stderr, "FAIL: outer ColorModifier lost inner opacity shader state: blend=%d alphaTest=%d zWrite=%d\n",
			HitOpacityCall.BlendMode, HitOpacityCall.AlphaTest, HitOpacityCall.DepthWrite);
		return 1;
	}

	UShader* HitTranslucentShader = new UShader;
	HitTranslucentShader->Diffuse = HitAlphaBitmap;
	HitTranslucentShader->OutputBlending = OB_Translucent;
	UColorModifier* HitTranslucentModifier = ConstructObject<UColorModifier>(UColorModifier::StaticClass());
	HitTranslucentModifier->Material = HitTranslucentShader;
	HitTranslucentModifier->AlphaBlend = 1;
	FVulkanRenderInterface HitTranslucentInterface(HitAlphaDevice);
	HitTranslucentInterface.SetDynamicStream(VS_FixedFunction, &HitAlphaStream);
	HitTranslucentInterface.SetIndexBuffer(nullptr, 0);
	const size_t HitTranslucentDrawCount = HitTranslucentInterface.GetFrame().DrawCalls.size();
	if (HitTranslucentInterface.SetMaterial(HitTranslucentModifier, nullptr, nullptr, nullptr) != 1)
		return 1;
	HitTranslucentInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (HitTranslucentInterface.GetFrame().DrawCalls.size() != HitTranslucentDrawCount + 1)
		return 1;
	const FVulkanDrawCall& HitTranslucentCall = HitTranslucentInterface.GetFrame().DrawCalls.back();
	if (HitTranslucentCall.BlendMode != FB_Translucent || HitTranslucentCall.DepthWrite)
	{
		std::fprintf(stderr, "FAIL: outer ColorModifier replaced inner translucent shader state: blend=%d zWrite=%d\n",
			HitTranslucentCall.BlendMode, HitTranslucentCall.DepthWrite);
		return 1;
	}
	FSolidColorTexture BitmapColor(FColor(255, 255, 255, 255));
	FSolidColorTexture BitmapLightmap(FColor(255, 255, 255, 255));
	UProxyBitmapMaterial* PlainBitmap = new UProxyBitmapMaterial;
	PlainBitmap->SetTextureInterface(&BitmapColor);
	UVulkanRenderDevice* PlainBitmapDevice = new UVulkanRenderDevice;
	FVulkanRenderInterface PlainBitmapInterface(PlainBitmapDevice);
	FTestCanvasStream PlainBitmapStream;
	PlainBitmapInterface.SetDynamicStream(VS_FixedFunction, &PlainBitmapStream);
	PlainBitmapInterface.SetIndexBuffer(nullptr, 0);
	PlainBitmapInterface.EnableLighting(0, 0, 1, &BitmapLightmap, 0, FSphere(FVector(0.f, 0.f, 0.f), 1.f));
	PlainBitmapInterface.SetMaterial(PlainBitmap, nullptr, nullptr, nullptr);
	PlainBitmapInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (!(PlainBitmapInterface.GetFrame().DrawCalls.back().MaterialFlags & VMF_IgnoreVertexColor))
	{
		std::fprintf(stderr, "FAIL: lightmapped plain bitmap did not select the original texture-only base path\n");
		return 1;
	}
	PlainBitmapInterface.EnableLighting(0, 0, 1, nullptr, 0, FSphere(FVector(0.f, 0.f, 0.f), 1.f));
	PlainBitmapInterface.SetMaterial(PlainBitmap, nullptr, nullptr, nullptr);
	PlainBitmapInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (!(PlainBitmapInterface.GetFrame().DrawCalls.back().MaterialFlags & VMF_IgnoreVertexColor))
	{
		std::fprintf(stderr, "FAIL: unlit plain bitmap did not select the original texture-only base path\n");
		return 1;
	}
	PlainBitmapInterface.EnableLighting(1, 0, 1, &BitmapLightmap, 0, FSphere(FVector(0.f, 0.f, 0.f), 1.f));
	PlainBitmapInterface.SetMaterial(PlainBitmap, nullptr, nullptr, nullptr);
	PlainBitmapInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (PlainBitmapInterface.GetFrame().DrawCalls.back().MaterialFlags & VMF_IgnoreVertexColor)
	{
		std::fprintf(stderr, "FAIL: dynamic lighting incorrectly discarded plain-bitmap vertex lighting\n");
		return 1;
	}

	for (INT Mode = 0; Mode < 5; ++Mode)
	{
		PlainBitmapInterface.EnableLighting(Mode == 3, Mode == 1 || Mode == 2 || Mode == 4, Mode != 1,
			Mode == 4 ? &BitmapLightmap : nullptr, 0);
		PlainBitmapInterface.SetMaterial(PlainBitmap, nullptr, nullptr, nullptr);
		PlainBitmapInterface.DrawPrimitive(PT_TriangleList, 0, 1);
		const INT Flags = PlainBitmapInterface.GetFrame().DrawCalls.back().MaterialFlags;
		if (bool(Flags & VMF_DiffuseLighting2X) != (Mode == 2 || Mode == 3))
		{
			std::fprintf(stderr, "FAIL: plain bitmap lighting mode %d selected flags=%d\n", Mode, Flags);
			return 1;
		}
	}

	UTexMatrix* LitBitmapMatrix = ConstructObject<UTexMatrix>(UTexMatrix::StaticClass());
	LitBitmapMatrix->Material = PlainBitmap;
	LitBitmapMatrix->Matrix = FMatrix::Identity;
	UFinalBlend* LitBitmapBlend = ConstructObject<UFinalBlend>(UFinalBlend::StaticClass());
	LitBitmapBlend->Material = LitBitmapMatrix;
	LitBitmapBlend->FrameBufferBlending = FB_Brighten;
	for (INT Mode = 0; Mode < 4; ++Mode)
	{
		PlainBitmapInterface.EnableLighting(Mode == 2, Mode == 1 || Mode == 3, 1, Mode == 3 ? &BitmapLightmap : nullptr, 0);
		PlainBitmapInterface.SetMaterial(LitBitmapBlend, nullptr, nullptr, nullptr);
		PlainBitmapInterface.DrawPrimitive(PT_TriangleList, 0, 1);
		const FVulkanDrawCall& Call = PlainBitmapInterface.GetFrame().DrawCalls.back();
		if (bool(Call.MaterialFlags & VMF_DiffuseLighting2X) != (Mode == 1 || Mode == 2) ||
			(Call.MaterialFlags & VMF_IgnoreVertexColor) || Call.BlendMode != FB_Brighten)
		{
			std::fprintf(stderr, "FAIL: wrapped bitmap lighting mode %d selected flags=%d and blend=%d\n", Mode, Call.MaterialFlags, Call.BlendMode);
			return 1;
		}
	}
	LitBitmapBlend->Material = ConstructObject<UVertexColor>(UVertexColor::StaticClass());
	PlainBitmapInterface.EnableLighting(0, 1, 1, nullptr, 0);
	PlainBitmapInterface.SetMaterial(LitBitmapBlend, nullptr, nullptr, nullptr);
	PlainBitmapInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (PlainBitmapInterface.GetFrame().DrawCalls.back().MaterialFlags & VMF_DiffuseLighting2X)
	{
		std::fprintf(stderr, "FAIL: wrapped non-bitmap material selected bitmap lighting\n");
		return 1;
	}

	UVulkanRenderDevice* FogDevice = new UVulkanRenderDevice;
	FVulkanRenderInterface FogInterface(FogDevice);
	FTestCanvasStream FogStream;
	FogInterface.SetDynamicStream(VS_FixedFunction, &FogStream);
	FogInterface.SetIndexBuffer(nullptr, 0);
	FogInterface.SetDistanceFog(1, 1000.f, 3000.f, FColor(23, 31, 55, 247));
	FogInterface.SetTransform(TT_LocalToWorld, FTranslationMatrix(FVector(0.f, 0.f, 2000.f)));
	FogInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (FogInterface.GetFrame().Vertices.back().FogDepth != 2000.f || !FogInterface.GetFrame().DrawCalls.back().FogEnabled ||
		FogInterface.GetFrame().DrawCalls.back().FogColor != (23u | (31u << 8) | (55u << 16)))
	{
		std::fprintf(stderr, "FAIL: active distance fog did not retain eye depth, range, or color\n");
		return 1;
	}
	FogInterface.State.Projection.M[2][3] = 1.f;
	FogInterface.State.Projection.M[3][3] = 0.f;
	FogInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (FogInterface.GetFrame().Vertices.back().FogDepth != 2000.f || FogInterface.GetFrame().Vertices.back().Position[3] != 2000.f)
	{
		std::fprintf(stderr, "FAIL: perspective fog depth did not match clip-space eye depth\n");
		return 1;
	}
	FogInterface.State.Projection.M[2][3] = 0.f;
	FogInterface.State.Projection.M[3][3] = 1.f;
	FogInterface.PushState();
	FogInterface.SetDistanceFog(0, 0.f, 0.f, FColor(0, 0, 0, 0));
	FogInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (FogInterface.GetFrame().Vertices.back().FogDepth != 0.f || FogInterface.GetFrame().DrawCalls.back().FogEnabled)
	{
		std::fprintf(stderr, "FAIL: fog-disabled draw retained active fog state\n");
		return 1;
	}
	FogInterface.PopState();
	FogInterface.SetBlend(FB_Modulate);
	FogInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (!FogInterface.GetFrame().DrawCalls.back().FogEnabled ||
		FogInterface.GetFrame().DrawCalls.back().FogColor != (127u | (127u << 8) | (127u << 16)))
	{
		std::fprintf(stderr, "FAIL: restored modulate draw did not use the original neutral fog override\n");
		return 1;
	}
	FogInterface.SetBlend(FB_Translucent);
	FogInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (FogInterface.GetFrame().DrawCalls.back().FogColor != 0)
	{
		std::fprintf(stderr, "FAIL: translucent draw did not use the original black fog override\n");
		return 1;
	}
	FSolidColorTexture NestedSkinColor(FColor(255, 255, 255, 255));
	UProxyBitmapMaterial* NestedSkinBitmap = new UProxyBitmapMaterial;
	NestedSkinBitmap->SetTextureInterface(&NestedSkinColor);
	UPSSkinShader* NestedSkin = new UPSSkinShader;
	NestedSkin->Diffuse = NestedSkinBitmap;
	NestedSkin->Color = FColor(255, 255, 255, 255);
	UFinalBlend* NestedBlend = new UFinalBlend;
	NestedBlend->Material = NestedSkin;
	NestedBlend->FrameBufferBlending = FB_Modulate;
	FogInterface.SetMaterial(NestedBlend, nullptr, nullptr, nullptr);
	FogInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (FogInterface.GetFrame().DrawCalls.back().FogColor != (127u | (127u << 8) | (127u << 16)))
	{
		std::fprintf(stderr, "FAIL: nested modulate FinalBlend lost its neutral fog override: color=%08x\n",
			FogInterface.GetFrame().DrawCalls.back().FogColor);
		return 1;
	}
	NestedBlend->FrameBufferBlending = FB_Translucent;
	FogInterface.SetMaterial(NestedBlend, nullptr, nullptr, nullptr);
	FogInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (FogInterface.GetFrame().DrawCalls.back().FogColor != 0)
	{
		std::fprintf(stderr, "FAIL: nested translucent FinalBlend lost its black fog override: color=%08x\n",
			FogInterface.GetFrame().DrawCalls.back().FogColor);
		return 1;
	}

	FBspVertexStream BSPStream;
	BSPStream.Vertices.Add(3);
	appMemzero(&BSPStream.Vertices(0), 3 * sizeof(FBspVertex));
	BSPStream.Vertices(0).U = 0.5f;
	BSPStream.Vertices(0).V = 0.25f;
	BSPStream.Vertices(0).U2 = 0.75f;
	BSPStream.Vertices(0).V2 = 0.125f;
	UVulkanRenderDevice* LightmapDevice = new UVulkanRenderDevice;
	FVulkanRenderInterface LightmapInterface(LightmapDevice);
	FSolidColorTexture Lightmap(FColor(64, 128, 255, 255));
	LightmapInterface.EnableLighting(0, 0, 1, &Lightmap, 0, FSphere(FVector(0.f, 0.f, 0.f), 1.f));
	LightmapInterface.SetMaterial(nullptr, nullptr, nullptr, nullptr);
	LightmapInterface.SetDynamicStream(VS_FixedFunction, &BSPStream);
	LightmapInterface.SetIndexBuffer(nullptr, 0);
	LightmapInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	const FVulkanDrawCall& LightmapCall = LightmapInterface.GetFrame().DrawCalls.back();
	const FVulkanVertex& LightmapVertex = LightmapInterface.GetFrame().Vertices[0];
	if (!LightmapCall.LightmapTexture || LightmapCall.LightmapScale != 2.f || LightmapCall.LightingOnly ||
		LightmapVertex.UV[0] != 0.5f || LightmapVertex.UV[1] != 0.25f ||
		LightmapVertex.UV4[0] != 0.75f || LightmapVertex.UV4[1] != 0.125f)
	{
		std::fprintf(stderr, "FAIL: lightmap texture, 2X state, or independent second UV channel was lost\n");
		return 1;
	}

	FSolidColorTexture DiffuseTexture(FColor(255, 255, 255, 255));
	FSolidColorTexture EmissiveMaskTexture(FColor(255, 255, 255, 4));
	UProxyBitmapMaterial* DiffuseMaterial = new UProxyBitmapMaterial;
	UProxyBitmapMaterial* EmissiveMaskMaterial = new UProxyBitmapMaterial;
	DiffuseMaterial->SetTextureInterface(&DiffuseTexture);
	EmissiveMaskMaterial->SetTextureInterface(&EmissiveMaskTexture);
	FSolidColorTexture OpacitySkinColor(FColor(16, 32, 64, 192));
	FSolidColorTexture OpacityRimColor(FColor(128, 64, 32, 255));
	UProxyBitmapMaterial* OpacitySkinBitmap = new UProxyBitmapMaterial;
	UProxyBitmapMaterial* OpacityRimBitmap = new UProxyBitmapMaterial;
	UProxyBitmapMaterial* OpacityAlphaBitmap = new UProxyBitmapMaterial;
	OpacitySkinBitmap->SetTextureInterface(&OpacitySkinColor);
	OpacityRimBitmap->SetTextureInterface(&OpacityRimColor);
	OpacityAlphaBitmap->SetTextureInterface(&EmissiveMaskTexture);
	UPSSkinShaderOpacity* OpacitySkin = new UPSSkinShaderOpacity;
	OpacitySkin->Diffuse = OpacitySkinBitmap;
	OpacitySkin->Specular = DiffuseMaterial;
	OpacitySkin->RimLight = OpacityRimBitmap;
	OpacitySkin->Opacity = OpacityAlphaBitmap;
	OpacitySkin->Color = FColor(255, 255, 255, 255);
	OpacitySkin->PixelShaderType = PS_SkinShaderOpacity;
	FVulkanRenderInterface OpacityInterface(LightmapDevice);
	OpacityInterface.SetMaterial(OpacitySkin, nullptr, nullptr, nullptr);
	OpacityInterface.SetDynamicStream(VS_FixedFunction, &BSPStream);
	OpacityInterface.SetIndexBuffer(nullptr, 0);
	OpacityInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	const FVulkanDrawCall& OpacityCall = OpacityInterface.GetFrame().DrawCalls.back();
	if (OpacityCall.ShaderType != PS_SkinShaderOpacity || OpacityCall.BlendMode != FB_Overwrite ||
		!OpacityCall.MaskTexture || OpacityCall.MaskTexture->Pixels[3] != 4 ||
		!OpacityCall.SelfIlluminationTexture || OpacityCall.SelfIlluminationTexture->Pixels[2] != 128)
	{
		std::fprintf(stderr, "FAIL: opacity skin shader selection or stage-3 rim binding: shader=%d blend=%d rim=%p alpha=%u\n",
			OpacityCall.ShaderType, OpacityCall.BlendMode, OpacityCall.SelfIlluminationTexture,
			OpacityCall.MaskTexture && OpacityCall.MaskTexture->Pixels.size() == 4 ? OpacityCall.MaskTexture->Pixels[3] : 0);
		return 1;
	}
	OpacitySkin->bUseLightingForSpecular = 1;
	OpacityInterface.SetMaterial(OpacitySkin, nullptr, nullptr, nullptr);
	OpacityInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (OpacityInterface.GetFrame().DrawCalls.back().ShaderType != PS_SkinShaderSpecLightOpacity)
	{
		std::fprintf(stderr, "FAIL: opacity specular-lighting shader selection used BaseShaderType\n");
		return 1;
	}

	UPSTeamSkinShaderOpacity* TeamOpacitySkin = new UPSTeamSkinShaderOpacity;
	TeamOpacitySkin->Diffuse = OpacitySkinBitmap;
	TeamOpacitySkin->Specular = DiffuseMaterial;
	TeamOpacitySkin->Opacity = OpacityAlphaBitmap;
	TeamOpacitySkin->SpecularMask = DiffuseMaterial;
	TeamOpacitySkin->PixelShaderType = PS_TeamSkinShaderOpacity;
	TeamOpacitySkin->Color = FColor(255, 255, 255, 255);
	OpacityInterface.SetMaterial(TeamOpacitySkin, nullptr, nullptr, nullptr);
	OpacityInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (OpacityInterface.GetFrame().DrawCalls.back().ShaderType != PS_TeamSkinShaderOpacity ||
		OpacityInterface.GetFrame().DrawCalls.back().BlendMode != FB_Overwrite)
	{
		std::fprintf(stderr, "FAIL: team-opacity skin did not use original opaque/alpha-test state\n");
		return 1;
	}
	TeamOpacitySkin->bUseLightingForSpecular = 1;
	OpacityInterface.SetMaterial(TeamOpacitySkin, nullptr, nullptr, nullptr);
	OpacityInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (OpacityInterface.GetFrame().DrawCalls.back().ShaderType != PS_TeamSkinShaderSpecLightOpacity)
	{
		std::fprintf(stderr, "FAIL: team-opacity specular-lighting shader selection used BaseShaderType\n");
		return 1;
	}
	UPSTeamSkinShader* TranslucentTeamSkin = new UPSTeamSkinShader;
	TranslucentTeamSkin->Diffuse = OpacitySkinBitmap;
	TranslucentTeamSkin->Specular = DiffuseMaterial;
	TranslucentTeamSkin->SpecularMask = DiffuseMaterial;
	TranslucentTeamSkin->BaseShaderType = PS_TeamSkinShader;
	TranslucentTeamSkin->PixelShaderType = PS_TeamSkinShader;
	TranslucentTeamSkin->Color = FColor(255, 255, 255, 0);
	OpacityInterface.SetMaterial(TranslucentTeamSkin, nullptr, nullptr, nullptr);
	OpacityInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (OpacityInterface.GetFrame().DrawCalls.back().ShaderType != PS_TeamSkinShaderSpecLightAlpha ||
		OpacityInterface.GetFrame().DrawCalls.back().BlendMode != FB_AlphaBlend)
	{
		std::fprintf(stderr, "FAIL: translucent team skin did not select its original alpha shader and blend\n");
		return 1;
	}

	TranslucentTeamSkin->Color = FColor(255, 255, 255, 255);
	TranslucentTeamSkin->PixelShaderType = PS_TeamSkinShader;
	UColorModifier* TranslucentTeamModifier = new UColorModifier;
	TranslucentTeamModifier->Material = TranslucentTeamSkin;
	TranslucentTeamModifier->Color = FColor(128, 64, 32, 0);
	OpacityInterface.SetMaterial(TranslucentTeamModifier, nullptr, nullptr, nullptr);
	OpacityInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	const FVulkanDrawCall& ModifiedTeamCall = OpacityInterface.GetFrame().DrawCalls.back();
	if (ModifiedTeamCall.ShaderType != PS_TeamSkinShaderSpecLightAlpha ||
		ModifiedTeamCall.BlendMode != FB_AlphaBlend || ModifiedTeamCall.ShaderColor[0] != 128.f / 255.f ||
		ModifiedTeamCall.ShaderColor[1] != 64.f / 255.f || ModifiedTeamCall.ShaderColor[2] != 32.f / 255.f ||
		ModifiedTeamCall.Tint[0] != 1.f || ModifiedTeamCall.Tint[1] != 1.f || ModifiedTeamCall.Tint[2] != 1.f)
	{
		std::fprintf(stderr, "FAIL: modifier-adjusted translucent team skin has wrong alpha shader, blend, or effective color\n");
		return 1;
	}

	UPSEmissiveShader* EmissiveMaterial = new UPSEmissiveShader;
	EmissiveMaterial->Diffuse = DiffuseMaterial;
	EmissiveMaterial->EmissiveMask = EmissiveMaskMaterial;
	EmissiveMaterial->EmissiveBlendMode = EBM_Normal;
	FVulkanRenderInterface EmissiveInterface(LightmapDevice);
	EmissiveInterface.SetMaterial(EmissiveMaterial, nullptr, nullptr, nullptr);
	EmissiveInterface.SetDynamicStream(VS_FixedFunction, &BSPStream);
	EmissiveInterface.SetIndexBuffer(nullptr, 0);
	EmissiveInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	const FVulkanDrawCall& EmissiveCall = EmissiveInterface.GetFrame().DrawCalls.back();
	if (EmissiveCall.ShaderType != PS_EmissiveShaderDiffuseOnly || !EmissiveCall.MaskTexture ||
		EmissiveCall.MaskTexture->Pixels.size() != 4 || EmissiveCall.MaskTexture->Pixels[3] != 4)
	{
		std::fprintf(stderr, "FAIL: actual emissive material discarded its stage-3 mask\n");
		return 1;
	}
	UPSEmissiveShader* EmissiveSpecularMaterial = new UPSEmissiveShader;
	EmissiveSpecularMaterial->Diffuse = DiffuseMaterial;
	EmissiveSpecularMaterial->Specular = OpacityRimBitmap;
	EmissiveSpecularMaterial->SpecularMask = DiffuseMaterial;
	EmissiveSpecularMaterial->EmissiveMask = EmissiveMaskMaterial;
	FVulkanRenderInterface EmissiveSpecularInterface(LightmapDevice);
	EmissiveSpecularInterface.SetMaterial(EmissiveSpecularMaterial, nullptr, nullptr, nullptr);
	EmissiveSpecularInterface.SetDynamicStream(VS_FixedFunction, &BSPStream);
	EmissiveSpecularInterface.SetIndexBuffer(nullptr, 0);
	EmissiveSpecularInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	const FVulkanDrawCall& EmissiveSpecularCall = EmissiveSpecularInterface.GetFrame().DrawCalls.back();
	if (EmissiveSpecularCall.ShaderType != PS_EmissiveShaderSpec || !EmissiveSpecularCall.SpecularTexture ||
		EmissiveSpecularCall.SpecularTexture->Pixels.size() != 4 || EmissiveSpecularCall.SpecularTexture->Pixels[0] != 32)
	{
		std::fprintf(stderr, "FAIL: emissive shader lost its stage-1 specular texture: shader=%d texture=%p\n",
			EmissiveSpecularCall.ShaderType, EmissiveSpecularCall.SpecularTexture);
		return 1;
	}

	UProxyBitmapMaterial* SelfMaterial = new UProxyBitmapMaterial;
	SelfMaterial->SetTextureInterface(&DiffuseTexture);
	UShader* OrdinaryMaterial = new UShader;
	OrdinaryMaterial->Diffuse = DiffuseMaterial;
	OrdinaryMaterial->Specular = DiffuseMaterial;
	OrdinaryMaterial->SpecularityMask = DiffuseMaterial;
	OrdinaryMaterial->SelfIllumination = SelfMaterial;
	OrdinaryMaterial->SelfIlluminationMask = EmissiveMaskMaterial;
	OrdinaryMaterial->PerformLightingOnSpecularPass = 0;
	FVulkanRenderInterface OrdinaryInterface(LightmapDevice);
	OrdinaryInterface.SetCullMode(CM_CW);
	OrdinaryMaterial->TwoSided = 0;
	OrdinaryInterface.SetMaterial(OrdinaryMaterial, nullptr, nullptr, nullptr);
	OrdinaryInterface.SetDynamicStream(VS_FixedFunction, &BSPStream);
	OrdinaryInterface.SetIndexBuffer(nullptr, 0);
	OrdinaryInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	const FVulkanDrawCall& OrdinaryCall = OrdinaryInterface.GetFrame().DrawCalls.back();
	if (OrdinaryCall.CullMode != CM_CW)
	{
		std::fprintf(stderr, "FAIL: one-sided shader discarded requested CW culling: mode=%d\n", OrdinaryCall.CullMode);
		return 1;
	}
	OrdinaryMaterial->TwoSided = 1;
	OrdinaryInterface.SetMaterial(OrdinaryMaterial, nullptr, nullptr, nullptr);
	OrdinaryInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (OrdinaryInterface.GetFrame().DrawCalls.back().CullMode != CM_None)
	{
		std::fprintf(stderr, "FAIL: two-sided shader retained CW culling: mode=%d\n", OrdinaryInterface.GetFrame().DrawCalls.back().CullMode);
		return 1;
	}
	OrdinaryMaterial->TwoSided = 0;
	UPSDiffuseOpacitySpecularMask* GlassCull = new UPSDiffuseOpacitySpecularMask;
	GlassCull->Diffuse = DiffuseMaterial;
	GlassCull->Specular = DiffuseMaterial;
	GlassCull->SpecMask = DiffuseMaterial;
	GlassCull->bIsTwoSided = 1;
	OrdinaryInterface.SetMaterial(GlassCull, nullptr, nullptr, nullptr);
	OrdinaryInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (OrdinaryInterface.GetFrame().DrawCalls.back().CullMode != CM_None)
	{
		std::fprintf(stderr, "FAIL: two-sided optimized glass shader retained CW culling: mode=%d\n",
			OrdinaryInterface.GetFrame().DrawCalls.back().CullMode);
		return 1;
	}
	GlassCull->bIsTwoSided = 0;
	OrdinaryInterface.SetMaterial(GlassCull, nullptr, nullptr, nullptr);
	OrdinaryInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (OrdinaryInterface.GetFrame().DrawCalls.back().CullMode != CM_CW)
	{
		std::fprintf(stderr, "FAIL: one-sided optimized glass shader discarded requested CW culling: mode=%d\n",
			OrdinaryInterface.GetFrame().DrawCalls.back().CullMode);
		return 1;
	}
	GlassCull->bIsTwoSided = 1;
	UFinalBlend* GlassCullBlend = ConstructObject<UFinalBlend>(UFinalBlend::StaticClass());
	GlassCullBlend->Material = GlassCull;
	GlassCullBlend->TwoSided = 0;
	GlassCullBlend->ZWrite = 1;
	GlassCullBlend->ZTest = 1;
	OrdinaryInterface.SetMaterial(GlassCullBlend, nullptr, nullptr, nullptr);
	OrdinaryInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (OrdinaryInterface.GetFrame().DrawCalls.back().CullMode != CM_CW)
	{
		std::fprintf(stderr, "FAIL: one-sided final blend did not override optimized glass culling: mode=%d\n",
			OrdinaryInterface.GetFrame().DrawCalls.back().CullMode);
		return 1;
	}
	GlassCull->bIsTwoSided = 0;
	UColorModifier* GlassCullModifier = ConstructObject<UColorModifier>(UColorModifier::StaticClass());
	GlassCullModifier->Material = GlassCull;
	GlassCullModifier->RenderTwoSided = 1;
	UFinalBlend* TwoSidedGlassCullBlend = ConstructObject<UFinalBlend>(UFinalBlend::StaticClass());
	TwoSidedGlassCullBlend->Material = GlassCull;
	TwoSidedGlassCullBlend->TwoSided = 1;
	TwoSidedGlassCullBlend->ZWrite = 1;
	TwoSidedGlassCullBlend->ZTest = 1;
	OrdinaryInterface.SetMaterial(TwoSidedGlassCullBlend, nullptr, nullptr, nullptr);
	OrdinaryInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (OrdinaryInterface.GetFrame().DrawCalls.back().CullMode != CM_None)
	{
		std::fprintf(stderr, "FAIL: two-sided final blend did not override one-sided optimized glass culling: mode=%d\n",
			OrdinaryInterface.GetFrame().DrawCalls.back().CullMode);
		return 1;
	}
	GlassCull->bIsTwoSided = 0;
	OrdinaryInterface.SetMaterial(GlassCullModifier, nullptr, nullptr, nullptr);
	OrdinaryInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (OrdinaryInterface.GetFrame().DrawCalls.back().CullMode != CM_CW)
	{
		std::fprintf(stderr, "FAIL: one-sided optimized shader did not override enclosing color-modifier culling: mode=%d\n",
			OrdinaryInterface.GetFrame().DrawCalls.back().CullMode);
		return 1;
	}
	GlassCull->bIsTwoSided = 1;
	OrdinaryInterface.SetMaterial(GlassCullModifier, nullptr, nullptr, nullptr);
	OrdinaryInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (OrdinaryInterface.GetFrame().DrawCalls.back().CullMode != CM_None)
	{
		std::fprintf(stderr, "FAIL: two-sided optimized shader was not retained inside color modifier: mode=%d\n",
			OrdinaryInterface.GetFrame().DrawCalls.back().CullMode);
		return 1;
	}
	GlassCull->bIsTwoSided = 0;
	UFinalBlend* NestedOuterGlassCullBlend = ConstructObject<UFinalBlend>(UFinalBlend::StaticClass());
	NestedOuterGlassCullBlend->Material = GlassCullModifier;
	NestedOuterGlassCullBlend->TwoSided = 0;
	NestedOuterGlassCullBlend->ZWrite = 1;
	NestedOuterGlassCullBlend->ZTest = 1;
	OrdinaryInterface.SetMaterial(NestedOuterGlassCullBlend, nullptr, nullptr, nullptr);
	OrdinaryInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (OrdinaryInterface.GetFrame().DrawCalls.back().CullMode != CM_None)
	{
		std::fprintf(stderr, "FAIL: inner color modifier did not contribute to final-blend culling: mode=%d\n",
			OrdinaryInterface.GetFrame().DrawCalls.back().CullMode);
		return 1;
	}
	GlassCull->bIsTwoSided = 1;
	UColorModifier* OuterGlassCullModifier = ConstructObject<UColorModifier>(UColorModifier::StaticClass());
	OuterGlassCullModifier->Material = GlassCullBlend;
	OuterGlassCullModifier->RenderTwoSided = 1;
	GlassCullBlend->TwoSided = 0;
	OrdinaryInterface.SetMaterial(OuterGlassCullModifier, nullptr, nullptr, nullptr);
	OrdinaryInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (OrdinaryInterface.GetFrame().DrawCalls.back().CullMode != CM_CW)
	{
		std::fprintf(stderr, "FAIL: inner final blend did not override outer color-modifier culling: mode=%d\n",
			OrdinaryInterface.GetFrame().DrawCalls.back().CullMode);
		return 1;
	}
	UFinalBlend* CullBlend = ConstructObject<UFinalBlend>(UFinalBlend::StaticClass());
	CullBlend->Material = OrdinaryMaterial;
	CullBlend->TwoSided = 1;
	CullBlend->ZWrite = 1;
	CullBlend->ZTest = 1;
	OrdinaryInterface.SetMaterial(CullBlend, nullptr, nullptr, nullptr);
	OrdinaryInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (OrdinaryInterface.GetFrame().DrawCalls.back().CullMode != CM_None)
	{
		std::fprintf(stderr, "FAIL: two-sided final blend retained CW culling: mode=%d\n", OrdinaryInterface.GetFrame().DrawCalls.back().CullMode);
		return 1;
	}
	const INT ExpectedWriteMasks[4] = {0, 2, 3, 1};
	for (INT Mask = 0; Mask < 4; ++Mask)
	{
		CullBlend->ColorWriteEnable = (Mask & 1) != 0;
		CullBlend->AlphaWriteEnable = (Mask & 2) != 0;
		OrdinaryInterface.SetMaterial(CullBlend, nullptr, nullptr, nullptr);
		OrdinaryInterface.DrawPrimitive(PT_TriangleList, 0, 1);
		if (OrdinaryInterface.GetFrame().DrawCalls.back().ColorWriteEnable != ExpectedWriteMasks[Mask])
		{
			std::fprintf(stderr, "FAIL: final blend color/alpha write mask %d became %d; expected %d\n",
				Mask, OrdinaryInterface.GetFrame().DrawCalls.back().ColorWriteEnable, ExpectedWriteMasks[Mask]);
			return 1;
		}
	}
	CullBlend->FrameBufferBlending = FB_Invisible;
	CullBlend->ZTest = 0;
	OrdinaryInterface.SetMaterial(CullBlend, nullptr, nullptr, nullptr);
	OrdinaryInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (OrdinaryInterface.GetFrame().DrawCalls.back().Layer != 0)
	{
		std::fprintf(stderr, "FAIL: invisible depth reset queued after the scene resolve\n");
		return 1;
	}
	UColorModifier* CullColor = ConstructObject<UColorModifier>(UColorModifier::StaticClass());
	CullColor->Material = OrdinaryMaterial;
	CullColor->RenderTwoSided = 1;
	OrdinaryInterface.SetMaterial(CullColor, nullptr, nullptr, nullptr);
	OrdinaryInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (OrdinaryInterface.GetFrame().DrawCalls.back().CullMode != CM_None)
	{
		std::fprintf(stderr, "FAIL: two-sided color modifier retained CW culling: mode=%d\n", OrdinaryInterface.GetFrame().DrawCalls.back().CullMode);
		return 1;
	}
	if (!OrdinaryCall.SpecularTexture || !OrdinaryCall.SelfIlluminationTexture || !OrdinaryCall.MaskTexture ||
		(OrdinaryCall.MaterialFlags & (VMF_Specular | VMF_SpecularMaskDiffuse | VMF_SelfIlluminationMask)) !=
		(VMF_Specular | VMF_SpecularMaskDiffuse | VMF_SelfIlluminationMask))
	{
		std::fprintf(stderr, "FAIL: ordinary shader lost specular or self-illumination channels\n");
		return 1;
	}
	OrdinaryMaterial->SelfIlluminationMask = nullptr;
	OrdinaryInterface.SetMaterial(OrdinaryMaterial, nullptr, nullptr, nullptr);
	OrdinaryInterface.EnableLighting(0, 0, 1, &Lightmap, 0);
	OrdinaryInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	const FVulkanDrawCall& UnlitCall = OrdinaryInterface.GetFrame().DrawCalls.back();
	if (UnlitCall.LightmapTexture || !(UnlitCall.MaterialFlags & VMF_Unlit) || !UnlitCall.Texture)
	{
		std::fprintf(stderr, "FAIL: unlit self-illumination did not replace diffuse and suppress the lightmap\n");
		return 1;
	}

	OrdinaryMaterial->SelfIllumination = nullptr;
	OrdinaryMaterial->SelfIlluminationMask = nullptr;
	FVulkanRenderInterface DiffuseLightingInterface(LightmapDevice);
	DiffuseLightingInterface.SetDynamicStream(VS_FixedFunction, &BSPStream);
	for (INT Mode = 0; Mode < 4; ++Mode)
	{
		DiffuseLightingInterface.EnableLighting(Mode == 3, Mode == 1 || Mode == 2, Mode != 1, nullptr, 0);
		DiffuseLightingInterface.SetMaterial(OrdinaryMaterial, nullptr, nullptr, nullptr);
		DiffuseLightingInterface.DrawPrimitive(PT_TriangleList, 0, 1);
		const FVulkanDrawCall& LightingCall = DiffuseLightingInterface.GetFrame().DrawCalls.back();
		if (bool(LightingCall.MaterialFlags & VMF_DiffuseLighting2X) != (Mode >= 2))
		{
			std::fprintf(stderr, "FAIL: ordinary bitmap shader mode %d has incorrect 2x diffuse lighting selection (flags=%d)\n", Mode, LightingCall.MaterialFlags);
			return 1;
		}
	}
	OrdinaryMaterial->Opacity = DiffuseMaterial;
	const size_t OpacityPass = DiffuseLightingInterface.GetFrame().DrawCalls.size();
	DiffuseLightingInterface.SetMaterial(OrdinaryMaterial, nullptr, nullptr, nullptr);
	DiffuseLightingInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (DiffuseLightingInterface.GetFrame().DrawCalls.size() != OpacityPass + 2 ||
		DiffuseLightingInterface.GetFrame().DrawCalls.back().BlendMode != FB_ShadowBlend)
	{
		std::fprintf(stderr, "FAIL: the specular of a shader with an opacity is not added in a pass of its own (%d calls, blend=%d)\n",
			INT(DiffuseLightingInterface.GetFrame().DrawCalls.size() - OpacityPass), DiffuseLightingInterface.GetFrame().DrawCalls.back().BlendMode);
		return 1;
	}
	const INT OpacityLightingFlags = DiffuseLightingInterface.GetFrame().DrawCalls[OpacityPass].MaterialFlags;
	OrdinaryMaterial->Opacity = nullptr;
	OrdinaryMaterial->SelfIllumination = SelfMaterial;
	DiffuseLightingInterface.SetMaterial(OrdinaryMaterial, nullptr, nullptr, nullptr);
	DiffuseLightingInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	const INT UnlitLightingFlags = DiffuseLightingInterface.GetFrame().DrawCalls.back().MaterialFlags;
	DiffuseLightingInterface.SetMaterial(OpacitySkin, nullptr, nullptr, nullptr);
	DiffuseLightingInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	const INT PixelShaderLightingFlags = DiffuseLightingInterface.GetFrame().DrawCalls.back().MaterialFlags;
	if (!(OpacityLightingFlags & VMF_DiffuseLighting2X))
	{
		std::fprintf(stderr, "FAIL: shader with an opacity lost the 2x diffuse lighting of Direct3D 8\n");
		return 1;
	}
	if ((UnlitLightingFlags | PixelShaderLightingFlags) & VMF_DiffuseLighting2X)
	{
		std::fprintf(stderr, "FAIL: fixed-function 2x diffuse lighting leaked into an excluded material\n");
		return 1;
	}
	OrdinaryMaterial->SelfIllumination = nullptr;
	OrdinaryMaterial->SpecularityMask = EmissiveMaskMaterial;
	OrdinaryInterface.SetMaterial(OrdinaryMaterial, nullptr, nullptr, nullptr);
	OrdinaryInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	const FVulkanDrawCall& ExplicitMaskCall = OrdinaryInterface.GetFrame().DrawCalls.back();
	const FVulkanVertex& ExplicitMaskVertex = OrdinaryInterface.GetFrame().Vertices[0];
	if (!ExplicitMaskCall.SpecularMaskTexture || !(ExplicitMaskCall.MaterialFlags & VMF_SpecularMaskTexture) ||
		ExplicitMaskVertex.UV7[0] != 0.5f || ExplicitMaskVertex.UV7[1] != 0.25f)
	{
		std::fprintf(stderr, "FAIL: explicit specular mask lost its texture or UV channel\n");
		return 1;
	}
	{
		// D3D8 HandleCombinedMaterial gives Material1, Material2 and Mask each a copy of the
		// enclosing modifiers plus only their own; Material2's panner must not move the others.
		UTexMatrix* Material2Scale = ConstructObject<UTexMatrix>(UTexMatrix::StaticClass());
		Material2Scale->Material = SelfMaterial;
		Material2Scale->Matrix = FMatrix::Identity;
		Material2Scale->Matrix.M[0][0] = 2.f;
		Material2Scale->Matrix.M[1][1] = 3.f;
		UCombiner* PannedCombiner = ConstructObject<UCombiner>(UCombiner::StaticClass());
		PannedCombiner->Material1 = DiffuseMaterial;
		PannedCombiner->Material2 = Material2Scale;
		PannedCombiner->Mask = EmissiveMaskMaterial;
		PannedCombiner->CombineOperation = CO_AlphaBlend_With_Mask;
		UTexMatrix* OuterScale = ConstructObject<UTexMatrix>(UTexMatrix::StaticClass());
		OuterScale->Material = PannedCombiner;
		OuterScale->Matrix = FMatrix::Identity;
		OuterScale->Matrix.M[0][0] = 4.f;
		OuterScale->Matrix.M[1][1] = 4.f;
		FVulkanRenderInterface CombinerInterface(LightmapDevice);
		CombinerInterface.SetDynamicStream(VS_FixedFunction, &BSPStream);
		CombinerInterface.SetIndexBuffer(nullptr, 0);
		CombinerInterface.SetMaterial(OuterScale, nullptr, nullptr, nullptr);
		CombinerInterface.DrawPrimitive(PT_TriangleList, 0, 1);
		const FVulkanVertex& CombinerVertex = CombinerInterface.GetFrame().Vertices[0];
		if (CombinerVertex.UV[0] != 2.f || CombinerVertex.UV[1] != 1.f ||
			CombinerVertex.UV2[0] != 4.f || CombinerVertex.UV2[1] != 3.f ||
			CombinerVertex.UV3[0] != 2.f || CombinerVertex.UV3[1] != 1.f)
		{
			std::fprintf(stderr, "FAIL: combiner Material2 modifier leaked into Material1/Mask: UV=%f,%f UV2=%f,%f UV3=%f,%f; expected 2,1 4,3 2,1\n",
				CombinerVertex.UV[0], CombinerVertex.UV[1], CombinerVertex.UV2[0], CombinerVertex.UV2[1], CombinerVertex.UV3[0], CombinerVertex.UV3[1]);
			return 1;
		}

		// A combiner inside a combiner (HUD_Overlay_Annoucement_CMB) keeps both blends and all three textures.
		PannedCombiner->Mask = nullptr;
		PannedCombiner->CombineOperation = CO_Multiply;
		PannedCombiner->Modulate2X = 1;
		UTexMatrix* OperandScale = ConstructObject<UTexMatrix>(UTexMatrix::StaticClass());
		OperandScale->Material = SelfMaterial;
		OperandScale->Matrix = FMatrix::Identity;
		OperandScale->Matrix.M[0][0] = 5.f;
		OperandScale->Matrix.M[1][1] = 7.f;
		UCombiner* OuterCombiner = ConstructObject<UCombiner>(UCombiner::StaticClass());
		OuterCombiner->CombineOperation = CO_Subtract;
		OuterCombiner->AlphaOperation = AO_Multiply;
		OuterScale->Material = OuterCombiner;
		for (INT Swapped = 0; Swapped < 2; ++Swapped)
		{
			OuterCombiner->Material1 = Swapped ? (UMaterial*)OperandScale : PannedCombiner;
			OuterCombiner->Material2 = Swapped ? (UMaterial*)PannedCombiner : OperandScale;
			const size_t FirstVertex = CombinerInterface.GetFrame().Vertices.size();
			CombinerInterface.SetMaterial(OuterScale, nullptr, nullptr, nullptr);
			CombinerInterface.DrawPrimitive(PT_TriangleList, 0, 1);
			const FVulkanDrawCall& Call = CombinerInterface.GetFrame().DrawCalls.back();
			const FVulkanVertex& Vertex = CombinerInterface.GetFrame().Vertices[FirstVertex];
			const int Outer = VulkanCombinerStep(CO_Subtract, AO_Multiply, 1, 0, Swapped != 0);
			const int Inner = VulkanCombinerStep(CO_Multiply, AO_Use_Mask, 3, 1);
			if (Call.CombinerSteps[0] != Outer || Call.CombinerSteps[1] != Inner || Call.CombinerSteps[2] ||
				!Call.Texture || !Call.Texture2 || !Call.CombinerTexture ||
				Vertex.UV[0] != 2.f || Vertex.UV[1] != 1.f || Vertex.UV2[0] != 10.f || Vertex.UV2[1] != 7.f ||
				Vertex.UV9[0] != 4.f || Vertex.UV9[1] != 3.f)
			{
				std::fprintf(stderr, "FAIL: nested combiner %d: steps=%d,%d,%d expected %d,%d,0; UV=%f,%f UV2=%f,%f UV9=%f,%f; expected 2,1 10,7 4,3\n",
					Swapped, Call.CombinerSteps[0], Call.CombinerSteps[1], Call.CombinerSteps[2], Outer, Inner,
					Vertex.UV[0], Vertex.UV[1], Vertex.UV2[0], Vertex.UV2[1], Vertex.UV9[0], Vertex.UV9[1]);
				return 1;
			}
		}

		// A constant operand is a color of its own, not a tint of the texture.
		UConstantColor* HalfRed = ConstructObject<UConstantColor>(UConstantColor::StaticClass());
		HalfRed->Color = FColor(255, 0, 0, 51);
		PannedCombiner->Material2 = HalfRed;
		CombinerInterface.SetMaterial(PannedCombiner, nullptr, nullptr, nullptr);
		CombinerInterface.DrawPrimitive(PT_TriangleList, 0, 1);
		const FVulkanDrawCall& ConstantCall = CombinerInterface.GetFrame().DrawCalls.back();
		if (ConstantCall.Texture || !ConstantCall.Texture2 || ConstantCall.CombinerSteps[1] ||
			ConstantCall.CombinerSteps[0] != VulkanCombinerStep(CO_Multiply, AO_Use_Mask, 1, 1, true) ||
			ConstantCall.Tint[0] != 1.f || ConstantCall.Tint[1] != 0.f || ConstantCall.Tint[3] != 0.2f)
		{
			std::fprintf(stderr, "FAIL: combiner with a constant color: textures=%p,%p step=%d tint=%f,%f,%f,%f\n", ConstantCall.Texture, ConstantCall.Texture2,
				ConstantCall.CombinerSteps[0], ConstantCall.Tint[0], ConstantCall.Tint[1], ConstantCall.Tint[2], ConstantCall.Tint[3]);
			return 1;
		}

		// D3D8 swaps two bitmaps to get an inverted mask from Material2.
		PannedCombiner->Material2 = Material2Scale;
		PannedCombiner->Mask = Material2Scale;
		PannedCombiner->InvertMask = 1;
		CombinerInterface.SetMaterial(PannedCombiner, nullptr, nullptr, nullptr);
		const int InvertedStep = CombinerInterface.Material.CombinerSteps[0];
		PannedCombiner->Mask = HalfRed;
		CombinerInterface.SetMaterial(PannedCombiner, nullptr, nullptr, nullptr);
		const int ConstantStep = CombinerInterface.Material.CombinerSteps[0];
		PannedCombiner->InvertMask = 0;
		if (InvertedStep != VulkanCombinerStep(CO_Multiply, AO_Use_Mask, 1, 1, true, true) ||
			ConstantStep != VulkanCombinerStep(CO_Multiply, AO_Use_Mask, 1, 1, false, false, CMS_Constant, 51))
		{
			std::fprintf(stderr, "FAIL: combiner masks: inverted Material2 %d, constant color %d\n", InvertedStep, ConstantStep);
			return 1;
		}

		// A combiner as specular is a pass of its own, which keeps both operands.
		UShader* CombinedSpecular = ConstructObject<UShader>(UShader::StaticClass());
		CombinedSpecular->Diffuse = DiffuseMaterial;
		CombinedSpecular->Specular = PannedCombiner;
		PannedCombiner->Mask = nullptr;
		UMaterial* const SpecularOperands[][2] = {{EmissiveMaskMaterial, nullptr}, {EmissiveMaskMaterial, HalfRed}, {HalfRed, EmissiveMaskMaterial}};
		CombinerInterface.SetMaterial(EmissiveMaskMaterial, nullptr, nullptr, nullptr);
		const FVulkanTexture* CombinedTexture = CombinerInterface.Material.Texture;
		for (const auto& Operands : SpecularOperands)
		{
			PannedCombiner->Material1 = Operands[0];
			PannedCombiner->Material2 = Operands[1];
			CombinerInterface.SetMaterial(CombinedSpecular, nullptr, nullptr, nullptr);
			const auto Passes = CombinerInterface.Material.NextPasses;
			if (!CombinedTexture || !Passes || Passes->size() != 1 ||
				(Passes->front().Texture != CombinedTexture && Passes->front().Texture2 != CombinedTexture))
			{
				std::fprintf(stderr, "FAIL: specular combiner case %d lost its texture\n", INT(&Operands - SpecularOperands));
				return 1;
			}
		}
		PannedCombiner->Material1 = DiffuseMaterial;

		// The mask of a combiner must not replace the self illumination mask of the shader.
		PannedCombiner->Material2 = Material2Scale;
		PannedCombiner->Mask = Material2Scale;
		UShader* MaskedGlow = ConstructObject<UShader>(UShader::StaticClass());
		MaskedGlow->Diffuse = OuterCombiner;
		MaskedGlow->SelfIllumination = SelfMaterial;
		MaskedGlow->SelfIlluminationMask = EmissiveMaskMaterial;
		CombinerInterface.SetMaterial(EmissiveMaskMaterial, nullptr, nullptr, nullptr);
		const FVulkanTexture* GlowMask = CombinerInterface.Material.Texture;
		CombinerInterface.SetMaterial(MaskedGlow, nullptr, nullptr, nullptr);
		if (CombinerInterface.Material.MaskTexture != GlowMask || CombinerInterface.Material.CombinerSlots & 4 ||
			((CombinerInterface.Material.CombinerSteps[1] >> 12) & 7) != CMS_Operand)
		{
			std::fprintf(stderr, "FAIL: combiner took the self illumination mask slot: slots=%d step=%d\n",
				CombinerInterface.Material.CombinerSlots, CombinerInterface.Material.CombinerSteps[1]);
			return 1;
		}
	}

	UTexPanner* MultiSpecTexture = ConstructObject<UTexPanner>(UTexPanner::StaticClass());
	MultiSpecTexture->Material = DiffuseMaterial;
	UTexPanner* MultiSpecMask = ConstructObject<UTexPanner>(UTexPanner::StaticClass());
	MultiSpecMask->Material = EmissiveMaskMaterial;
	UShader* MaskedSpecularMaterial = new UShader;
	MaskedSpecularMaterial->Diffuse = DiffuseMaterial;
	MaskedSpecularMaterial->SelfIllumination = SelfMaterial;
	MaskedSpecularMaterial->SelfIlluminationMask = EmissiveMaskMaterial;
	MaskedSpecularMaterial->Specular = MultiSpecTexture;
	MaskedSpecularMaterial->SpecularityMask = MultiSpecMask;
	MaskedSpecularMaterial->TwoSided = 1;
	FVulkanRenderInterface MultiSpecInterface(LightmapDevice);
	MultiSpecInterface.SetCullMode(CM_CW);
	MultiSpecInterface.EnableLighting(0, 0, 1, nullptr, 0);
	INT MultiSpecPasses = 0;
	const INT MultiSpecResult = MultiSpecInterface.SetMaterial(MaskedSpecularMaterial, nullptr, nullptr, &MultiSpecPasses);
	MultiSpecInterface.SetDynamicStream(VS_FixedFunction, &BSPStream);
	MultiSpecInterface.SetIndexBuffer(nullptr, 0);
	MultiSpecInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	const FVulkanFrame& MultiSpecFrame = MultiSpecInterface.GetFrame();
	if (MultiSpecResult != 2 || MultiSpecPasses != 2 || MultiSpecFrame.DrawCalls.size() != 2)
	{
		std::fprintf(stderr, "FAIL: four-stage masked specular material lost its second pass: result=%d passes=%d calls=%llu\n",
			MultiSpecResult, MultiSpecPasses, (unsigned long long)MultiSpecFrame.DrawCalls.size());
		return 1;
	}
	const FVulkanDrawCall& MaskedBaseCall = MultiSpecFrame.DrawCalls[0];
	const FVulkanDrawCall& MaskedSpecularCall = MultiSpecFrame.DrawCalls[1];
	if ((MaskedBaseCall.MaterialFlags & VMF_Specular) || MaskedSpecularCall.Texture != MaskedBaseCall.SpecularTexture ||
		MaskedSpecularCall.MaskTexture != MaskedBaseCall.SpecularMaskTexture || MaskedSpecularCall.BlendMode != FB_ShadowBlend ||
		MaskedSpecularCall.DepthWrite || MaskedSpecularCall.CullMode != CM_None || MaskedSpecularCall.ColorWriteEnable != 2)
	{
		std::fprintf(stderr, "FAIL: masked specular pass does not preserve original textures, alpha blend, depth, or two-sided state\n");
		return 1;
	}

	AActor* LightActor = new AActor;
	LightActor->LightEffect = LE_None;
	FDynamicLight Light(LightActor);
	Light.LightEffect = LE_None;
	Light.Position = FVector(0.f, 0.f, 10.f);
	Light.Radius = 100.f;
	Light.Color = FPlane(1.f, 0.5f, 0.25f, 1.f);
	Light.Alpha = 1.f;
	BSPStream.Vertices(0).Normal = FVector(0.f, 0.f, 1.f);
	FVulkanRenderInterface DynamicInterface(LightmapDevice);
	DynamicInterface.SetAmbientLight(FColor(0, 0, 0, 0));
	DynamicInterface.EnableLighting(1, 0, 0, nullptr, 0);
	DynamicInterface.SetLight(0, &Light);
	DynamicInterface.SetMaterial(nullptr, nullptr, nullptr, nullptr);
	DynamicInterface.SetDynamicStream(VS_FixedFunction, &BSPStream);
	DynamicInterface.SetIndexBuffer(nullptr, 0);
	DynamicInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	FColor ExpectedLight = FColor(Light.Color * Light.SampleIntensity(FVector(0.f, 0.f, 0.f), FVector(0.f, 0.f, 1.f)));
	ExpectedLight.A = 255;
	if (DynamicInterface.GetFrame().Vertices[0].Color != ExpectedLight.DWColor())
	{
		std::fprintf(stderr, "FAIL: dynamic point light did not illuminate the vertex normal; got=%08x expected=%08x intensity=%f radius=%f z=%f\n",
			DynamicInterface.GetFrame().Vertices[0].Color, ExpectedLight.DWColor(),
			Light.SampleIntensity(FVector(0.f, 0.f, 0.f), FVector(0.f, 0.f, 1.f)), Light.Radius, Light.Position.Z);
		return 1;
	}

	FVulkanRenderInterface NoLightInterface(LightmapDevice);
	NoLightInterface.SetAmbientLight(FColor(64, 32, 16, 0));
	NoLightInterface.EnableLighting(1, 0, 0, nullptr, 0);
	NoLightInterface.SetMaterial(nullptr, nullptr, nullptr, nullptr);
	NoLightInterface.SetDynamicStream(VS_FixedFunction, &BSPStream);
	NoLightInterface.SetIndexBuffer(nullptr, 0);
	NoLightInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (NoLightInterface.GetFrame().Vertices[0].Color != FColor(64, 32, 16, 255).DWColor())
	{
		std::fprintf(stderr, "FAIL: global ambient baseline was discarded with no dynamic lights\n");
		return 1;
	}

	const FVertexComponent PackedLayout[] = {
		FVertexComponent(CT_PByte3, FVF_Position), FVertexComponent(CT_PByte2, FVF_TexCoord0),
		FVertexComponent(CT_RGBA4, FVF_Diffuse)};
	const BYTE PackedBytes[] = {
		255, 128, 0, 64, 32, 255, 128, 64, 32,
		0, 64, 255, 128, 64, 32, 64, 128, 255};
	FTestVertexStream PackedStream(PackedBytes, sizeof(PackedBytes), 9, PackedLayout, 3);
	FVulkanRenderInterface PackedInterface(nullptr);
	FVertexStream* PackedInputs[] = {&PackedStream};
	PackedInterface.SetVertexStreams(VS_FixedFunction, PackedInputs, 1);
	PackedInterface.SetIndexBuffer(nullptr, 0);
	PackedInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	const std::vector<FVulkanVertex>& PackedVertices = PackedInterface.GetFrame().Vertices;
	if (PackedVertices.size() != 2 ||
		PackedVertices[0].Position[0] != 1.f || PackedVertices[0].Position[1] != 128.f / 255.f || PackedVertices[0].Position[2] != 0.f ||
		PackedVertices[0].UV[0] != 64.f / 255.f || PackedVertices[0].UV[1] != 32.f / 255.f ||
		PackedVertices[0].Color != FColor(255, 128, 64, 32).DWColor() ||
		PackedVertices[1].Position[0] != 0.f || PackedVertices[1].Position[1] != 64.f / 255.f || PackedVertices[1].Position[2] != 1.f ||
		PackedVertices[1].UV[0] != 128.f / 255.f || PackedVertices[1].UV[1] != 64.f / 255.f ||
		PackedVertices[1].Color != FColor(32, 64, 128, 255).DWColor())
	{
		std::fprintf(stderr, "FAIL: packed byte or RGBA4 vertex data was decoded with the wrong size or values\n");
		return 1;
	}
	const FVertexComponent PackedSpecularLayout[] = {FVertexComponent(CT_Color, FVF_Specular)};
	DWORD PackedSpecularColors[] = {FColor(128, 128, 128, 255).DWColor(), 0};
	FTestVertexStream PackedSpecularStream(PackedSpecularColors, sizeof(PackedSpecularColors), sizeof(DWORD), PackedSpecularLayout, 1);
	FVertexStream* PackedInputsWithSpecular[] = {&PackedStream, &PackedSpecularStream};
	FVulkanRenderInterface Color2Interface(LightmapDevice);
	Color2Interface.SetVertexStreams(VS_FixedFunction, PackedInputsWithSpecular, 2);
	Color2Interface.SetIndexBuffer(nullptr, 0);
	Color2Interface.SetAmbientLight(FColor(255, 255, 255, 0));
	Color2Interface.EnableLighting(1, 1, 0, nullptr, 0);
	Color2Interface.SetMaterial(nullptr, nullptr, nullptr, nullptr);
	Color2Interface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (Color2Interface.GetFrame().Vertices[0].Color != FColor(255, 255, 192, 255).DWColor())
	{
		std::fprintf(stderr, "FAIL: lit fixed-function COLOR2 did not use the second vertex color: got=%08x expected=%08x\n",
			Color2Interface.GetFrame().Vertices[0].Color, FColor(255, 255, 192, 255).DWColor());
		return 1;
	}
	PackedInterface.SetVertexStreams(VS_FixedFunction, PackedInputsWithSpecular, 2);
	PackedInterface.SetAmbientLight(FColor(64, 32, 16, 0));
	PackedInterface.EnableLighting(1, 0, 0, nullptr, 0);
	PackedInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	const FVulkanFrame& SpecularModeFrame = PackedInterface.GetFrame();
	if (SpecularModeFrame.Vertices[SpecularModeFrame.Indices[SpecularModeFrame.DrawCalls.back().FirstIndex]].Color != FColor(64, 32, 16, 255).DWColor())
	{
		std::fprintf(stderr, "FAIL: lit fixed-function material source changed ambient color or alpha; got=%08x expected=%08x\n",
			SpecularModeFrame.Vertices[SpecularModeFrame.Indices[SpecularModeFrame.DrawCalls.back().FirstIndex]].Color,
			FColor(64, 32, 16, 255).DWColor());
		return 1;
	}
	PackedInterface.SetVertexStreams(VS_StaticMeshVertexColor, PackedInputsWithSpecular, 2);
	PackedInterface.Locked(nullptr, nullptr, nullptr);
	FVertexStream* FlaggedStreams[] = {&BSPStream, &PackedSpecularStream};
	PackedInterface.SetVertexStreams(VS_StaticMeshVertexColor, FlaggedStreams, 2);
	PackedInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	const FVulkanFrame& StaticSpecularFrame = PackedInterface.GetFrame();
	if (StaticSpecularFrame.Vertices[0].Color != FColor(32, 16, 8, 255).DWColor())
	{
		std::fprintf(stderr, "FAIL: flagged static-mesh specular mode did not multiply ambient light; got=%08x expected=%08x\n",
			StaticSpecularFrame.Vertices[0].Color, FColor(32, 16, 8, 255).DWColor());
		return 1;
	}
	PackedInterface.SetAmbientLight(FColor(0, 0, 0, 0));
	PackedInterface.EnableLighting(1, 1, 0, nullptr, 0);
	PackedInterface.Locked(nullptr, nullptr, nullptr);
	PackedInterface.SetVertexStreams(VS_StaticMeshVertexColor, PackedInputsWithSpecular, 2);
	PackedInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	const FVulkanFrame& StaticFrame = PackedInterface.GetFrame();
	if (StaticFrame.Vertices[0].Color != FColor(255, 128, 64, 255).DWColor())
	{
		std::fprintf(stderr, "FAIL: zero-ambient static lighting did not preserve the D3D8 emissive result; got=%08x expected=%08x\n",
			StaticFrame.Vertices[0].Color, FColor(255, 128, 64, 255).DWColor());
		return 1;
	}

	FVector SourceNormal(0.f, 0.f, 1.f);
	FPackedNormal PackedNormal(SourceNormal);
	struct FPackedNormalVertex
	{
		FLOAT Position[3];
		DWORD Normal;
	};
	const FPackedNormalVertex NormalVertex = {{0.f, 0.f, 0.f}, PackedNormal.dwPacked};
	const FVertexComponent NormalLayout[] = {
		FVertexComponent(CT_Float3, FVF_Position), FVertexComponent(CT_NormPacked3, FVF_Normal)};
	FTestVertexStream NormalStream(&NormalVertex, sizeof(NormalVertex), sizeof(NormalVertex), NormalLayout, 2);
	FVulkanRenderInterface NormalInterface(LightmapDevice);
	NormalInterface.SetAmbientLight(FColor(0, 0, 0, 0));
	NormalInterface.EnableLighting(1, 0, 0, nullptr, 0);
	NormalInterface.SetLight(0, &Light);
	NormalInterface.SetMaterial(nullptr, nullptr, nullptr, nullptr);
	FVertexStream* NormalInputs[] = {&NormalStream};
	NormalInterface.SetVertexStreams(VS_FixedFunction, NormalInputs, 1);
	NormalInterface.SetIndexBuffer(nullptr, 0);
	NormalInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (NormalInterface.GetFrame().Vertices[0].Color != ExpectedLight.DWColor())
	{
		std::fprintf(stderr, "FAIL: packed normal was not decoded for dynamic lighting\n");
		return 1;
	}

	LightActor->LightEffect = LE_Directional;
	Light.LightEffect = LE_Directional;
	Light.Direction = FVector(0.f, 0.f, -1.f);
	DynamicInterface.SetLight(0, &Light);
	DynamicInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	FColor ExpectedDirectional = FColor(Light.Color);
	ExpectedDirectional.A = 255;
	const FVulkanFrame& DirectionalFrame = DynamicInterface.GetFrame();
	const FVulkanVertex& DirectionalVertex = DirectionalFrame.Vertices[DirectionalFrame.Indices[DirectionalFrame.DrawCalls.back().FirstIndex]];
	if (DirectionalVertex.Color != ExpectedDirectional.DWColor())
	{
		std::fprintf(stderr, "FAIL: directional light did not use its direction and vertex normal; got=%08x expected=%08x\n",
			DirectionalVertex.Color, ExpectedDirectional.DWColor());
		return 1;
	}
	LightActor->LightEffect = LE_None;
	Light.LightEffect = LE_None;
	FDynamicLight AmbientLight(LightActor);
	AmbientLight.LightEffect = LE_Ambient;
	AmbientLight.Color = FPlane(0.25f, 0.5f, 0.75f, 1.f);
	AmbientLight.Alpha = 1.f;
	DynamicInterface.SetAmbientLight(FColor(0, 0, 0, 0));
	DynamicInterface.SetLight(0, &Light);
	DynamicInterface.SetLight(1, &AmbientLight);
	DynamicInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	const FColor PointColor = FColor(Light.Color * Light.SampleIntensity(FVector(0.f, 0.f, 0.f), FVector(0.f, 0.f, 1.f)));
	const FColor AmbientColor = FColor(AmbientLight.Color * 0.5f);
	const FColor ExpectedAmbient = FColor(Min<INT>(PointColor.R + AmbientColor.R, 255),
		Min<INT>(PointColor.G + AmbientColor.G, 255), Min<INT>(PointColor.B + AmbientColor.B, 255), 255);
	const FVulkanFrame& AmbientFrame = DynamicInterface.GetFrame();
	const FVulkanVertex& AmbientVertex = AmbientFrame.Vertices[AmbientFrame.Indices[AmbientFrame.DrawCalls.back().FirstIndex]];
	if (AmbientVertex.Color != ExpectedAmbient.DWColor())
	{
		std::fprintf(stderr, "FAIL: ambient light contribution was not retained with dynamic lighting; got=%08x expected=%08x\n",
			AmbientVertex.Color, ExpectedAmbient.DWColor());
		return 1;
	}

	DynamicInterface.EnableLighting(1, 0, 1, &Lightmap, 0);
	DynamicInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (!DynamicInterface.GetFrame().DrawCalls.back().LightmapTexture)
	{
		std::fprintf(stderr, "FAIL: dynamic lighting discarded the lightmap\n");
		return 1;
	}

	FSolidColorTexture ProjectedColor(FColor(127, 127, 127, 255));
	UProxyBitmapMaterial* ProjectedBitmap = new UProxyBitmapMaterial;
	ProjectedBitmap->SetTextureInterface(&ProjectedColor);
	UTexMatrix* ProjectedModifier = ConstructObject<UTexMatrix>(UTexMatrix::StaticClass());
	ProjectedModifier->Material = ProjectedBitmap;
	ProjectedModifier->Matrix = FMatrix::Identity;
	ProjectedModifier->Matrix.M[0][0] = 3.f;
	ProjectedModifier->Matrix.M[1][1] = 5.f;
	ProjectedModifier->Matrix.M[3][0] = 1.f;
	ProjectedModifier->Matrix.M[3][1] = 2.f;
	UProjectorMaterial* SingleProjector = ConstructObject<UProjectorMaterial>(UProjectorMaterial::StaticClass());
	SingleProjector->Projected = ProjectedModifier;
	SingleProjector->BaseMaterialBlending = PB_None;
	SingleProjector->FrameBufferBlending = PB_Modulate;
	SingleProjector->bStaticProjector = 0;
	SingleProjector->bProjected = 1;
	SingleProjector->Matrix = FMatrix::Identity;
	SingleProjector->Matrix.M[0][0] = 2.f;
	SingleProjector->Matrix.M[1][1] = 4.f;
	SingleProjector->Matrix.M[3][0] = 0.5f;
	SingleProjector->Matrix.M[3][1] = 0.25f;
	SingleProjector->Matrix.M[3][2] = 2.f;
	UVulkanRenderDevice* ProjectorDevice = new UVulkanRenderDevice;
	FVulkanRenderInterface ProjectorInterface(ProjectorDevice);
	ProjectorInterface.SetTransform(TT_LocalToWorld, FTranslationMatrix(FVector(10.f, -2.f, 0.f)));
	ProjectorInterface.SetMaterial(SingleProjector, nullptr, nullptr, nullptr);
	FTestCanvasStream ProjectorStream;
	ProjectorInterface.SetDynamicStream(VS_FixedFunction, &ProjectorStream);
	ProjectorInterface.SetIndexBuffer(nullptr, 0);
	ProjectorInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	const std::vector<FVulkanVertex>& ProjectedVertices = ProjectorInterface.GetFrame().Vertices;
	if (ProjectedVertices.size() != 3 ||
		std::fabs(ProjectedVertices[0].UV[0] - 31.25f) > 0.00001f || std::fabs(ProjectedVertices[0].UV[1] + 18.375f) > 0.00001f ||
		std::fabs(ProjectedVertices[1].UV[0] - 34.25f) > 0.00001f || std::fabs(ProjectedVertices[1].UV[1] + 18.375f) > 0.00001f)
	{
		std::fprintf(stderr, "FAIL: dynamic single projector used mesh UVs instead of its matrix: vertex0=%f,%f vertex1=%f,%f; expected 31.25,-18.375 and 34.25,-18.375\n",
			ProjectedVertices.size() > 0 ? ProjectedVertices[0].UV[0] : -1.f,
			ProjectedVertices.size() > 0 ? ProjectedVertices[0].UV[1] : -1.f,
			ProjectedVertices.size() > 1 ? ProjectedVertices[1].UV[0] : -1.f,
			ProjectedVertices.size() > 1 ? ProjectedVertices[1].UV[1] : -1.f);
		return 1;
	}

	struct FStaticProjectorTestVertex
	{
		FVector Position;
		FVector Normal;
		FColor Attenuation;
		FVector ProjectedPosition;
		FLOAT BaseU;
		FLOAT BaseV;
	};
	FStaticProjectorTestVertex StaticVertices[3] = {};
	for (FStaticProjectorTestVertex& Vertex : StaticVertices)
	{
		Vertex.Attenuation = FColor(255, 255, 255, 255);
		Vertex.ProjectedPosition = FVector(2.f, 3.f, 4.f);
		Vertex.BaseU = 0.5f;
		Vertex.BaseV = 0.25f;
	}
	const FVertexComponent StaticProjectorLayout[] = {
		FVertexComponent(CT_Float3, FVF_Position), FVertexComponent(CT_Float3, FVF_Normal),
		FVertexComponent(CT_Color, FVF_Diffuse), FVertexComponent(CT_Float3, FVF_TexCoord0),
		FVertexComponent(CT_Float2, FVF_TexCoord1)};
	FTestVertexStream StaticProjectorStream(StaticVertices, sizeof(StaticVertices), sizeof(FStaticProjectorTestVertex), StaticProjectorLayout, 5);
	UProjectorMaterial* StaticProjector = ConstructObject<UProjectorMaterial>(UProjectorMaterial::StaticClass());
	StaticProjector->Projected = ProjectedModifier;
	StaticProjector->BaseMaterialBlending = PB_None;
	StaticProjector->FrameBufferBlending = PB_Modulate;
	StaticProjector->bStaticProjector = 1;
	FVulkanRenderInterface StaticProjectorInterface(ProjectorDevice);
	StaticProjectorInterface.SetMaterial(StaticProjector, nullptr, nullptr, nullptr);
	StaticProjectorInterface.SetDynamicStream(VS_FixedFunction, &StaticProjectorStream);
	StaticProjectorInterface.SetIndexBuffer(nullptr, 0);
	StaticProjectorInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	const FVulkanVertex& StaticProjectedVertex = StaticProjectorInterface.GetFrame().Vertices[0];
	if (std::fabs(StaticProjectedVertex.UV[0] - 1.75f) > 0.00001f || std::fabs(StaticProjectedVertex.UV[1] - 4.25f) > 0.00001f)
	{
		std::fprintf(stderr, "FAIL: static projected stream lost its perspective component: UV=%f,%f; expected 1.75,4.25\n",
			StaticProjectedVertex.UV[0], StaticProjectedVertex.UV[1]);
		return 1;
	}
	StaticProjector->BaseMaterial = ProjectedBitmap;
	StaticProjector->BaseMaterialBlending = PB_AlphaBlend;
	StaticProjectorInterface.SetMaterial(StaticProjector, nullptr, nullptr, nullptr);
	StaticProjectorInterface.SetDynamicStream(VS_FixedFunction, &StaticProjectorStream);
	StaticProjectorInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	const FVulkanVertex& StaticBaseVertex = StaticProjectorInterface.GetFrame().Vertices.back();
	if (std::fabs(StaticBaseVertex.UV[0] - 0.5f) > 0.00001f || std::fabs(StaticBaseVertex.UV[1] - 0.25f) > 0.00001f ||
		std::fabs(StaticBaseVertex.UV2[0] - 1.75f) > 0.00001f || std::fabs(StaticBaseVertex.UV2[1] - 4.25f) > 0.00001f)
	{
		std::fprintf(stderr, "FAIL: static projector base/projected streams are crossed: base=%f,%f projected=%f,%f; expected 0.5,0.25 and 1.75,4.25\n",
			StaticBaseVertex.UV[0], StaticBaseVertex.UV[1], StaticBaseVertex.UV2[0], StaticBaseVertex.UV2[1]);
		return 1;
	}
	const FVulkanDrawCall& AlphaProjectorCall = StaticProjectorInterface.GetFrame().DrawCalls.back();
	if (AlphaProjectorCall.CombineOperation != 5 || AlphaProjectorCall.AlphaOperation != 4 ||
		AlphaProjectorCall.Texture == nullptr || AlphaProjectorCall.Texture2 == nullptr)
	{
		std::fprintf(stderr, "FAIL: alpha projector did not select projected-texture output alpha: operation=%d alpha=%d flags=%d\n",
			AlphaProjectorCall.CombineOperation, AlphaProjectorCall.AlphaOperation, AlphaProjectorCall.MaterialFlags);
		return 1;
	}

	auto UsesStaticProjectorModulation = [&]()
	{
		StaticProjectorInterface.SetMaterial(StaticProjector, nullptr, nullptr, nullptr);
		StaticProjectorInterface.DrawPrimitive(PT_TriangleList, 0, 1);
		return (StaticProjectorInterface.GetFrame().DrawCalls.back().MaterialFlags & VMF_StaticProjectorModulate) != 0;
	};
	StaticProjector->BaseMaterialBlending = PB_None;
	const bool SimpleStatic = UsesStaticProjectorModulation();
	UShader* ProjectorBase = ConstructObject<UShader>(UShader::StaticClass());
	ProjectorBase->Diffuse = ProjectedBitmap;
	ProjectorBase->Opacity = ProjectedBitmap;
	StaticProjector->BaseMaterial = ProjectorBase;
	// A surface with opacity takes the same path, its transparent parts are left alone by the alpha at the surface's coordinates.
	const bool WithOpacity = UsesStaticProjectorModulation();
	const bool OpacityBound = StaticProjectorInterface.GetFrame().DrawCalls.back().OpacityTexture != nullptr;
	StaticProjector->BaseMaterial = ProjectedBitmap;
	StaticProjector->BaseMaterialBlending = PB_AlphaBlend;
	const bool WithBaseBlend = UsesStaticProjectorModulation();
	StaticProjector->BaseMaterialBlending = PB_None;
	StaticProjector->Projected = ProjectorBase;
	const bool ComplexProjected = UsesStaticProjectorModulation();
	StaticProjector->Projected = ProjectedModifier;
	StaticProjector->FrameBufferBlending = PB_Add;
	const bool Additive = UsesStaticProjectorModulation();
	StaticProjector->FrameBufferBlending = PB_Modulate;
	StaticProjector->bStaticProjector = 0;
	const bool Dynamic = UsesStaticProjectorModulation();
	if (!SimpleStatic || !WithOpacity || !OpacityBound || WithBaseBlend || ComplexProjected || Additive || Dynamic)
	{
		std::fprintf(stderr, "FAIL: static projector modulation selection: simple=%d opacity=%d bound=%d base=%d complex=%d additive=%d dynamic=%d\n",
			SimpleStatic, WithOpacity, OpacityBound, WithBaseBlend, ComplexProjected, Additive, Dynamic);
		return 1;
	}

	SingleProjector->Gradient = ProjectedBitmap;
	SingleProjector->bGradient = 1;
	SingleProjector->bProjectOnBackfaces = 0;
	SingleProjector->GradientMatrix = FMatrix::Identity;
	SingleProjector->GradientMatrix.M[0][0] = 0.025f;
	SingleProjector->GradientMatrix.M[3][1] = 2.5f;
	StaticVertices[0].Normal = FVector(0.f, 0.f, -1.f);
	StaticVertices[1].Normal = FVector(0.f, 0.f, 1.f);
	FTestVertexStream GradientStream(StaticVertices, sizeof(StaticVertices), sizeof(FStaticProjectorTestVertex), StaticProjectorLayout, 5);
	ProjectorInterface.SetMaterial(SingleProjector, nullptr, nullptr, nullptr);
	ProjectorInterface.SetDynamicStream(VS_FixedFunction, &GradientStream);
	ProjectorInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	const FVulkanFrame& GradientFrame = ProjectorInterface.GetFrame();
	const FVulkanDrawCall& GradientCall = GradientFrame.DrawCalls.back();
	const FVulkanVertex& FacingVertex = GradientFrame.Vertices[GradientFrame.Indices[GradientCall.FirstIndex]];
	const FVulkanVertex& BackVertex = GradientFrame.Vertices[GradientFrame.Indices[GradientCall.FirstIndex + 1]];
	if (GradientCall.Texture2 != GradientCall.Texture || !GradientCall.Texture2 ||
		FacingVertex.UV2[0] != 0.25f || FacingVertex.UV2[1] != 0.5f ||
		FacingVertex.ProjectorAttenuation[2] != 1.f || BackVertex.ProjectorAttenuation[2] != -1.f)
	{
		std::fprintf(stderr, "FAIL: dynamic projector gradient UV=(%f,%f), facing Z=%f/%f, gradient texture=%p\n",
			FacingVertex.UV2[0], FacingVertex.UV2[1], FacingVertex.ProjectorAttenuation[2], BackVertex.ProjectorAttenuation[2], GradientCall.Texture2);
		return 1;
	}
	SingleProjector->bGradient = 0;
	SingleProjector->BaseMaterial = ProjectedBitmap;
	SingleProjector->BaseMaterialBlending = PB_AlphaBlend;
	ProjectorInterface.SetMaterial(SingleProjector, nullptr, nullptr, nullptr);
	ProjectorInterface.SetDynamicStream(VS_FixedFunction, &ProjectorStream);
	ProjectorInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	const FVulkanFrame& ProjectorBaseFrame = ProjectorInterface.GetFrame();
	const FVulkanDrawCall& ProjectorBaseCall = ProjectorBaseFrame.DrawCalls.back();
	const FVulkanVertex& ProjectorBaseVertex = ProjectorBaseFrame.Vertices[ProjectorBaseFrame.Indices[ProjectorBaseCall.FirstIndex]];
	if (std::fabs(ProjectorBaseVertex.UV[0] - 0.5f) > 0.00001f || std::fabs(ProjectorBaseVertex.UV[1] - 0.25f) > 0.00001f ||
		std::fabs(ProjectorBaseVertex.UV2[0] - 31.25f) > 0.00001f || std::fabs(ProjectorBaseVertex.UV2[1] + 18.375f) > 0.00001f)
	{
		std::fprintf(stderr, "FAIL: single-projector base/projected UV stages are incorrect: base=%f,%f projected=%f,%f; expected 0.5,0.25 and 31.25,-18.375\n",
			ProjectorBaseVertex.UV[0], ProjectorBaseVertex.UV[1], ProjectorBaseVertex.UV2[0], ProjectorBaseVertex.UV2[1]);
		return 1;
	}

	FSolidColorTexture TintedColor(FColor(255, 255, 255, 255));
	UProxyBitmapMaterial* UntintedMaterial = new UProxyBitmapMaterial;
	UntintedMaterial->SetTextureInterface(&TintedColor);
	UConstantColor* TintedMaterial = ConstructObject<UConstantColor>(UConstantColor::StaticClass());
	TintedMaterial->Color = FColor(128, 64, 32, 128);
	UVulkanRenderDevice* TintDevice = new UVulkanRenderDevice;
	FVulkanRenderInterface TintInterface(TintDevice);
	FTestCanvasStream TintStream;
	TintInterface.SetGlobalColor(FColor(128, 255, 64, 255));
	TintInterface.SetMaterial(TintedMaterial, nullptr, nullptr, nullptr);
	TintInterface.SetDynamicStream(VS_FixedFunction, &TintStream);
	TintInterface.SetIndexBuffer(nullptr, 0);
	TintInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	const FVulkanDrawCall TintedCall = TintInterface.GetFrame().DrawCalls.back();
	if (std::fabs(TintedCall.Tint[0] - 128.f / 255.f) > 0.00001f || std::fabs(TintedCall.Tint[1] - 64.f / 255.f) > 0.00001f ||
		std::fabs(TintedCall.Tint[2] - 32.f / 255.f) > 0.00001f || std::fabs(TintedCall.Tint[3] - 128.f / 255.f) > 0.00001f)
	{
		std::fprintf(stderr, "FAIL: the color of a material did not replace the global one: %f,%f,%f,%f\n",
			TintedCall.Tint[0], TintedCall.Tint[1], TintedCall.Tint[2], TintedCall.Tint[3]);
		return 1;
	}
	TintInterface.SetMaterial(UntintedMaterial, nullptr, nullptr, nullptr);
	TintInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	const FVulkanDrawCall& UntintedCall = TintInterface.GetFrame().DrawCalls.back();
	if (UntintedCall.Tint[0] != 1.f || UntintedCall.Tint[1] != 1.f || UntintedCall.Tint[2] != 1.f || UntintedCall.Tint[3] != 1.f)
	{
		std::fprintf(stderr, "FAIL: material tint leaked into a later draw: tint=%f,%f,%f,%f; expected 1,1,1,1\n",
			UntintedCall.Tint[0], UntintedCall.Tint[1], UntintedCall.Tint[2], UntintedCall.Tint[3]);
		return 1;
	}

	UTexture* RotatedTexture = ConstructObject<UTexture>(UTexture::StaticClass());
	RotatedTexture->USize = RotatedTexture->VSize = 128;
	RotatedTexture->RenderInterface = appPointerIndex(&TintedColor);
	UTexRotator* CrosshairRotator = ConstructObject<UTexRotator>(UTexRotator::StaticClass());
	CrosshairRotator->Material = RotatedTexture;
	CrosshairRotator->TexRotationType = TR_FixedRotation;
	CrosshairRotator->Rotation = FRotator(0, 16384, 0);
	CrosshairRotator->UOffset = CrosshairRotator->VOffset = 64.f;
	UVulkanRenderDevice* RotationDevice = new UVulkanRenderDevice;
	FVulkanRenderInterface RotationInterface(RotationDevice);
	RotationInterface.SetMaterial(CrosshairRotator, nullptr, nullptr, nullptr);
	FTestCanvasStream RotationStream;
	for (FCanvasVertex& Vertex : RotationStream.Vertices)
		Vertex.U = Vertex.V = 0.5f;
	RotationInterface.SetDynamicStream(VS_FixedFunction, &RotationStream);
	RotationInterface.SetIndexBuffer(nullptr, 0);
	RotationInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	const FVulkanVertex& RotatedPivot = RotationInterface.GetFrame().Vertices[0];
	if (std::fabs(RotatedPivot.UV[0] - 0.5f) > 0.00001f || std::fabs(RotatedPivot.UV[1] - 0.5f) > 0.00001f)
	{
		std::fprintf(stderr, "FAIL: crosshair texture pivot moved during 90-degree rotation: UV=%f,%f; expected 0.5,0.5\n",
			RotatedPivot.UV[0], RotatedPivot.UV[1]);
		return 1;
	}

	UCubemap* ReflectionCube = ConstructObject<UCubemap>(UCubemap::StaticClass());
	UTexture* CubeFaces[6] = {};
	FStaticTexture* CubeFaceResources[6] = {};
	for (INT Face = 0; Face < 6; ++Face)
	{
		CubeFaces[Face] = ConstructObject<UTexture>(UTexture::StaticClass());
		CubeFaces[Face]->Format = TEXF_RGBA8;
		CubeFaces[Face]->USize = CubeFaces[Face]->VSize = 2;
		CubeFaces[Face]->UBits = CubeFaces[Face]->VBits = 1;
		CubeFaces[Face]->MinLOD = 0;
		CubeFaces[Face]->bParametric = 1;
		new(CubeFaces[Face]->Mips) FMipmap(1, 1, 16);
		new(CubeFaces[Face]->Mips) FMipmap(0, 0, 4);
		CubeFaces[Face]->Mips(0).DataArray.Load();
		CubeFaces[Face]->Mips(1).DataArray.Load();
		const FColor FaceColors[6] = {
			FColor(255, 0, 0, 255), FColor(0, 255, 0, 255), FColor(0, 0, 255, 255),
			FColor(255, 255, 0, 255), FColor(255, 0, 255, 255), FColor(0, 255, 255, 255)};
		for (INT Pixel = 0; Pixel < 4; ++Pixel)
			memcpy(&CubeFaces[Face]->Mips(0).DataArray(Pixel * 4), &FaceColors[Face], 4);
		const FColor MipFaceColor(0, 0, BYTE(40 + Face), 255);
		memcpy(&CubeFaces[Face]->Mips(1).DataArray(0), &MipFaceColor, 4);
		CubeFaceResources[Face] = new FStaticTexture(CubeFaces[Face]);
		CubeFaces[Face]->RenderInterface = appPointerIndex(CubeFaceResources[Face]);
		ReflectionCube->Faces[Face] = CubeFaces[Face];
	}
	const FVulkanTexture* ResolvedReflectionCube = RotationInterface.GetTexture(ReflectionCube->GetRenderInterface());
	if (!ResolvedReflectionCube || !ResolvedReflectionCube->CubeCompatible || ResolvedReflectionCube->ArrayLayers != 6 ||
		ResolvedReflectionCube->MipCount != 2 || ResolvedReflectionCube->Pixels.size() != 6 * 2 * 2 * 4 ||
		ResolvedReflectionCube->AdditionalMips.size() != 6 * 4)
	{
		std::fprintf(stderr, "FAIL: Vulkan GetTexture did not preserve FCubemap mip chains: texture=%p cube=%d layers=%u mips=%u baseBytes=%llu extraBytes=%llu\n",
			ResolvedReflectionCube, ResolvedReflectionCube ? ResolvedReflectionCube->CubeCompatible : 0,
			ResolvedReflectionCube ? ResolvedReflectionCube->ArrayLayers : 0, ResolvedReflectionCube ? ResolvedReflectionCube->MipCount : 0,
			(unsigned long long)(ResolvedReflectionCube ? ResolvedReflectionCube->Pixels.size() : 0),
			(unsigned long long)(ResolvedReflectionCube ? ResolvedReflectionCube->AdditionalMips.size() : 0));
		RotationInterface.FlushResources();
		RotationDevice->Destroy();
		for (INT Face = 0; Face < 6; ++Face)
		{
			CubeFaces[Face]->RenderInterface = 0;
			delete CubeFaceResources[Face];
		}
		return 1;
	}
	for (INT Face = 0; Face < 6; ++Face)
		if (memcmp(ResolvedReflectionCube->Pixels.data() + Face * 16, &CubeFaces[Face]->Mips(0).DataArray(0), 16) != 0 ||
			memcmp(ResolvedReflectionCube->AdditionalMips.data() + Face * 4, &CubeFaces[Face]->Mips(1).DataArray(0), 4) != 0)
		{
			std::fprintf(stderr, "FAIL: FCubemap face %d base/mip upload order or content mismatch\n", Face);
			RotationInterface.FlushResources();
			RotationDevice->Destroy();
			for (INT CleanupFace = 0; CleanupFace < 6; ++CleanupFace)
			{
				CubeFaces[CleanupFace]->RenderInterface = 0;
				delete CubeFaceResources[CleanupFace];
			}
			return 1;
		}
	UCubemap* FirstMipCube = ConstructObject<UCubemap>(UCubemap::StaticClass());
	for (INT Face = 0; Face < 6; ++Face)
	{
		CubeFaces[Face]->MinLOD = 1;
		FirstMipCube->Faces[Face] = CubeFaces[Face];
	}
	const FVulkanTexture* FirstMipTexture = RotationInterface.GetTexture(FirstMipCube->GetRenderInterface());
	bool FirstMipMatches = FirstMipTexture && FirstMipTexture->Width == 1 && FirstMipTexture->MipCount == 1 &&
		FirstMipTexture->Pixels.size() == 6 * 4;
	for (INT Face = 0; Face < 6 && FirstMipMatches; ++Face)
		FirstMipMatches = memcmp(FirstMipTexture->Pixels.data() + Face * 4, &CubeFaces[Face]->Mips(1).DataArray(0), 4) == 0;
	if (!FirstMipMatches)
	{
		std::fprintf(stderr, "FAIL: cubemap FirstMip selection did not promote all six authored lower levels\n");
		RotationInterface.FlushResources();
		RotationDevice->Destroy();
		for (INT CleanupFace = 0; CleanupFace < 6; ++CleanupFace)
		{
			CubeFaces[CleanupFace]->RenderInterface = 0;
			delete CubeFaceResources[CleanupFace];
		}
		return 1;
	}
	for (INT Face = 0; Face < 6; ++Face)
		CubeFaces[Face]->MinLOD = 0;
	RotationInterface.FlushResources();
	RotationDevice->Destroy();
	for (INT Face = 0; Face < 6; ++Face)
	{
		CubeFaces[Face]->RenderInterface = 0;
		delete CubeFaceResources[Face];
	}

	FSolidColorTexture CubeFaceColors[] = {
		FSolidColorTexture(FColor(255, 0, 0, 255)), FSolidColorTexture(FColor(0, 255, 0, 255)),
		FSolidColorTexture(FColor(0, 0, 255, 255)), FSolidColorTexture(FColor(255, 255, 0, 255)),
		FSolidColorTexture(FColor(255, 0, 255, 255)), FSolidColorTexture(FColor(0, 255, 255, 255))};
	UCubemap* WaterCube = ConstructObject<UCubemap>(UCubemap::StaticClass());
	UTexture* WaterCubeFaces[6] = {};
	for (INT Face = 0; Face < 6; ++Face)
	{
		WaterCubeFaces[Face] = ConstructObject<UTexture>(UTexture::StaticClass());
		WaterCubeFaces[Face]->USize = WaterCubeFaces[Face]->VSize = 128;
		WaterCubeFaces[Face]->RenderInterface = appPointerIndex(&CubeFaceColors[Face]);
		WaterCube->Faces[Face] = WaterCubeFaces[Face];
	}
	UTexEnvMap* WaterEnvironment = ConstructObject<UTexEnvMap>(UTexEnvMap::StaticClass());
	WaterEnvironment->Material = WaterCube;
	WaterEnvironment->EnvMapType = EM_WorldSpace;
	UShader* WaterShader = ConstructObject<UShader>(UShader::StaticClass());
	WaterShader->Diffuse = UntintedMaterial;
	WaterShader->Specular = WaterEnvironment;
	UVulkanRenderDevice* WaterDevice = new UVulkanRenderDevice;
	FVulkanRenderInterface WaterInterface(WaterDevice);
	WaterInterface.SetMaterial(WaterShader, nullptr, nullptr, nullptr);
	if (!WaterInterface.Material.ReflectionCubeTexture || WaterInterface.Material.SpecularEnvMap != EM_WorldSpace)
	{
		std::fprintf(stderr, "FAIL: world-space cubemap Specular was not preserved: cube=%p env=%d\n",
			WaterInterface.Material.ReflectionCubeTexture, WaterInterface.Material.SpecularEnvMap);
		WaterInterface.FlushResources();
		WaterDevice->Destroy();
		return 1;
	}
	const FPositionNormal WaterVertices[3] = {
		{{0.f, 0.f, 1.f}, {0.f, 0.f, 1.f}},
		{{0.f, 0.f, 1.f}, {0.f, 0.f, 1.f}},
		{{0.f, 0.f, 1.f}, {0.f, 0.f, 1.f}},
	};
	FTestVertexStream WaterStream(WaterVertices, sizeof(WaterVertices), sizeof(FPositionNormal), PositionLayout, 2);
	FVertexStream* WaterStreams[] = {&WaterStream};
	WaterInterface.SetVertexStreams(VS_FixedFunction, WaterStreams, 1);
	WaterInterface.SetIndexBuffer(nullptr, 0);
	WaterInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	const FVulkanDrawCall& WaterCall = WaterInterface.GetFrame().DrawCalls.back();
	const FVulkanVertex& WaterVertex = WaterInterface.GetFrame().Vertices[WaterCall.FirstVertex];
	if (WaterCall.ReflectionCubeTexture != WaterInterface.Material.ReflectionCubeTexture ||
		!(WaterCall.MaterialFlags & VMF_CubeSpecular) || WaterCall.SpecularTexture ||
		!std::isfinite(WaterVertex.ReflectionDirection[0]) || !std::isfinite(WaterVertex.ReflectionDirection[1]) ||
		!std::isfinite(WaterVertex.ReflectionDirection[2]) || WaterVertex.ReflectionDirection[0] != 0.f ||
		WaterVertex.ReflectionDirection[1] != 0.f || WaterVertex.ReflectionDirection[2] != -1.f)
	{
		std::fprintf(stderr, "FAIL: cubemap Specular draw lost its cube/reflection vector: drawCube=%p materialCube=%p flags=%x specular=%p direction=%f,%f,%f\n",
			WaterCall.ReflectionCubeTexture, WaterInterface.Material.ReflectionCubeTexture, WaterCall.MaterialFlags,
			WaterCall.SpecularTexture, WaterVertex.ReflectionDirection[0], WaterVertex.ReflectionDirection[1], WaterVertex.ReflectionDirection[2]);
		WaterInterface.FlushResources();
		WaterDevice->Destroy();
		return 1;
	}
	for (INT Face = 0; Face < 6; ++Face)
		WaterCubeFaces[Face]->RenderInterface = 0;
	WaterInterface.FlushResources();
	WaterDevice->Destroy();

	UTexEnvMap* SkinEnvironment = ConstructObject<UTexEnvMap>(UTexEnvMap::StaticClass());
	SkinEnvironment->Material = UntintedMaterial;
	SkinEnvironment->EnvMapType = EM_SphereMap;
	UPSSkinShader* EnvironmentSkin = ConstructObject<UPSSkinShader>(UPSSkinShader::StaticClass());
	EnvironmentSkin->Diffuse = UntintedMaterial;
	EnvironmentSkin->Specular = SkinEnvironment;
	EnvironmentSkin->RimLight = SkinEnvironment;
	EnvironmentSkin->BaseShaderType = PS_SkinShader;
	EnvironmentSkin->bUseLightingForSpecular = 1;
	EnvironmentSkin->Color = FColor(255, 255, 255, 255);
	struct FEnvironmentVertex
	{
		FVector Position;
		FVector Normal;
		FLOAT U;
		FLOAT V;
	};
	FEnvironmentVertex EnvironmentVertices[3] = {};
	for (FEnvironmentVertex& Vertex : EnvironmentVertices)
	{
		Vertex.Normal = FVector(1.f, 0.f, 0.f);
		Vertex.U = 0.5f;
		Vertex.V = 0.25f;
	}
	EnvironmentVertices[0].Position = FVector(1.f, 0.f, 0.f);
	const FVertexComponent EnvironmentLayout[] = {
		FVertexComponent(CT_Float3, FVF_Position), FVertexComponent(CT_Float3, FVF_Normal),
		FVertexComponent(CT_Float2, FVF_TexCoord0)};
	FTestVertexStream EnvironmentStream(EnvironmentVertices, sizeof(EnvironmentVertices), sizeof(FEnvironmentVertex), EnvironmentLayout, 3);
	FVulkanRenderInterface EnvironmentInterface(ProjectorDevice);
	EnvironmentInterface.SetTransform(TT_WorldToCamera, FRotationMatrix(FRotator(0, 16384, 0)));
	EnvironmentInterface.SetMaterial(EnvironmentSkin, nullptr, nullptr, nullptr);
	EnvironmentInterface.SetDynamicStream(VS_FixedFunction, &EnvironmentStream);
	EnvironmentInterface.SetIndexBuffer(nullptr, 0);
	EnvironmentInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	const FVulkanVertex& EnvironmentVertex = EnvironmentInterface.GetFrame().Vertices[0];
	if (std::fabs(EnvironmentVertex.UV[0] - 0.5f) > 0.00001f || std::fabs(EnvironmentVertex.UV[1] - 0.25f) > 0.00001f ||
		std::fabs(EnvironmentVertex.UV5[0] - 0.5f) > 0.00001f || std::fabs(EnvironmentVertex.UV5[1]) > 0.00001f ||
		std::fabs(EnvironmentVertex.UV6[0] - 0.5f) > 0.00001f || std::fabs(EnvironmentVertex.UV6[1]) > 0.00001f)
	{
		std::fprintf(stderr, "FAIL: sphere-mapped skin used ordinary UVs: base=%f,%f specular=%f,%f rim=%f,%f; expected 0.5,0.25 and 0.5,0.0\n",
			EnvironmentVertex.UV[0], EnvironmentVertex.UV[1], EnvironmentVertex.UV5[0], EnvironmentVertex.UV5[1],
			EnvironmentVertex.UV6[0], EnvironmentVertex.UV6[1]);
		return 1;
	}

	UShader* EnvironmentShader = ConstructObject<UShader>(UShader::StaticClass());
	EnvironmentShader->Diffuse = UntintedMaterial;
	EnvironmentShader->Specular = SkinEnvironment;
	FVulkanRenderInterface OrdinaryEnvironmentInterface(ProjectorDevice);
	OrdinaryEnvironmentInterface.SetTransform(TT_WorldToCamera, FRotationMatrix(FRotator(0, 16384, 0)));
	OrdinaryEnvironmentInterface.SetMaterial(EnvironmentShader, nullptr, nullptr, nullptr);
	OrdinaryEnvironmentInterface.SetDynamicStream(VS_FixedFunction, &EnvironmentStream);
	OrdinaryEnvironmentInterface.SetIndexBuffer(nullptr, 0);
	OrdinaryEnvironmentInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	const FVulkanVertex& OrdinaryEnvironmentVertex = OrdinaryEnvironmentInterface.GetFrame().Vertices[0];
	if (std::fabs(OrdinaryEnvironmentVertex.UV[0] - 0.5f) > 0.00001f || std::fabs(OrdinaryEnvironmentVertex.UV[1] - 0.25f) > 0.00001f ||
		std::fabs(OrdinaryEnvironmentVertex.UV5[0] - 0.5f) > 0.00001f || std::fabs(OrdinaryEnvironmentVertex.UV5[1]) > 0.00001f)
	{
		std::fprintf(stderr, "FAIL: ordinary shader specular environment used mesh UVs: base=%f,%f specular=%f,%f; expected 0.5,0.25 and 0.5,0.0\n",
			OrdinaryEnvironmentVertex.UV[0], OrdinaryEnvironmentVertex.UV[1], OrdinaryEnvironmentVertex.UV5[0], OrdinaryEnvironmentVertex.UV5[1]);
		return 1;
	}

	const INT EnvironmentModes[] = {EM_WorldSpace, EM_CameraSpace, EM_SphereMap, EM_SphereMapOld, EM_ProjectSpace};
	EnvironmentShader->Diffuse = SkinEnvironment;
	EnvironmentShader->SelfIllumination = SkinEnvironment;
	EnvironmentShader->SelfIlluminationMask = MultiSpecMask;
	EnvironmentShader->SpecularityMask = MultiSpecMask;
	MultiSpecMask->Material = SkinEnvironment;
	MultiSpecMask->TexCoordSource = TCS_NoChange;
	for (INT EnvironmentMode : EnvironmentModes)
	{
		SkinEnvironment->EnvMapType = EnvironmentMode;
		OrdinaryEnvironmentInterface.SetTransform(TT_LocalToWorld, FMatrix::Identity);
		OrdinaryEnvironmentInterface.SetTransform(TT_WorldToCamera, FMatrix::Identity);
		OrdinaryEnvironmentInterface.SetTransform(TT_CameraToScreen, FMatrix::Identity);
		OrdinaryEnvironmentInterface.SetMaterial(EnvironmentShader, nullptr, nullptr, nullptr);
		OrdinaryEnvironmentInterface.SetDynamicStream(VS_FixedFunction, &EnvironmentStream);
		OrdinaryEnvironmentInterface.SetIndexBuffer(nullptr, 0);
		OrdinaryEnvironmentInterface.DrawPrimitive(PT_TriangleList, 0, 1);
		const FVulkanFrame& EnvironmentFrame = OrdinaryEnvironmentInterface.GetFrame();
		if (EnvironmentFrame.DrawCalls.size() < 2)
		{
			std::fprintf(stderr, "FAIL: environment multipass produced %llu draws\n", (unsigned long long)EnvironmentFrame.DrawCalls.size());
			return 1;
		}
		const FVulkanVertex& BaseVertex = EnvironmentFrame.Vertices[EnvironmentFrame.Indices[EnvironmentFrame.DrawCalls[EnvironmentFrame.DrawCalls.size() - 2].FirstIndex]];
		const FVulkanVertex& ModeVertex = EnvironmentFrame.Vertices[EnvironmentFrame.Indices[EnvironmentFrame.DrawCalls.back().FirstIndex]];
		const FLOAT ExpectedX = EnvironmentMode == EM_WorldSpace || EnvironmentMode == EM_CameraSpace ? -1.f : 1.f;
		const FLOAT ExpectedY = EnvironmentMode == EM_WorldSpace || EnvironmentMode == EM_CameraSpace ? 0.f : 0.5f;
		const FLOAT* Channels[] = {BaseVertex.UV, BaseVertex.UV5, BaseVertex.UV6, BaseVertex.UV3, BaseVertex.UV7, ModeVertex.UV, ModeVertex.UV3};
		for (INT Channel = 0; Channel < 7; ++Channel)
			if (std::fabs(Channels[Channel][0] - ExpectedX) > 0.00001f || std::fabs(Channels[Channel][1] - ExpectedY) > 0.00001f)
			{
				std::fprintf(stderr, "FAIL: environment mode %d channel %d produced UV=%f,%f; expected %f,%f (modes %d,%d,%d,%d)\n",
					EnvironmentMode, Channel, Channels[Channel][0], Channels[Channel][1], ExpectedX, ExpectedY,
					OrdinaryEnvironmentInterface.Material.SpecularEnvMap, OrdinaryEnvironmentInterface.Material.SelfIllumEnvMap,
					OrdinaryEnvironmentInterface.Material.MaskEnvMap, OrdinaryEnvironmentInterface.Material.SpecularMaskEnvMap);
				return 1;
			}
	}

	UTexMatrix* WorldMatrix = ConstructObject<UTexMatrix>(UTexMatrix::StaticClass());
	WorldMatrix->Material = SkinEnvironment;
	WorldMatrix->Matrix = FScaleMatrix(FVector(2.f, 3.f, 1.f));
	WorldMatrix->TexCoordSource = TCS_NoChange;
	SkinEnvironment->EnvMapType = EM_WorldSpace;
	EnvironmentShader->Specular = WorldMatrix;
	OrdinaryEnvironmentInterface.SetTransform(TT_WorldToCamera, FRotationMatrix(FRotator(0, 16384, 0)));
	OrdinaryEnvironmentInterface.SetMaterial(EnvironmentShader, nullptr, nullptr, nullptr);
	OrdinaryEnvironmentInterface.SetDynamicStream(VS_FixedFunction, &EnvironmentStream);
	OrdinaryEnvironmentInterface.SetIndexBuffer(nullptr, 0);
	OrdinaryEnvironmentInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	const FVulkanFrame& ChainedWorldFrame = OrdinaryEnvironmentInterface.GetFrame();
	const FVulkanVertex& ChainedWorldVertex = ChainedWorldFrame.Vertices[ChainedWorldFrame.Indices[ChainedWorldFrame.DrawCalls.back().FirstIndex]];
	if (std::fabs(ChainedWorldVertex.UV[0] + 3.f) > 0.00001f || std::fabs(ChainedWorldVertex.UV[1]) > 0.00001f)
	{
		std::fprintf(stderr, "FAIL: world reflection modifier order produced UV=%f,%f; expected -3,0\n",
			ChainedWorldVertex.UV[0], ChainedWorldVertex.UV[1]);
		return 1;
	}

	UTexMatrix* IdentityWorld = ConstructObject<UTexMatrix>(UTexMatrix::StaticClass());
	IdentityWorld->Material = UntintedMaterial;
	IdentityWorld->Matrix = FMatrix::Identity;
	IdentityWorld->TexCoordSource = TCS_WorldCoords;
	UShader* IdentityWorldShader = ConstructObject<UShader>(UShader::StaticClass());
	IdentityWorldShader->Diffuse = IdentityWorld;
	FVulkanRenderInterface IdentityWorldInterface(ProjectorDevice);
	IdentityWorldInterface.SetTransform(TT_LocalToWorld, FTranslationMatrix(FVector(10.f, 20.f, 30.f)));
	IdentityWorldInterface.SetMaterial(IdentityWorldShader, nullptr, nullptr, nullptr);
	IdentityWorldInterface.SetDynamicStream(VS_FixedFunction, &EnvironmentStream);
	IdentityWorldInterface.SetIndexBuffer(nullptr, 0);
	IdentityWorldInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	const FVulkanVertex& IdentityWorldVertex = IdentityWorldInterface.GetFrame().Vertices[0];
	if (std::fabs(IdentityWorldVertex.UV[0] - 11.f) > 0.00001f || std::fabs(IdentityWorldVertex.UV[1] - 20.f) > 0.00001f)
	{
		std::fprintf(stderr, "FAIL: identity world-coordinate matrix returned mesh UVs: UV=%f,%f; expected 11,20\n",
			IdentityWorldVertex.UV[0], IdentityWorldVertex.UV[1]);
		return 1;
	}

	UTexMatrix* StreamSource = ConstructObject<UTexMatrix>(UTexMatrix::StaticClass());
	StreamSource->Material = IdentityWorld;
	StreamSource->Matrix = FMatrix::Identity;
	StreamSource->TexCoordSource = TCS_Stream0;
	IdentityWorldShader->Diffuse = StreamSource;
	IdentityWorldInterface.SetMaterial(IdentityWorldShader, nullptr, nullptr, nullptr);
	IdentityWorldInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	const FVulkanVertex& StreamSourceVertex = IdentityWorldInterface.GetFrame().Vertices[3];
	if (std::fabs(StreamSourceVertex.UV[0] - 0.5f) > 0.00001f || std::fabs(StreamSourceVertex.UV[1] - 0.25f) > 0.00001f)
	{
		std::fprintf(stderr, "FAIL: inner world modifier overrode the outer stream source: UV=%f,%f\n",
			StreamSourceVertex.UV[0], StreamSourceVertex.UV[1]);
		return 1;
	}

	UPSDistortionMaterial* EnvironmentDistortion = ConstructObject<UPSDistortionMaterial>(UPSDistortionMaterial::StaticClass());
	SkinEnvironment->EnvMapType = EM_SphereMap;
	EnvironmentDistortion->DistortionMaterial = UntintedMaterial;
	EnvironmentDistortion->Mask = SkinEnvironment;
	EnvironmentDistortion->DistortionAmount = 25.f;
	EnvironmentDistortion->PixelShaderType = PS_Distortion;
	FVulkanRenderInterface DistortionInterface(ProjectorDevice);
	DistortionInterface.SetTransform(TT_WorldToCamera, FRotationMatrix(FRotator(0, 16384, 0)));
	DistortionInterface.SetMaterial(EnvironmentDistortion, nullptr, nullptr, nullptr);
	DistortionInterface.SetDynamicStream(VS_FixedFunction, &EnvironmentStream);
	DistortionInterface.SetIndexBuffer(nullptr, 0);
	DistortionInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	const FVulkanVertex& DistortionVertex = DistortionInterface.GetFrame().Vertices[0];
	if (std::fabs(DistortionVertex.UV3[0] - 0.5f) > 0.00001f || std::fabs(DistortionVertex.UV3[1]) > 0.00001f)
	{
		std::fprintf(stderr, "FAIL: sphere-mapped distortion mask used mesh UVs: UV=%f,%f; expected 0.5,0.0\n",
			DistortionVertex.UV3[0], DistortionVertex.UV3[1]);
		return 1;
	}
	UParticleMaterial* Particle = ConstructObject<UParticleMaterial>(UParticleMaterial::StaticClass());
	Particle->BitmapMaterial = UntintedMaterial;
	Particle->ParticleBlending = PTDS_AlphaBlend;
	Particle->UseTFactor = 1;
	Particle->AlphaTest = 1;
	Particle->AlphaRef = 64;
	UVulkanRenderDevice* ParticleDevice = new UVulkanRenderDevice;
	FVulkanRenderInterface ParticleInterface(ParticleDevice);
	ParticleInterface.SetGlobalColor(FColor(128, 64, 32, 128));
	ParticleInterface.SetMaterial(Particle, nullptr, nullptr, nullptr);
	FTestCanvasStream ParticleStream;
	const FColor ParticleVertexColor(64, 32, 16, 64);
	for (FCanvasVertex& Vertex : ParticleStream.Vertices)
		Vertex.Diffuse = ParticleVertexColor;
	ParticleInterface.SetDynamicStream(VS_FixedFunction, &ParticleStream);
	ParticleInterface.SetIndexBuffer(nullptr, 0);
	ParticleInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	const FVulkanFrame& TFactorFrame = ParticleInterface.GetFrame();
	if (TFactorFrame.Vertices[0].Color != 0xffffffffU || !TFactorFrame.DrawCalls.back().AlphaTest ||
		std::fabs(TFactorFrame.DrawCalls.back().AlphaRef - 64.f / 255.f) > 0.00001f)
	{
		std::fprintf(stderr, "FAIL: TFactor particle retained vertex color or lost alpha test: color=%08x alphaRef=%f; expected ffffffff,%f\n",
			TFactorFrame.Vertices[0].Color, TFactorFrame.DrawCalls.back().AlphaRef, 64.f / 255.f);
		return 1;
	}
	Particle->UseTFactor = 0;
	ParticleInterface.SetMaterial(Particle, nullptr, nullptr, nullptr);
	ParticleInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	const FVulkanDrawCall& VertexParticleCall = ParticleInterface.GetFrame().DrawCalls.back();
	if (VertexParticleCall.Tint[0] != 1.f || VertexParticleCall.Tint[1] != 1.f ||
		VertexParticleCall.Tint[2] != 1.f || VertexParticleCall.Tint[3] != 1.f)
	{
		std::fprintf(stderr, "FAIL: vertex-colored particle also applied global tint: %f,%f,%f,%f; expected 1,1,1,1\n",
			VertexParticleCall.Tint[0], VertexParticleCall.Tint[1], VertexParticleCall.Tint[2], VertexParticleCall.Tint[3]);
		return 1;
	}

	// Each way of blending of a particle. A FinalBlend around its texture has no say in it.
	{
		const INT Styles[][2] = { { PTDS_Regular, FB_Overwrite }, { PTDS_AlphaBlend, FB_AlphaBlend }, { PTDS_Modulated, FB_Modulate },
			{ PTDS_Translucent, FB_Translucent }, { PTDS_AlphaModulate_MightNotFogCorrectly, FB_AlphaModulate_MightNotFogCorrectly },
			{ PTDS_Darken, FB_Darken }, { PTDS_Brighten, FB_Brighten }, { PTDS_SourceDarken, 9 } };
		UFinalBlend* Inner = ConstructObject<UFinalBlend>(UFinalBlend::StaticClass());
		Inner->Material = UntintedMaterial;
		Inner->FrameBufferBlending = FB_ShadowBlend;
		Inner->ZTest = 0;
		Inner->ZWrite = 1;
		UParticleMaterial* Styled = ConstructObject<UParticleMaterial>(UParticleMaterial::StaticClass());
		Styled->ZTest = 1;
		Styled->ZWrite = 0;
		for (INT Case = 0; Case < 2 * ARRAY_COUNT(Styles); ++Case)
		{
			const INT* Style = Styles[Case / 2];
			Styled->BitmapMaterial = Case % 2 ? (UMaterial*)Inner : UntintedMaterial;
			Styled->ParticleBlending = Style[0];
			ParticleInterface.SetMaterial(Styled, nullptr, nullptr, nullptr);
			ParticleInterface.DrawPrimitive(PT_TriangleList, 0, 1);
			const FVulkanDrawCall& Call = ParticleInterface.GetFrame().DrawCalls.back();
			if (Call.BlendMode != Style[1] || !Call.DepthTest || Call.DepthWrite)
			{
				std::fprintf(stderr, "FAIL: particle style %d%s: blend=%d depth test=%d write=%d; expected %d,1,0\n", Style[0],
					Case % 2 ? " with a FinalBlend" : "", (INT)Call.BlendMode, (INT)Call.DepthTest, (INT)Call.DepthWrite, Style[1]);
				return 1;
			}
		}
	}

	Particle->BlendBetweenSubdivisions = 1;
	Particle->UseTFactor = 1;
	ParticleInterface.SetMaterial(Particle, nullptr, nullptr, nullptr);
	ParticleInterface.SetDynamicStream(VS_FixedFunction, &BSPStream);
	ParticleInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	const FVulkanFrame& SubdivisionFrame = ParticleInterface.GetFrame();
	const FVulkanDrawCall& SubdivisionCall = SubdivisionFrame.DrawCalls.back();
	const FVulkanVertex& SubdivisionVertex = SubdivisionFrame.Vertices[SubdivisionFrame.Indices[SubdivisionCall.FirstIndex]];
	if (SubdivisionVertex.UV2[0] != 0.75f || SubdivisionVertex.UV2[1] != 0.125f || SubdivisionCall.Tint[0] != 1.f ||
		!SubdivisionCall.Texture || SubdivisionCall.Texture2 != SubdivisionCall.Texture)
	{
		std::fprintf(stderr, "FAIL: interpolated particle uses UV2=(%f,%f), tint=%f; expected stream1 UV and vertex color\n",
			SubdivisionVertex.UV2[0], SubdivisionVertex.UV2[1], SubdivisionCall.Tint[0]);
		return 1;
	}

	for (ECullMode Cull : {CM_CW, CM_CCW})
	{
		ParticleInterface.SetCullMode(Cull);
		for (INT TwoSided : {1, 0})
		{
			Particle->RenderTwoSided = TwoSided;
			ParticleInterface.SetMaterial(Particle, nullptr, nullptr, nullptr);
			ParticleInterface.DrawPrimitive(PT_TriangleList, 0, 1);
			const INT ActualCull = ParticleInterface.GetFrame().DrawCalls.back().CullMode;
			if (ActualCull != (TwoSided ? CM_None : Cull))
			{
				std::fprintf(stderr, "FAIL: particle RenderTwoSided=%d with requested cull=%d resolved to %d\n", TwoSided, Cull, ActualCull);
				return 1;
			}
		}
	}

	FSolidColorTexture TerrainColor0(FColor(64, 32, 16, 128));
	FSolidColorTexture TerrainColor1(FColor(32, 16, 8, 128));
	FSolidColorTexture TerrainColor2(FColor(128, 64, 32, 128));
	FSolidColorTexture TerrainWeight(FColor(255, 255, 255, 128));
	FSolidColorTexture UnrelatedLightmap(FColor(1, 2, 3, 255));
	UProxyBitmapMaterial* TerrainLayer0 = new UProxyBitmapMaterial;
	UProxyBitmapMaterial* TerrainLayer1 = new UProxyBitmapMaterial;
	UProxyBitmapMaterial* TerrainLayer2 = new UProxyBitmapMaterial;
	UProxyBitmapMaterial* TerrainWeightMaterial = new UProxyBitmapMaterial;
	TerrainLayer0->SetTextureInterface(&TerrainColor0);
	TerrainLayer1->SetTextureInterface(&TerrainColor1);
	TerrainLayer2->SetTextureInterface(&TerrainColor2);
	TerrainWeightMaterial->SetTextureInterface(&TerrainWeight);
	UTerrainMaterial* TerrainMaterial = ConstructObject<UTerrainMaterial>(UTerrainMaterial::StaticClass());
	TerrainMaterial->Layers.Add(3);
	for (INT Layer = 0; Layer < 3; ++Layer)
	{
		TerrainMaterial->Layers(Layer).Texture = Layer == 0 ? (UMaterial*)TerrainLayer0 : Layer == 1 ? (UMaterial*)TerrainLayer1 : (UMaterial*)TerrainLayer2;
		TerrainMaterial->Layers(Layer).AlphaWeight = TerrainWeightMaterial;
		TerrainMaterial->Layers(Layer).TextureMatrix = FMatrix::Identity;
	}
	TerrainMaterial->RenderMethod = RM_CombinedWeightMap;
	TerrainMaterial->FirstPass = 1;
	TerrainMaterial->Layers(0).TextureMatrix.M[0][0] = 0.5f;
	TerrainMaterial->Layers(0).TextureMatrix.M[1][1] = 0.25f;
	TerrainMaterial->Layers(0).TextureMatrix.M[3][0] = 1.f;
	TerrainMaterial->Layers(0).TextureMatrix.M[3][1] = -0.5f;
	UVulkanRenderDevice* TerrainDevice = new UVulkanRenderDevice;
	FVulkanRenderInterface TerrainInterface(TerrainDevice);
	TerrainInterface.State.Local.M[3][0] = 10.f;
	TerrainInterface.State.Local.M[3][1] = 20.f;
	TerrainInterface.EnableLighting(0, 0, 1, &UnrelatedLightmap, 0);
	TerrainInterface.SetMaterial(TerrainMaterial, nullptr, nullptr, nullptr);
	FTestCanvasStream TerrainStream;
	for (INT Vertex = 0; Vertex < 3; ++Vertex)
		TerrainStream.Vertices[Vertex].Position = FVector((Vertex + 1) * 1.f, (Vertex + 1) * 2.f, 0.f);
	TerrainInterface.SetDynamicStream(VS_FixedFunction, &TerrainStream);
	TerrainInterface.SetIndexBuffer(nullptr, 0);
	TerrainInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	auto TerrainCleanup = [&]()
	{
		TerrainInterface.FlushResources();
		TerrainDevice->Destroy();
	};
	const FVulkanDrawCall& CombinedTerrain = TerrainInterface.GetFrame().DrawCalls.back();
	const FVulkanVertex& TerrainVertex = TerrainInterface.GetFrame().Vertices[0];
	if (CombinedTerrain.ShaderType != PS_Terrain3Layer || CombinedTerrain.TerrainLayerCount != 3 ||
		!CombinedTerrain.Texture || !CombinedTerrain.Texture2 || !CombinedTerrain.MaskTexture || !CombinedTerrain.LightmapTexture ||
		CombinedTerrain.LightmapTexture == TerrainInterface.State.LightmapTexture || CombinedTerrain.SpecularTexture ||
		TerrainVertex.UV[0] != 0.5f || TerrainVertex.UV[1] != 0.25f ||
		std::fabs(TerrainVertex.UV2[0] - 6.5f) > 0.00001f || std::fabs(TerrainVertex.UV2[1] - 5.f) > 0.00001f ||
		std::fabs(TerrainVertex.UV3[0] - 11.f) > 0.00001f || std::fabs(TerrainVertex.UV3[1] - 22.f) > 0.00001f ||
		std::fabs(TerrainVertex.UV4[0] - 11.f) > 0.00001f || std::fabs(TerrainVertex.UV4[1] - 22.f) > 0.00001f)
	{
		std::fprintf(stderr, "FAIL: combined terrain lost layer bindings or world UVs: shader=%d layers=%d weightUV=%f,%f layerUV=%f,%f secondUV=%f,%f\n",
			CombinedTerrain.ShaderType, CombinedTerrain.TerrainLayerCount, TerrainVertex.UV[0], TerrainVertex.UV[1],
			TerrainVertex.UV2[0], TerrainVertex.UV2[1], TerrainVertex.UV3[0], TerrainVertex.UV3[1]);
		TerrainCleanup();
		return 1;
	}
	TerrainMaterial->RenderMethod = RM_WeightMap;
	TerrainMaterial->FirstPass = 0;
	TerrainMaterial->Layers.Remove(2, 1);
	TerrainInterface.SetMaterial(TerrainMaterial, nullptr, nullptr, nullptr);
	TerrainInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	const FVulkanDrawCall& WeightTerrain = TerrainInterface.GetFrame().DrawCalls.back();
	const FVulkanVertex& WeightVertex = TerrainInterface.GetFrame().Vertices[3];
	if (WeightTerrain.ShaderType != 100 || WeightTerrain.TerrainLayerCount != 2 || WeightTerrain.BlendMode != FB_Translucent ||
		WeightTerrain.DepthWrite || !WeightTerrain.Texture || !WeightTerrain.Texture2 || !WeightTerrain.MaskTexture || !WeightTerrain.LightmapTexture ||
		WeightTerrain.SpecularTexture || std::fabs(WeightVertex.UV[0] - 6.5f) > 0.00001f || std::fabs(WeightVertex.UV[1] - 5.f) > 0.00001f || WeightVertex.UV2[0] != 0.5f ||
		WeightVertex.UV3[0] != 11.f || WeightVertex.UV4[0] != 0.5f)
	{
		std::fprintf(stderr, "FAIL: independent terrain layers/weights used incorrect slots or blend state: shader=%d layers=%d blend=%d depthWrite=%d UV=%f,%f,%f,%f\n",
			WeightTerrain.ShaderType, WeightTerrain.TerrainLayerCount, WeightTerrain.BlendMode, WeightTerrain.DepthWrite,
			WeightVertex.UV[0], WeightVertex.UV2[0], WeightVertex.UV3[0], WeightVertex.UV4[0]);
		TerrainCleanup();
		return 1;
	}
	UShader* TransparentTerrainLayer = ConstructObject<UShader>(UShader::StaticClass());
	TransparentTerrainLayer->Diffuse = TerrainLayer0;
	TransparentTerrainLayer->Opacity = TerrainLayer2;
	TransparentTerrainLayer->Specular = TerrainLayer1;
	TransparentTerrainLayer->SpecularityMask = TerrainLayer2;
	TerrainMaterial->Layers(0).Texture = TransparentTerrainLayer;
	TerrainMaterial->RenderMethod = RM_AlphaMap;
	TerrainInterface.EnableLighting(0, 1, 1, nullptr, 0);
	TerrainInterface.SetMaterial(TerrainMaterial, nullptr, nullptr, nullptr);
	TerrainInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	const FVulkanDrawCall& AlphaTerrain = TerrainInterface.GetFrame().DrawCalls.back();
	const FVulkanVertex& AlphaVertex = TerrainInterface.GetFrame().Vertices[6];
	if (AlphaTerrain.ShaderType != -1 || AlphaTerrain.TerrainLayerCount != 0 || AlphaTerrain.BlendMode != FB_AlphaBlend ||
		AlphaTerrain.DepthWrite || !AlphaTerrain.AlphaTest || AlphaTerrain.AlphaRef != 0.f ||
		!(AlphaTerrain.MaterialFlags & VMF_DiffuseLighting2X) || !AlphaTerrain.SpecularTexture || !AlphaTerrain.SpecularMaskTexture ||
		!AlphaTerrain.OpacityTexture || std::fabs(AlphaVertex.UV[0] - 6.5f) > 0.00001f || std::fabs(AlphaVertex.UV[1] - 5.f) > 0.00001f ||
		std::fabs(AlphaVertex.UV5[0] - 6.5f) > 0.00001f || std::fabs(AlphaVertex.UV7[0] - 6.5f) > 0.00001f ||
		AlphaVertex.UV8[0] != 0.5f || AlphaVertex.UV8[1] != 0.25f)
	{
		std::fprintf(stderr, "FAIL: shader alpha-map terrain lost inputs/coordinates: shader=%d layers=%d blend=%d depth=%d alpha=%d/%f flags=%d specular=%p mask=%p opacity=%p UV=%f,%f/%f/%f/%f,%f\n",
			AlphaTerrain.ShaderType, AlphaTerrain.TerrainLayerCount, AlphaTerrain.BlendMode, AlphaTerrain.DepthWrite, AlphaTerrain.AlphaTest,
			AlphaTerrain.AlphaRef, AlphaTerrain.MaterialFlags, AlphaTerrain.SpecularTexture, AlphaTerrain.SpecularMaskTexture, AlphaTerrain.OpacityTexture,
			AlphaVertex.UV[0], AlphaVertex.UV[1], AlphaVertex.UV5[0], AlphaVertex.UV7[0], AlphaVertex.UV8[0], AlphaVertex.UV8[1]);
		TerrainCleanup();
		return 1;
	}
	TerrainMaterial->FirstPass = 1;
	TerrainInterface.SetMaterial(TerrainMaterial, nullptr, nullptr, nullptr);
	TerrainInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	const FVulkanDrawCall& FirstAlphaTerrain = TerrainInterface.GetFrame().DrawCalls.back();
	const FVulkanVertex& FirstAlphaVertex = TerrainInterface.GetFrame().Vertices[9];
	if (FirstAlphaTerrain.BlendMode != FB_AlphaBlend || !FirstAlphaTerrain.AlphaTest || FirstAlphaTerrain.DepthWrite ||
		!FirstAlphaTerrain.SpecularTexture || !FirstAlphaTerrain.SpecularMaskTexture || !FirstAlphaTerrain.OpacityTexture ||
		std::fabs(FirstAlphaVertex.UV8[0] - 6.5f) > 0.00001f || std::fabs(FirstAlphaVertex.UV8[1] - 5.f) > 0.00001f)
	{
		std::fprintf(stderr, "FAIL: first shader alpha-map pass lost original opacity/specular or alpha/depth state: blend=%d depth=%d alpha=%d opacity=%p UV=%f,%f\n",
			FirstAlphaTerrain.BlendMode, FirstAlphaTerrain.DepthWrite, FirstAlphaTerrain.AlphaTest,
			FirstAlphaTerrain.OpacityTexture, FirstAlphaVertex.UV8[0], FirstAlphaVertex.UV8[1]);
		TerrainCleanup();
		return 1;
	}
	FVulkanRenderInterface InvalidInterface(nullptr);
	UTerrainMaterial* InvalidTerrain = ConstructObject<UTerrainMaterial>(UTerrainMaterial::StaticClass());
	INT InvalidPasses = 1;
	if (InvalidInterface.SetMaterial(InvalidTerrain, nullptr, nullptr, &InvalidPasses) != 0 || InvalidPasses != 0)
	{
		std::fprintf(stderr, "FAIL: empty terrain reported a successful material pass\n");
		TerrainCleanup();
		return 1;
	}
	InvalidTerrain->Layers.AddZeroed(1);
	InvalidTerrain->RenderMethod = RM_WeightMap;
	if (InvalidInterface.SetMaterial(InvalidTerrain, nullptr, nullptr, &InvalidPasses) != 0 || InvalidPasses != 0)
	{
		std::fprintf(stderr, "FAIL: missing terrain textures reported a successful material pass\n");
		TerrainCleanup();
		return 1;
	}
	TerrainCleanup();

	UTexture* DetailTexture = ConstructObject<UTexture>(UTexture::StaticClass());
	DetailTexture->Format = TEXF_RGBA8;
	DetailTexture->USize = DetailTexture->VSize = 2;
	DetailTexture->UBits = DetailTexture->VBits = 1;
	DetailTexture->bParametric = 1;
	DetailTexture->FilterMode = TF_BILINEAR;
	new(DetailTexture->Mips)FMipmap(1, 1);
	DetailTexture->Mips(0).DataArray.Add(12);
	DetailTexture->Mips(0).DataArray.Load();
	appMemset(&DetailTexture->Mips(0).DataArray(0), 255, DetailTexture->Mips(0).DataArray.Num());
	if (DetailTexture->Mips(0).DataArray.Num() != 16)
	{
		std::fprintf(stderr, "FAIL: detail fixture mip allocation is not 2x2 RGBA8\n");
		return 1;
	}
	FStaticTexture StaticDetailTexture(DetailTexture);
	DetailTexture->RenderInterface = appPointerIndex(&StaticDetailTexture);
	UTexture* DiffuseWithDetail = ConstructObject<UTexture>(UTexture::StaticClass());
	DiffuseWithDetail->Format = TEXF_RGBA8;
	DiffuseWithDetail->USize = DiffuseWithDetail->VSize = 2;
	DiffuseWithDetail->UBits = DiffuseWithDetail->VBits = 1;
	DiffuseWithDetail->bParametric = 1;
	new(DiffuseWithDetail->Mips)FMipmap(1, 1);
	DiffuseWithDetail->Mips(0).DataArray.Add(12);
	DiffuseWithDetail->Mips(0).DataArray.Load();
	appMemset(&DiffuseWithDetail->Mips(0).DataArray(0), 255, DiffuseWithDetail->Mips(0).DataArray.Num());
	if (DiffuseWithDetail->Mips(0).DataArray.Num() != 16)
	{
		std::fprintf(stderr, "FAIL: diffuse fixture mip allocation is not 2x2 RGBA8\n");
		return 1;
	}
	FStaticTexture StaticDiffuseWithDetail(DiffuseWithDetail);
	DiffuseWithDetail->RenderInterface = appPointerIndex(&StaticDiffuseWithDetail);
	DiffuseWithDetail->Detail = DetailTexture;
	DiffuseWithDetail->DetailScale = 4.f;
	DiffuseWithDetail->FilterMode = TF_NEAREST;
	UShader* DetailShader = ConstructObject<UShader>(UShader::StaticClass());
	DetailShader->Diffuse = DiffuseWithDetail;
	UVulkanRenderDevice* DetailDevice = new UVulkanRenderDevice;
	DetailDevice->DetailTextures = 1;
	DetailDevice->DefaultTexMipBias = -0.5f;
	DetailDevice->DetailTexMipBias = 0.8f;
	FVulkanRenderInterface DetailInterface(DetailDevice);
	const FVulkanTexture* DefaultVariant = DetailInterface.GetTexture(&TintedColor, nullptr, -0.5f);
	const FVulkanTexture* DetailVariant = DetailInterface.GetTexture(&TintedColor, nullptr, 0.8f);
	if (!DefaultVariant || !DetailVariant || DefaultVariant == DetailVariant || DetailInterface.TextureCache[&TintedColor].size() != 2)
	{
		std::fprintf(stderr, "FAIL: texture cache did not retain independent default/detail sampler variants\n");
		DetailInterface.FlushResources();
		DetailDevice->Destroy();
		return 1;
	}
	auto DetailCleanup = [&]()
	{
		DetailInterface.FlushResources();
		DiffuseWithDetail->RenderInterface = 0;
		DetailTexture->RenderInterface = 0;
		DetailDevice->Destroy();
	};
	DetailInterface.SetMaterial(DetailShader, nullptr, nullptr, nullptr);
	DetailInterface.SetDynamicStream(VS_FixedFunction, &Stream);
	DetailInterface.SetIndexBuffer(nullptr, 0);
	DetailInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	const FVulkanDrawCall& DetailCall = DetailInterface.GetFrame().DrawCalls.back();
	const FVulkanVertex& DetailVertex = DetailInterface.GetFrame().Vertices[0];
	if (!DetailCall.DetailEnabled || !DetailCall.Texture2 || DetailVertex.UV2[0] != 2.f || DetailVertex.UV2[1] != 1.f ||
		DetailCall.Texture->SamplerState.MipmapMode != VK_SAMPLER_MIPMAP_MODE_LINEAR || DetailCall.Texture->SamplerState.MaxLod != 0.f ||
		DetailCall.Texture2->SamplerState.MipmapMode != VK_SAMPLER_MIPMAP_MODE_LINEAR || DetailCall.Texture2->SamplerState.MaxLod >= 0.f ||
		std::fabs(DetailCall.Texture->SamplerState.LodBias + 0.5f) > 0.00001f || std::fabs(DetailCall.Texture2->SamplerState.LodBias - 0.8f) > 0.00001f)
	{
		std::fprintf(stderr, "FAIL: automatic UTexture.Detail lost binding/scale/filter: enabled=%d texture=%p UV=%f,%f mip=%d/%d max=%f/%f bias=%f/%f\n",
			DetailCall.DetailEnabled, DetailCall.Texture2, DetailVertex.UV2[0], DetailVertex.UV2[1],
			DetailCall.Texture->SamplerState.MipmapMode, DetailCall.Texture2->SamplerState.MipmapMode,
			DetailCall.Texture->SamplerState.MaxLod, DetailCall.Texture2->SamplerState.MaxLod,
			DetailCall.Texture->SamplerState.LodBias, DetailCall.Texture2->SamplerState.LodBias);
		DetailCleanup();
		return 1;
	}
	DetailInterface.SetMaterial(DiffuseWithDetail, nullptr, nullptr, nullptr);
	DetailInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	const FVulkanDrawCall& SimpleDetailCall = DetailInterface.GetFrame().DrawCalls.back();
	const FVulkanVertex& SimpleDetailVertex = DetailInterface.GetFrame().Vertices[3];
	if (!SimpleDetailCall.DetailEnabled || !SimpleDetailCall.Texture2 || SimpleDetailVertex.UV2[0] != 2.f || SimpleDetailVertex.UV2[1] != 1.f)
	{
		std::fprintf(stderr, "FAIL: simple UTexture material lost its detail stage: enabled=%d texture=%p UV=%f,%f\n",
			SimpleDetailCall.DetailEnabled, SimpleDetailCall.Texture2, SimpleDetailVertex.UV2[0], SimpleDetailVertex.UV2[1]);
		DetailCleanup();
		return 1;
	}
	DiffuseWithDetail->Detail = nullptr;
	DetailShader->Detail = DetailTexture;
	DetailShader->DetailScale = 4.f;
	UTexMatrix* OuterDetailTransform = ConstructObject<UTexMatrix>(UTexMatrix::StaticClass());
	OuterDetailTransform->Material = DetailShader;
	OuterDetailTransform->Matrix = FMatrix::Identity;
	OuterDetailTransform->Matrix.M[0][0] = 3.f;
	OuterDetailTransform->Matrix.M[1][1] = 5.f;
	INT ExplicitResult = DetailInterface.SetMaterial(OuterDetailTransform, nullptr, nullptr, nullptr);
	DetailInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	const FVulkanDrawCall& ExplicitDetailCall = DetailInterface.GetFrame().DrawCalls.back();
	const FVulkanVertex& ExplicitDetailVertex = DetailInterface.GetFrame().Vertices[6];
	if (!ExplicitDetailCall.DetailEnabled || ExplicitDetailVertex.UV2[0] != 6.f || ExplicitDetailVertex.UV2[1] != 5.f)
	{
		std::fprintf(stderr, "FAIL: explicit shader detail lost outer transform: result=%d calls=%llu vertices=%llu enabled=%d UV=%f,%f transform=%f,%f expected=6,5\n",
			ExplicitResult, (unsigned long long)DetailInterface.GetFrame().DrawCalls.size(), (unsigned long long)DetailInterface.GetFrame().Vertices.size(),
			ExplicitDetailCall.DetailEnabled, ExplicitDetailVertex.UV2[0], ExplicitDetailVertex.UV2[1],
			DetailInterface.Material.Texture2Transform.M[0][0], DetailInterface.Material.Texture2Transform.M[1][1]);
		DetailCleanup();
		return 1;
	}
	UTexMatrix* ChainedDetailTransform = ConstructObject<UTexMatrix>(UTexMatrix::StaticClass());
	ChainedDetailTransform->Material = OuterDetailTransform;
	ChainedDetailTransform->Matrix = FMatrix::Identity;
	ChainedDetailTransform->Matrix.M[0][0] = 2.f;
	ChainedDetailTransform->Matrix.M[1][1] = 7.f;
	INT ChainedResult = DetailInterface.SetMaterial(ChainedDetailTransform, nullptr, nullptr, nullptr);
	DetailInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	const FVulkanDrawCall& ChainedDetailCall = DetailInterface.GetFrame().DrawCalls.back();
	const FVulkanVertex& ChainedDetailVertex = DetailInterface.GetFrame().Vertices[9];
	if (!ChainedDetailCall.DetailEnabled || ChainedDetailVertex.UV2[0] != 12.f || ChainedDetailVertex.UV2[1] != 35.f)
	{
		std::fprintf(stderr, "FAIL: detail modifier chain did not compose: result=%d UV=%f,%f; expected 12,35\n",
			ChainedResult, ChainedDetailVertex.UV2[0], ChainedDetailVertex.UV2[1]);
		DetailCleanup();
		return 1;
	}
	UCombiner* MultiDetailCombiner = ConstructObject<UCombiner>(UCombiner::StaticClass());
	MultiDetailCombiner->Material1 = DiffuseWithDetail;
	MultiDetailCombiner->Material2 = DiffuseWithDetail;
	MultiDetailCombiner->CombineOperation = CO_Multiply;
	DetailShader->Diffuse = MultiDetailCombiner;
	DetailShader->Detail = DetailTexture;
	DetailShader->DetailScale = 4.f;
	const size_t BeforeMultiDetail = DetailInterface.GetFrame().DrawCalls.size();
	DetailInterface.SetMaterial(DetailShader, nullptr, nullptr, nullptr);
	DetailInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	const FVulkanDrawCall& MultiDetailCall = DetailInterface.GetFrame().DrawCalls.back();
	if (DetailInterface.GetFrame().DrawCalls.size() != BeforeMultiDetail + 2 || MultiDetailCall.BlendMode != FB_Modulate ||
		MultiDetailCall.DepthWrite || MultiDetailCall.ColorWriteEnable != 2 || !MultiDetailCall.Texture ||
		!(MultiDetailCall.MaterialFlags & VMF_IgnoreVertexColor) || MultiDetailCall.DetailEnabled)
	{
		std::fprintf(stderr, "FAIL: combiner detail did not produce the original second pass: calls=%llu blend=%d zwrite=%d color=%d texture=%p flags=%d\n",
			(unsigned long long)DetailInterface.GetFrame().DrawCalls.size(), MultiDetailCall.BlendMode, MultiDetailCall.DepthWrite,
			MultiDetailCall.ColorWriteEnable, MultiDetailCall.Texture, MultiDetailCall.MaterialFlags);
		DetailCleanup();
		return 1;
	}
	UCombiner* MaskedAdd = ConstructObject<UCombiner>(UCombiner::StaticClass());
	MaskedAdd->Material1 = DiffuseMaterial;
	MaskedAdd->Material2 = SelfMaterial;
	MaskedAdd->Mask = SelfMaterial;
	MaskedAdd->CombineOperation = CO_Add_With_Mask_Modulation;
	MaskedAdd->AlphaOperation = AO_Use_Mask;
	UShader* MaskedAddShader = ConstructObject<UShader>(UShader::StaticClass());
	MaskedAddShader->Diffuse = MaskedAdd;
	FVulkanRenderInterface MaskedAddInterface(LightmapDevice);
	MaskedAddInterface.SetDynamicStream(VS_FixedFunction, &BSPStream);
	for (INT Mode = 0; Mode < 4; ++Mode)
	{
		MaskedAdd->InvertMask = Mode == 3;
		MaskedAddInterface.EnableLighting(0, Mode != 0, Mode >= 2, nullptr, 0);
		MaskedAddInterface.SetMaterial(MaskedAddShader, nullptr, nullptr, nullptr);
		MaskedAddInterface.DrawPrimitive(PT_TriangleList, 0, 1);
		const FVulkanDrawCall& MaskedAddCall = MaskedAddInterface.GetFrame().DrawCalls.back();
		const INT LightingFlags = VMF_MaskedAdd | VMF_IgnoreVertexColor | VMF_DiffuseLighting2X;
		const INT Expected[] = {VMF_MaskedAdd | VMF_IgnoreVertexColor, VMF_MaskedAdd, VMF_MaskedAdd | VMF_DiffuseLighting2X, VMF_DiffuseLighting2X};
		if ((MaskedAddCall.MaterialFlags & LightingFlags) != Expected[Mode])
		{
			std::fprintf(stderr, "FAIL: DX8 masked-add mode %d selected flags=%d, expected %d\n", Mode, MaskedAddCall.MaterialFlags, Expected[Mode]);
			return 1;
		}
	}
	const INT CombinerFlags = VMF_Combiner | VMF_CombinerLit | VMF_IgnoreVertexColor | VMF_DiffuseLighting2X;
	UVertexColor* VertexAlpha = ConstructObject<UVertexColor>(UVertexColor::StaticClass());
	UTexEnvMap* Reflection = ConstructObject<UTexEnvMap>(UTexEnvMap::StaticClass());
	Reflection->Material = SelfMaterial;
	Reflection->EnvMapType = EM_CameraSpace;
	UCombiner* Blend = ConstructObject<UCombiner>(UCombiner::StaticClass());
	Blend->Material1 = DiffuseMaterial;
	Blend->Material2 = Reflection;
	Blend->CombineOperation = CO_AlphaBlend_With_Mask;
	UShader* BlendShader = ConstructObject<UShader>(UShader::StaticClass());
	BlendShader->Diffuse = Blend;
	const struct { UMaterial* Material; UMaterial* Mask; INT Lit; INT Expected; INT MaskSource; } BlendCases[] = {
		{BlendShader, EmissiveMaskMaterial, 0, VMF_Combiner | VMF_CombinerLit | VMF_IgnoreVertexColor, CMS_Texture},
		{BlendShader, VertexAlpha, 1, VMF_Combiner | VMF_CombinerLit | VMF_DiffuseLighting2X, CMS_Vertex},
		{BlendShader, Reflection, 1, VMF_Combiner | VMF_CombinerLit | VMF_DiffuseLighting2X, CMS_Operand},
		{BlendShader, DiffuseMaterial, 1, VMF_Combiner | VMF_CombinerLit | VMF_DiffuseLighting2X, CMS_Current},
		{Blend, nullptr, 0, VMF_Combiner | VMF_IgnoreVertexColor, CMS_Current},
		{Blend, nullptr, 1, VMF_Combiner | VMF_DiffuseLighting2X, CMS_Current},
	};
	for (const auto& Case : BlendCases)
	{
		Blend->Mask = Case.Mask;
		MaskedAddInterface.EnableLighting(0, Case.Lit, Case.Lit, nullptr, 0);
		MaskedAddInterface.SetMaterial(Case.Material, nullptr, nullptr, nullptr);
		MaskedAddInterface.DrawPrimitive(PT_TriangleList, 0, 1);
		const INT Flags = MaskedAddInterface.GetFrame().DrawCalls.back().MaterialFlags & CombinerFlags;
		const INT MaskSource = (MaskedAddInterface.GetFrame().DrawCalls.back().CombinerSteps[0] >> 12) & 7;
		if (Flags != Case.Expected || MaskSource != Case.MaskSource || MaskedAddInterface.Material.Texture2EnvMap != EM_CameraSpace || MaskedAddInterface.Material.TextureEnvMap >= 0)
		{
			std::fprintf(stderr, "FAIL: combiner case %d: flags=%d expected %d, mask source %d expected %d, environment maps %d and %d\n", INT(&Case - BlendCases),
				Flags, Case.Expected, MaskSource, Case.MaskSource, MaskedAddInterface.Material.TextureEnvMap, MaskedAddInterface.Material.Texture2EnvMap);
			return 1;
		}
	}
	DetailShader->Diffuse = DiffuseWithDetail;
	DetailDevice->DetailTextures = 0;
	DetailInterface.SetMaterial(DetailShader, nullptr, nullptr, nullptr);
	DetailInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (DetailInterface.GetFrame().DrawCalls.back().DetailEnabled)
	{
		std::fprintf(stderr, "FAIL: DetailTextures=False left the detail stage enabled\n");
		DetailCleanup();
		return 1;
	}
	DetailDevice->DetailTextures = 1;
	DiffuseWithDetail->Detail = DetailTexture;
	UFinalBlend* DetailFinalBlend = ConstructObject<UFinalBlend>(UFinalBlend::StaticClass());
	DetailFinalBlend->Material = DiffuseWithDetail;
	DetailFinalBlend->FrameBufferBlending = FB_Overwrite;
	DetailFinalBlend->ZWrite = 1;
	DetailFinalBlend->ZTest = 1;
	DetailInterface.SetMaterial(DetailFinalBlend, nullptr, nullptr, nullptr);
	DetailInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (DetailInterface.GetFrame().DrawCalls.back().DetailEnabled)
	{
		std::fprintf(stderr, "FAIL: FinalBlend incorrectly enabled the simple detail stage\n");
		DetailCleanup();
		return 1;
	}
	DetailShader->Opacity = DetailTexture;
	DetailInterface.SetMaterial(DetailShader, nullptr, nullptr, nullptr);
	DetailInterface.DrawPrimitive(PT_TriangleList, 0, 1);
	if (DetailInterface.GetFrame().DrawCalls.back().DetailEnabled)
	{
		std::fprintf(stderr, "FAIL: shader opacity incorrectly enabled the detail stage\n");
		DetailCleanup();
		return 1;
	}
	DetailShader->Opacity = nullptr;
	DetailCleanup();
	RotatedTexture->RenderInterface = 0;

	std::puts("VulkanVertexTests: packed, split, compressed, and lightmap streams retain their data");
	return 0;
}

int main(int argc, char** argv)
{
	GMalloc = &Malloc;
	GMalloc->Init();
	FName::StaticInit();
	GConfig = new FConfigCacheIni;
	GConfig->Init(TEXT("Default.ini"), TEXT("User.ini"), 0);
	UObject::StaticInit();
	const INT Result = RunTests(argc, argv);
	UObject::StaticExit();
	FName::StaticExit();
	return Result;
}
