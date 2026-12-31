// What is seen of a level from one place, what hides something else, and the order in which it is drawn.
#include "Engine.h"
#include "SDLDrv.h"
#include "FConfigCacheIni.h"
#include "Messages.h"
#include "SystemFiles.h"
#include "NoRenderer.h"
#include "NullRenderDevice.h"
#include "VisibleZones.h"

#include <stdio.h>
#include <unistd.h>

extern "C" { TCHAR GPackage[] = TEXT("VisibilityTests"); }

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

static ULevel* Level;
static ALevelInfo* Info;
static AZoneInfo* Rooms[3];
static USDLViewport* View;

// Writes down what is drawn, and answers how much of it is seen.
class FRecorder : public FNoRenderer
{
public:
	TArray<UMaterial*>	Materials;
	TArray<FVector>		Places;
	TArray<DWORD>		Queries;
	INT					Counting = 0, Drawn = 0, Boxes = 0;
	DWORD				Pixels = 1;
	UBOOL				Ready = 1;

	INT SetMaterial(UMaterial* New, FString*, UMaterial**, INT*)			{ Material = New; return 1; }
	void SetTransform(ETransformType Type, const FMatrix& Matrix)			{ if (Type == TT_LocalToWorld) Place = Matrix.TransformFVector(FVector(0, 0, 0)); }
	void DrawPrimitive(EPrimitiveType, INT, INT NumPrimitives, INT, INT)
	{
		Materials.AddItem(Material);
		Places.AddItem(Place);
		++Drawn;
		Boxes += Counting && NumPrimitives == 12;
	}
	UBOOL BeginOcclusionQuery()												{ Counting = 1; return 1; }
	UBOOL EndOcclusionQuery(DWORD Query)									{ Counting = 0; Queries.AddItem(Query); return 1; }
	UBOOL GetOcclusionQueryResults(DWORD, DWORD& Result)					{ Result = Pixels; return Ready; }

	INT Find(const AActor* Actor) const
	{
		for (INT Index = 0; Index < Materials.Num(); ++Index)
			if (Materials(Index) == Actor->Skins(0))
				return Index;
		return INDEX_NONE;
	}
	bool Shows(const AActor* Actor) const									{ return Find(Actor) != INDEX_NONE; }

private:
	UMaterial*	Material = NULL;
	FVector		Place;
};

class FScreen : public FRenderTarget
{
public:
	INT GetRevision()				{ return 1; }
	INT GetWidth()					{ return 128; }
	INT GetHeight()					{ return 128; }
	INT GetFirstMip()				{ return 0; }
	INT GetNumMips()				{ return 1; }
	ETextureFormat GetFormat()		{ return TEXF_RGBA8; }
};

static FScreen Screen;

/*-----------------------------------------------------------------------------
	Two rooms: X below 0 is the first one, the other lies behind a window of 200 x 200 in the plane X = 0.
-----------------------------------------------------------------------------*/

static void AddSquare(UModel* Model, const FPlane& Plane, const FVector* Corners, ABrush* Brush, DWORD Flags)
{
	const INT First = Model->Points.Num();
	for (INT Index = 0; Index < 4; ++Index)
	{
		FVert Vert = {Model->Points.AddItem(Corners[Index]), INDEX_NONE};
		Model->Verts.AddItem(Vert);
	}
	FBspSurf& Surf = Model->Surfs(Model->Surfs.AddZeroed());
	Surf.Material = Make<UTexture>();
	Surf.pBase = First;
	Surf.vTextureV = 1;
	Surf.Plane = Plane;
	Surf.PolyFlags = Flags;
	Surf.Actor = Brush;
	FBspNode& Node = Model->Nodes(Model->Nodes.AddZeroed());
	Node.Plane = Plane;
	Node.iVertPool = Node.iFirstVertex = First;
	Node.NumVertices = 4;
	Node.iSurf = Model->Surfs.Num() - 1;
	Node.iFront = Node.iBack = Node.iPlane = Node.iRenderBound = Node.iCollisionBound = Node.iLightMap = Node.iSection = INDEX_NONE;
	Node.iLeaf[0] = 0;
	Node.iLeaf[1] = 1;
	Node.iZone[0] = 1;
	Node.iZone[1] = 2;
	Node.ZoneMask = 6;
	Node.ExclusiveSphereBound = FSphere(FVector(0, 0, 0), 142);
}

static void MakeWorld()
{
	new(UInteractions::StaticClass(), TEXT("EInputKey"), RF_Public) UEnum(NULL);	// The input asks for the names of the keys.
	USDLClient* const Client = new USDLClient;
	UGameEngine* const Engine = Make<UGameEngine>();
	Engine->Client = Client;
	Engine->Cylinder = Make<UPrimitive>();
	Client->Engine = Engine;

	Level = Make<ULevel>();
	Level->Engine = Engine;
	UModel* const Model = Level->Model = new(Level) UModel(NULL, 1);
	Info = Make<ALevelInfo>();
	Level->Actors.AddItem(Info);
	Rooms[0] = Info;
	Rooms[1] = Make<AZoneInfo>();
	Rooms[2] = Make<AZoneInfo>();
	Model->NumZones = 3;
	for (INT Index = 0; Index < 3; ++Index)
	{
		Rooms[Index]->Level = Info;
		Rooms[Index]->XLevel = Level;
		Rooms[Index]->Region.Zone = Rooms[Index];
		Model->Zones[Index].ZoneActor = Rooms[Index];
		if (Index)
			Level->Actors.AddItem(Rooms[Index]);
	}
	Info->Brightness = 1;
	Info->TimeSeconds = 1;

	APlayerController* const Player = Make<APlayerController>();
	Player->Level = Info;
	Player->XLevel = Level;
	Player->FovAngle = 90;
	Player->ShowFlags = SHOW_PlayerCtrl | SHOW_Actors | SHOW_StaticMeshes | SHOW_BSP;
	Player->RendMap = REN_DynLight;
	Level->Actors.AddItem(Player);
	GIsEditor = 1;			// Without a profile, which needs the scripts.
	View = new(Client) USDLViewport;
	GIsEditor = 0;
	if (Client->Viewports.FindItemIndex(View) == INDEX_NONE)
		Client->Viewports.AddItem(View);
	View->Actor = Player;
	View->RenDev = Make<UNullRenderDevice>();
	View->SizeX = View->SizeY = 128;
	View->ScaleX = View->ScaleY = 1;
	View->NextStencilMask = 1;

	ABrush* const Window = Make<ABrush>();
	Window->Level = Info;
	Window->XLevel = Level;
	Window->DrawScale = 1;
	Window->DrawScale3D = FVector(1, 1, 1);
	Window->Brush = new(Level) UModel(Window, 0);
	Window->Brush->Polys = Make<UPolys>();
	const FVector Corners[] = {FVector(0, -100, -100), FVector(0, 100, -100), FVector(0, 100, 100), FVector(0, -100, 100)};
	FPoly Polygon;
	Polygon.Init();
	Polygon.NumVertices = 4;
	for (INT Index = 0; Index < 4; ++Index)
		Polygon.Vertex[Index] = Corners[Index];
	Polygon.Normal = FVector(1, 0, 0);
	Window->Brush->Polys->Element.AddItem(Polygon);

	Model->RootOutside = 0;
	Model->Vectors.AddItem(FVector(0, 1, 0));
	Model->Vectors.AddItem(FVector(0, 0, 1));
	AddSquare(Model, FPlane(1, 0, 0, 0), Corners, Window, PF_Portal | PF_Invisible | PF_TwoSided);
	for (INT Index = 0; Index < 2; ++Index)
	{
		FLeaf& Leaf = Model->Leaves(Model->Leaves.AddZeroed());
		Leaf.iZone = Index + 1;
		Leaf.iPermeating = INDEX_NONE;
		new(Level->LeafRenderInfo) FLeafRenderInfo;
	}
	Level->iFirstDynamicActor = Level->Actors.Num();
}

// A cube of 20 units with its own material. All its triangles are one section.
static AStaticMeshActor* MakeThing(const FVector& Location, INT iLeaf, UMaterial* Skin)
{
	static UStaticMesh* Mesh = NULL;
	if (!Mesh)
	{
		Mesh = Make<UStaticMesh>();
		for (INT Side = 0; Side < 6; ++Side)
			for (INT Half = 0; Half < 2; ++Half)
			{
				FStaticMeshTriangle Triangle = {};
				for (INT Corner = 0; Corner < 3; ++Corner)
				{
					const INT Number = Half ? 3 - Corner : Corner;
					const FLOAT Flat[] = {Side & 1 ? 10.f : -10.f, Number & 1 ? 10.f : -10.f, Number & 2 ? 10.f : -10.f};
					Triangle.Vertices[Corner] = FVector(Flat[(Side / 2) % 3], Flat[(Side / 2 + 1) % 3], Flat[(Side / 2 + 2) % 3]);
				}
				Triangle.SmoothingMask = 1;
				Triangle.NumUVs = 1;
				Mesh->RawTriangles.AddItem(Triangle);
			}
		new(Mesh->Materials) FStaticMeshMaterial(Make<UTexture>());
		Mesh->Build();
	}
	AStaticMeshActor* const Actor = Make<AStaticMeshActor>();
	Actor->Level = Info;
	Actor->XLevel = Level;
	Actor->Region.Zone = Rooms[iLeaf + 1];
	Actor->Region.ZoneNumber = iLeaf + 1;
	Actor->Location = Location;
	Actor->DrawType = DT_StaticMesh;
	Actor->DrawScale = 1;
	Actor->DrawScale3D = FVector(1, 1, 1);
	Actor->StaticMesh = Mesh;
	Actor->bStatic = Actor->bHidden = 0;
	Actor->bUnlit = 1;
	Actor->Skins.AddItem(Skin ? Skin : Make<UTexture>());
	Actor->Leaves.AddItem(iLeaf);
	Level->Actors.AddItem(Actor);
	return Actor;
}

static UMaterial* MakeGlass()
{
	UFinalBlend* const Glass = Make<UFinalBlend>();
	Glass->FrameBufferBlending = FB_AlphaBlend;
	Glass->Material = Make<UTexture>();
	return Glass;
}

static void Draw(FRecorder& Recorder, const FVector& Eye, const FRotator& Direction = FRotator(0, 0, 0))
{
	View->RI = &Recorder;
	Info->TimeSeconds += 0.1f;
	View->NextStencilMask = 1;
	FCameraSceneNode Node(View, &Screen, View->Actor, Eye, Direction, 90);
	Node.FLevelSceneNode::Render(&Recorder);
	View->RI = NULL;
}

/*-----------------------------------------------------------------------------
	Tests.
-----------------------------------------------------------------------------*/

static FBox Around(const FVector& Center, FLOAT Extent)
{
	return FBox(Center - FVector(Extent, Extent, Extent), Center + FVector(Extent, Extent, Extent));
}

static UConvexVolume* MakeCube(FLOAT Extent)
{
	UConvexVolume* const Cube = Make<UConvexVolume>();
	INT Ends[6][4];
	for (INT Side = 0; Side < 6; ++Side)
	{
		FConvexVolumeFace& Face = *new(Cube->Faces) FConvexVolumeFace;
		const INT Axis = Side / 2;
		const FLOAT Sign = Side & 1 ? 1.f : -1.f;
		FVector Normal(0, 0, 0);
		Normal[Axis] = Sign;
		Face.Plane = FPlane(Normal * Extent, Normal);
		for (INT Corner = 0; Corner < 4; ++Corner)
		{
			const FLOAT U = Corner == 1 || Corner == 2 ? 1.f : -1.f, V = Corner >= 2 ? 1.f : -1.f;
			FVector Point;
			Point[Axis] = Sign;
			Point[(Axis + 1) % 3] = U * Sign;
			Point[(Axis + 2) % 3] = V;
			Face.Vertices.AddItem(Point * Extent);
			Ends[Side][Corner] = (Point.X > 0) + 2 * (Point.Y > 0) + 4 * (Point.Z > 0);
		}
	}
	for (INT A = 0; A < 6; ++A)
		for (INT B = A + 1; B < 6; ++B)
			for (INT I = 0; I < 4; ++I)
				for (INT J = 0; J < 4; ++J)
					if (Ends[A][I] == Ends[B][(J + 1) % 4] && Ends[A][(I + 1) % 4] == Ends[B][J])
					{
						FConvexVolumeEdge Edge = {{A, B}, {I, J}};
						Cube->Edges.AddItem(Edge);
					}
	return Cube;
}

static void TestZones()
{
	FMemMark Mark(GSceneMem);
	FPoly Square;
	Square.Init();
	Square.NumVertices = 4;
	Square.Vertex[0] = FVector(100, -50, -50);
	Square.Vertex[1] = FVector(100, 50, -50);
	Square.Vertex[2] = FVector(100, 50, 50);
	Square.Vertex[3] = FVector(100, -50, 50);
	Square.Normal = FVector(1, 0, 0);
	const FVector Eye(0, 0, 0);

	FVisibleZone Zone;
	Expect(!Zone.Visible(Around(FVector(200, 0, 0), 10)), "nothing is seen without an opening");
	const FConvexVolume* const Opening = VolumeBehind(Eye, Square);
	Expect(Opening && Opening->NumPlanes == 5, "a square gives five planes");
	Zone.Openings.Add(Opening);
	Expect(Zone.Visible(Around(FVector(200, 0, 0), 10)) && Zone.Visible(Around(FVector(200, 95, 0), 10)), "behind the opening");
	Expect(!Zone.Visible(Around(FVector(200, 120, 0), 10)) && !Zone.Visible(Around(FVector(50, 0, 0), 10)), "beside it and before it");
	Expect(Zone.Visible(FSphere(FVector(1000, 480, 0), 10)) && !Zone.Visible(FSphere(FVector(1000, 520, 0), 10)), "far away");

	UConvexVolume* const Cube = MakeCube(10);
	Expect(Cube->Edges.Num() == 12, "a cube has twelve edges");
	for (INT Mirrored = 0; Mirrored < 2; ++Mirrored)
	{
		const FMatrix Place = FScaleMatrix(FVector(1, Mirrored ? -1.f : 1.f, 1)) * FTranslationMatrix(FVector(200, 0, 0));
		FConvexVolume* const Behind = VolumeBehind(Eye, *Cube, Place);
		Expect(Behind && Behind->NumPlanes == 5, "one side and its outline");
		FVisibleZone Blocked;
		Blocked.Openings.Add(Opening);
		Blocked.AddBlocker(Behind);
		Blocked.AddBlocker(Behind);
		Expect(Blocked.Blockers.Num() == 1, "a blocker is known once");
		Expect(!Blocked.Visible(Around(FVector(400, 0, 0), 10)), "hidden behind the antiportal");
		Expect(Blocked.Visible(Around(FVector(400, 15, 0), 10)) && Blocked.Visible(Around(FVector(150, 0, 0), 5)), "partly seen, and before it");
		Expect(!VolumeBehind(FVector(200, 0, 0), *Cube, Place), "from inside it hides nothing");
	}
	FConvexVolume* const Corner = VolumeBehind(FVector(0, 200, 200), *Cube, FTranslationMatrix(FVector(200, 0, 0)));
	Expect(Corner && Corner->NumPlanes == 9, "three sides and six edges");
	Expect(!VolumeBehind(FVector(100.5f, 0, 0), Square), "from within the plane nothing is behind it");

	FVisibleZone Unblocked;
	Unblocked.AddBlocker(NULL);
	Expect(Unblocked.Blockers.Num() == 0, "no volume, no blocker");

	TSceneList<INT> List;
	List.Add(2);
	List.Add(4);
	List.Insert(List.GetFirst(), 1);
	List.Insert(&(*List.GetFirst())->Next->Next, 3);
	List.Add(5);
	INT Sum = 0;
	for (INT Value : List)
		Sum = Sum * 10 + Value;
	Expect(Sum == 12345 && List.Num() == 5, "a list in its order");
	Mark.Pop();
}

static void TestRooms()
{
	const FVector Eye(-500, 0, 0);
	AActor* const Before = MakeThing(FVector(-200, 0, 0), 0, NULL);
	AActor* const Above = MakeThing(FVector(-200, 0, 600), 0, NULL);
	AActor* const Behind = MakeThing(FVector(500, 150, 0), 1, NULL);
	AActor* const Beside = MakeThing(FVector(500, 350, 0), 1, NULL);
	AActor* const Small = MakeThing(FVector(300, 0, 0), 1, NULL);
	Small->CullDistance = 700;
	{
		FRecorder Recorder;
		Draw(Recorder, Eye);
		Expect(Recorder.Shows(Before) && !Recorder.Shows(Above), "in the room of the eye the view decides");
		Expect(Recorder.Shows(Behind) && !Recorder.Shows(Beside), "in the other one the window does");
		Expect(!Recorder.Shows(Small), "too small for the distance");
	}
	{
		View->Actor->FovAngle = 60;
		FRecorder Recorder;
		Draw(Recorder, Eye);
		Expect(Recorder.Shows(Small), "seen with a narrow view");
		View->Actor->FovAngle = 90;
	}
	{
		FRecorder Recorder;
		Draw(Recorder, FVector(200, 350, 0));
		Expect(Recorder.Shows(Beside) && !Recorder.Shows(Before), "from the other room, looking away");
		FRecorder Back;
		Draw(Back, FVector(300, 0, 100), FRotator(0, 32768, 0));
		Expect(Back.Shows(Before) && !Back.Shows(Behind), "back through the window");
	}
	{
		Rooms[2]->bLonelyZone = 1;
		FRecorder Recorder;
		Draw(Recorder, Eye);
		Expect(Recorder.Shows(Before) && !Recorder.Shows(Behind), "a lonely zone is not looked into");
		Rooms[2]->bLonelyZone = 0;
		Rooms[1]->ManualExcludes.AddItem(Rooms[2]);
		FRecorder Excluded;
		Draw(Excluded, Eye);
		Expect(!Excluded.Shows(Behind), "nor one that is left out by hand");
		Rooms[1]->ManualExcludes.Empty();
	}
	{
		// A wall of 100 x 100 right before the window hides the middle, also in the room behind.
		AStaticMeshActor* const Wall = MakeThing(FVector(-100, 0, 0), 0, NULL);
		Wall->DrawType = DT_AntiPortal;
		Wall->AntiPortal = MakeCube(50);
		Level->Actors.RemoveItem(Wall);
		Level->ZoneRenderInfo.Empty();
		for (INT Index = 0; Index < 3; ++Index)
			new(Level->ZoneRenderInfo) FZoneRenderInfo;
		Level->ZoneRenderInfo(1).AntiPortals.AddItem(Wall);
		AActor* const Middle = MakeThing(FVector(500, 0, 0), 1, NULL);
		FRecorder Recorder;
		Draw(Recorder, Eye);
		Expect(Recorder.Shows(Before) && Recorder.Shows(Behind) && !Recorder.Shows(Middle), "hidden by an antiportal of another room");
		FRecorder Inside;
		Draw(Inside, FVector(-100, 0, 0));
		Expect(Inside.Shows(Middle), "but not from inside of it");
		Level->ZoneRenderInfo(1).AntiPortals.Empty();
		Level->Actors.RemoveItem(Middle);
	}
	for (AActor* Actor : {Before, Above, Behind, Beside, Small})
		Level->Actors.RemoveItem(Actor);
}

static void TestOrder()
{
	const FVector Eye(-500, 0, 0);
	AActor* const FarGlass = MakeThing(FVector(300, 0, 0), 1, MakeGlass());
	AActor* const NearGlass = MakeThing(FVector(-300, 0, 0), 0, MakeGlass());
	AActor* const MiddleGlass = MakeThing(FVector(-100, 0, 0), 0, MakeGlass());
	UMaterial* const Shared = Make<UTexture>();
	AActor* const First = MakeThing(FVector(200, 0, 0), 1, Shared);
	AActor* const Other = MakeThing(FVector(100, 0, 0), 1, NULL);
	AActor* const Second = MakeThing(FVector(-200, 0, 0), 0, Shared);
	FRecorder Recorder;
	Draw(Recorder, Eye);
	const INT Far = Recorder.Find(FarGlass), Middle = Recorder.Find(MiddleGlass), Near = Recorder.Find(NearGlass), Solid = Recorder.Find(Other);
	Expect(Solid != INDEX_NONE && Far > Solid && Middle > Far && Near > Middle, "first what is solid, then glass from far to near");
	INT NumShared = 0, LastShared = INDEX_NONE;
	bool Together = true;
	for (INT Index = 0; Index < Recorder.Materials.Num(); ++Index)
		if (Recorder.Materials(Index) == Shared)
		{
			Together = Together && (!NumShared || LastShared == Index - 1);
			LastShared = Index;
			++NumShared;
		}
	Expect(NumShared == 2 && Together, "the same material one after another");
	for (AActor* Actor : {FarGlass, NearGlass, MiddleGlass, First, Other, Second})
		Level->Actors.RemoveItem(Actor);
}

static void TestOcclusion()
{
	const FVector Eye(-500, 0, 0);
	AActor* const Thing = MakeThing(FVector(-200, 0, 0), 0, NULL);
	Thing->bUseHWOcclusionTests = 1;
	Thing->ClearRenderData();
	{
		FRecorder First;
		Draw(First, Eye);
		Expect(First.Shows(Thing) && First.Boxes == 1 && First.Queries.Num() == 1, "drawn, and its box is counted");
		FRecorder Hidden;
		Hidden.Pixels = 0;
		Draw(Hidden, Eye);
		Expect(!Hidden.Shows(Thing) && Hidden.Boxes == 1, "hidden after the answer, and asked again");
		FRecorder Late;
		Late.Pixels = 0;
		Late.Ready = 0;
		Draw(Late, Eye);
		Expect(Late.Shows(Thing), "seen while there is no answer");
		FRecorder Seen;
		Draw(Seen, Eye);
		Expect(Seen.Shows(Thing), "seen again");
		Seen.Pixels = 0;
		FRecorder Close;
		Close.Pixels = 0;
		Draw(Close, FVector(-250, 0, 0));
		FRecorder Next;
		Next.Pixels = 0;
		Draw(Next, FVector(-250, 0, 0));
		Expect(Next.Boxes == 0, "no question from within its box");
	}
	{
		AActor* const Direct = MakeThing(FVector(-200, 50, 0), 0, NULL);
		Direct->bUseHWOcclusionTests = Direct->bUseDeferredHWOcclusionTests = 1;
		Level->Actors.RemoveItem(Thing);
		FRecorder First;
		Draw(First, Eye);
		Expect(First.Shows(Direct) && First.Boxes == 0 && First.Queries.Num() == 1, "its own pixels are counted");
		FRecorder Hidden;
		Hidden.Pixels = 0;
		Draw(Hidden, Eye);
		Expect(!Hidden.Shows(Direct) && Hidden.Boxes == 1, "those of its box while it is hidden");
		Level->Actors.RemoveItem(Direct);
		Direct->ConditionalDestroy();
		FRecorder Gone;
		Draw(Gone, Eye);
		Expect(Gone.Boxes == 0, "nobody asks for what is gone");
	}
	{
		Level->Actors.AddItem(Thing);
		FRecorder First;
		Draw(First, Eye);
		GOcclusionTests.Forget(View);
		FRecorder Hidden;
		Hidden.Pixels = 0;
		Draw(Hidden, Eye);
		Expect(Hidden.Shows(Thing), "forgotten questions have no answers");
		Level->Actors.RemoveItem(Thing);
	}
	{
		AActor* const Large = MakeThing(FVector(-200, 0, 0), 0, NULL);
		Large->bUseHWOcclusionTests = 1;
		Large->DrawScale = 100;
		FRecorder First;
		Draw(First, FVector(-3000, 0, 0));
		Expect(First.Shows(Large) && !First.Queries.Num(), "large things are not asked for");
		Level->Actors.RemoveItem(Large);
	}
}

int main()
{
	static FSystemFileManager Files;
	static FConsoleErrors Errors;
	static FConsoleMessages Messages;
	GIsStarted = 1;
	appInit(TEXT("Avaris"), TEXT("Test -NOHOMEDIR"), GNull, &Errors, &Messages, &Files, FConfigCacheIni::Factory, 0);
	GIsScriptable = 0;
	GIsClient = 1;
	GConfig->SetString(TEXT("Engine.Engine"), TEXT("Canvas"), TEXT("Engine.Canvas"));
	GConfig->SetString(TEXT("Engine.Engine"), TEXT("Input"), TEXT("Engine.Input"));
	ConstructObject<UFont>(UFont::StaticClass(), UObject::CreatePackage(NULL, TEXT("WarfareFonts")), TEXT("DefaultFont"), RF_Public | RF_Standalone);
	GGlobalTempObjects = (UGlobalTempObjects*)UObject::StaticConstructObject(UGlobalTempObjects::StaticClass());
	GMem.Init(65536);
	GEngineMem.Init(65536);
	GSceneMem.Init(65536);
	ALevelInfo::StaticClass()->ClassFlags &= ~CLASS_Abstract;

	MakeWorld();
	TestZones();
	TestRooms();
	TestOrder();
	TestOcclusion();
	printf(Failures ? "FAILED\n" : "PASS\n");
	fflush(NULL);
	_exit(Failures != 0);
}
