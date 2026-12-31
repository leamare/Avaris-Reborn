// Movement without a level: steps, corners, turning, falling, projectiles and movers.
#include "Engine.h"
#include "FConfigCacheIni.h"
#include "Messages.h"
#include "Movement.h"
#include "SystemFiles.h"

#include <stdio.h>
#include <unistd.h>

extern "C" { TCHAR GPackage[] = TEXT("PhysicsTests"); }

static INT Failures = 0;
static void Expect(bool Condition, const char* What)
{
	if (Condition)
		return;
	++Failures;
	fprintf(stderr, "FAIL: %s\n", What);
}

static bool Near(FLOAT A, FLOAT B, FLOAT Tolerance = 0.01f)	{ return Abs(A - B) < Tolerance; }

template<class T> static T* Make(UObject* Outer = UObject::GetTransientPackage())
{
	return (T*)UObject::StaticConstructObject(T::StaticClass(), Outer);
}

static ALevelInfo* Info;
static ULevel* Level;

static APhysicsVolume* Volume;

template<class T> static T* MakeActor()
{
	T* Actor = Make<T>();
	Actor->Level = Info;
	Actor->XLevel = Level;
	Actor->Region.Zone = Info;
	Actor->PhysicsVolume = Volume;
	Actor->GravityScale = 1;
	Actor->bIgnoreOutOfWorld = 1;
	Actor->bMovable = 1;
	return Actor;
}

static void TestSteps()
{
	Expect(Movement::NextStep(0.02f) == 0.02f && Near(Movement::NextStep(0.08f), 0.04f, 1.e-5f) && Movement::NextStep(1) == 0.05f, "parts of a frame");
	FVector Fast(300, 400, 0);
	Movement::LimitLength(Fast, 50);
	Expect(Near(Fast.X, 30) && Near(Fast.Y, 40), "limit of a length");
	Expect(Near(Movement::Along(FVector(10, 5, 0), FVector(-1, 0, 0)).X, 0), "way along a wall");
}

static void TestCorners()
{
	// A sharp corner of two walls: only up or down is left.
	FVector Delta(10, 0, 4);
	AActor::TwoWallAdjust(FVector(1, 0, 0), Delta, FVector(0, -1, 0), FVector(-1, 0, 0), 0.5f);
	Expect(Near(Delta.X, 0) && Near(Delta.Y, 0) && Near(Abs(Delta.Z), 2), "along the edge of a corner");

	// A wide corner that leads back: stop.
	Delta = FVector(10, 0, 0);
	AActor::TwoWallAdjust(FVector(0, 1, 0), Delta, FVector(-0.6f, -0.8f, 0), FVector(-0.8f, -0.6f, 0), 0);
	Expect(Delta.IsZero(), "does not go back");

	Expect(AActor::IsAcrossStair(FVector(-1, 0, 0), 0) && !AActor::IsAcrossStair(FVector(0, 0, 1), 0), "side of a stair");
}

static void TestTurning()
{
	ATriggers* Actor = MakeActor<ATriggers>();
	Actor->bRotateToDesired = 1;
	Expect(Actor->TurnAngle(1000, 64536, 500) == 500 && Actor->TurnAngle(64536, 1000, 5000) == 1000, "shorter way over zero");
	Actor->bFixedRotationDir = 1;
	Expect(Actor->TurnAngle(1000, 500, 5000) == 6000 && Actor->TurnAngle(1000, 500, -5000) == 500, "fixed direction");
	Actor->bRotateToDesired = 0;
	Expect(Actor->TurnAngle(65000, 0, 1000) == 464, "endless turning");

	const FRotator Slope = Actor->FindSlopeRotation(FVector(-0.6f, 0, 0.8f), FRotator(0, 0, 0));
	Expect(Near(Slope.Pitch, 6712, 60) && Slope.Yaw == 0, "lies on a slope");
	Expect(Actor->FindSlopeRotation(FVector(0, 0, 1), FRotator(500, 7, 900)) == FRotator(0, 7, 0), "lies on the ground");
}

static void TestFall()
{
	// Whatever the length of the frames is, the way must be nearly the same.
	for (FLOAT Frame : { 0.01f, 0.025f, 0.1f })
	{
		ATriggers* Actor = MakeActor<ATriggers>();
		Actor->Physics = PHYS_Falling;
		Actor->Velocity = FVector(100, 0, 500);
		for (INT Index = appRound(1.f / Frame); Index > 0; --Index)
			Actor->performPhysics(Frame);
		Expect(Near(Actor->Location.X, 100, 0.5f) && Near(Actor->Location.Z, 0, 1.f) && Near(Actor->Velocity.Z, -500, 1.f), "way of a fall");
	}
	ATriggers* Actor = MakeActor<ATriggers>();
	Actor->Physics = PHYS_Falling;
	for (INT Index = 0; Index < 200; ++Index)
		Actor->performPhysics(0.05f);
	Expect(Near(Actor->Velocity.Z, -2500, 1.f), "terminal velocity");
}

static void TestLandingTime()
{
	ATriggers* Actor = MakeActor<ATriggers>();
	Expect(Near(Actor->GetLandingTime(FVector(0, 0, 500), FVector(0, 0, 0), FVector(0, 0, 0), 0), 1), "time of a fall");
	Expect(Near(Actor->GetLandingTime(FVector(0, 0, 0), FVector(0, 0, 0), FVector(0, 0, 500), 0), 1), "time of a throw");
	Actor->GravityScale = 0;
	Expect(Actor->GetLandingTime(FVector(0, 0, 500), FVector(0, 0, 0), FVector(0, 0, 0), 0) == -1, "never lands without gravity");
	Expect(Near(Actor->GetLandingTime(FVector(0, 0, 500), FVector(0, 0, 0), FVector(0, 0, -250), 0), 2), "constant speed without gravity");
}

static void TestProjectile()
{
	AProjectile* Rocket = MakeActor<AProjectile>();
	Rocket->Physics = PHYS_Projectile;
	Rocket->Velocity = FVector(100, 0, 0);
	Rocket->Acceleration = FVector(1000, 0, 0);
	Rocket->MaxSpeed = 300;
	for (INT Index = 0; Index < 10; ++Index)
		Rocket->performPhysics(0.1f);
	Expect(Near(Rocket->Velocity.X, 300) && Near(Rocket->Location.X, 290, 0.5f), "speed limit of a projectile");
}

static void TestMover()
{
	AMover* Door = MakeActor<AMover>();
	Door->Physics = PHYS_MovingBrush;
	Door->MoverGlideType = MV_GlideByTime;
	Door->KeyPos[1] = FVector(0, 0, 100);
	Door->KeyRot[1] = FRotator(0, 1000, 0);
	Door->KeyNum = 1;
	Door->PhysRate = 1;
	Door->bInterpolating = 1;
	Door->performPhysics(0.25f);
	Expect(Near(Door->Location.Z, 15.625f) && Near(Door->Velocity.Z, 62.5f), "starts slowly");
	Door->performPhysics(0.25f);
	Expect(Near(Door->Location.Z, 50) && Door->Rotation.Yaw == 500, "half of the way");
	Door->performPhysics(2);
	Expect(Near(Door->Location.Z, 100) && Door->Rotation.Yaw == 1000 && !Door->bInterpolating, "stands at the key");
	Door->performPhysics(0.1f);
	Expect(Near(Door->Location.Z, 100) && Door->Velocity.IsZero(), "stays there");

	// A key number beyond the last key must not read behind the array.
	Door->KeyNum = 255;
	Door->PhysAlpha = 0;
	Door->bInterpolating = 1;
	Door->performPhysics(2);
	Expect(Door->Location == Door->OldPos + (Door->BasePos + Door->KeyPos[ARRAY_COUNT(Door->KeyPos) - 1] - Door->OldPos), "wrong key number");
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
	Info->TimeDilation = 1;
	Level = Make<ULevel>();
	Level->Model = new(Level) UModel(NULL, 1);
	Level->Actors.AddItem(Info);
	Info->Level = Info;
	Info->XLevel = Level;
	Volume = Make<ADefaultPhysicsVolume>();
	Volume->Gravity = FVector(0, 0, -1000);
	Volume->TerminalVelocity = 2500;
	Volume->Level = Info;
	Info->PhysicsVolume = Volume;
	Info->KillZ = -100000;
	TestSteps();
	TestCorners();
	TestTurning();
	TestFall();
	TestLandingTime();
	TestProjectile();
	TestMover();

	printf("%s\n", Failures ? "FAILED" : "PASS");
	fflush(NULL);
	_exit(Failures != 0);
}
