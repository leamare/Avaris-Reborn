// Vertex meshes: playing movements, points between two frames, and the picture with fewer details.
#include "Engine.h"
#include "UnRender.h"
#include "SDLDrv.h"
#include "FConfigCacheIni.h"
#include "Messages.h"
#include "SystemFiles.h"
#include "NoRenderer.h"

#include <stdio.h>
#include <unistd.h>

extern "C" { TCHAR GPackage[] = TEXT("VertexMeshTests"); }

static INT Failures = 0;
static void Expect(bool Condition, const char* What)
{
	if (Condition)
		return;
	++Failures;
	fprintf(stderr, "FAIL: %s\n", What);
}

static bool Near(FLOAT A, FLOAT B, FLOAT Tolerance = 0.001f)	{ return Abs(A - B) < Tolerance; }

template<class T> static T* Make(UObject* Outer = UObject::GetTransientPackage())
{
	return (T*)UObject::StaticConstructObject(T::StaticClass(), Outer);
}

static ULevel* Level;
static USDLViewport* View;

static void MakeWorld()
{
	new(UInteractions::StaticClass(), TEXT("EInputKey"), RF_Public) UEnum(NULL);
	USDLClient* const Client = new USDLClient;
	UGameEngine* const Engine = Make<UGameEngine>();
	Engine->Client = Client;
	Engine->Cylinder = Make<UPrimitive>();
	Client->Engine = Engine;
	Level = Make<ULevel>();
	Level->Engine = Engine;
	Level->Model = new(Level) UModel(NULL, 1);
	// A level without walls would be shown as lines.
	Level->Model->RootOutside = 1;
	FBspNode& Node = Level->Model->Nodes(Level->Model->Nodes.AddZeroed());
	Node.Plane = FPlane(0, 0, 1, -100000);
	Node.iFront = Node.iBack = Node.iPlane = Node.iRenderBound = Node.iCollisionBound = INDEX_NONE;
	Node.iLeaf[0] = Node.iLeaf[1] = INDEX_NONE;
	ALevelInfo* const Info = Make<ALevelInfo>(Level);
	Info->Level = Info;
	Info->XLevel = Level;
	Info->Region.Zone = Info;
	Level->Actors.AddItem(Info);
	APlayerController* const Player = Make<APlayerController>(Level);
	Player->Level = Info;
	Player->XLevel = Level;
	Player->Region.Zone = Info;
	Player->ShowFlags = SHOW_GameDefault;
	Player->RendMap = REN_DynLight;
	Player->FovAngle = 90;
	Level->Actors.AddItem(Player);
	GIsEditor = 1;
	View = new(Client) USDLViewport;
	GIsEditor = 0;
	View->Actor = Player;
	View->SizeX = 640;
	View->SizeY = 480;
	Player->Player = View;
}

// A square of four points that rises by 10 from frame to frame.
static AActor* MakeActor(INT NumFrames)
{
	UVertMesh* const Mesh = Make<UVertMesh>();
	Mesh->ModelVerts = Mesh->FrameVerts = 4;
	Mesh->AnimFrames = NumFrames;
	Mesh->Scale = FVector(1, 1, 1);
	Mesh->LODStrength = 1;
	for (INT Frame = 0; Frame < NumFrames; ++Frame)
		for (INT Vertex = 0; Vertex < 4; ++Vertex)
		{
			Mesh->Verts.AddItem(FMeshVert(FVector(Vertex & 1 ? 50 : -50, Vertex & 2 ? 50 : -50, Frame * 10)));
			Mesh->AnimNormals.AddItem(FMeshNorm(512, 512, 1023));
		}
	for (INT Index = 0; Index < 4; ++Index)
	{
		FMeshWedge Wedge;
		Wedge.iVertex = Index;
		Wedge.TexUV.U = Wedge.TexUV.V = Index;
		Mesh->Wedges.AddItem(Wedge);
		Mesh->CollapseWedgeThus.AddItem(Max(Index - 1, 0));
	}
	for (INT Index = 0; Index < 2; ++Index)
	{
		FMeshFace Face = { { 0, 1, (_WORD)(2 + Index) }, (_WORD)Index };
		Mesh->Faces.AddItem(Face);
		Mesh->FaceLevel.AddItem(Index ? 4 : 3);
		FMeshMaterial Material = { 0, Index };
		Mesh->MeshMaterials.AddItem(Material);
		Mesh->Materials.AddItem(Make<UTexture>());
	}
	FMeshAnimSeq* const Rise = new(Mesh->AnimSeqs) FMeshAnimSeq;
	Rise->Name = FName(TEXT("Rise"));
	Rise->NumFrames = NumFrames;
	Rise->Rate = NumFrames;
	Mesh->BoundingBoxes.Add(NumFrames);
	Mesh->BoundingSpheres.Add(NumFrames);

	AActor* const Actor = Make<AActor>(Level);
	Actor->Level = Level->GetLevelInfo();
	Actor->XLevel = Level;
	Actor->Region.Zone = Actor->Level;
	Actor->Mesh = Mesh;
	Actor->DrawType = DT_Mesh;
	Actor->DrawScale = 1;
	Actor->DrawScale3D = FVector(1, 1, 1);
	Actor->bUnlit = 1;
	UMeshInstance* const Instance = Mesh->MeshGetInstance(Actor);
	Instance->MeshBuildBounds();
	Instance->SetScale(FVector(1, 1, 1));
	Level->Actors.AddItem(Actor);
	return Actor;
}

static FLOAT Height(AActor* Actor)
{
	FVector Points[4];
	INT Num = 4;
	Actor->Mesh->MeshGetInstance(Actor)->GetFrame(Actor, NULL, Points, sizeof(FVector), Num, GF_RawVerts);
	return Points[3].Z;
}

static void TestPlaying()
{
	const FName Rise(TEXT("Rise"));
	AActor* const Actor = MakeActor(5);
	UMeshInstance* const Instance = Actor->Mesh->MeshGetInstance(Actor);
	Expect(Actor->Mesh->MeshGetInstance(Actor) == Instance, "an actor keeps its instance");
	Expect(Actor->Mesh->MeshGetInstance(NULL) != Instance, "others have one of their own");
	Expect(!Instance->PlayAnim(0, FName(TEXT("Nothing")), 1, 0, 0), "a movement that is not there");
	Expect(Instance->PlayAnim(0, Rise, 1, 0, 0) && Instance->IsAnimating(0), "a movement starts");
	Instance->UpdateAnimation(0.299f);
	Expect(Near(Instance->GetActiveAnimFrame(0), 0.3f) && Near(Height(Actor), 15, 0.01f), "between two frames");
	Instance->UpdateAnimation(2);
	Expect(!Instance->IsAnimating(0) && Near(Instance->GetActiveAnimFrame(0), 0.8f), "it ends at the last frame");
	Expect(Near(Height(Actor), 40, 0.01f), "and looks like it");

	// The next movement starts from where the points are.
	Expect(Instance->PlayAnim(0, Rise, 1, 1, 0) != 0, "a movement with a transition");
	Expect(Near(Instance->GetActiveAnimFrame(0), -0.2f), "it counts up to 0");
	Height(Actor);
	Instance->UpdateAnimation(0.5f);
	Expect(Near(Height(Actor), 20, 0.1f), "half of the way");

	Instance->PlayAnim(0, Rise, 1, 0, 1);
	Instance->UpdateAnimation(1.2f);
	Expect(Instance->IsAnimating(0) && Near(Instance->GetActiveAnimFrame(0), 0.2f, 0.01f), "a loop starts again");

	Expect(Instance->PlayAnim(0, Rise, 0, 0, 0) && !Instance->IsAnimating(0) && Near(Height(Actor), 0), "a rate of 0 shows the first frame");
	Instance->SetAnimFrame(0, 2, 1);
	Expect(Near(Instance->GetActiveAnimFrame(0), 0.5f), "a frame by its number");

	AActor* const Still = MakeActor(1);
	UMeshInstance* const Other = Still->Mesh->MeshGetInstance(Still);
	Expect(Other->PlayAnim(0, Rise, 1, 0, 1) != 0, "a movement of one frame");
	Other->UpdateAnimation(1);
	Other->SetAnimFrame(0, 0, 1);
	Expect(Near(Height(Still), 0), "stays where it is");
}

class FRecorder : public FNoRenderer
{
public:
	UMaterial*		Material = NULL;
	FIndexBuffer*	Indices = NULL;
	FMatrix			ToWorld;
	INT				NumDraws = 0, NumTriangles = 0;
	UMaterial*		Used[2] = {};
	TArray<_WORD>	Corners;

	INT SetMaterial(UMaterial* New, FString*, UMaterial**, INT*)			{ Material = New; return 1; }
	void SetTransform(ETransformType Type, const FMatrix& Matrix)			{ if (Type == TT_LocalToWorld) ToWorld = Matrix; }
	INT SetDynamicIndexBuffer(FIndexBuffer* New, INT)						{ Corners = ((FRawIndexBuffer*)New)->Indices; return 0; }
	void DrawPrimitive(EPrimitiveType, INT, INT NumPrimitives, INT, INT)
	{
		if (NumDraws < 2)
			Used[NumDraws] = Material;
		++NumDraws;
		NumTriangles += NumPrimitives;
	}
};

class FScreen : public FRenderTarget
{
public:
	INT GetRevision()				{ return 1; }
	INT GetWidth()					{ return 640; }
	INT GetHeight()					{ return 480; }
	INT GetFirstMip()				{ return 0; }
	INT GetNumMips()				{ return 1; }
	ETextureFormat GetFormat()		{ return TEXF_RGBA8; }
};

static void Draw(AActor* Actor, FLOAT Distance, FRecorder& Recorder)
{
	Actor->Location = FVector(Distance, 0, 0);
	Actor->ClearRenderData();
	static FScreen Screen;
	View->RI = &Recorder;
	View->ScaleX = View->ScaleY = 1;
	FCameraSceneNode Node(View, &Screen, View->Actor, FVector(0, 0, 0), FRotator(0, 0, 0), 90);
	Actor->Mesh->MeshGetInstance(Actor)->Render(Actor->GetActorRenderData(), &Node, NULL, NULL, &Recorder);
}

static void TestDrawing()
{
	AActor* const Actor = MakeActor(2);
	ULodMesh* const Mesh = (ULodMesh*)Actor->Mesh;
	Mesh->Origin = FVector(7, 0, 0);
	Mesh->MeshScaleMax = 1;
	FRecorder Near1;
	Draw(Actor, 50, Near1);
	Expect(Near1.NumDraws == 2 && Near1.NumTriangles == 2, "both triangles");
	Expect(Near1.Used[0] == Mesh->Materials(0) && Near1.Used[1] == Mesh->Materials(1), "each with its material");
	const FVector Place = Near1.ToWorld.TransformFVector(FVector(7, 0, 0));
	Expect(Near(Place.X, 50) && Near(Place.Y, 0), "the origin of the mesh is at the place of the actor");
	Expect(Near1.Corners.Num() == 6 && Near1.Corners(3) == 3, "corners in turned order");

	Mesh->LODMinVerts = 3;
	FRecorder Far;
	Draw(Actor, 50000, Far);
	Expect(Far.NumDraws == 1 && Far.NumTriangles == 1, "only one is left far away");

	UTexture* const Skin = Make<UTexture>();
	Actor->Skins.AddItem(Skin);
	FRecorder Dressed;
	Draw(Actor, 50, Dressed);
	Expect(Dressed.Used[0] == Skin && Dressed.Used[1] == Mesh->Materials(1), "a skin of the actor comes before the first material");
}

int main()
{
	static FSystemFileManager Files;
	static FConsoleErrors Errors;
	static FConsoleMessages Messages;
	GIsStarted = 1;
	appInit(TEXT("Avaris"), TEXT("Test -NOHOMEDIR"), GNull, &Errors, &Messages, &Files, FConfigCacheIni::Factory, 0);
	GConfig->SetString(TEXT("Engine.Engine"), TEXT("Canvas"), TEXT("Engine.Canvas"));
	GConfig->SetString(TEXT("Engine.Engine"), TEXT("Input"), TEXT("Engine.Input"));
	GIsScriptable = 0;
	GMem.Init(65536);
	GEngineMem.Init(65536);
	GGlobalTempObjects = (UGlobalTempObjects*)UObject::StaticConstructObject(UGlobalTempObjects::StaticClass());
	MakeWorld();
	TestPlaying();
	TestDrawing();
	fprintf(stderr, "VertexMeshTests: %i failures\n", Failures);
	fflush(NULL);
	_exit(Failures ? 1 : 0);
}
