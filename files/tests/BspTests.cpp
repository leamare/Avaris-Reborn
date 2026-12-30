// Models without a level around them: leaves, vertices, marks of projectors, light maps and the form in a package.
#include "Engine.h"
#include "FConfigCacheIni.h"
#include "Messages.h"
#include "SystemFiles.h"
#include "LightView.h"
#include "LightMapLayout.h"

#include <stdio.h>

extern "C" { TCHAR GPackage[] = TEXT("BspTests"); }

static INT Failures = 0;
static void Expect(bool Condition, const char* What)
{
	if (Condition)
		return;
	++Failures;
	fprintf(stderr, "FAIL: %s\n", What);
}

template<class T> static T* Make(UObject* Outer = UObject::GetTransientPackage())
{
	return (T*)UObject::StaticConstructObject(T::StaticClass(), Outer);
}

static bool Near(FLOAT A, FLOAT B, FLOAT Tolerance = 0.01f)	{ return Abs(A - B) < Tolerance; }

static UTexture* MakePicture(INT Size)
{
	UTexture* const Picture = Make<UTexture>();
	Picture->USize = Picture->VSize = Size;
	return Picture;
}

// Floors one above the other. Leaf 0 is below all of them, leaf 1 above the first, leaf 2 above the second and so on.
static ULevel* MakeFloors(INT Count, FLOAT Size, UMaterial* Material)
{
	ULevel* const Level = Make<ULevel>();
	UModel* const Model = Level->Model = new(Level) UModel(NULL, 1);
	Level->Actors.AddItem(Make<ALevelInfo>(Level));
	Level->Actors(0)->XLevel = Level;
	((ALevelInfo*)Level->Actors(0))->AmbientBrightness = 128;
	((ALevelInfo*)Level->Actors(0))->AmbientSaturation = 255;	// no colour

	Model->NumZones = 2;
	Model->Vectors.AddItem(FVector(0, 0, 1));
	Model->Vectors.AddItem(FVector(1, 0, 0));
	Model->Vectors.AddItem(FVector(0, 1, 0));
	for (INT Index = 0; Index < Count; ++Index)
	{
		const FLOAT Z = 100.f * Index;
		const INT First = Model->Points.Num();
		for (const FVector& Point : {FVector(0, 0, Z), FVector(Size, 0, Z), FVector(Size, Size, Z), FVector(0, Size, Z)})
		{
			FVert Vert = {Model->Points.AddItem(Point), INDEX_NONE};
			Model->Verts.AddItem(Vert);
		}

		FBspSurf& Surf = Model->Surfs(Model->Surfs.AddZeroed());
		Surf.Material = Material;
		Surf.pBase = First;
		Surf.vTextureU = 1;
		Surf.vTextureV = 2;
		Surf.Plane = FPlane(0, 0, 1, Z);
		Surf.LightMapScale = 32;

		FBspNode& Node = Model->Nodes(Model->Nodes.AddZeroed());
		Node.Plane = Surf.Plane;
		Node.iSurf = Index;
		Node.iVertPool = First;
		Node.NumVertices = 4;
		Node.iBack = Node.iPlane = Node.iRenderBound = Node.iCollisionBound = INDEX_NONE;
		Node.iFront = Index + 1 < Count ? Index + 1 : INDEX_NONE;
		Node.iLeaf[0] = Index ? INDEX_NONE : 0;
		Node.iLeaf[1] = INDEX_NONE;
		if (Index)		// The room between two floors is behind the upper one.
			Node.iLeaf[0] = Index;
		if (Index + 1 == Count)
			Node.iLeaf[1] = Count;
		Node.iZone[0] = Node.iZone[1] = 1;
		Node.iSection = Node.iFirstVertex = Node.iLightMap = INDEX_NONE;
	}
	return Level;
}

static FString LeavesAt(UModel* Model, const FVector& Center, const FVector& Extent)
{
	TArray<INT> Leaves;
	Model->BoxLeaves(Leaves, FBox(Center - Extent, Center + Extent));
	FString Text;
	for (INT Leaf : Leaves)
		Text += FString::Printf(TEXT("%i "), Leaf);
	return Text;
}

static void TestLeaves()
{
	UModel* const Model = MakeFloors(3, 1000, NULL)->Model;
	const FVector Flat(50, 50, 5);
	Expect(LeavesAt(Model, FVector(0, 0, -50), Flat) == TEXT("0 "), "below everything");
	Expect(LeavesAt(Model, FVector(0, 0, 50), Flat) == TEXT("1 "), "between two floors");
	Expect(LeavesAt(Model, FVector(0, 0, 98), Flat) == TEXT("1 2 "), "through a floor");
	Expect(LeavesAt(Model, FVector(0, 0, 100), FVector(300, 300, 300)) == TEXT("0 1 2 3 "), "through all floors");
	Expect(LeavesAt(Model, FVector(0, 0, 85), FVector(10, 10, 10)) == TEXT("1 2 "), "a cube counts as the sphere around it");
	UModel* const Nothing = new(UObject::GetTransientPackage()) UModel(NULL, 1);
	Expect(LeavesAt(Nothing, FVector(0, 0, 0), Flat) == TEXT(""), "a model without leaves");
}

static void TestLeafLights()
{
	UModel* const Model = MakeFloors(1, 1000, NULL)->Model;
	AActor* const A = Make<ALight>();
	AActor* const B = Make<ALight>();
	AActor* const Dead = (AActor*)FLeaf::INVALID_LIGHT;
	for (AActor* Light : {Dead, A, (AActor*)NULL, Dead, (AActor*)NULL, A, Dead, B, (AActor*)NULL})
		Model->Lights.AddItem(Light);
	for (INT List : {0, 3, 5, -1})
		Model->Leaves.AddItem(FLeaf(0, List));

	Expect(Model->HasInvalidLeafLights(), "lights that are gone");
	Model->RemoveInvalidLeafLights();
	const TArray<FLeaf>& Leaves = Model->Leaves;
	Expect(!Model->HasInvalidLeafLights() && Model->Lights.Num() == 6, "only the others are left");
	Expect(Model->Lights(Leaves(0).iPermeating) == A && !Model->Lights(Leaves(0).iPermeating + 1), "the list of the first leaf");
	Expect(!Model->Lights(Leaves(1).iPermeating), "a list that is empty now");
	Expect(Model->Lights(Leaves(2).iPermeating) == A && Model->Lights(Leaves(2).iPermeating + 1) == B, "the list of the third leaf");
	Expect(Leaves(3).iPermeating == INDEX_NONE, "a leaf without a list");
}

static void TestSections()
{
	UTexture* const Picture = MakePicture(64);
	UModel* const Model = MakeFloors(3, 1024, Picture)->Model;
	Model->Surfs(1).PolyFlags = PF_Unlit;
	Model->Surfs(2).PolyFlags = PF_Portal;
	Model->BuildRenderData();
	Expect(Model->Sections.Num() == 2 && Model->Nodes(0).iSection == Model->Nodes(2).iSection, "what looks the same is drawn together");
	Expect(Model->Nodes(2).iFirstVertex == 4 && Model->Sections(0).NumNodes == 2, "one after the other");
	const FBspVertex& Corner = Model->Sections(0).Vertices.Vertices(2);
	Expect(Corner.Position == FVector(1024, 1024, 0) && Corner.U == 8 && Corner.V == 8, "small numbers for the place in the material");

	Model->ClearRenderData(NULL);
	Expect(!Model->Sections.Num() && Model->Nodes(0).iSection == INDEX_NONE, "vertices go");

	// The light of a map of the disc is only known from its vertices.
	Model->BuildRenderData();
	new(Model->LightMapTextures) FLightMapTexture((ULevel*)NULL);
	Model->Sections(0).iLightMapTexture = 0;
	Model->Sections(0).Vertices.Vertices(6).U2 = 0.25f;
	Model->Surfs(2).PolyFlags |= PF_Selected;
	Model->ClearRenderData(NULL);
	Expect(Model->Sections.Num() == 2 && Model->bSectionsChanged, "the only light is kept");
	Model->BuildRenderData();
	const FBspNode& Moved = Model->Nodes(2);
	Expect(Model->Sections.Num() == 3 && Moved.iSection == 2 && Moved.iFirstVertex == 0, "a selected wall");
	Expect(Model->Sections(2).iLightMapTexture == 0 && Model->Sections(2).Vertices.Vertices(2).U2 == 0.25f, "its light comes with it");
}

static void TestProjection()
{
	UModel* const Model = MakeFloors(1, 1000, MakePicture(100))->Model;
	AProjector* const Projector = Make<AProjector>();
	Projector->Level = Make<ALevelInfo>();
	Projector->Location = FVector(500, 500, 200);
	Projector->Rotation = FRotator(-16384, 0, 0);
	Projector->ProjTexture = MakePicture(64);
	Projector->DrawScale = 1;
	Projector->FOV = 0;
	Projector->MaxTraceDistance = 400;
	Projector->CalcMatrix();
	FProjectorRenderInfo* const Picture = NEW FProjectorRenderInfo(Projector);
	Picture->AddReference();

	const TArray<FStaticProjectorInfo*>& Marks = Model->Nodes(0).Projectors;
	Model->AttachProjector(0, Picture, NULL);
	Expect(Marks.Num() == 1 && Marks(0)->Vertices.Num() == 4 && Marks(0)->Indices.Num() == 6, "a whole wall");
	Model->AttachProjector(0, Picture, Projector->FrustumPlanes);
	Expect(Marks.Num() == 2 && Marks(1)->Vertices.Num() == 4 && Marks(1)->BaseUVs.Num() == 4, "the part of it in the light");
	bool Right = Marks.Num() == 2;
	for (INT Index = 0; Right && Index < 4; ++Index)
	{
		const FStaticProjectorVertex& Vertex = Marks(1)->Vertices(Index);
		const FStaticProjectorUV& UV = Marks(1)->BaseUVs(Index);
		Right = Near(Abs(Vertex.WorldPosition.X - 500) + Abs(Vertex.WorldPosition.Y - 500), 64) && Near(Vertex.Attenuation, 1)
			&& Near(UV.U * 100, Vertex.WorldPosition.X, 0.1f) && Near(UV.V * 100, Vertex.WorldPosition.Y, 0.1f);
	}
	Expect(Right, "the corners of the light and their place in the material");

	Model->Surfs(0).PolyFlags = PF_Invisible;
	Model->AttachProjector(0, Picture, NULL);
	Expect(Marks.Num() == 2 && Picture->ReferenceCount == 3, "nothing on what cannot be seen");
	Model->EmptyModel(1, 0);
	Expect(Picture->ReferenceCount == 1 && Model->NumZones == 0 && !Model->Surfs.Num(), "an empty model");
}

static void TestPacker()
{
	static BYTE Taken[128][128];
	FRectanglePacker Packer(128, 128);
	INT Placed = 0;
	bool Apart = true;
	for (INT Index = 0, X = 0, Y = 0; Index < 200; ++Index)
	{
		const INT SizeX = 3 + Index * 7 % 23, SizeY = 2 + Index * 11 % 29;
		if (!Packer.Place(SizeX, SizeY, X, Y))
			continue;
		Placed += SizeX * SizeY;
		Apart = Apart && X >= 0 && Y >= 0 && X + SizeX <= 128 && Y + SizeY <= 128;
		for (INT Row = Y; Apart && Row < Y + SizeY; ++Row)
			for (INT Column = X; Column < X + SizeX; ++Column)
				Apart = Apart && !Taken[Row][Column]++;
	}
	INT X, Y;
	Expect(Apart && Placed > 128 * 128 * 2 / 3, "rectangles close together, but not over each other");
	Expect(!Packer.Place(128, 128, X, Y), "no room left");
	Packer.Clear();
	Expect(Packer.Place(128, 128, X, Y) && !X && !Y, "all of it");
}

static void TestLightMaps()
{
	GRebuildTools.Init();
	GRebuildTools.GetCurrent()->LightmapFormat = TEXF_DXT1;
	ULevel* const Level = MakeFloors(4, 1000, MakePicture(64));
	UModel* const Model = Level->Model;
	Model->Surfs(1).PolyFlags = PF_NoShadows;
	Model->Surfs(2).LightMapScale = 1;		// far too fine for its size
	Model->BuildRenderData();
	LayOutLightMaps(Level);
	Expect(Model->LightMaps.Num() == 3 && Model->Nodes(1).iLightMap == INDEX_NONE, "a light map for each wall with shadows");

	bool Right = true;
	for (INT Index : {0, 2, 3})
	{
		const FLightMap& LightMap = Model->LightMaps(Model->Nodes(Index).iLightMap);
		const FVector First = LightMap.WorldToLightMap.TransformFVector(FVector(0, 0, 100.f * Index));
		const FVector Last = LightMap.WorldToLightMap.TransformFVector(FVector(1000, 1000, 100.f * Index));
		for (const auto& Side : {FVector(First.X, Last.X, LightMap.SizeX), FVector(First.Y, Last.Y, LightMap.SizeY)})
			Right = Right && Near(Min(Side.X, Side.Y), 1) && Near(Max(Side.X, Side.Y), Side.Z - 1);
		Right = Right && LightMap.iSurf == Index && LightMap.iZone == 1 && Near(LightMap.LightMapBase.Z, 100.f * Index)
			&& !(LightMap.SizeX & 7) && LightMap.SizeX == (Index == 2 ? 256 : 40);
	}
	Expect(Right, "the wall fills all but the edge");

	FLightBitmap Bitmap(NULL, 3, 0, 12, 4);
	Expect(Bitmap.Stride == 2 && Bitmap.Bits.Num() == 10 && Bitmap.IsDark(), "a bit for each texel");
	Bitmap.Mark(9, 1);
	Expect(Bitmap.Bits(3) == 2 && !Bitmap.IsDark(), "a texel in the light");

	// Without lights there is the light of the zone, half as bright as it is said to be.
	GEngineMem.Init(65536);
	GCache.Init(1024 * 1024);
	Model->CompressLightmaps();
	FLightMapTexture& Texture = Model->LightMapTextures(0);
	Expect(Texture.StaticTexture.Revision == Texture.Revision && Texture.StaticTexture.GetNumMips() == 2, "finished textures");
	Expect(Texture.StaticTexture.Data[0].Num() == 512 * 512 / 2 && Texture.StaticTexture.Data[1].Num() == 256 * 256 / 2, "at two sizes");
	const FLightMap& LightMap = Model->LightMaps(0);
	const BYTE* Block = &Texture.StaticTexture.Data[0]((LightMap.OffsetY / 4 * 128 + LightMap.OffsetX / 4) * 8);
	const _WORD Color = Block[0] | Block[1] << 8;
	Expect((Color & 31) >= 6 && (Color & 31) <= 9 && Color >> 11 == (Color & 31), "the grey of the zone");
}

static void TestFormat()
{
	UModel* const Source = MakeFloors(3, 1000, MakePicture(64))->Model;
	Source->BuildRenderData();
	Source->Leaves.AddItem(FLeaf(1, 7));
	Source->Nodes(1).NodeFlags = NF_NotCsg | NF_IsNew;

	TArray<BYTE> Bytes;
	FBufferWriter Writer(Bytes);
	Writer << Source->Nodes(1) << Source->Surfs(2) << Source->Sections(0).Vertices;
	FBspNode Node;
	FBspSurf Surf;
	FBspVertexStream Stream;
	appMemzero(&Node, sizeof(Node));
	appMemzero(&Surf, sizeof(Surf));
	FBufferReader Reader(Bytes);
	Reader << Node << Surf << Stream;
	Expect(Reader.AtEnd() && Node.iSurf == 1 && Node.iFront == 2 && Node.iBack == INDEX_NONE && Node.iLeaf[0] == 1, "a node");
	Expect(Node.NodeFlags == NF_NotCsg, "without the marks of the editor");
	Expect(Surf.Plane.W == 200 && Surf.vTextureV == 2 && Surf.LightMapScale == 32, "a wall");
	Expect(Stream.Vertices.Num() == 12 && Stream.Vertices(11).Position == FVector(0, 1000, 200), "vertices");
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

	TestLeaves();
	TestLeafLights();
	TestSections();
	TestProjection();
	TestPacker();
	TestLightMaps();
	TestFormat();

	printf("%s\n", Failures ? "FAILED" : "PASS");
	fflush(NULL);
	_exit(Failures != 0);
}
