// What is sent to the renderer for walls, static meshes and what projectors cover.
#include "Engine.h"
#include "SDLDrv.h"
#include "FConfigCacheIni.h"
#include "Messages.h"
#include "SystemFiles.h"
#include "NoRenderer.h"
#include "NullRenderDevice.h"
#include "ProjectorBatches.h"
#include "BspDrawing.h"

#include <stdio.h>
#include <unistd.h>

extern "C" { TCHAR GPackage[] = TEXT("SurfaceDrawingTests"); }

static INT Failures = 0;
static void Expect(bool Condition, const char* What)
{
	if (Condition)
		return;
	++Failures;
	fprintf(stderr, "FAIL: %s\n", What);
}

static bool Near(FLOAT A, FLOAT B, FLOAT Range = 0.01f)
{
	return Abs(A - B) <= Range;
}

template<class T> static T* Make(UObject* Outer = UObject::GetTransientPackage())
{
	return (T*)UObject::StaticConstructObject(T::StaticClass(), Outer);
}

static ULevel* Level;
static ALevelInfo* Info;
static USDLViewport* View;

// Writes down every triangle with what it was drawn with.
class FRecorder : public FNoRenderer
{
public:
	struct FDraw
	{
		UMaterial*		Material;
		UMaterial*		Projected;
		EPrimitiveType	Type;
		INT				First, NumPrimitives, NumStreams;
		ECullMode		CullMode;
		INT				ZBias;
		FBaseTexture*	LightMap;
		FColor			Ambient;
		UBOOL			Diffuse;
	};
	TArray<FDraw>	Draws;
	TArray<BYTE>	Vertices;		// of the last dynamic stream
	INT				Stride = 0;
	TArray<_WORD>	Corners;
	INT				NumLights = 0;
	FMatrix			ToWorld = FMatrix::Identity;

	INT SetMaterial(UMaterial* New, FString*, UMaterial**, INT*)
	{
		Now.Material = New;
		Now.Projected = New && New->IsA(UProjectorMaterial::StaticClass()) ? ((UProjectorMaterial*)New)->Projected : NULL;
		return 1;
	}
	void SetTransform(ETransformType Type, const FMatrix& Matrix)			{ if (Type == TT_LocalToWorld) ToWorld = Matrix; }
	void SetCullMode(ECullMode Mode)										{ Now.CullMode = Mode; }
	void SetZBias(INT Bias)													{ Now.ZBias = Bias; }
	void SetAmbientLight(FColor Color)										{ Now.Ambient = Color; }
	void EnableLighting(UBOOL, UBOOL, UBOOL Diffuse, FBaseTexture* LightMap, UBOOL, const FSphere&)
	{
		Now.LightMap = LightMap;
		Now.Diffuse = Diffuse;
	}
	void SetLight(INT, FDynamicLight*, FLOAT)								{ ++NumLights; }
	void PushState()														{ Saved.AddItem(Now); }
	void PopState()															{ Now = Saved.Pop(); }
	INT SetVertexStreams(QWORD, FVertexStream**, INT Num)					{ Now.NumStreams = Num; return 0; }
	INT SetDynamicStream(QWORD, FVertexStream* Stream)
	{
		Stride = Stream->GetStride();
		Vertices.Empty();
		Vertices.Add(Stream->GetSize());
		Stream->GetStreamData(&Vertices(0));
		return 0;
	}
	INT SetDynamicIndexBuffer(FIndexBuffer* New, INT)
	{
		Corners.Empty();
		Corners.Add(New->GetSize() / sizeof(_WORD));
		New->GetContents(&Corners(0));
		return 0;
	}
	void DrawPrimitive(EPrimitiveType Type, INT First, INT NumPrimitives, INT, INT)
	{
		Now.Type = Type;
		Now.First = First;
		Now.NumPrimitives = NumPrimitives;
		Draws.AddItem(Now);
	}

private:
	FDraw			Now = {};
	TArray<FDraw>	Saved;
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

static void MakeWorld()
{
	new(UInteractions::StaticClass(), TEXT("EInputKey"), RF_Public) UEnum(NULL);	// The input asks for the names of the keys.
	USDLClient* const Client = new USDLClient;
	UGameEngine* const Engine = Make<UGameEngine>();
	Engine->Client = Client;
	Engine->Cylinder = Make<UPrimitive>();
	Client->Engine = Engine;
	Client->Decals = Client->Projectors = 1;

	Level = Make<ULevel>();
	Level->Engine = Engine;
	Level->Model = new(Level) UModel(NULL, 1);
	Info = Make<ALevelInfo>();
	Info->Level = Info;
	Info->XLevel = Level;
	Info->Region.Zone = Info;
	Info->Brightness = 1;
	Level->Actors.AddItem(Info);

	APlayerController* const Player = Make<APlayerController>();
	Player->Level = Info;
	Player->XLevel = Level;
	Player->ShowFlags = SHOW_PlayerCtrl | SHOW_Projectors;
	Player->RendMap = REN_DynLight;
	Level->Actors.AddItem(Player);
	GIsEditor = 1;			// Without a profile, which needs the scripts.
	View = new(Client) USDLViewport;
	GIsEditor = 0;
	View->Actor = Player;
	View->RenDev = Make<UNullRenderDevice>();
	View->SizeX = View->SizeY = 128;
	View->ScaleX = View->ScaleY = 1;

	// A square floor of 1000 units with a corner in the origin, and one below it.
	UModel* const Model = Level->Model;
	Model->RootOutside = 1;
	Model->NumZones = 2;
	Model->Vectors.AddItem(FVector(0, 0, 1));
	Model->Vectors.AddItem(FVector(1, 0, 0));
	Model->Vectors.AddItem(FVector(0, 1, 0));
	FBspSection& Section = *new(Model->Sections) FBspSection;
	Section.Material = Make<UTexture>();
	Section.NumNodes = 2;
	for (INT Index = 0; Index < 2; ++Index)
	{
		const FLOAT Z = -900.f * Index;
		const INT First = Model->Points.Num();
		for (const FVector& Point : {FVector(0, 0, Z), FVector(1000, 0, Z), FVector(1000, 1000, Z), FVector(0, 1000, Z)})
		{
			FVert Vert = {Model->Points.AddItem(Point), INDEX_NONE};
			Model->Verts.AddItem(Vert);
			FBspVertex& Corner = Section.Vertices.Vertices(Section.Vertices.Vertices.AddZeroed());
			Corner.Position = Point;
			Corner.U = Point.X / 256;
			Corner.V = Point.Y / 256;
		}
		FBspSurf& Surf = Model->Surfs(Model->Surfs.AddZeroed());
		Surf.Material = Section.Material;
		Surf.pBase = First;
		Surf.vTextureU = 1;
		Surf.vTextureV = 2;
		Surf.Plane = FPlane(0, 0, 1, Z);
		FBspNode& Node = Model->Nodes(Model->Nodes.AddZeroed());
		Node.Plane = Surf.Plane;
		Node.iSurf = Index;
		Node.iVertPool = Node.iFirstVertex = First;
		Node.NumVertices = 4;
		Node.iFront = Node.iBack = Node.iPlane = Node.iRenderBound = Node.iCollisionBound = Node.iLightMap = INDEX_NONE;
		Node.iLeaf[0] = Node.iLeaf[1] = INDEX_NONE;
		Node.iSection = 0;
		Node.ExclusiveSphereBound = FSphere(FVector(500, 500, Z), 708);
	}
}

static ALight* MakeLight(const FVector& Location, INT Effect)
{
	ALight* const Light = Make<ALight>();
	Light->Level = Info;
	Light->XLevel = Level;
	Light->Location = Location;
	Light->LightEffect = Effect;
	Light->LightType = LT_Steady;
	Light->LightBrightness = Light->LightSaturation = 255;
	Light->LightRadius = 39;			// 1000 units
	Light->bDynamicLight = 1;
	return Light;
}

struct FLightCorner
{
	FVector	Position;
	FColor	Color;
	FLOAT	U, V, SpotU, SpotV;
};

static void TestWalls()
{
	UModel* const Model = Level->Model;
	FMemMark Mark(GSceneMem);
	FRecorder Recorder;
	FCameraSceneNode Node(View, &Screen, View->Actor, FVector(500, 500, 300), FRotator(-16384, 0, 0), 90);

	FBspDrawList Floors(Model, 0);
	Floors.AddNode(0, NULL, 0, NULL, 0, 0);
	Floors.AddNode(1, NULL, 0, NULL, 0, 0);
	Floors.Render(&Node, &Recorder);
	Expect(Recorder.Draws.Num() == 1 && Recorder.Draws(0).NumPrimitives == 4 && Recorder.Draws(0).Material == Model->Sections(0).Material, "both floors at once");
	const _WORD Wanted[] = {0, 2, 1, 0, 3, 2, 4, 6, 5, 4, 7, 6};
	Expect(Recorder.Corners.Num() == 12 && !appMemcmp(&Recorder.Corners(0), Wanted, sizeof(Wanted)), "their corners");

	// The floor lies 200 units below the first light, the other one out of its reach.
	new(Model->LightMapTextures) FLightMapTexture(Level);
	Model->Sections(0).iLightMapTexture = 0;
	FDynamicLight* const Lights[] = {
		MakeLight(FVector(300, 400, -200), LE_None)->GetLightRenderData(), MakeLight(FVector(500, 500, 600), LE_QuadraticNonIncidence)->GetLightRenderData(),
		MakeLight(FVector(500, 500, 100), LE_Sunlight)->GetLightRenderData()};
	for (FDynamicLight* Light : Lights)
		Light->Dynamic = 1;
	FBspDrawList Lit(Model, 0);
	Lit.AddNode(0, Lights, 3, NULL, 0, 0);
	Lit.AddNode(1, Lights, 1, NULL, 0, 0);
	FRecorder Lamp;
	Lit.Render(&Node, &Lamp);
	Expect(Lamp.Draws.Num() == 3, "two lights are drawn, the sun is not");
	Expect(Lamp.Draws(0).LightMap == &Model->LightMapTextures(0), "the light map lies below");
	Expect(Lamp.Draws(1).NumPrimitives == 2 && Lamp.Draws(1).Material->IsA(UFinalBlend::StaticClass())
		&& ((UFinalBlend*)Lamp.Draws(1).Material)->Material == Model->Sections(0).Material, "with the picture of the wall");
	Expect(Lamp.Draws(2).NumPrimitives == 4, "the first light reaches both floors");
	const FLightCorner* const Corners = (FLightCorner*)&Lamp.Vertices(0);
	Expect(Lamp.Stride == sizeof(FLightCorner), "the size of a corner");
	// The light is at (300, 400), and at 200 of 1000 units the ball is 1960 wide.
	const FLOAT Away = appSqrt(Square(Corners[0].SpotU - 0.5f) + Square(Corners[0].SpotV - 0.5f));
	Expect(Near(Away, 500 / 1959.6f, 0.001f), "the middle of the spot is below the light");
	Expect(Near(Corners[0].Color.R, Lights[0]->Color.X * appSqrt(0.8f) * 255, 2) && Corners[0].Color.A == 255, "weaker with the distance");
	Expect(Near(Corners[2].U, 1000 / 256.f), "the picture of the wall stays in its place");

	View->Actor->RendMap = REN_Polys;
	FRecorder Single;
	Floors.Render(&Node, &Single);
	Expect(Single.Draws.Num() == 2 && Single.Draws(1).First == 6 && Single.Draws(1).NumPrimitives == 2, "one after another in a view of the editor");
	View->Actor->RendMap = REN_DynLight;

	FBspStencilList Mask(Model, 0, 4);
	Mask.AddNode(1);
	FRecorder Masked;
	Mask.Render(&Node, &Masked);
	Expect(Masked.Draws.Num() == 1 && Masked.Draws(0).NumPrimitives == 2 && Masked.Corners(0) == 4, "a mask");
	FBspDrawList Nothing(Model, 0);
	FRecorder Empty;
	Nothing.Render(&Node, &Empty);
	Expect(Empty.Draws.Num() == 0, "nothing for no nodes");
	Mark.Pop();
}

static AProjector* MakeProjector(const FVector& Location)
{
	AProjector* const Projector = Make<AProjector>();
	Projector->Level = Info;
	Projector->XLevel = Level;
	Projector->Location = Location;
	Projector->Rotation = FRotator(-16384, 0, 0);
	Projector->DrawScale = 1;
	Projector->DrawScale3D = FVector(1, 1, 1);
	Projector->MaxTraceDistance = 1000;
	UTexture* const Picture = Make<UTexture>();
	Picture->USize = Picture->VSize = 256;
	Projector->ProjTexture = Picture;
	Projector->bProjectBSP = Projector->bProjectStaticMesh = 1;
	Projector->FrameBufferBlendingOp = PB_Modulate;
	Projector->CalcMatrix();
	return Projector;
}

struct FProjectedCorner
{
	FVector	Position, Normal;
	FColor	Strength;
	FVector	Place;
	FLOAT	U, V;
};

static void TestProjectors()
{
	UModel* const Model = Level->Model;
	FMemMark Mark(GSceneMem);
	FRecorder Recorder;
	FProjectorBatches::FOwn Own;

	AProjector* const First = MakeProjector(FVector(500, 500, 300));
	FProjectorRenderInfo* const Moving = (new FProjectorRenderInfo(First))->AddReference();
	FProjectorRenderInfo* const Projectors[] = {Moving};
	FBspDrawList Floor(Model, 0);
	Floor.AddNode(0, NULL, 0, Projectors, 1, 0);
	Floor.AddNode(1, NULL, 0, Projectors, 1, 0);
	GProjectorBatches.Draw(&Recorder, 0);
	Expect(Recorder.Draws.Num() == 1 && Recorder.Draws(0).NumPrimitives == 2 && Recorder.Draws(0).ZBias == 1, "the moving projector reaches one floor");
	Expect(Recorder.Draws.Num() && Recorder.Draws(0).Projected == First->ProjTexture, "with its picture");
	Expect(Recorder.Stride == sizeof(FProjectedCorner), "the size of a corner");
	const FProjectedCorner* const Corners = (FProjectedCorner*)&Recorder.Vertices(0);
	FBox Covered(0), Places(0);
	for (INT Index = 0; Index < Recorder.Vertices.Num() / Recorder.Stride; ++Index)
	{
		Covered += Corners[Index].Position;
		Places += Corners[Index].Place;
	}
	// The shaft of a projector goes around the corners of its picture.
	Expect(Near(Covered.Min.X, 244) && Near(Covered.Max.Y, 756) && Near(Covered.Max.Z, 0), "cut to the shaft of the projector");
	Expect(Near(Places.Min.X, -0.5f) && Near(Places.Max.X, 1.5f) && Near(Places.Min.Y, -0.5f) && Near(Places.Max.Y, 1.5f) && Places.Min.Z == 1 && Places.Max.Z == 1,
		"with the picture in the middle");
	Expect(Corners[0].Strength.R == 255, "at its full strength");
	FRecorder Again;
	GProjectorBatches.Draw(&Again, 0);
	Expect(Again.Draws.Num() == 0, "drawn once only");

	// Decals: two with one picture share a batch, a third has another one.
	FStaticProjectorInfo Decals[3];
	FProjectorRenderInfo* const Other = (new FProjectorRenderInfo(MakeProjector(FVector(100, 100, 100)), 10))->AddReference();
	for (INT Index = 0; Index < 3; ++Index)
	{
		Decals[Index].RenderInfo = Index == 2 ? Other : Moving;
		for (INT Corner = 0; Corner < 3; ++Corner)
		{
			FStaticProjectorVertex Vertex = {FVector(Corner, Index, 0), FVector(0, 0, 1), 1, FVector(Corner, Index, 5)};
			Decals[Index].Vertices.AddItem(Vertex);
			Decals[Index].Indices.AddItem(2 - Corner);
		}
	}
	Other->LastRenderTime = 9.5;
	for (const FStaticProjectorInfo& Decal : Decals)
		GProjectorBatches.Add(Decal);
	{
		FProjectorBatches::FOwn Mirror;
		FRecorder Inner;
		GProjectorBatches.Draw(&Inner, 0);
		Expect(Inner.Draws.Num() == 0, "a mirror does not take what belongs to the room");
		GProjectorBatches.Add(Decals[2]);
	}
	FRecorder Shared;
	GProjectorBatches.Draw(&Shared, 0);
	Expect(Shared.Draws.Num() == 2 && Shared.Draws(0).NumPrimitives == 1 && Shared.Draws(1).NumPrimitives == 2, "one batch for each picture, the newest first");
	Expect(Shared.Corners.Num() == 6 && Shared.Corners(0) == 2 && Shared.Corners(3) == 5, "the second decal comes behind the first one");
	Expect(((FProjectedCorner*)&Shared.Vertices(0))[0].Place.Z == 1, "it does not widen");
	GProjectorBatches.Add(Decals[2]);
	GProjectorBatches.Draw(&Shared, 0);
	Expect(((FProjectedCorner*)&Shared.Vertices(0))[0].Strength.R == 127, "half gone half a second before its end");
	GProjectorBatches.Add(Decals[2]);
	FRecorder Hits;
	GProjectorBatches.Draw(&Hits, 1);
	GProjectorBatches.Draw(&Hits, 0);
	Expect(Hits.Draws.Num() == 0, "nothing for the mouse of the editor");
	Mark.Pop();
}

static UStaticMesh* MakeMesh()
{
	UStaticMesh* const Mesh = Make<UStaticMesh>();
	UTexture* const Solid = Make<UTexture>();
	UFinalBlend* const Glass = Make<UFinalBlend>();
	Glass->FrameBufferBlending = FB_AlphaBlend;
	Glass->Material = Solid;
	for (INT Side = 0; Side < 2; ++Side)
	{
		FStaticMeshTriangle Triangle = {};
		for (INT Corner = 0; Corner < 3; ++Corner)
			Triangle.Vertices[Corner] = FVector(Corner == 1 ? 100 : 0, Corner == 2 ? 100 : 0, Side * 10);
		Triangle.MaterialIndex = Side;
		Triangle.SmoothingMask = 1;
		Triangle.NumUVs = 1;
		Mesh->RawTriangles.AddItem(Triangle);
	}
	new(Mesh->Materials) FStaticMeshMaterial(Glass);
	new(Mesh->Materials) FStaticMeshMaterial(Solid);
	Mesh->Build();
	return Mesh;
}

static void TestMeshes()
{
	FMemMark Mark(GSceneMem);
	FProjectorBatches::FOwn Own;
	AStaticMeshActor* const Actor = Make<AStaticMeshActor>();
	Actor->Level = Info;
	Actor->XLevel = Level;
	Actor->Region.Zone = Info;
	Actor->DrawType = DT_StaticMesh;
	Actor->DrawScale = 1;
	Actor->DrawScale3D = FVector(1, 1, 1);
	Actor->StaticMesh = MakeMesh();
	Actor->bAcceptsProjectors = 1;

	FCameraSceneNode Node(View, &Screen, View->Actor, FVector(0, 0, 300), FRotator(-16384, 0, 0), 90);
	const ECullMode Front = Node.Determinant < 0 ? CM_CCW : CM_CW, Back = Front == CM_CW ? CM_CCW : CM_CW;
	FDynamicLight* const Light = MakeLight(FVector(0, 0, 100), LE_None)->GetLightRenderData();
	TList<FDynamicLight*> Lights(Light);
	FRecorder Recorder;
	Actor->GetActorRenderData()->Render(&Node, &Lights, NULL, &Recorder);
	Expect(Recorder.Draws.Num() == 2 && Recorder.Draws(0).Material == Actor->StaticMesh->Materials(1).Material
		&& Recorder.Draws(1).Material == Actor->StaticMesh->Materials(0).Material, "the solid part first, then the glass");
	Expect(Recorder.NumLights == 1 && Recorder.Draws(0).Diffuse, "in the light");
	Expect(Recorder.Draws(0).CullMode == Front, "the front");

	Actor->DrawScale3D = FVector(-1, 1, 1);
	Actor->ClearRenderData();
	FRecorder Mirrored;
	Actor->GetActorRenderData()->Render(&Node, &Lights, NULL, &Mirrored);
	Expect(Mirrored.Draws.Num() == 2 && Mirrored.Draws(0).CullMode == Back, "a mirrored mesh is inside out");
	Actor->DrawScale3D = FVector(1, 1, 1);
	Actor->ClearRenderData();

	Actor->bUnlit = 1;
	FRecorder Unlit;
	Actor->GetActorRenderData()->Render(&Node, &Lights, NULL, &Unlit);
	Expect(Unlit.NumLights == 0 && !Unlit.Draws(0).Diffuse && Unlit.Draws(0).Ambient == FColor(255, 255, 255), "without light all is white");

	// One projector that is there, one that is over, and a decal.
	auto& Attached = Actor->Projectors;
	Attached.AddItem((new FProjectorRenderInfo(MakeProjector(FVector(0, 0, 100))))->AddReference());
	Attached.AddItem((new FProjectorRenderInfo(MakeProjector(FVector(0, 0, 100)), 1))->AddReference());
	Info->TimeSeconds = 5;
	FRecorder Covered;
	Actor->GetActorRenderData()->Render(&Node, NULL, NULL, &Covered);
	Expect(Covered.Draws.Num() == 4 && Covered.Draws(2).ZBias == 1 && Covered.Draws(1).ZBias == 0, "all of it once more under the projector");
	Expect(Attached.Num() == 1, "what is over is gone");
	FProjectorRenderInfo* const Hidden = Attached(0);
	View->Actor->ShowFlags &= ~SHOW_Projectors;
	FRecorder Plain;
	Actor->GetActorRenderData()->Render(&Node, NULL, NULL, &Plain);
	Expect(Plain.Draws.Num() == 2, "a view without projectors");
	View->Actor->ShowFlags |= SHOW_Projectors;

	View->Actor->RendMap = REN_Wire;
	FRecorder Wires;
	Actor->GetActorRenderData()->Render(&Node, NULL, NULL, &Wires);
	Expect(Wires.Draws.Num() == 1 && Wires.Draws(0).Type == PT_LineList && Wires.Draws(0).NumPrimitives == 6, "the edges");
	View->Actor->RendMap = REN_DynLight;
	Mark.Pop();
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
	TestWalls();
	TestProjectors();
	TestMeshes();
	printf(Failures ? "FAILED\n" : "PASS\n");
	fflush(NULL);
	_exit(Failures != 0);
}
