// The views of a level: where things come to be on the screen, sprites, the glare of lights, and what is known of an actor.
#include "Engine.h"
#include "SDLDrv.h"
#include "FConfigCacheIni.h"
#include "Messages.h"
#include "SystemFiles.h"
#include "NoRenderer.h"
#include "NullRenderDevice.h"
#include "Coronas.h"
#include "SceneParts.h"

#include <stdio.h>
#include <unistd.h>

extern "C" { TCHAR GPackage[] = TEXT("SceneTests"); }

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

static bool Near(const FVector& A, const FVector& B, FLOAT Tolerance = 0.01f)
{
	return (A - B).GetAbsMax() <= Tolerance;
}

static ULevel* Level;
static ALevelInfo* Info;
static USDLViewport* View;

// Keeps the corners of the sprites.
class FRecorder : public FNoRenderer
{
public:
	TArray<FSpriteCorners::FCorner>	Corners;
	TArray<UMaterial*>				Materials;
	INT								Triangles = 0;

	INT SetDynamicStream(QWORD, FVertexStream* Stream)
	{
		if (Stream->GetStride() == sizeof(FSpriteCorners::FCorner) && Stream->GetSize() == 4 * Stream->GetStride())
			Stream->GetStreamData(&Corners(Corners.Add(4)));
		return 0;
	}
	INT SetMaterial(UMaterial* New, FString*, UMaterial**, INT*)		{ Materials.AddItem(New); return 1; }
	void DrawPrimitive(EPrimitiveType, INT, INT NumPrimitives, INT, INT)	{ Triangles += NumPrimitives; }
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

	Level = Make<ULevel>();
	Level->Engine = Engine;
	UModel* const Model = Level->Model = new(Level) UModel(NULL, 1);
	Info = Make<ALevelInfo>();
	Info->Level = Info;
	Info->XLevel = Level;
	Info->Region.Zone = Info;
	Level->Actors.AddItem(Info);
	Info->Brightness = 1;
	Info->TimeSeconds = 1;
	Info->DetailMode = DM_High;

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

	// A floor below everything.
	const FVector Floor[] = {FVector(-999, -999, -500), FVector(999, -999, -500), FVector(999, 999, -500), FVector(-999, 999, -500)};
	Model->RootOutside = 1;
	Model->Vectors.AddItem(FVector(1, 0, 0));
	Model->Vectors.AddItem(FVector(0, 1, 0));
	FBspSurf& Surf = Model->Surfs(Model->Surfs.AddZeroed());
	Surf.Material = Make<UTexture>();
	Surf.vTextureV = 1;
	FBspNode& Node = Model->Nodes(Model->Nodes.AddZeroed());
	Surf.Plane = Node.Plane = FPlane(0, 0, 1, -500);
	Node.NumVertices = 4;
	Node.iFront = Node.iBack = Node.iPlane = Node.iRenderBound = Node.iCollisionBound = Node.iLightMap = Node.iSection = INDEX_NONE;
	Node.iLeaf[0] = Node.iLeaf[1] = INDEX_NONE;
	for (INT Index = 0; Index < 4; ++Index)
	{
		FVert Vert = {Model->Points.AddItem(Floor[Index]), INDEX_NONE};
		Model->Verts.AddItem(Vert);
	}
	Level->SetActorCollision(1);
}

template<class T> static T* MakeActor(const FVector& Location)
{
	T* const Actor = Make<T>();
	Actor->Level = Info;
	Actor->XLevel = Level;
	Actor->Region.Zone = Info;
	Actor->Location = Location;
	Actor->DrawScale = 1;
	Actor->DrawScale3D = FVector(1, 1, 1);
	Actor->bHidden = 0;
	Level->Actors.AddItem(Actor);
	return Actor;
}

static UTexture* MakePicture(INT Size)
{
	UTexture* const Picture = Make<UTexture>();
	Picture->USize = Picture->VSize = Picture->UClamp = Picture->VClamp = Size;
	return Picture;
}

/*-----------------------------------------------------------------------------
	Tests.
-----------------------------------------------------------------------------*/

static void TestScreen()
{
	FCameraSceneNode Node(View, &Screen, View->Actor, FVector(100, 0, 50), FRotator(0, 0, 0), 90);
	FPlane Place = Node.Project(FVector(300, 0, 50));
	Expect(Near(Place, FVector(0, 0, Place.Z)) && Abs(Place.W - 200) < 0.01f, "straight ahead is the middle");
	Place = Node.Project(FVector(300, 200, 250));
	Expect(Abs(Place.X - 1) < 0.001f && Abs(Place.Y - 1) < 0.001f, "right and up are the edges at 45 degrees");
	const FVector Point(740, 210, -333);
	Expect(Near(Node.Deproject(Node.Project(Point)), Point, 0.1f), "and back");
	Expect(Near(Node.CameraX.SafeNormal(), FVector(0, 1, 0)) && Near(Node.CameraY.SafeNormal(), FVector(0, 0, 1)), "one pixel to the right and up");

	const FConvexVolume Frustum = Node.GetViewFrustum();
	const FVector Extent(1, 1, 1);
	Expect(Frustum.BoxCheck(FVector(300, 190, 50), Extent) & CF_Inside, "inside of the view");
	Expect(!(Frustum.BoxCheck(FVector(300, 210, 50), Extent) & CF_Inside) && !(Frustum.BoxCheck(FVector(0, 0, 50), Extent) & CF_Inside), "beside it and behind");

	// The ray under the mouse.
	View->HitX = View->HitY = 64;
	View->HitXL = View->HitYL = 0;
	const HCoords Middle(&Node);
	View->HitX = 127;
	const HCoords Right(&Node);
	Expect(Near(Middle.Direction.SafeNormal(), FVector(1, 0, 0)) && Right.Direction.SafeNormal().Y > 0.69f, "a click gives the direction");
}

static void TestInner()
{
	FCameraSceneNode Node(View, &Screen, View->Actor, FVector(100, 20, 50), FRotator(0, 0, 0), 90);
	View->NextStencilMask = 1;
	// A mirror at X = 300: what is behind it shows what is as far before it.
	FMirrorSceneNode Mirror(&Node, FPlane(-1, 0, 0, -300), 0, 0);
	Expect(Near(Mirror.ViewOrigin, FVector(500, 20, 50)), "the eye is behind the mirror");
	Expect(Near(Mirror.Project(FVector(200, 60, 70)), Node.Project(FVector(400, 60, 70))), "the picture in it");
	Expect(Mirror.Determinant * Node.Determinant < 0, "is mirrored");
	Expect(Near(Mirror.Deproject(Mirror.Project(FVector(210, 5, 7))), FVector(210, 5, 7), 0.05f), "both ways fit");
	Expect(Mirror.Recursion == 1 && Mirror.StencilMask == 1 && View->NextStencilMask == 2 && Mirror.IsChildNode(), "one level deeper");
	FMirrorSceneNode Again(&Mirror, FPlane(-1, 0, 0, -300), 0, 0);
	Expect(Near(Again.ViewOrigin, Node.ViewOrigin) && Again.Determinant * Node.Determinant > 0, "twice is as before");

	// The sky is seen from its own middle, turned as it is.
	Info->Location = FVector(5000, 6000, 7000);
	Info->Rotation = FRotator(0, 16384, 0);
	FSkySceneNode Sky(&Node, 0);
	Expect(Near(Sky.ViewOrigin, Info->Location, 0.1f), "from the middle of the sky");
	const FPlane Ahead = Sky.Project(FVector(5000, 6100, 7000));
	Expect(Abs(Ahead.X) < 0.001f && Abs(Ahead.Y) < 0.001f && Ahead.W > 0, "it turns with its actor");
	Info->Location = FVector(0, 0, 0);
	Info->Rotation = FRotator(0, 0, 0);
	View->NextStencilMask = 1;
}

static void TestSprites()
{
	FCameraSceneNode Node(View, &Screen, View->Actor, FVector(0, 0, 0), FRotator(0, 0, 0), 90);
	AActor* const Actor = MakeActor<AStaticMeshActor>(FVector(200, 0, 0));
	Actor->DrawScale = 0.5f;
	Actor->DrawScale3D = FVector(1, 2, 1);
	Actor->Texture = MakePicture(64);
	Actor->DrawType = DT_Sprite;
	FRecorder Recorder;
	DrawActorSprite(Actor, &Node, &Recorder);
	Expect(Recorder.Corners.Num() == 4 && Recorder.Triangles == 2, "two triangles");
	Expect(Near(Recorder.Corners(0).Position, FVector(200, -16, 32)) && Near(Recorder.Corners(2).Position, FVector(200, 16, -32)), "size and place");
	Expect(Recorder.Corners(0).U == 0 && Recorder.Corners(1).U == 1 && Recorder.Corners(1).V == 0 && Recorder.Corners(3).V == 1, "the picture is upright");

	const auto Blend = [&](BYTE Style)
	{
		Actor->Style = Style;
		DrawActorSprite(Actor, &Node, &Recorder);
		return (UFinalBlend*)Recorder.Materials.Last();
	};
	Expect(Blend(STY_Translucent)->FrameBufferBlending == FB_Translucent && !Blend(STY_Translucent)->ZWrite, "translucent");
	Expect(Blend(STY_Masked)->AlphaTest && Blend(STY_Masked)->ZWrite, "with holes");
	const UFinalBlend* const Plain = Blend(STY_Normal);
	Expect(Plain->FrameBufferBlending == FB_Overwrite && Plain->ZWrite && !Plain->AlphaTest, "nothing is left of the one before");
}

static void TestCoronas()
{
	FCameraSceneNode Node(View, &Screen, View->Actor, FVector(0, 0, 0), FRotator(0, 0, 0), 90);
	const auto MakeLamp = [](const FVector& Place)
	{
		ALight* const Lamp = MakeActor<ALight>(Place);
		Lamp->bCorona = 1;
		Lamp->LightSaturation = 255;		// white
		Lamp->MinCoronaSize = 0;
		Lamp->MaxCoronaSize = 100000;
		Lamp->Skins.AddItem(MakePicture(16));
		return Lamp;
	};
	ALight* const Lamp = MakeLamp(FVector(400, 0, 0));
	FCoronas Coronas;
	Coronas.Reset();
	const auto Brightness = [&](DOUBLE Now, UBOOL bInView, INT* Number = NULL)
	{
		FRecorder Recorder;
		View->CurrentTime = Now;
		if (bInView)
			Coronas.Add(View, Lamp);
		Coronas.Draw(&Node, &Recorder);
		if (Number)
			*Number = Recorder.Corners.Num() / 4;
		return Recorder.Corners.Num() ? (INT)Recorder.Corners(0).Diffuse.R : 0;
	};
	Expect(Brightness(100, 1) == 255, "it is there at once");
	{
		FRecorder Recorder;
		Coronas.Add(View, Lamp);
		Coronas.Draw(&Node, &Recorder);
		Expect(Recorder.Corners.Num() == 4 && Near(Recorder.Corners(0).Position, FVector(400, -204.8f, 204.8f), 0.1f), "as large as the distance asks for");
	}

	// It fades by the time, however many pictures there are.
	Expect(Brightness(100.04, 0) > 0, "it fades");
	const INT AtOnce = Brightness(100.05, 0);
	Coronas.Reset();
	Brightness(200, 1);
	INT InSteps = 0;
	for (INT Frame = 1; Frame <= 25; ++Frame)
		InSteps = Brightness(200 + Frame / 500., 0);
	Expect(AtOnce > 0 && AtOnce < 200 && Abs(InSteps - AtOnce) <= 3, "equally fast at every speed");
	Expect(Brightness(200.3, 0) == 0, "until nothing is left");

	// Something comes in between.
	Brightness(300, 1);
	AActor* const Wall = MakeActor<AStaticMeshActor>(FVector(200, 0, 0));
	Wall->bCollideActors = Wall->bWorldGeometry = Wall->bBlockActors = Wall->bBlockZeroExtentTraces = 1;
	Wall->CollisionRadius = Wall->CollisionHeight = 40;
	Level->Hash->AddActor(Wall);
	Brightness(301.5, 1);
	const INT Behind = Brightness(303, 1);
	Level->Hash->RemoveActor(Wall);
	Expect(Behind == 0, "hidden");
	Expect(Brightness(304.6, 1) == 255, "and seen again");

	// Each view has its own.
	INT Number = 0;
	UViewport* const Mine = View;
	Coronas.Add((UViewport*)&Number, Lamp);
	Brightness(305, 1, &Number);
	Expect(Number == 1 && Mine == View, "that of another view is not drawn");

	Lamp->bDeleteMe = 1;
	Expect(Brightness(305.01, 0) == 0, "a light that is gone");

	// More than there is room for.
	Coronas.Reset();
	for (INT Index = 0; Index < 200; ++Index)
		Coronas.Add(View, MakeLamp(FVector(400, Index, 0)));
	Brightness(400, 0, &Number);
	Expect(Number == 128, "the list is full");
}

static void TestActors()
{
	AActor* const Actor = MakeActor<AStaticMeshActor>(FVector(100, 200, 300));
	Actor->DrawType = DT_None;
	FDynamicActor* const Drawn = Actor->GetActorRenderData();
	Expect(Near(Drawn->BoundingBox.GetCenter(), Actor->Location) && Near(Drawn->BoundingSphere, Actor->Location), "without a shape it is a point");

	AProjector* const Projector = MakeActor<AProjector>(FVector(0, 0, 0));
	Projector->bProjectActor = Projector->bProjectStaticMesh = 1;
	FProjectorRenderInfo* const Projection = new FProjectorRenderInfo(Projector);
	for (INT Index = 0; Index < 6; ++Index)
	{
		FVector Normal(0, 0, 0);
		Normal[Index / 2] = Index & 1 ? 1.f : -1.f;
		Projection->FrustumPlanes[Index] = FPlane(Actor->Location - Normal * 5.f, Normal);
	}
	Expect(Drawn->Accepts(Projection), "inside of the projection");
	Drawn->AddProjector(Projection);
	Expect(!Drawn->Accepts(Projection), "but only once");
	Drawn->EmptyProjectors();
	Expect(!Drawn->ActorProjectors && Drawn->Accepts(Projection), "and again later");
	Projection->FrustumPlanes[0] = FPlane(FVector(0, 0, 0), FVector(-1, 0, 0));
	Expect(!Drawn->Accepts(Projection), "outside of it");
	Projection->FrustumPlanes[0] = FPlane(Actor->Location + FVector(5, 0, 0), FVector(-1, 0, 0));

	// The order in which things are drawn.
	Actor->DrawType = DT_Sprite;
	Actor->Texture = MakePicture(8);
	Drawn->NeedsSortUpdate = 1;
	Drawn->UpdateSorting();
	Expect(Drawn->IsTranslucent && !Drawn->IsEmissive, "sprites are sorted");
	Actor->bDisableSorting = 1;
	Drawn->UpdateSorting();
	Expect(Drawn->IsTranslucent, "nothing has changed that it knows of");
	Actor->bSkinsChanged = 1;
	Drawn->UpdateSorting();
	Expect(!Drawn->IsTranslucent && !Actor->bSkinsChanged, "until it is told");

	// Who is shown.
	FCameraSceneNode Node(View, &Screen, View->Actor, FVector(0, 0, 0), FRotator(0, 0, 0), 90);
	Node.ViewActor = View->Actor;
	Expect(Node.FilterActor(Actor), "usually");
	Actor->bOnlyOwnerSee = 1;
	Expect(!Node.FilterActor(Actor), "only for its owner");
	Actor->Owner = View->Actor;
	Expect(Node.FilterActor(Actor), "who is this one");
	Actor->bOnlyOwnerSee = 0;
	Actor->bOwnerNoSee = 1;
	Expect(!Node.FilterActor(Actor), "never for its owner");
	View->Actor->bBehindView = 1;
	Expect(Node.FilterActor(Actor), "unless seen from behind");
	View->Actor->bBehindView = 0;
	Actor->bHidden = 1;
	Actor->bOwnerNoSee = 0;
	Expect(!Node.FilterActor(Actor), "hidden");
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
	TestScreen();
	TestInner();
	TestSprites();
	TestCoronas();
	TestActors();
	printf(Failures ? "FAILED\n" : "PASS\n");
	fflush(NULL);
	_exit(Failures != 0);
}
