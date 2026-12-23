#include "EnginePrivate.h"
#include "RenderTrace.h"
#include "FMallocAnsi.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <limits>
#include <string>

static FMallocAnsi Malloc;

int main(int argc, char** argv)
{
	GMalloc = &Malloc;
	GMalloc->Init();
	if (argc != 2)
		return 2;
	RenderTrace::Start(argv[1]);
	if (!RenderTrace::Active())
	{
		std::fprintf(stderr, "FAIL: render trace did not open\n");
		return 1;
	}
	const char Byte = 'a';
	const uint64_t ExpectedHash = 0xaf63dc4c8601ec8cull;
	if (RenderTrace::Hash(&Byte, 1) != ExpectedHash)
	{
		std::fprintf(stderr, "FAIL: unstable trace hash %016llx\n", (unsigned long long)RenderTrace::Hash(&Byte, 1));
		return 1;
	}
	FRenderTraceDraw DynamicIndexed;
	RenderTrace::SourceRange(DynamicIndexed, 1, 112, 528, 6, 4, 512, 96);
	FRenderTraceDraw DynamicNonindexed;
	RenderTrace::SourceRange(DynamicNonindexed, 0, 514, 514, 0, 3, 512, 0);
	if (DynamicIndexed.SourceFirstIndex != 16 || DynamicIndexed.SourceFirstVertex != 16 ||
		DynamicIndexed.SourceIndexCount != 6 || DynamicIndexed.SourceVertexCount != 4 ||
		DynamicNonindexed.SourceFirstIndex != 2 || DynamicNonindexed.SourceFirstVertex != 2 ||
		DynamicNonindexed.SourceIndexCount != 0 || DynamicNonindexed.SourceVertexCount != 3)
	{
		std::fprintf(stderr, "FAIL: dynamic source-range normalization\n");
		return 1;
	}
	RenderTrace::BeginFrame("test-backend", 17);
	FRenderTraceDraw Draw;
	Draw.Material = "Mat\"\\Name";
	Draw.Texture = "Diffuse";
	Draw.Textures[7] = "ReflectionCube";
	Draw.Primitive = 3;
	Draw.Pass = 2;
	Draw.Shader = 74;
	Draw.VertexShader = 0x1234;
	Draw.SourceBlend = 5;
	Draw.DestinationBlend = 6;
	Draw.BlendOperation = 1;
	Draw.AlphaTest = 1;
	Draw.AlphaRef = std::numeric_limits<FLOAT>::quiet_NaN();
	Draw.VertexCount = 3;
	Draw.IndexCount = 3;
	RenderTrace::SourceRange(Draw, 1, 4, 7, 6, 8, 0, 0);
	Draw.VerticesHash = ExpectedHash;
	Draw.IndicesHash = ExpectedHash;
	Draw.IndexMin = 7;
	Draw.IndexMax = 9;
	Draw.IndexOutOfRange = 0;
	const INT DrawId = RenderTrace::Draw(Draw);
	FRenderTraceDraw InvalidDraw = Draw;
	InvalidDraw.IndexMin = 2;
	InvalidDraw.IndexMax = 11;
	InvalidDraw.IndexOutOfRange = 3;
	const INT InvalidDrawId = RenderTrace::Draw(InvalidDraw);
	RenderTrace::MaterialStage(DrawId, 2, 1, "Lightmap", 4, 0, 1, 2, 5, 3, 4, 6, 1, 2, nullptr);
	RenderTrace::Stream(DrawId, 0, 24, "0:2;1:2", &Byte, 1);
	FRenderTraceDeviceState Device;
	Device.VertexShader = 0x142;
	Device.ColorVertex = 1;
	Device.DiffuseSource = 2;
	RenderTrace::DeviceState(DrawId, Device);
	const std::string NativeA = RenderTrace::NativeTexture(&Byte, 64, 32, 5);
	const std::string NativeRepeated = RenderTrace::NativeTexture(&Byte, 64, 32, 5);
	const std::string NativeB = RenderTrace::NativeTexture(&Draw, 128, 64, 6);
	RenderTrace::EndFrame();
	RenderTrace::BeginFrame("test-backend", 18);
	const std::string NativeAfterFrame = RenderTrace::NativeTexture(&Byte, 64, 32, 5);
	const std::string NativeC = RenderTrace::NativeTexture(&DrawId, 256, 128, 7);
	RenderTrace::EndFrame();
	RenderTrace::Shutdown();
	if (RenderTrace::Active())
	{
		std::fprintf(stderr, "FAIL: render trace remained active after shutdown\n");
		return 1;
	}
	std::ifstream Input(argv[1]);
	const std::string Text((std::istreambuf_iterator<char>(Input)), std::istreambuf_iterator<char>());
	std::remove(argv[1]);
	const bool Passed = DrawId == 0 && InvalidDrawId == 1 &&
		Text.find("\"indexMin\":7,\"indexMax\":9,\"indexOutOfRange\":0") != std::string::npos &&
		Text.find("\"indexMin\":2,\"indexMax\":11,\"indexOutOfRange\":3") != std::string::npos &&
		Text.find("\"reflectionCubeTexture\":\"ReflectionCube\"") != std::string::npos &&
		NativeA == NativeRepeated && NativeA != NativeB &&
		NativeA == "native/0/64x32/5" && NativeB == "native/1/128x64/6" &&
		NativeAfterFrame == NativeA && NativeC == "native/2/256x128/7" &&
		Text.find("{\"event\":\"frame\",\"backend\":\"test-backend\",\"frame\":0,\"viewportFrame\":17}") != std::string::npos &&
		Text.find("\"material\":\"Mat\\\"\\\\Name\"") != std::string::npos &&
		Text.find("\"shader\":74") != std::string::npos &&
		Text.find("\"pass\":2") != std::string::npos &&
		Text.find("\"vertexShader\":\"0000000000001234\"") != std::string::npos &&
		Text.find("\"sourceBlend\":5,\"destinationBlend\":6,\"blendOperation\":1") != std::string::npos &&
		Text.find("{\"event\":\"materialStage\",\"frame\":0,\"draw\":0,\"pass\":2,\"stage\":1,\"texture\":\"Lightmap\",\"colorOp\":4,\"colorArgs\":[0,1,2],\"alphaOp\":5,\"alphaArgs\":[3,4,6],\"coordinateIndex\":1,\"coordinateCount\":2") != std::string::npos &&
		Text.find("\"alphaRef\":null") != std::string::npos &&
		Text.find("\"verticesHash\":\"af63dc4c8601ec8c\"") != std::string::npos &&
		Text.find("\"sourceFirstIndex\":4,\"sourceIndexCount\":6,\"sourceFirstVertex\":7,\"sourceVertexCount\":8") != std::string::npos &&
		Text.find("{\"event\":\"stream\",\"frame\":0,\"draw\":0,\"stream\":0,\"stride\":24") != std::string::npos &&
		Text.find("{\"event\":\"deviceState\",\"frame\":0,\"draw\":0,\"vertexShader\":\"00000142\",\"textureFactor\":\"00000000\",\"lighting\":0,\"colorVertex\":1,\"diffuseSource\":2") != std::string::npos &&
		Text.find("\"indexMin\":7,\"indexMax\":9,\"indexOutOfRange\":0") != std::string::npos &&
		Text.find("\"indexMin\":2,\"indexMax\":11,\"indexOutOfRange\":3") != std::string::npos &&
		Text.find("{\"event\":\"endFrame\",\"frame\":0,\"draws\":2}") != std::string::npos;
	if (!Passed)
	{
		std::fprintf(stderr, "FAIL: canonical trace output mismatch\n%s\n", Text.c_str());
		return 1;
	}
	std::puts("RenderTraceTests: canonical JSONL, hashes and shutdown passed");
	return 0;
}
