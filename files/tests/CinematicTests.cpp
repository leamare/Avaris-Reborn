// Filmed scenes without a level: the ways of the camera, the times of the steps and scenes that are not complete.
#include "Engine.h"
#include "FConfigCacheIni.h"
#include "Messages.h"
#include "SystemFiles.h"

#include <stdio.h>

extern "C" { TCHAR GPackage[] = TEXT("CinematicTests"); }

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

static UActionMoveCamera* AddMove(ASceneManager* Scene, const FVector& Place, FLOAT Seconds, BYTE Style = PATHSTYLE_Linear)
{
	UActionMoveCamera* const Move = Make<UActionMoveCamera>();
	Move->IntPoint = Make<AInterpolationPoint>();
	Move->IntPoint->Location = Place;
	Move->Duration = Seconds;
	Move->PathStyle = Style;
	Scene->Actions.AddItem(Move);
	return Move;
}

static bool Near(const FVector& A, const FVector& B)	{ return (A - B).Size() < 0.01f; }
static bool Near(FLOAT A, FLOAT B)						{ return Abs(A - B) < 0.001f; }

static void TestEasing()
{
	FEasing Easing;
	Expect(Easing.GetValue() == 1.f, "nothing to ease yet");
	Easing.Start(2.f);
	Expect(Easing.GetValue() == 0.f, "the beginning");
	Easing.Tick(0.5f);
	Expect(Near(Easing.GetValue(), 0.125f), "a quarter of the time");
	Easing.Tick(0.5f);
	Expect(Near(Easing.GetValue(), 0.5f), "half of the time");
	Easing.Tick(0.5f);
	Expect(Near(Easing.GetValue(), 0.875f), "three quarters of the time");
	Easing.Start(0.f);
	Expect(Easing.GetValue() == 1.f, "at once");
	Easing.Start(1.f);
	Easing.Tick(5.f);
	Expect(Easing.GetValue() == 1.f, "after the end");
}

static void TestPaths()
{
	ASceneManager* const Scene = Make<ASceneManager>();
	UActionMoveCamera* const First = AddMove(Scene, FVector(0, 0, 0), 0);
	UActionMoveCamera* const Line = AddMove(Scene, FVector(300, 0, 0), 2);
	UActionMoveCamera* const Curve = AddMove(Scene, FVector(300, 300, 0), 2, PATHSTYLE_Bezier);
	Line->StartControlPoint = FVector(300, 0, 0);
	Curve->EndControlPoint = FVector(300, 0, 0);
	Curve->bConstantPathVelocity = 1;
	Curve->PathVelocity = 100;
	Scene->PreparePath();
	Expect(First->SampleLocations.Num() == 100 && Scene->SampleLocations.Num() == 300, "places along the ways");
	Expect(Near(First->SampleLocations(0), FVector(300, 300, 0)) && Near(First->SampleLocations(99), FVector(0, 0, 0)), "the first comes from the last");
	Expect(Near(Line->SampleLocations(33), FVector(100, 0, 0)) && Near(Line->PathLength, 300.f), "a straight way");
	const FVector Middle = (Curve->SampleLocations(49) + Curve->SampleLocations(50)) / 2;
	Expect(Abs(Middle.X - 525.f) < 0.5f && Abs(Middle.Y - 150.f) < 0.5f, "a curve");
	Expect(Curve->PathLength > 500 && Near(Curve->Duration, Curve->PathLength / 100.f), "constant velocity");

	Scene->InterpActor = Line->IntPoint;
	Curve->bConstantPathVelocity = 0;
	Curve->Duration = 2;
	Scene->SetSceneStartTime();
	Expect(Scene->GetTotalSceneTime() == 4.f && Near(Line->PctEnding, 0.5f) && Near(Curve->PctStarting, 0.5f), "shares of the scene");
	Scene->CurrentAction = Line;
	Expect(Near(Scene->GetLocation(&Line->SampleLocations, 0.25f), FVector(150, 0, 0)), "half of the way");
	Expect(Near(Scene->GetLocation(&Line->SampleLocations, 0.9f), FVector(300, 0, 0)), "never beyond the end");

	Curve->IntPoint = NULL;
	Scene->PreparePath();
	Expect(!Curve->SampleLocations.Num() && !First->SampleLocations.Num() && Line->SampleLocations.Num() == 100, "a point is missing");
	Expect(Near(Scene->GetLocation(&Curve->SampleLocations, 0.7f), Line->IntPoint->Location), "without a way the camera stays");
}

static void TestIncomplete()
{
	ASceneManager* const Scene = Make<ASceneManager>();
	Scene->PreparePath();
	Scene->SetSceneStartTime();
	Scene->UpdateViewerFromPct(0.5f);
	Expect(!Scene->CurrentAction && !GMatineeTools.GetPrevAction(Scene, NULL), "a scene without actions");
	UActionMoveCamera* const Only = AddMove(Scene, FVector(5, 6, 7), 0);
	Scene->PreparePath();
	Scene->SetSceneStartTime();
	Expect(!Only->SampleLocations.Num() && Only->PctStarting == 0.f && Only->PctEnding == 0.f, "one action that takes no time");
	Expect(GMatineeTools.GetPrevAction(Scene, Only) == Only, "the one before the only one");
}

static void TestSteps()
{
	ASceneManager* const Scene = Make<ASceneManager>();
	APlayerController* const Player = Make<APlayerController>();
	Scene->Viewer = Player;
	Player->ScreenFlash = Make<UScreenFlash>();
	Player->FovAngle = 80;
	UActionMoveCamera* const Move = AddMove(Scene, FVector(0, 0, 0), 10);
	USubActionFOV* const Fov = Make<USubActionFOV>();
	Fov->Delay = 2;
	Fov->Duration = 4;
	Fov->FOV = FRange(0, 40);
	USubActionFade* const Fade = Make<USubActionFade>();
	Fade->Duration = 5;
	Fade->bFadeOut = 1;
	Move->SubActions.AddItem(Fov);
	Move->SubActions.AddItem(Fade);
	Scene->SetSceneStartTime();
	Expect(Scene->SubActions.Num() == 2 && Near(Fov->PctStarting, 0.2f) && Near(Fov->PctEnding, 0.6f), "times of the steps");

	const auto Play = [&](FLOAT Share)
	{
		for (INT Index = 0; Index < Scene->SubActions.Num(); ++Index)
			if (Scene->SubActions(Index)->Status != SASTATUS_Expired)
				Scene->SubActions(Index)->Update(Share, Scene);
	};
	Play(0.1f);
	Expect(Fov->Status == SASTATUS_Waiting && Player->FovAngle == 80 && Near(Player->ScreenFlash->FlashScale.X, 0.8f), "before the step");
	Play(0.4f);
	Expect(Fov->Status == SASTATUS_Running && Near(Player->FovAngle, 60.f), "from the present value");
	Play(0.7f);
	Expect(Fov->Status == SASTATUS_Ending && Player->FovAngle == 40 && Player->ScreenFlash->FlashScale.X == 0.f, "the last value");
	Play(0.8f);
	Expect(Fov->Status == SASTATUS_Expired && Fade->Status == SASTATUS_Expired, "over");
	Scene->SetCurrentTime(3);
	Expect(Fov->Status == SASTATUS_Running && Fade->Status == SASTATUS_Running, "back again");

	USubActionFOV* const Moment = Make<USubActionFOV>();
	Moment->FOV = FRange(50, 90);
	Moment->Status = SASTATUS_Running;
	Moment->Update(0.f, Scene);
	Expect(Player->FovAngle == 90, "a step without duration");
	Expect(Fov->GetStatString() == TEXT("TYPE : , Status : SASTATUS_Running, Delay : 2.0, Duration : 4.0, Start : 80.0, End : 40.0\n")
		|| Fov->Desc.Len(), "a description");
}

int main()
{
	static FSystemFileManager Files;
	static FConsoleErrors Errors;
	static FConsoleMessages Messages;
	GIsStarted = 1;
	appInit(TEXT("Avaris"), TEXT("Test -NOHOMEDIR"), GNull, &Errors, &Messages, &Files, FConfigCacheIni::Factory, 0);
	GIsScriptable = 0;

	TestEasing();
	TestPaths();
	TestIncomplete();
	TestSteps();

	printf("%s\n", Failures ? "FAILED" : "PASS");
	fflush(NULL);
	_exit(Failures != 0);
}
