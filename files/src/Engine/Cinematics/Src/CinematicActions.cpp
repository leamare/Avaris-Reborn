// The actions of a filmed scene and what can happen during them.
//
// OpenUT2k4 by GloriousEggroll and contributors (https://github.com/GloriousEggroll/OpenUT2k4, MIT License)
// was used as closest reference implementation.
#include "Engine.h"

IMPLEMENT_CLASS(AInterpolationPoint);
IMPLEMENT_CLASS(UMatObject);
IMPLEMENT_CLASS(UMeshObject);
IMPLEMENT_CLASS(UMatAction);
IMPLEMENT_CLASS(UActionMoveCamera);
IMPLEMENT_CLASS(UActionPause);
IMPLEMENT_CLASS(UActionAttachCameraToBone);
IMPLEMENT_CLASS(UMatSubAction);
IMPLEMENT_CLASS(USubActionCameraShake);
IMPLEMENT_CLASS(USubActionFade);
IMPLEMENT_CLASS(USubActionFOV);
IMPLEMENT_CLASS(USubActionGameSpeed);
IMPLEMENT_CLASS(USubActionOrientation);
IMPLEMENT_CLASS(USubActionSceneSpeed);
IMPLEMENT_CLASS(USubActionTrigger);

// Changes in the editor.

void AInterpolationPoint::PostEditChange()
{
	Super::PostEditChange();
	GMatineeTools.RefreshPaths();
}

void AInterpolationPoint::PostEditMove()
{
	Super::PostEditMove();
	GMatineeTools.RefreshPaths();
}

void UMatAction::PostEditChange()
{
	Super::PostEditChange();
	GMatineeTools.RefreshPaths();
}

void UMatSubAction::PostEditChange()
{
	Super::PostEditChange();
	GMatineeTools.RefreshPaths();
}

// Levels can name actors that were deleted.

template<class T> static void ForgetDeleted(T*& Actor)
{
	if (Actor && Actor->bDeleteMe)
		Actor = NULL;
}

void UMatAction::PostLoad()
{
	Super::PostLoad();
	ForgetDeleted(IntPoint);
}

void USubActionOrientation::PostLoad()
{
	Super::PostLoad();
	ForgetDeleted(CamOrientation.LookAt);
}

// Beginning and end.

UBOOL UMatAction::Update(FLOAT ScenePct, ASceneManager* Scene)
{
	if (Status != SASTATUS_Running)
	{
		if (ScenePct > PctStarting)
		{
			eventBeginAction(Scene);
			Status = SASTATUS_Running;
		}
		return 1;
	}
	if (ScenePct <= PctEnding)
		return 1;
	eventEndAction(Scene);
	Status = SASTATUS_Expired;
	return 0;
}

UBOOL UMatSubAction::Update(FLOAT ScenePct, ASceneManager* Scene)
{
	switch (Status)
	{
	case SASTATUS_Ending:
		Status = SASTATUS_Expired;
		return 0;
	case SASTATUS_Running:
		if (ScenePct > PctEnding)
		{
			eventEndSubAction(Scene);
			Status = SASTATUS_Ending;
		}
		return 1;
	default:
		if (ScenePct > PctStarting)
		{
			eventBeginSubAction(Scene);
			Status = SASTATUS_Running;
		}
		return 1;
	}
}

UBOOL UMatSubAction::IsRunning()
{
	return Status == SASTATUS_Running || Status == SASTATUS_Ending;
}

FLOAT UMatSubAction::GetShare(FLOAT ScenePct) const
{
	if (Status == SASTATUS_Ending || PctDuration <= 0)
		return 1.f;
	return Clamp((ScenePct - PctStarting) / PctDuration, 0.0001f, 1.f);
}

FLOAT UMatSubAction::GetValue(FRange& Range, FLOAT Present, FLOAT ScenePct) const
{
	if (!Range.Min)
		Range.Min = Present;
	return Range.Min + (Range.Max - Range.Min) * GetShare(ScenePct);
}

// What each step does.

UBOOL USubActionTrigger::Update(FLOAT ScenePct, ASceneManager* Scene)
{
	const UBOOL bGoesOn = Super::Update(ScenePct, Scene);
	if (bGoesOn && IsRunning())
		Scene->eventTriggerEvent(EventName, Scene->Viewer, Scene->OldPawn, 0);
	return bGoesOn;
}

UBOOL USubActionFOV::Update(FLOAT ScenePct, ASceneManager* Scene)
{
	const UBOOL bGoesOn = Super::Update(ScenePct, Scene);
	APlayerController* const Player = Cast<APlayerController>(Scene->Viewer);
	if (bGoesOn && IsRunning() && Player)
		Player->FovAngle = GetValue(FOV, Player->FovAngle, ScenePct);
	return bGoesOn;
}

UBOOL USubActionCameraShake::Update(FLOAT ScenePct, ASceneManager* Scene)
{
	const UBOOL bGoesOn = Super::Update(ScenePct, Scene);
	if (bGoesOn && IsRunning())
		Scene->CameraShake += Shake.GetRand();
	return bGoesOn;
}

// The scene keeps the orientation, so this is over at once.
UBOOL USubActionOrientation::Update(FLOAT ScenePct, ASceneManager* Scene)
{
	const UBOOL bGoesOn = Super::Update(ScenePct, Scene);
	if (!bGoesOn || !IsRunning())
		return bGoesOn;
	Scene->ChangeOrientation(CamOrientation);
	Status = SASTATUS_Expired;
	return 0;
}

// In the editor the scene looks for the orientation itself.
UBOOL USubActionOrientation::IsRunning()
{
	return !GIsEditor && Super::IsRunning();
}

UBOOL USubActionGameSpeed::Update(FLOAT ScenePct, ASceneManager* Scene)
{
	const UBOOL bGoesOn = Super::Update(ScenePct, Scene);
	if (bGoesOn && IsRunning())
		Scene->Level->TimeDilation = GetValue(GameSpeed, Scene->Level->TimeDilation, ScenePct);
	return bGoesOn;
}

UBOOL USubActionSceneSpeed::Update(FLOAT ScenePct, ASceneManager* Scene)
{
	const UBOOL bGoesOn = Super::Update(ScenePct, Scene);
	if (bGoesOn && IsRunning())
		Scene->SceneSpeed = GetValue(SceneSpeed, Scene->SceneSpeed, ScenePct);
	return bGoesOn;
}

UBOOL USubActionFade::Update(FLOAT ScenePct, ASceneManager* Scene)
{
	const UBOOL bGoesOn = Super::Update(ScenePct, Scene);
	APlayerController* const Player = Cast<APlayerController>(Scene->Viewer);
	UScreenFlash* const Flash = Player ? Cast<UScreenFlash>(Player->ScreenFlash) : NULL;
	if (bGoesOn && IsRunning() && Flash)
	{
		const FLOAT Share = GetShare(ScenePct);
		Flash->FlashFog = FadeColor;
		Flash->FlashScale.X = bFadeOut ? 1.f - Share : Share;
	}
	return bGoesOn;
}

// Texts for the editor.

FString UMatSubAction::GetStatusDesc()
{
	static const TCHAR* const Names[] = { TEXT("Waiting"), TEXT("Running"), TEXT("Ending"), TEXT("Expired") };
	return FString(TEXT("SASTATUS_")) + (Status < ARRAY_COUNT(Names) ? Names[Status] : TEXT("Unknown"));
}

FString UMatSubAction::GetStatString()
{
	return FString::Printf(TEXT("TYPE : %s, Status : %s, Delay : %1.1f, Duration : %1.1f"), *Desc, *GetStatusDesc(), Delay,
		Duration);
}

FString UMatSubAction::DescribeRange(const FRange& Range)
{
	return UMatSubAction::GetStatString() + FString::Printf(TEXT(", Start : %1.1f, End : %1.1f\n"), Range.Min, Range.Max);
}

FString USubActionFOV::GetStatString()			{ return DescribeRange(FOV); }
FString USubActionGameSpeed::GetStatString()	{ return DescribeRange(GameSpeed); }
FString USubActionSceneSpeed::GetStatString()	{ return DescribeRange(SceneSpeed); }
FString USubActionCameraShake::GetStatString()	{ return TEXT(""); }

FString USubActionTrigger::GetStatString()
{
	return Super::GetStatString() + FString::Printf(TEXT(", Event : %s\n"), *EventName);
}

FString USubActionFade::GetStatString()
{
	return Super::GetStatString() + FString::Printf(TEXT(", Fade [%s], Color : %d,%d,%d\n"), bFadeOut ? TEXT("Out") : TEXT("In"),
		FadeColor.R, FadeColor.G, FadeColor.B);
}

FString USubActionOrientation::GetStatString()
{
	FString Text = Super::GetStatString() + TEXT(", Orientation : ") + GMatineeTools.GetOrientationDesc(CamOrientation.CamOrientation);
	if (CamOrientation.CamOrientation == CAMORIENT_LookAtActor)
		Text += FString::Printf(TEXT(", Actor : %s"), CamOrientation.LookAt ? CamOrientation.LookAt->GetName() : TEXT("NULL"));
	return Text + FString::Printf(TEXT(", EaseInTime : %1.1f\n"), CamOrientation.EaseInTime);
}
