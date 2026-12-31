// What the engine hands to a renderer: resources and their copies, lines, volumes, and the options for rebuilding.
#include "Engine.h"
#include "FConfigCacheIni.h"
#include "Messages.h"
#include "SystemFiles.h"
#include "NullRenderDevice.h"
#include "NoRenderer.h"

#include <set>
#include <stdio.h>
#include <vector>

extern "C" { TCHAR GPackage[] = TEXT("RenderResourceTests"); }

static INT Failures = 0;
static void Expect(bool Condition, const char* What)
{
	if (Condition)
		return;
	++Failures;
	fprintf(stderr, "FAIL: %s\n", What);
}

static bool Near(FLOAT A, FLOAT B, FLOAT Tolerance = 0.01f)	{ return Abs(A - B) < Tolerance; }

// Notes what has to be thrown away.
class UTestRenderDevice : public UNullRenderDevice
{
public:
	std::set<_WORD> Kept;
	std::vector<std::pair<_WORD, ECacheHint>> Flushed;

	UBOOL ResourceCached(_WORD CacheId, ECacheHint)				{ return Kept.count(CacheId) != 0; }
	void FlushResource(_WORD CacheId, ECacheHint Kind)			{ Flushed.push_back({CacheId, Kind}); Kept.erase(CacheId); }
};

static void TestCache(UTestRenderDevice* Device)
{
	Device->Kept = {7, 8, 9};
	{
		FRawIndexBuffer Indices;
		Indices.SetCacheId(7, Device);
		FRawIndexBuffer Copy(Indices);
		Expect(Copy.GetCacheId() == INVALID_CACHEID && !Copy.CacheDevice, "a copy is not on the video card");
		FRawColorStream Colors;
		Colors.SetCacheId(8, Device);
		Colors = FRawColorStream();
		Expect(Colors.GetCacheId() == INVALID_CACHEID, "a new content");
		Expect(Device->Flushed.size() == 1 && Device->Flushed[0].first == 8 && Device->Flushed[0].second == CH_VertexBuffer, "replaces the old one");
	}
	Expect(Device->Flushed.size() == 2 && Device->Flushed[1].first == 7 && Device->Flushed[1].second == CH_IndexBuffer, "the end of a buffer");
	{
		FAuxRenderTarget Target(16, 8, TEXF_RGBA8);
		Target.SetCacheId(9, Device);
		Expect(Target.GetRenderTargetInterface() == &Target && !Target.GetTextureInterface() && Target.GetUClamp() == TC_Clamp, "a picture to draw to");
	}
	Expect(Device->Flushed.size() == 3 && Device->Flushed[2].second == CH_Texture, "the end of a picture");
	{
		FSolidColorTexture Color(FColor(1, 2, 3));
		Color.SetCacheId(20, Device);
	}
	Expect(Device->Flushed.size() == 3, "the renderer has forgotten it already");
}

static void TestFormats()
{
	Expect(GetBytesPerPixel(TEXF_DXT1, 16) == 8 && GetBytesPerPixel(TEXF_DXT3, 16) == 16 && GetBytesPerPixel(TEXF_P8, 7) == 7, "small formats");
	Expect(GetBytesPerPixel(TEXF_RGB8, 5) == 15 && GetBytesPerPixel(TEXF_RGBA8, 3) == 12 && GetBytesPerPixel(TEXF_G16, 3) == 6, "large formats");
	Expect(GetBytesPerPixel(TEXF_NODATA, 100) == 0, "no pixels");
	Expect(GetBytesPerPixel(TEXF_RGBA8, 16384 * 16384) == 1073741824, "a large picture");
}

struct FColorStream : FRawColorStream
{
	explicit FColorStream(INT Count, INT InRevision)			{ Colors.AddZeroed(Count); Revision = InRevision; }
};

static void TestPools(UTestRenderDevice* Device)
{
	FColorStream Small(10, 1), Large(100, 5), Medium(50, 2);
	FVertexStream* const LargePool = GetVertexPool(&Large);
	const INT First = LargePool->GetRevision();
	Expect(GetVertexPool(&Large) == LargePool && LargePool->GetRevision() == First, "the same place in a frame");
	Large.Revision++;
	Expect(LargePool->GetRevision() > First, "changed content");
	FVertexStream* const SmallPool = GetVertexPool(&Small);
	Expect(SmallPool != LargePool && SmallPool->GetSize() == 40 && LargePool->GetSize() == 400, "a place for each");

	UpdateVertexPools();
	const INT Before = First + 1;
	Expect(GetVertexPool(&Medium) == LargePool && LargePool->GetRevision() > Before, "used again");
	Expect(GetVertexPool(&Small) == SmallPool, "the smallest that is large enough");

	Device->Flushed.clear();
	Device->Kept = {3};
	SmallPool->SetCacheId(3, Device);
	for (INT Frame = 0; Frame < 499; Frame++)
		UpdateVertexPools();
	Expect(Device->Flushed.empty(), "kept for a while");
	UpdateVertexPools();
	Expect(Device->Flushed.size() == 1 && Device->Flushed[0].first == 3, "and given up");
}

static void TestVolume()
{
	FConvexVolume Cube;
	for (const FVector& Side : {FVector(1, 0, 0), FVector(-1, 0, 0), FVector(0, 1, 0), FVector(0, -1, 0), FVector(0, 0, 1), FVector(0, 0, -1)})
		Cube.BoundingPlanes[Cube.NumPlanes++] = FPlane(Side, 100.f);

	Expect(Cube.SphereCheck(FSphere(FVector(0, 0, 0), 50)) == CF_Inside, "a sphere inside");
	Expect(Cube.SphereCheck(FSphere(FVector(90, 0, 0), 50)) == (CF_Inside | CF_Outside), "a sphere across a side");
	Expect(Cube.SphereCheck(FSphere(FVector(0, -200, 0), 50)) == CF_Outside, "a sphere outside");
	Expect(Cube.BoxCheck(FVector(0, 0, 0), FVector(99, 99, 99)) == CF_Inside, "a box inside");
	Expect(Cube.BoxCheck(FVector(0, 0, 150), FVector(10, 10, 60)) == (CF_Inside | CF_Outside), "a box across a side");
	Expect(Cube.BoxCheck(FVector(0, 0, 150), FVector(500, 500, 40)) == CF_Outside, "a box outside");
	Expect(FConvexVolume().SphereCheck(FSphere(FVector(9, 9, 9), 1)) == CF_Inside, "a volume without sides");

	FPoly Floor;
	Floor.Init();
	Floor.NumVertices = 4;
	Floor.Normal = FVector(0, 0, 1);
	Floor.Vertex[0] = FVector(0, 0, 10);
	Floor.Vertex[1] = FVector(500, 0, 10);
	Floor.Vertex[2] = FVector(500, 500, 10);
	Floor.Vertex[3] = FVector(0, 500, 10);
	const FPoly Rest = Cube.ClipPolygon(Floor);
	FBox Bounds(0);
	for (INT i = 0; i < Rest.NumVertices; i++)
		Bounds += Rest.Vertex[i];
	Expect(Rest.NumVertices == 4 && Bounds.Min == FVector(0, 0, 10) && Bounds.Max == FVector(100, 100, 10), "what is left of a wall");
	for (INT i = 0; i < 4; i++)
		Floor.Vertex[i].Z = 300;
	Expect(!Cube.ClipPolygon(Floor).NumVertices, "nothing is left");
}

// Keeps the lines that are drawn.
class FLineRenderer : public FNoRenderer
{
public:
	std::vector<FLineVertex> Vertices;
	INT Draws = 0;

	INT SetDynamicStream(QWORD, FVertexStream* Stream)
	{
		Vertices.resize(Stream->GetSize() / sizeof(FLineVertex));
		Stream->GetStreamData(Vertices.data());
		return 0;
	}
	void DrawPrimitive(EPrimitiveType Type, INT, INT Count, INT, INT)
	{
		Expect(Type == PT_LineList && Count * 2 == (INT)Vertices.size(), "all of the lines");
		Draws++;
	}
	FBox Bounds() const
	{
		FBox Box(0);
		for (const FLineVertex& Vertex : Vertices)
			Box += Vertex.Position;
		return Box;
	}
	// No line twice.
	bool Different() const
	{
		for (size_t A = 0; A < Vertices.size(); A += 2)
			for (size_t B = A + 2; B < Vertices.size(); B += 2)
				if ((Near(Vertices[A].Position, Vertices[B].Position) && Near(Vertices[A + 1].Position, Vertices[B + 1].Position))
					|| (Near(Vertices[A].Position, Vertices[B + 1].Position) && Near(Vertices[A + 1].Position, Vertices[B].Position)))
					return false;
		return true;
	}

private:
	static bool Near(const FVector& A, const FVector& B)		{ return (A - B).SizeSquared() < 0.01f; }
};

static void TestLines()
{
	const FVector X(1, 0, 0), Y(0, 1, 0), Z(0, 0, 1);
	const FColor Red(255, 0, 0);
	FLineRenderer RI;

	FLineBatcher(&RI).Flush();
	Expect(!RI.Draws, "no lines");

	FLineBatcher(&RI).DrawBox(FBox(FVector(1, 2, 3), FVector(4, 6, 9)), Red);
	Expect(RI.Vertices.size() == 24 && RI.Different() && RI.Bounds().Min == FVector(1, 2, 3) && RI.Bounds().Max == FVector(4, 6, 9), "a box");
	FLOAT Length = 0;
	for (size_t i = 0; i < RI.Vertices.size(); i += 2)
		Length += (RI.Vertices[i].Position - RI.Vertices[i + 1].Position).Size();
	Expect(Near(Length, 4 * (3 + 4 + 6)) && RI.Vertices[0].Diffuse == Red, "along its edges");

	FLineBatcher(&RI).DrawSphere(FVector(10, 0, 0), 5, Red, 8);
	bool Round = true;
	for (const FLineVertex& Vertex : RI.Vertices)
		Round = Round && Near((Vertex.Position - FVector(10, 0, 0)).Size(), 5);
	Expect(Round && RI.Different() && RI.Vertices.size() == 2 * 8 * (7 + 4), "a sphere");

	FLineBatcher(&RI).DrawCylinder(FVector(0, 0, 50), X, Y, Z, Red, 20, 30, 12);
	Expect(RI.Vertices.size() == 2 * 12 * 3 && RI.Different() && Near(RI.Bounds().Min.Z, 20) && Near(RI.Bounds().Max.Z, 80) && Near(RI.Bounds().Max.X, 20), "a cylinder");

	FLineBatcher(&RI).DrawDirectionalArrow(FVector(0, 0, 0), FRotator(0, 16384, 0), Red, 2);
	Expect(RI.Vertices.size() == 10 && Near(RI.Bounds().Max.Y, 96) && Near(RI.Bounds().Max.X, 32), "an arrow");

	FConvexVolume Cube;
	for (const FVector& Side : {X, -X, Y, -Y, Z, -Z})
		Cube.BoundingPlanes[Cube.NumPlanes++] = FPlane(Side, 100.f);
	FLineBatcher(&RI).DrawConvexVolume(Cube, Red);
	const FBox Bounds = RI.Bounds();
	Expect(RI.Vertices.size() == 48 && Near(Bounds.Min.X, -100, 0.1f) && Near(Bounds.Max.Z, 100, 0.1f), "a volume");
}

static void TestStayingLines()
{
	FTempLineBatcher Lines;
	FLineRenderer RI;
	Expect(!Lines.NeedsToRender(), "nothing yet");
	Lines.AddLine(FVector(0, 0, 0), FVector(1, 0, 0), FColor(1, 1, 1));
	Lines.AddSphere(FVector(0, 0, 0), 10, FColor(2, 2, 2), 4, 2);
	Lines.AddLine(FVector(0, 0, 0), FVector(2, 0, 0), FColor(3, 3, 3), 0);
	Lines.AddBox(FBox(FVector(0, 0, 0), FVector(1, 1, 1)), FColor(4, 4, 4), -1);
	const size_t Sphere = 2 * 4 * (3 + 2);
	Lines.Render(&RI);
	Expect(RI.Vertices.size() == 2 + Sphere + 24, "the first frame");
	Lines.Render(&RI);
	Expect(RI.Vertices.size() == Sphere + 24, "the second frame");
	for (INT i = 0; i < 5; i++)
		Lines.Render(&RI);
	Expect(RI.Vertices.size() == 24 && Lines.NeedsToRender(), "for ever");
}

static void TestRebuildOptions()
{
	const TCHAR* const File = TEXT("UnrealEd.ini");
	const TCHAR* const Section = TEXT("Rebuild Configs");
	GConfig->EmptySection(Section, File);

	FRebuildTools Tools;
	Expect(Tools.GetCurrent()->Balance == 15, "usable before the start");
	Tools.Init();
	Expect(Tools.Options.Num() == 1 && Tools.Options(0).Name == TEXT("Default") && Tools.GetCurrent()->Options == REBUILD_Default, "what is there without settings");
	Tools.GetCurrent()->Balance = 40;
	Tools.GetCurrent()->BspOpt = BSP_Good;
	Tools.GetCurrent()->LightmapFormat = TEXF_DXT1;
	Tools.Save(TEXT("Quick"));
	Tools.GetCurrent()->Balance = 41;
	Tools.Save(TEXT("Other"));
	Tools.Delete(TEXT("Other"));
	Tools.Delete(TEXT("Missing"));
	Tools.Shutdown();

	FRebuildTools Again;
	Again.Init();
	Expect(Again.Options.Num() == 2 && Again.GetCurrent()->Balance == 15 && !Again.GetFromName(TEXT("Other")), "written and read");
	Again.SetCurrent(TEXT("quick"));
	Expect(Again.GetCurrent()->Balance == 40 && Again.GetCurrent()->BspOpt == BSP_Good && Again.GetCurrent()->LightmapFormat == TEXF_DXT1
		&& Again.GetCurrent()->PortalBias == 70 && Again.GetIdxFromName(TEXT("Quick")) == 1, "with their values");
	GConfig->EmptySection(Section, File);
}

int main()
{
	static FSystemFileManager Files;
	static FConsoleErrors Errors;
	static FConsoleMessages Messages;
	GIsStarted = 1;
	appInit(TEXT("Avaris"), TEXT("Test -NOHOMEDIR"), GNull, &Errors, &Messages, &Files, FConfigCacheIni::Factory, 0);
	GIsScriptable = 0;
	GGlobalTempObjects = (UGlobalTempObjects*)UObject::StaticConstructObject(UGlobalTempObjects::StaticClass());
	static UTestRenderDevice Device;

	TestCache(&Device);
	TestFormats();
	TestPools(&Device);
	TestVolume();
	TestLines();
	TestStayingLines();
	TestRebuildOptions();

	printf("%s\n", Failures ? "FAILED" : "PASS");
	fflush(NULL);
	_exit(Failures != 0);
}
