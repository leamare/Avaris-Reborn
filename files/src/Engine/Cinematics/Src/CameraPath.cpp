// The way of the camera through a filmed scene and what it looks at.
//
// OpenUT2k4 by GloriousEggroll and contributors (https://github.com/GloriousEggroll/OpenUT2k4, MIT License)
// was used as closest reference implementation.
#include "Engine.h"

FLOAT SampleCurve(const FVector* Points, INT Count, TArray<FVector>& Places)
{
	FLOAT Length = 0;
	FVector Before = Points[0];
	for (INT Index = 0; Index < Count; ++Index)
	{
		const FLOAT T = Count > 1 ? (FLOAT)Index / (Count - 1) : 0.f, Rest = 1.f - T;
		const FVector Place = Points[0] * (Rest * Rest * Rest) + Points[1] * (3.f * Rest * Rest * T)
			+ Points[2] * (3.f * Rest * T * T) + Points[3] * (T * T * T);
		Length += (Place - Before).Size();
		Before = Place;
		Places.AddItem(Place);
	}
	return Length;
}

// An action leads from the point of the one before to its own. The first one comes from the last one.
void ASceneManager::BuildPath(INT Index)
{
	UMatAction* const To = Actions(Index);
	UMatAction* const From = Actions(Index > 0 ? Index - 1 : Actions.Num() - 1);
	To->SampleLocations.Empty();
	if (!From || From == To || !From->IntPoint || !To->IntPoint)
		return;

	const FVector Begin = From->IntPoint->Location, End = To->IntPoint->Location;
	FVector Points[4] = { Begin, Begin + (End - Begin) / 3.f, End - (End - Begin) / 3.f, End };
	if (GMatineeTools.GetPathStyle(To) == PATHSTYLE_Bezier)
	{
		Points[1] = Begin + From->StartControlPoint;
		Points[2] = End + To->EndControlPoint;
	}
	To->PathLength = SampleCurve(Points, FMatineeTools::NUM_SAMPLE_POINTS, To->SampleLocations);
}

void ASceneManager::PreparePath()
{
	guard(ASceneManager::PreparePath);

	SampleLocations.Empty();
	for (INT Index = 0; Index < Actions.Num(); ++Index)
	{
		UMatAction* const Action = Actions(Index);
		if (!Action)
			continue;
		BuildPath(Index);
		for (INT Place = 0; Place < Action->SampleLocations.Num(); ++Place)
			SampleLocations.AddItem(Action->SampleLocations(Place));
		if (Action->bConstantPathVelocity && Action->PathVelocity)
			Action->Duration = Action->PathLength / Action->PathVelocity;
	}
	if (GIsEditor)
		SetSceneStartTime();
	++GMatineeTools.Revision;

	unguard;
}

FLOAT ASceneManager::ShareOfAction(FLOAT ScenePct)
{
	if (!CurrentAction)
		CurrentAction = FindAction(ScenePct);
	if (!CurrentAction)
		return 0;
	const FLOAT Passed = ScenePct - CurrentAction->PctStarting;
	return Clamp(CurrentAction->PctDuration ? Passed / CurrentAction->PctDuration : Passed, 0.0001f, 1.f);
}

FVector ASceneManager::GetLocation(TArray<FVector>* Places, FLOAT ScenePct)
{
	guard(ASceneManager::GetLocation);

	const AActor* const Moved = FindMoved();
	if (!Moved)
		return Location;
	const INT Last = Places->Num() - 1;
	if (Last < 0)
		return Moved->Location;
	const FLOAT Position = Last * ShareOfAction(ScenePct);
	const INT Index = Min(appFloor(Position), Last);
	const FVector& Place = (*Places)(Index);
	return Place + ((*Places)(Min(Index + 1, Last)) - Place) * (Position - Index);

	unguard;
}

void ASceneManager::UpdateViewerLocation(FLOAT ScenePct)
{
	if (InterpActor && !CurrentAction->bSetsLocation)
		GetLevel()->FarMoveActor(InterpActor, GetLocation(&CurrentAction->SampleLocations, ScenePct), 0, 1, 1);
}

void ASceneManager::UpdateViewerRotation(FLOAT ScenePct)
{
	if (InterpActor && !CurrentAction->bSetsRotation)
	{
		FCheckResult Hit(1.f);
		GetLevel()->MoveActor(InterpActor, FVector(0, 0, 0), FindRotation(ScenePct), Hit);
	}
}

void ASceneManager::ChangeOrientation(const FOrientation& New)
{
	if (const AActor* const Moved = FindMoved())
	{
		CamOrientation = New;
		CamOrientation.StartingRotation = Moved->Rotation;
		RotInterpolator.Start(CamOrientation.EaseInTime);
	}
}

// The orientation at any time, for the editor. In the game the step itself sets it.
void ASceneManager::ChooseOrientation(FLOAT ScenePct)
{
	const USubActionOrientation* Latest = NULL;
	for (INT Index = 0; Index < SubActions.Num(); ++Index)
	{
		const USubActionOrientation* const Turn = Cast<USubActionOrientation>(SubActions(Index));
		if (Turn && Turn->PctStarting < ScenePct)
			Latest = Turn;
	}
	if ((Latest ? Latest->CamOrientation.MA : 0) == PrevOrientation.MA)
		return;
	if (Latest)
		PrevOrientation = Latest->CamOrientation;
	else
	{
		PrevOrientation.MA = 0;
		PrevOrientation.CamOrientation = CAMORIENT_None;
		PrevOrientation.EaseInTime = 0;
	}
	ChangeOrientation(PrevOrientation);
}

// Where the way goes. From one place to the next the direction changes evenly, also into the next action.
// The last action does not look ahead to the first one.
FVector ASceneManager::DirectionOfPath(UMatAction* Action, FLOAT Share)
{
	const TArray<FVector>& Places = Action->SampleLocations;
	const INT Last = Places.Num() - 1;
	if (Last < 1)
		return FVector(0, 0, 0);
	const FLOAT Position = Last * Share;
	const INT Index = Min(appFloor(Position), Last - 1);
	const FVector Now = Places(Index + 1) - Places(Index);
	FVector Then = Now;
	if (Index + 2 <= Last)
		Then = Places(Index + 2) - Places(Index + 1);
	else if (const UMatAction* const Next = GetAction(Actions.FindItemIndex(Action) + 1))
		if (Next->SampleLocations.Num() > 1)
			Then = Next->SampleLocations(1) - Next->SampleLocations(0);
	return Now + (Then - Now) * (Position - Index);
}

static FVector InFloats(const FRotator& Turn)
{
	return FVector(Turn.Pitch, Turn.Yaw, Turn.Roll);
}

static void TurnOtherWay(FLOAT& Angle)
{
	Angle += Angle < 0 ? 65535.f : -65535.f;
}

FRotator ASceneManager::FindRotation(FLOAT ScenePct)
{
	guard(ASceneManager::FindRotation);

	if (GIsEditor)
		ChooseOrientation(ScenePct);
	// The bone turns the camera.
	if (CurrentAction->IsA(UActionAttachCameraToBone::StaticClass()))
		CamOrientation.CamOrientation = CAMORIENT_None;

	const FLOAT Share = ShareOfAction(ScenePct);
	FVector Wanted = InFloats(InterpActor->Rotation);
	switch (CamOrientation.CamOrientation)
	{
	case CAMORIENT_FacePath:
	{
		const FVector Direction = DirectionOfPath(CurrentAction, Share);
		if (!Direction.IsZero())
			Wanted = InFloats(Direction.Rotation());
		break;
	}
	case CAMORIENT_LookAtActor:
		if (CamOrientation.LookAt)
			Wanted = InFloats((CamOrientation.LookAt->Location + CamOrientation.LookAtOffset - InterpActor->Location).Rotation());
		break;
	case CAMORIENT_Interpolate:
	{
		const UMatAction* const Before = GMatineeTools.GetPrevAction(this, CurrentAction);
		if (Before && Before->IntPoint && CurrentAction->IntPoint)
		{
			const FVector From = InFloats(Before->IntPoint->Rotation);
			Wanted = From + (InFloats(CurrentAction->IntPoint->Rotation) - From) * Share;
		}
		break;
	}
	}

	const FVector Start = InFloats(CamOrientation.StartingRotation);
	FVector Turn = Wanted - Start;
	if (CamOrientation.bReversePitch)
		TurnOtherWay(Turn.X);
	if (CamOrientation.bReverseYaw)
		TurnOtherWay(Turn.Y);
	if (CamOrientation.bReverseRoll)
		TurnOtherWay(Turn.Z);
	const FVector Result = Start + Turn * RotInterpolator.GetValue() + CameraShake;
	return FRotator((INT)Result.X, (INT)Result.Y, (INT)Result.Z);

	unguard;
}
