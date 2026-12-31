// Pawns and their controllers: who looks where, who sees and hears whom, jumps and the options of a player.
#include "Engine.h"
#include "FConfigCacheIni.h"
#include "Messages.h"
#include "SystemFiles.h"

#include <stdio.h>
#include <unistd.h>

extern "C" { TCHAR GPackage[] = TEXT("PawnTests"); }

static INT Failures = 0;
static void Expect(bool Condition, const char* What)
{
	if (Condition)
		return;
	++Failures;
	fprintf(stderr, "FAIL: %s\n", What);
}

static bool Near(FLOAT A, FLOAT B, FLOAT Range = 0.1f)
{
	return Abs(A - B) <= Range;
}

template<class T> static T* Make(UObject* Outer = UObject::GetTransientPackage())
{
	return (T*)UObject::StaticConstructObject(T::StaticClass(), Outer);
}

class ATestPawn : public APawn
{
	DECLARE_CLASS(ATestPawn, APawn, CLASS_Transient, PawnTests);
	ATestPawn() {}
};
IMPLEMENT_CLASS(ATestPawn);

class ATestController : public AController
{
	DECLARE_CLASS(ATestController, AController, CLASS_Transient, PawnTests);
	ATestController() {}
};
IMPLEMENT_CLASS(ATestController);

static ALevelInfo* Info;
static ULevel* Level;
static APhysicsVolume* Volume;

template<class T> static T* MakeActor(const FVector& Location)
{
	T* const Actor = Make<T>(Level);
	Actor->Level = Info;
	Actor->XLevel = Level;
	Actor->Region = FPointRegion(Info);
	Actor->PhysicsVolume = Volume;
	Actor->GravityScale = 1;
	Actor->Location = Location;
	Actor->Role = ROLE_Authority;
	Actor->bMovable = 1;
	Actor->DrawScale = 1;
	Actor->DrawScale3D = FVector(1, 1, 1);
	Level->Actors.AddItem(Actor);
	return Actor;
}

static AController* MakeBot(const FVector& Location)
{
	ATestPawn* const Pawn = MakeActor<ATestPawn>(Location);
	Pawn->CollisionRadius = 25;
	Pawn->CollisionHeight = 44;
	Pawn->BaseEyeHeight = 30;
	Pawn->GroundSpeed = 440;
	Pawn->JumpZ = 420;
	Pawn->SightRadius = 5000;
	Pawn->Visibility = 128;
	Pawn->HearingThreshold = 1000;
	Pawn->SoundDampening = 1;
	Pawn->bLOSHearing = 1;
	Pawn->Instigator = Pawn;
	AController* const Bot = MakeActor<ATestController>(Location);
	Bot->Pawn = Pawn;
	Pawn->Controller = Bot;
	return Bot;
}

// The world is free above Z = 0, the ground is solid.
static void MakeGround()
{
	UModel* const Model = Level->Model;
	Model->RootOutside = 1;
	FBspSurf& Surf = Model->Surfs(Model->Surfs.AddZeroed());
	Surf.Plane = FPlane(0, 0, 1, 0);
	Surf.vNormal = Model->Vectors.AddItem(FVector(0, 0, 1));
	FBspNode& Node = Model->Nodes(Model->Nodes.AddZeroed());
	Node.Plane = Surf.Plane;
	Node.NumVertices = 4;
	Node.iFront = Node.iBack = Node.iPlane = Node.iRenderBound = Node.iCollisionBound = INDEX_NONE;
	Node.iLeaf[0] = Node.iLeaf[1] = INDEX_NONE;
}

static void TestList()
{
	AController* const A = MakeBot(FVector(0, 0, 100));
	AController* const B = MakeBot(FVector(0, 0, 100));
	AController* const C = MakeBot(FVector(0, 0, 100));
	A->AddController();
	B->AddController();
	C->AddController();
	Expect(Info->ControllerList == C && C->nextController == B && B->nextController == A && !A->nextController, "the last one is the first of the list");
	B->RemoveController();
	Expect(C->nextController == A, "without the middle one");
	B->RemoveController();
	Expect(Info->ControllerList == C && C->nextController == A, "nothing happens to the others if it is not in the list");
	C->RemoveController();
	A->RemoveController();
	Expect(!Info->ControllerList, "empty");
}

static void TestSight()
{
	AController* const Watcher = MakeBot(FVector(0, 0, 100));
	AController* const Seen = MakeBot(FVector(1000, 0, 100));
	Expect(Watcher->GetViewTarget() == Watcher->Pawn, "looks out of its pawn");
	Expect(Watcher->LineOfSightTo(Seen->Pawn) && Watcher->CanSee(Seen->Pawn), "in front, nothing between");
	Watcher->Rotation = FRotator(0, 32768, 0);
	Expect(Watcher->LineOfSightTo(Seen->Pawn) && !Watcher->CanSee(Seen->Pawn), "behind its back");
	Watcher->Rotation = FRotator(0, 0, 0);
	Seen->Pawn->Visibility = 12;
	Expect(!Watcher->CanSee(Seen->Pawn), "somebody who is hard to see");
	Seen->Pawn->Visibility = 128;
	Seen->Pawn->Location = FVector(1000, 0, -500);
	Expect(!Watcher->LineOfSightTo(Seen->Pawn) && !Watcher->CanSee(Seen->Pawn), "below the ground");
	Expect(!Watcher->LineOfSightTo(NULL), "nobody");

	Info->TimeSeconds = 7;
	Watcher->Enemy = Seen->Pawn;
	Seen->Pawn->Location = FVector(1000, 0, 100);
	Expect(Watcher->LineOfSightTo(Seen->Pawn) && Watcher->LastSeenTime == 7 && Watcher->LastSeenPos == Seen->Pawn->Location && Watcher->bEnemyInfoValid, "remembers where the enemy was");
}

static void TestHearing()
{
	AController* const Listener = MakeBot(FVector(0, 0, 100));
	AController* const Loud = MakeBot(FVector(800, 0, 100));
	const FVector Place = Loud->Pawn->Location;
	Expect(Listener->CanHear(Place, 1, Loud->Pawn), "a noise within reach");
	Expect(!Listener->CanHear(Place, 0.5f, Loud->Pawn), "a quiet one");
	Expect(!Listener->CanHear(FVector(800, 0, -100), 1, Loud->Pawn), "through the ground");
	Listener->Pawn->bMuffledHearing = 1;
	Listener->bUsePlayerHearing = 1;
	Expect(!Listener->CanHear(Place, 1, Loud->Pawn), "players listen for themselves");

	APawn* const Pawn = Loud->Pawn;
	Level->TimeSeconds = 10;
	Pawn->MakeNoise(1);
	Expect(Pawn->noise1time == 10 && Pawn->noise1loudness == 1 && Pawn->noise1spot == Place && Pawn->noise2time == 0, "the first noise");
	Level->TimeSeconds = 10.1f;
	Pawn->MakeNoise(1);
	Expect(Pawn->noise1time == 10 && Pawn->noise2time == 0, "the same again is not heard");
	Pawn->Location.X += 200;
	Pawn->MakeNoise(1);
	Expect(Near(Pawn->noise2time, 10.1f, 0.001f) && Pawn->noise1time == 10, "but from another place it is");
}

// Follows the body until it is at the height of the goal again.
static FVector Landing(const FVector& Start, const FVector& Velocity, FLOAT Height)
{
	const FLOAT Gravity = Volume->Gravity.Z;
	const FLOAT Time = (-Velocity.Z - appSqrt(Velocity.Z * Velocity.Z + 2 * Gravity * (Height - Start.Z))) / Gravity;
	return FVector(Start.X + Velocity.X * Time, Start.Y + Velocity.Y * Time, Height);
}

static void TestJumps()
{
	APawn* const Pawn = MakeBot(FVector(0, 0, 100))->Pawn;
	for (const FVector& Goal : {FVector(300, 0, 100), FVector(200, 200, 40), FVector(-250, 100, 160)})
	{
		const FVector Speed = Pawn->SuggestJumpVelocity(Goal, 440, 0), Place = Landing(Pawn->Location, Speed, Goal.Z);
		Expect(Near(Place.X, Goal.X, 1) && Near(Place.Y, Goal.Y, 1), "a jump lands at its goal");
		Expect(Speed.Z <= Pawn->JumpZ && Speed.Size2D() <= Pawn->GroundSpeed + 0.1f, "with the strength of the pawn");
	}
	const FVector Up = Pawn->SuggestJumpVelocity(FVector(0, 0, 300), 440, 0);
	Expect(Up == FVector(0, 0, 420), "straight up");
	const FVector Thrown = Pawn->SuggestFallVelocity(FVector(600, 0, 100), FVector(0, 0, 100), 600, 0, 1000, 600);
	const FVector Place = Landing(FVector(0, 0, 100), Thrown, 100);
	Expect(Near(Place.X, 600, 1) && Near(Thrown.X, 600, 1), "something thrown");
}

static void TestReach()
{
	APawn* const Pawn = MakeBot(FVector(0, 0, 45))->Pawn;
	Expect(Pawn->ReachedDestination(FVector(10, 0, 5), NULL) && !Pawn->ReachedDestination(FVector(200, 0, 0), NULL), "arrived at a place");
	APawn* const Other = MakeBot(FVector(40, 0, 45))->Pawn;
	Expect(Pawn->HasReached(Other), "arrived at somebody");
	Other->Location.X = 400;
	Expect(!Pawn->HasReached(Other) && !Pawn->HasReached(NULL), "still on the way");
}

static void TestPlayer()
{
	APlayerController* const Player = MakeActor<APlayerController>(FVector(0, 0, 100));
	AController* const Bot = MakeBot(FVector(500, 0, 100));
	Expect(!Player->LocalPlayerController() && !Player->GetViewport(), "without a window");
	Expect(Player->GetViewTarget() == Player, "looks out of its own eyes");

	Level->URL = FURL(NULL);
	Player->UpdatePlayerURL(TEXT("Name"), TEXT("Ring"));
	Player->UpdatePlayerURL(TEXT("SpectatorOnly"), TEXT(""));
	FString Value;
	Expect(Player->GetPlayerURLOption(TEXT("Name"), Value) && Value == TEXT("Ring"), "an option");
	Expect(Player->GetPlayerURLOption(TEXT("SpectatorOnly"), Value) && Value == TEXT(""), "an option without a value");
	Expect(!Player->GetPlayerURLOption(TEXT("Team"), Value) && Value == TEXT(""), "an option that is missing");
	Player->ClearPlayerURL(TEXT("name=Other"));
	Expect(!Player->GetPlayerURLOption(TEXT("Name"), Value) && Player->GetPlayerURLOption(TEXT("SpectatorOnly"), Value), "only one is cleared");
	Player->ClearPlayerURL(TEXT(""));
	Expect(!Level->URL.Op.Num(), "all are cleared");

	APawn* const Body = Bot->Pawn;
	Player->Pawn = Body;
	Player->RotationRate = FRotator(4096, 0, 0);
	Body->Physics = PHYS_Walking;
	Player->TurnPawnToView(5000, 1000, 0);
	Expect(Body->Rotation == FRotator(0, 1000, 0), "a body on the ground stays upright");
	Body->Physics = PHYS_Flying;
	Player->TurnPawnToView(10000, 0, 0);
	Expect(Body->Rotation.Pitch == 8192, "in the air it bends");
	Player->TurnPawnToView(50000, 0, 0);
	Expect(Body->Rotation.Pitch == 65536 - 8192, "down as well");
	Player->TurnPawnToView(3000, 0, 512);
	Expect(Body->Rotation == FRotator(3000, 0, 512), "a small angle as it is");
	Player->Pawn = NULL;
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
	GMem.Init(65536);
	GEngineMem.Init(65536);
	Level = Make<ULevel>();
	Level->Model = new(Level) UModel(NULL, 1);
	UGameEngine* const Engine = Make<UGameEngine>();
	UEngine::GEngine = Engine;
	Level->Engine = Engine;
	Engine->Cylinder = Make<UPrimitive>();
	Info = Make<ALevelInfo>();
	Info->Level = Info;
	Info->XLevel = Level;
	Info->Region = FPointRegion(Info);
	Info->TimeDilation = 1;
	Info->NetMode = NM_DedicatedServer;
	Level->Actors.AddItem(Info);
	Volume = Make<APhysicsVolume>(Level);
	Volume->Gravity = FVector(0, 0, -950);
	((APhysicsVolume*)APhysicsVolume::StaticClass()->GetDefaultActor())->Gravity = Volume->Gravity;
	((AActor*)ATestPawn::StaticClass()->GetDefaultActor())->CollisionHeight = 44;
	MakeGround();

	TestList();
	TestSight();
	TestHearing();
	TestJumps();
	TestReach();
	TestPlayer();

	printf("%s\n", Failures ? "FAILED" : "PASS");
	fflush(NULL);
	_exit(Failures != 0);
}
