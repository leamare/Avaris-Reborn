// Terrain without a level: vertices, sectors, layers, holes, collision, decorations and the brushes of the editor.
#include "Engine.h"
#include "FConfigCacheIni.h"
#include "Messages.h"
#include "SystemFiles.h"

#include <stdio.h>
#include <unistd.h>

extern "C" { TCHAR GPackage[] = TEXT("TerrainTests"); }

static INT Failures = 0;
static void Expect(bool Condition, const char* What)
{
	if (Condition)
		return;
	++Failures;
	fprintf(stderr, "FAIL: %s\n", What);
}

static bool Near(FLOAT A, FLOAT B, FLOAT Tolerance = 0.05f)	{ return Abs(A - B) < Tolerance; }

template<class T> static T* Make(UObject* Outer = UObject::GetTransientPackage())
{
	return (T*)UObject::StaticConstructObject(T::StaticClass(), Outer);
}

static ALevelInfo* Info;
static ULevel* Level;

enum { SIZE = 16 };			// vertices on each side
const INT Ground = 32767;	// the height of the actor

static UTexture* MakePicture(ETextureFormat Format, INT Value)
{
	UTexture* Picture = Make<UTexture>();
	Picture->Format = Format;
	Picture->Init(SIZE, SIZE);
	TArray<BYTE>& Data = Picture->Mips(0).DataArray;
	for (INT Texel = 0; Texel < SIZE * SIZE; ++Texel)
	{
		if (Format == TEXF_G16)
			((_WORD*)&Data(0))[Texel] = Value;
		else if (Format == TEXF_RGBA8)
			((FColor*)&Data(0))[Texel] = FColor(255, 255, 255, Value);
		else
			Data(Texel) = Value;
	}
	return Picture;
}

// Flat ground of 16x16 vertices, 100 units apart. One unit of height are 256 steps.
static ATerrainInfo* MakeTerrain(INT SectorSize = 8)
{
	ATerrainInfo* Terrain = Make<ATerrainInfo>();
	Terrain->Level = Info;
	Terrain->XLevel = Level;
	Terrain->Region.Zone = Info;
	Terrain->TerrainMap = MakePicture(TEXF_G16, Ground);
	Terrain->TerrainScale = FVector(100, 100, 1);
	Terrain->TerrainSectorSize = SectorSize;
	Terrain->Layers[0].Texture = MakePicture(TEXF_L8, 0);
	Terrain->Layers[0].AlphaMap = MakePicture(TEXF_RGBA8, 255);
	Terrain->Layers[0].UScale = Terrain->Layers[0].VScale = 1;
	Terrain->PostEditChange();
	return Terrain;
}

static UBOOL Trace(ATerrainInfo* Terrain, FCheckResult& Hit, FLOAT X, FLOAT Y, FLOAT From = 500, FLOAT To = -500, const FVector& Extent = FVector(0, 0, 0))
{
	return !Terrain->LineCheck(Hit, FVector(X, Y, To), FVector(X, Y, From), Extent, 0, 0);
}

static void TestShape()
{
	ATerrainInfo* Terrain = MakeTerrain();
	Expect(Terrain->Sectors.Num() == 4 && Terrain->SectorBlocks.Num() == 1, "sectors and blocks");
	Expect(Terrain->Sectors(0)->QuadsX == 8 && Terrain->Sectors(3)->QuadsX == 7 && Terrain->Sectors(3)->QuadsY == 7, "the last sector has a quad less");
	const FVector& First = Terrain->GetVertexPos(0, 0);
	Expect(Near(First.X, -800) && Near(First.Y, -800) && Near(First.Z, 0), "the actor is in the middle");
	Expect(Near(Terrain->GetVertexNormal(5, 5).Z, 1), "normal of flat ground");
	const FVector Place = Terrain->WorldToHeightmap(Terrain->HeightmapToWorld(FVector(3, 7, 1000)));
	Expect(Near(Place.X, 3) && Near(Place.Y, 7) && Near(Place.Z, 1000, 1), "there and back");

	INT NumTriangles = 0;
	for (INT Index = 0; Index < 4; ++Index)
	{
		Expect(Terrain->Sectors(Index)->RenderPasses.Num() == 1, "one pass for one layer");
		NumTriangles += Terrain->Sectors(Index)->RenderPasses(0).Triangles.Num();
	}
	Expect(NumTriangles == 2 * 15 * 15, "two triangles for each quad");
	Expect(Terrain->Sectors(3)->RenderPasses(0).Triangles.MaxIndex == SIZE * SIZE + 2 * SIZE, "the sectors share a stream");

	// Small sectors must not need more vertices than an index can name.
	Terrain = MakeTerrain(2);
	Expect(Terrain->Sectors.Num() == 64 && Terrain->SectorBlocks(0)->VertexStream.Vertices.Num() <= 65536, "small sectors");
}

static void TestLayers()
{
	// The upper layer covers the left half.
	ATerrainInfo* Terrain = MakeTerrain();
	FTerrainLayer& Upper = Terrain->Layers[1];
	Upper = Terrain->Layers[0];
	Upper.LayerWeightMap = NULL;
	Upper.Texture = MakePicture(TEXF_L8, 0);
	Upper.AlphaMap = MakePicture(TEXF_RGBA8, 0);
	for (INT Y = 0; Y < SIZE; ++Y)
		for (INT X = 0; X < 4; ++X)
			Terrain->SetLayerAlpha(X, Y, 255, Upper.AlphaMap);
	Expect(Terrain->GetLayerAlpha(3, 9, Upper.AlphaMap) == 255 && !Terrain->GetLayerAlpha(4, 9, Upper.AlphaMap), "alpha of the layer");
	Terrain->PostEditChange();
	Expect(Terrain->Sectors(0)->RenderPasses.Num() == 2 && Terrain->Sectors(1)->RenderPasses.Num() == 1, "passes only where the layer is");
	Expect(Terrain->Sectors(0)->RenderPasses(1).Triangles.Num() < Terrain->Sectors(0)->RenderPasses(0).Triangles.Num(), "only the triangles of the layer");
	const FColor Covered = Terrain->GetTextureColor(1, 1, Terrain->Layers[0].LayerWeightMap), Free = Terrain->GetTextureColor(9, 1, Terrain->Layers[0].LayerWeightMap);
	Expect(Covered.R == 0 && Free.R == 255, "weight of the lower layer");
}

static void TestCollision()
{
	ATerrainInfo* Terrain = MakeTerrain();
	FCheckResult Hit(1.f);
	Expect(Trace(Terrain, Hit, 33, -61) && Near(Hit.Location.Z, 0.5f) && Near(Hit.Normal.Z, 1) && Hit.Actor == Terrain, "line from above");
	Expect(!Trace(Terrain, Hit, 33, -61, -500, 500), "nothing from below");
	Expect(!Trace(Terrain, Hit, 5000, 0), "nothing beside");
	Expect(Trace(Terrain, Hit, 33, -61, 500, -500, FVector(20, 20, 40)) && Near(Hit.Location.Z, 40.5f), "box from above");

	FCheckResult Inside(1.f);
	Expect(!Terrain->PointCheck(Inside, FVector(10, 10, 5), FVector(20, 20, 40)) && Near(Inside.Location.Z, 40.5f), "point in the ground");
	Expect(Terrain->PointCheck(Inside, FVector(10, 10, 50), FVector(20, 20, 40)), "point above the ground");

	// A line along the ground against a wall.
	for (INT Y = 0; Y < SIZE; ++Y)
		Terrain->SetHeightmap(12, Y, Ground + 100 * 256);
	Terrain->Update(0);
	FCheckResult Wall(1.f);
	Expect(!Terrain->LineCheck(Wall, FVector(700, 20, 50), FVector(-700, 20, 50), FVector(0, 0, 0), 0, 0) && Wall.Normal.X < -0.5f && Wall.Location.X > 300 && Wall.Location.X < 400, "line against a slope");

	// Holes and the direction of the cut.
	Terrain = MakeTerrain();
	Terrain->SetQuadVisibilityBitmap(8, 8, 0);
	Terrain->Update(0);
	Expect(!Trace(Terrain, Hit, 50, 50) && Trace(Terrain, Hit, 150, 50), "a hole");
	Expect(!Terrain->LineCheck(Hit, FVector(50, 50, -500), FVector(50, 50, 500), FVector(0, 0, 0), 0, 1), "a hole for the editor");
	Expect(Terrain->Sectors(3)->RenderPasses(0).Triangles.Num() == 2 * (7 * 7 - 1), "a hole is not drawn");
	Terrain->SetHeightmap(8, 8, Ground + 100 * 256);
	Terrain->SetQuadVisibilityBitmap(8, 8, 1);
	Terrain->Update(0);
	Trace(Terrain, Hit, 50, 50);
	const FLOAT Straight = Hit.Location.Z;
	Terrain->SetEdgeTurnBitmap(8, 8, 1);
	Terrain->Update(0);
	Trace(Terrain, Hit, 50, 50);
	Expect(Near(Straight, 50.5f, 1.f) && Near(Hit.Location.Z, 0.5f, 1.f), "the turned edge goes past the top");

	Terrain = MakeTerrain();
	Terrain->Inverted = 1;
	Terrain->PostEditChange();
	Expect(Trace(Terrain, Hit, 33, -61, -500, 500) && Near(Hit.Normal.Z, -1) && !Trace(Terrain, Hit, 33, -61), "a ceiling");
}

static void TestDecorations()
{
	ATerrainInfo* Terrain = MakeTerrain();
	FDecorationLayer& Layer = Terrain->DecoLayers(Terrain->DecoLayers.AddZeroed());
	Layer.ShowOnTerrain = 1;
	Layer.StaticMesh = Make<UStaticMesh>();
	Layer.DensityMap = MakePicture(TEXF_L8, 128);
	Layer.DensityMultiplier = FRange(1, 1);
	Layer.ScaleMultiplier = FRangeVector(FRange(1, 2), FRange(1, 2), FRange(1, 2));
	Layer.MaxPerQuad = 4;
	Layer.Seed = 5;
	Layer.RandomYaw = 1;
	Terrain->SetQuadVisibilityBitmap(0, 0, 0);
	Terrain->PostEditChange();

	const TArray<FDecoInfo> Before = Terrain->DecoLayerData(0).Sectors(0).DecoInfo;
	Expect(Before.Num() > 80 && Before.Num() < 175, "half of the decorations");
	bool bOnGround = true, bInHole = false;
	for (INT Index = 0; Index < Before.Num(); ++Index)
	{
		bOnGround = bOnGround && Near(Before(Index).Location.Z, 0) && Before(Index).Scale.X >= 1 && Before(Index).Scale.X <= 2;
		bInHole = bInHole || (Before(Index).Location.X < -700 && Before(Index).Location.Y < -700);
	}
	Expect(bOnGround && !bInHole, "on the ground and not in holes");
	Terrain->UpdateDecorations(0);
	const TArray<FDecoInfo>& After = Terrain->DecoLayerData(0).Sectors(0).DecoInfo;
	Expect(After.Num() == Before.Num() && After(7).Location == Before(7).Location && After(7).Rotation == Before(7).Rotation, "the same each time");
}

static void TestBrushes()
{
	GTerrainTools.Init();
	Expect(GTerrainTools.Brushes.Num() == 12 && GTerrainTools.CurrentBrush->ID == TB_VertexEdit, "the brushes");
	Expect(GTerrainTools.GetExecFromBrushName(TEXT("Edge Turn")) == TEXT("EDGETURN"), "name for commands");
	ATerrainInfo* Terrain = MakeTerrain();
	GTerrainTools.SetCurrentTerrainInfo(Terrain);

	Expect(Terrain->SelectVertex(FVector(110, -90, 0)) && Terrain->SelectedVertices.Num() == 1 && Terrain->SelectedVertices(0).X == 9, "nearest vertex");
	Expect(!Terrain->SelectVertex(FVector(110, -90, 0)) && !Terrain->SelectedVertices.Num(), "the second click takes it out");
	Terrain->SelectVertex(FVector(110, -90, 0));
	Terrain->SoftSelect(100, 300);
	Expect(Terrain->SelectedVertices.Num() > 9, "soft selection");
	Terrain->MoveVertices(32);
	Expect(Terrain->GetHeightmap(9, 7) == Ground - 256 && Terrain->GetHeightmap(1, 1) == Ground && Near(Terrain->GetVertexPos(9, 7).Z, -1), "moved vertices");
	Terrain->ResetMove();
	Expect(Terrain->GetHeightmap(9, 7) == Ground, "back again");
	Terrain->SoftDeselect();
	Expect(Terrain->SelectedVertices.Num() <= 9, "without the soft ones");

	// On the axis itself the mirrored vertex is the same one.
	Terrain->SelectedVertices.Empty();
	GTerrainTools.SetMirrorAxis(MIRRORAXIS_XY);
	Terrain->SelectVertex(Terrain->GetVertexPos(3, 5));
	Expect(Terrain->SelectedVertices.Num() == 4, "mirrored vertices");
	Terrain->SelectedVertices.Empty();
	Terrain->SelectVertex(Terrain->GetVertexPos(8, 5));
	Expect(Terrain->SelectedVertices.Num() == 2, "vertex on the axis");
	Terrain->SelectedVertices.Empty();
	Terrain->SelectVertex(Terrain->GetVertexPos(0, 0));
	Expect(Terrain->SelectedVertices.Num() == 1, "mirrored vertices beyond the edge");
	GTerrainTools.SetMirrorAxis(MIRRORAXIS_NONE);

	// Smoothing a corner uses only what is there.
	Terrain->SelectedVertices.Empty();
	Terrain->SelectVertex(Terrain->GetVertexPos(0, 0));
	Terrain->SetHeightmap(0, 0, Ground + 900);
	GTerrainTools.SetCurrentBrush(TB_Smooth);
	Terrain->SelectVertex(Terrain->GetVertexPos(0, 0));
	GTerrainTools.CurrentBrush->Execute(1);
	Expect(Terrain->GetHeightmap(0, 0) == Ground + 400, "smoothed corner");

	GTerrainTools.SetCurrentBrush(TB_Noise);
	GTerrainTools.SetAdjust(0);
	Terrain->SelectVertex(Terrain->GetVertexPos(4, 4));
	GTerrainTools.CurrentBrush->Execute(1);
	Expect(Terrain->GetHeightmap(4, 4) == Ground, "noise of no strength");

	GTerrainTools.SetCurrentBrush(TB_Flatten);
	GTerrainTools.bFirstClick = 1;
	Terrain->SelectVertex(Terrain->GetVertexPos(0, 0));
	Terrain->SelectVertex(Terrain->GetVertexPos(15, 15));
	GTerrainTools.CurrentBrush->Execute(1);
	Expect(Terrain->GetHeightmap(15, 15) == Ground + 400, "flattened to the first vertex");

	GTerrainTools.SetCurrentBrush(TB_Visibility);
	Terrain->SelectVertex(Terrain->GetVertexPos(2, 2));
	GTerrainTools.CurrentBrush->Execute(0);
	Expect(!Terrain->GetQuadVisibilityBitmap(2, 2), "hole by brush");

	GTerrainTools.SetCurrentBrush(TB_Paint);
	GTerrainTools.CurrentLayer = 1;
	GTerrainTools.CurrentAlphaMap = Terrain->Layers[0].AlphaMap;
	GTerrainTools.SetAdjust(55);
	Terrain->SelectVertex(Terrain->GetVertexPos(6, 6));
	GTerrainTools.CurrentBrush->Execute(0);
	Expect(Terrain->GetLayerAlpha(6, 6, Terrain->Layers[0].AlphaMap) == 200, "painted layer");
	GTerrainTools.CurrentBrush->Execute(1);
	GTerrainTools.CurrentBrush->Execute(1);
	Expect(Terrain->GetLayerAlpha(6, 6, Terrain->Layers[0].AlphaMap) == 255, "no more than full");

	Terrain->SelectVerticesInBox(FBox(FVector(-5000, -5000, 0), FVector(5000, 5000, 0)));
	Expect(Terrain->SelectedVertices.Num() == SIZE * SIZE, "a box larger than the terrain");
	GTerrainTools.SetCurrentTerrainInfo(NULL);
	GTerrainTools.CurrentBrush->Execute(1);
}

int main()
{
	static FSystemFileManager Files;
	static FConsoleErrors Errors;
	static FConsoleMessages Messages;
	GIsStarted = 1;
	appInit(TEXT("Avaris"), TEXT("Test -NOHOMEDIR"), GNull, &Errors, &Messages, &Files, FConfigCacheIni::Factory, 0);
	GIsScriptable = 0;
	GEngineStats.Init();

	Info = Make<ALevelInfo>();
	Info->Level = Info;
	Level = Make<ULevel>();
	Level->Engine = Make<UGameEngine>();
	Level->Model = new(Level) UModel(NULL, 1);
	Level->Actors.AddItem(Info);
	Info->XLevel = Level;
	TestShape();
	TestLayers();
	TestCollision();
	TestDecorations();
	TestBrushes();

	printf("%s\n", Failures ? "FAILED" : "PASS");
	fflush(NULL);
	_exit(Failures != 0);
}
