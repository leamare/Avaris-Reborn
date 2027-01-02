// Filmed scenes: their parts, their player, and what the mouse does to their ways in the views.
#include "MatineeWork.h"
#include "ClassExport.h"

#include <algorithm>

#include "CinematicPreview.h"
#include "EditModes.h"
#include "LineDrawing.h"

UNREALED_API FSceneMarks GSceneMarks;

static UBOOL bPlaying = 0;			// The player moves things itself.

/*-----------------------------------------------------------------------------
	What is chosen.
-----------------------------------------------------------------------------*/

std::vector<ASceneManager*> FindScenes()
{
	std::vector<ASceneManager*> Scenes;
	const TArray<AActor*>& Actors = GUnrealEd->Level->Actors;
	for (INT Index = 0; Index < Actors.Num(); ++Index)
		if (ASceneManager* const Scene = Cast<ASceneManager>(Actors(Index)))
			if (!Scene->bDeleteMe)
				Scenes.push_back(Scene);
	return Scenes;
}

// The old editor made parts whose changes could not be undone.
static void MakeUndoable(ASceneManager* Scene)
{
	for (INT Index = 0; Index < Scene->Actions.Num(); ++Index)
	{
		UMatAction* const Action = Scene->Actions(Index);
		if (!Action)
			continue;
		Action->SetFlags(RF_Transactional);
		for (INT Step = 0; Step < Action->SubActions.Num(); ++Step)
			if (Action->SubActions(Step))
				Action->SubActions(Step)->SetFlags(RF_Transactional);
	}
}

ASceneManager* GetCurrentScene()
{
	guard(GetCurrentScene);
	const std::vector<ASceneManager*> Scenes = FindScenes();
	ASceneManager* Scene = NULL;
	for (ASceneManager* const Other : Scenes)
		if (Other == GMatineeTools.GetCurrent())
			Scene = Other;
	if (!Scene)
	{
		ChooseScene(Scenes.empty() ? NULL : Scenes[0]);
		return GMatineeTools.GetCurrent();
	}
	MakeUndoable(Scene);
	// Undo takes parts away.
	UMatAction* const Action = GMatineeTools.GetCurrentAction();
	if (Action ? Scene->Actions.FindItemIndex(Action) == INDEX_NONE : Scene->Actions.Num() != 0)
		GMatineeTools.SetCurrentAction(Scene->GetAction(0));
	else if (Action && (GMatineeTools.GetCurrentSubAction() ? GMatineeTools.GetSubActionIdx(GMatineeTools.GetCurrentSubAction()) == INDEX_NONE : Action->SubActions.Num() != 0))
		GMatineeTools.SetCurrentSubAction(Action->SubActions.Num() ? Action->SubActions(0) : NULL);
	if (GSceneMarks.Handle && Scene->Actions.FindItemIndex(GSceneMarks.Handle) == INDEX_NONE)
		GSceneMarks.Handle = NULL;
	return Scene;
	unguard;
}

void ChooseScene(ASceneManager* Scene)
{
	guard(ChooseScene);
	GSceneMarks.Handle = NULL;
	GSceneMarks.Directions.clear();
	GMatineeTools.SetCurrent(GUnrealEd, GUnrealEd->Level, Scene);
	if (Scene)
	{
		MakeUndoable(Scene);
		Scene->PreparePath();
	}
	unguard;
}

void CheckScene()
{
	guard(CheckScene);
	for (ASceneManager* const Scene : FindScenes())
		if (Scene == GMatineeTools.GetCurrent())
		{
			GetCurrentScene();
			Scene->PreparePath();
			GSceneMarks.bStale = 1;
			return;
		}
	ChooseScene(NULL);
	unguard;
}

void ForgetHandle()
{
	GSceneMarks.Handle = NULL;
}

void NoteSceneChange()
{
	if (!bPlaying)
		GSceneMarks.bStale = 1;
}

std::vector<UClass*> FindPartClasses(UClass* Base)
{
	std::vector<UClass*> Classes;
	for (TObjectIterator<UClass> It; It; ++It)
		if (It->IsChildOf(Base) && !(It->ClassFlags & CLASS_Abstract))
			Classes.push_back(*It);
	std::sort(Classes.begin(), Classes.end(), [](UClass* A, UClass* B) { return appStricmp(A->GetName(), B->GetName()) < 0; });
	return Classes;
}

/*-----------------------------------------------------------------------------
	Changes.
-----------------------------------------------------------------------------*/

namespace
{

// One step for Undo that changes the scene and its chosen action.
class FSceneStep
{
public:
	FSceneStep(const TCHAR* Name, ASceneManager* InScene) : Scene(InScene)
	{
		GUnrealEd->Trans->Begin(Name);
		if (!Scene)
			return;
		Scene->Modify();
		if (UMatAction* const Action = GMatineeTools.GetCurrentAction())
			Action->Modify();
	}
	~FSceneStep()
	{
		GUnrealEd->Trans->End();
		if (Scene)
			Scene->PreparePath();
		GSceneMarks.bStale = 1;
		GUnrealEd->SetChanged(1);
		GUnrealEd->EdCallback(EDC_RedrawAllViewports, 0, 0);
	}

private:
	ASceneManager* const Scene;
};

template<class T> T* MakePart(ASceneManager* Scene, UClass* Class, T* Like = NULL)
{
	return CastChecked<T>(UObject::StaticConstructObject(Class, Scene->GetOuter(), NAME_None, RF_Public | RF_Transactional, Like));
}

UMatAction* CopyAction(ASceneManager* Scene, UMatAction* Action)
{
	UMatAction* const Copy = MakePart<UMatAction>(Scene, Action->GetClass(), Action);
	for (INT Index = 0; Index < Copy->SubActions.Num(); ++Index)
		if (UMatSubAction* const Step = Copy->SubActions(Index))
			Copy->SubActions(Index) = MakePart<UMatSubAction>(Scene, Step->GetClass(), Step);
	return Copy;
}

void InsertAction(ASceneManager* Scene, UMatAction* Action)
{
	const INT Place = GMatineeTools.GetActionIdx(Scene, GMatineeTools.GetCurrentAction()) + 1;
	Scene->Actions.InsertZeroed(Place);
	Scene->Actions(Place) = Action;
	GMatineeTools.SetCurrentAction(Action);
}

APlayerController* GetCamera()
{
	UViewport* const View = GUnrealEd->GetCurrentViewport();
	return View ? View->Actor : NULL;
}

AActor* AddPoint(UClass* Class, const FVector& Place, const FRotator& Direction)
{
	AActor* const Point = GUnrealEd->AddActor(GUnrealEd->Level, Class, Place);
	if (Point)
	{
		Point->Location = Place;
		Point->Rotation = Direction;
		Point->PostEditMove();
	}
	return Point;
}

}

void AddScene()
{
	guard(AddScene);
	const APlayerController* const Camera = GetCamera();
	if (ASceneManager* const Scene = Cast<ASceneManager>(GUnrealEd->AddActor(GUnrealEd->Level, ASceneManager::StaticClass(), Camera ? Camera->Location : FVector(0, 0, 0))))
		ChooseScene(Scene);
	unguard;
}

FString ExportComboScene(const TCHAR* Package, const TCHAR* Class, FString& Problem)
{
	guard(ExportComboScene);
	ASceneManager* const Scene = GetCurrentScene();
	if (!Scene)
		return TEXT("");
	INT Points = 0;
	for (INT Index = 0; Index < Scene->Actions.Num(); ++Index)
	{
		const UMatAction* const Action = Scene->Actions(Index);
		if (!Action)
			continue;
		Points += Action->IntPoint != NULL;
		for (INT Step = 0; Step < Action->SubActions.Num(); ++Step)
		{
			const USubActionOrientation* const Turn = Cast<USubActionOrientation>(Action->SubActions(Step));
			if (Turn && Turn->CamOrientation.CamOrientation == CAMORIENT_LookAtActor && Turn->CamOrientation.LookAt && !Turn->CamOrientation.bLookAtByTag)
				Problem = TEXT("A step looks at an actor of the map, which the class cannot know. With bLookAtByTag it gets one of its own, else the camera looks at the fighter.");
		}
	}
	if (!Points)
	{
		Problem = TEXT("The scene has no action with a point");
		return TEXT("");
	}
	const UBOOL bChanged = GUnrealEd->IsChanged();
	AUCComboSceneManager* const Combo = (AUCComboSceneManager*)GUnrealEd->Level->SpawnActor(AUCComboSceneManager::StaticClass(), NAME_None, Scene->Location, Scene->Rotation);
	if (!Combo)
	{
		Problem = TEXT("There is no place for the scene");
		return TEXT("");
	}
	Combo->CopySceneManager(Scene);
	TArray<FString> Further;
	Further.AddItem(TEXT("IPSpawnPositions"));
	Further.AddItem(TEXT("ActorSpawnPositions"));
	Further.AddItem(TEXT("PathLength"));
	const FString Path = WriteAsClass(Combo, TEXT("UCComboSceneManager"), Package, Class, Further, Problem);
	GUnrealEd->Level->DestroyActor(Combo);
	GUnrealEd->SetChanged(bChanged);
	return Path;
	unguard;
}

void CopyScene()
{
	guard(CopyScene);
	ASceneManager* const Scene = GetCurrentScene();
	if (!Scene)
		return;
	ULevel* const Level = GUnrealEd->Level;
	GUnrealEd->Trans->Begin(TEXT("Duplicate Scene"));
	GUnrealEd->SelectNone(Level, 0);
	GUnrealEd->SelectActor(Level, Scene, 1, 0);
	GUnrealEd->DuplicateSelected(TEXT("Duplicate Scene"), FVector(32, 32, 0));
	ASceneManager* const Copy = Cast<ASceneManager>(GUnrealEd->GetFirstSelected());
	if (Copy && Copy != Scene)
	{
		for (INT Index = 0; Index < Copy->Actions.Num(); ++Index)
			if (Copy->Actions(Index))
				Copy->Actions(Index) = CopyAction(Copy, Copy->Actions(Index));
	}
	GUnrealEd->Trans->End();
	GUnrealEd->NoteSelectionChange(Level);
	if (Copy && Copy != Scene)
		ChooseScene(Copy);
	unguard;
}

void DeleteScene()
{
	guard(DeleteScene);
	ASceneManager* const Scene = GetCurrentScene();
	if (!Scene)
		return;
	ChooseScene(NULL);
	GUnrealEd->Trans->Begin(TEXT("Delete Scene"));
	const UBOOL bLocked = GTools.bSelectionLocked;
	GTools.bSelectionLocked = 0;
	GUnrealEd->SelectNone(GUnrealEd->Level, 0);
	GUnrealEd->SelectActor(GUnrealEd->Level, Scene, 1, 0);
	GUnrealEd->DeleteSelected();
	GTools.bSelectionLocked = bLocked;
	GUnrealEd->Trans->End();
	unguard;
}

void AddAction(UClass* Class)
{
	guard(AddAction);
	ASceneManager* const Scene = GetCurrentScene();
	if (!Scene)
		return;
	const FSceneStep Step(TEXT("New Action"), Scene);
	UMatAction* const Action = MakePart<UMatAction>(Scene, Class);
	// The first one only says where the scene begins.
	Action->Duration = Scene->Actions.Num() ? 1.f : 0.f;
	Action->IntPoint = Cast<AInterpolationPoint>(GUnrealEd->GetFirstSelected());
	InsertAction(Scene, Action);
	unguard;
}

void AddStep(UClass* Class, FLOAT Delay)
{
	guard(AddStep);
	ASceneManager* const Scene = GetCurrentScene();
	UMatAction* const Action = GMatineeTools.GetCurrentAction();
	if (!Scene || !Action)
		return;
	const FSceneStep Change(TEXT("New Step"), Scene);
	UMatSubAction* const Step = MakePart<UMatSubAction>(Scene, Class);
	if (!Step->IsA(USubActionOrientation::StaticClass()) && !Step->IsA(USubActionTrigger::StaticClass()))
		Step->Duration = Clamp(Action->Duration, 0.1f, 1.f);
	Step->Delay = Clamp(Delay, 0.f, Max(Action->Duration - Step->Duration, 0.f));
	if (USubActionFOV* const Lens = Cast<USubActionFOV>(Step))
		Lens->FOV.Max = 60.f;		// None at all would show a single point.
	const INT Place = GMatineeTools.GetSubActionIdx(GMatineeTools.GetCurrentSubAction()) + 1;
	Action->SubActions.InsertZeroed(Place);
	Action->SubActions(Place) = Step;
	GMatineeTools.SetCurrentSubAction(Step);
	unguard;
}

void CopyPart(UBOOL bStep)
{
	guard(CopyPart);
	ASceneManager* const Scene = GetCurrentScene();
	UMatAction* const Action = GMatineeTools.GetCurrentAction();
	UMatSubAction* const Step = GMatineeTools.GetCurrentSubAction();
	if (!Action || (bStep && !Step))
		return;
	const FSceneStep Change(bStep ? TEXT("Duplicate Step") : TEXT("Duplicate Action"), Scene);
	if (!bStep)
	{
		InsertAction(Scene, CopyAction(Scene, Action));
		return;
	}
	UMatSubAction* const Copy = MakePart<UMatSubAction>(Scene, Step->GetClass(), Step);
	const INT Place = GMatineeTools.GetSubActionIdx(Step) + 1;
	Action->SubActions.InsertZeroed(Place);
	Action->SubActions(Place) = Copy;
	GMatineeTools.SetCurrentSubAction(Copy);
	unguard;
}

void DeletePart(UBOOL bStep)
{
	guard(DeletePart);
	ASceneManager* const Scene = GetCurrentScene();
	UMatAction* const Action = GMatineeTools.GetCurrentAction();
	const INT Place = bStep ? GMatineeTools.GetSubActionIdx(GMatineeTools.GetCurrentSubAction()) : GMatineeTools.GetActionIdx(Scene, Action);
	if (!Action || Place == INDEX_NONE)
		return;
	const FSceneStep Change(bStep ? TEXT("Delete Step") : TEXT("Delete Action"), Scene);
	if (bStep)
	{
		Action->SubActions.Remove(Place);
		GMatineeTools.SetCurrentSubAction(Action->SubActions.Num() ? Action->SubActions(Min(Place, Action->SubActions.Num() - 1)) : NULL);
		return;
	}
	Scene->Actions.Remove(Place);
	GMatineeTools.SetCurrentAction(Scene->GetAction(Min(Place, Scene->Actions.Num() - 1)));
	GSceneMarks.Handle = NULL;
	unguard;
}

void MovePart(UBOOL bStep, INT Direction)
{
	guard(MovePart);
	ASceneManager* const Scene = GetCurrentScene();
	UMatAction* const Action = GMatineeTools.GetCurrentAction();
	const INT Place = bStep ? GMatineeTools.GetSubActionIdx(GMatineeTools.GetCurrentSubAction()) : GMatineeTools.GetActionIdx(Scene, Action);
	const INT Count = !Action ? 0 : bStep ? Action->SubActions.Num() : Scene->Actions.Num();
	if (Place == INDEX_NONE || Place + Direction < 0 || Place + Direction >= Count)
		return;
	const FSceneStep Change(bStep ? TEXT("Move Step") : TEXT("Move Action"), Scene);
	if (bStep)
		Exchange(Action->SubActions(Place), Action->SubActions(Place + Direction));
	else
		Exchange(Scene->Actions(Place), Scene->Actions(Place + Direction));
	unguard;
}

AActor* AddScenePoint(UClass* Class)
{
	const APlayerController* const Camera = GetCamera();
	return Camera ? AddPoint(Class, Camera->Location, Camera->Rotation) : NULL;
}

void AddMoveToCamera()
{
	guard(AddMoveToCamera);
	ASceneManager* const Scene = GetCurrentScene();
	if (!Scene)
		return;
	const FSceneStep Change(TEXT("Move to the Camera"), Scene);
	AInterpolationPoint* const Point = Cast<AInterpolationPoint>(AddScenePoint(AInterpolationPoint::StaticClass()));
	if (!Point)
		return;
	UMatAction* const Action = MakePart<UMatAction>(Scene, UActionMoveCamera::StaticClass());
	Action->IntPoint = Point;
	Action->Duration = Scene->Actions.Num() ? 2.f : 0.f;
	InsertAction(Scene, Action);
	unguard;
}

void TakePointToCamera()
{
	guard(TakePointToCamera);
	ASceneManager* const Scene = GetCurrentScene();
	const UMatAction* const Action = GMatineeTools.GetCurrentAction();
	const APlayerController* const Camera = GetCamera();
	if (!Action || !Action->IntPoint || !Camera)
		return;
	const FSceneStep Change(TEXT("Point to the Camera"), Scene);
	AInterpolationPoint* const Point = Action->IntPoint;
	Point->Modify();
	Point->Location = Camera->Location;
	Point->Rotation = Camera->Rotation;
	Point->PostEditMove();
	unguard;
}

void SplitWay(FLOAT Share)
{
	guard(SplitWay);
	ASceneManager* const Scene = GetCurrentScene();
	UMatAction* const To = GMatineeTools.GetCurrentAction();
	UMatAction* const From = To ? GMatineeTools.GetPrevAction(Scene, To) : NULL;
	if (!From || From == To || !From->IntPoint || !To->IntPoint || To->SampleLocations.Num() < 2)
		return;
	Share = Clamp(Share, 0.01f, 0.99f);
	const FSceneStep Change(TEXT("Add Interpolation Point"), Scene);
	From->Modify();

	// Cuts the curve in two that lie on it, after de Casteljau.
	const UBOOL bCurve = GMatineeTools.GetPathStyle(To) == PATHSTYLE_Bezier;
	const FVector Begin = From->IntPoint->Location, End = To->IntPoint->Location;
	const FVector Near = bCurve ? Begin + From->StartControlPoint : Begin + (End - Begin) / 3.f;
	const FVector Far = bCurve ? End + To->EndControlPoint : End - (End - Begin) / 3.f;
	const auto Between = [&](const FVector& A, const FVector& B) { return A + (B - A) * Share; };
	const FVector First = Between(Begin, Near), Middle = Between(Near, Far), Last = Between(Far, End);
	const FVector Left = Between(First, Middle), Right = Between(Middle, Last), Place = Between(Left, Right);

	const FRotator Before = From->IntPoint->Rotation, After = To->IntPoint->Rotation;
	const FRotator Direction(appRound(Lerp((FLOAT)Before.Pitch, (FLOAT)After.Pitch, Share)), appRound(Lerp((FLOAT)Before.Yaw, (FLOAT)After.Yaw, Share)),
		appRound(Lerp((FLOAT)Before.Roll, (FLOAT)After.Roll, Share)));
	AInterpolationPoint* const Point = Cast<AInterpolationPoint>(AddPoint(AInterpolationPoint::StaticClass(), Place, Direction));
	if (!Point)
		return;

	UMatAction* const Added = MakePart<UMatAction>(Scene, To->GetClass(), To);
	Added->IntPoint = Point;
	Added->Comment = TEXT("");
	Added->SubActions.Empty();
	const FLOAT Cut = To->Duration * Share;
	Added->Duration = Cut;
	To->Duration -= Cut;
	for (INT Index = 0; Index < To->SubActions.Num(); ++Index)
	{
		UMatSubAction* const Part = To->SubActions(Index);
		if (!Part)
			continue;
		if (Part->Delay < Cut)
		{
			Added->SubActions.AddItem(Part);
			To->SubActions.Remove(Index--);
			continue;
		}
		Part->Modify();
		Part->Delay -= Cut;
	}
	if (bCurve)
	{
		From->StartControlPoint = First - Begin;
		Added->EndControlPoint = Left - Place;
		Added->StartControlPoint = Right - Place;
		To->EndControlPoint = Last - End;
	}
	const INT Index = Scene->Actions.FindItemIndex(To);
	Scene->Actions.InsertZeroed(Index);
	Scene->Actions(Index) = Added;
	GMatineeTools.SetCurrentAction(Added);
	unguard;
}

UBOOL UUnrealEdEngine::ExecMatinee(const TCHAR* Command, FOutputDevice& Ar)
{
	guard(UUnrealEdEngine::ExecMatinee);
	if (ParseCommand(&Command, TEXT("ADDSCENE")))
		AddScene();
	else if (ParseCommand(&Command, TEXT("ADDPOINT")))
		AddScenePoint(AInterpolationPoint::StaticClass());
	else if (ParseCommand(&Command, TEXT("ADDTARGET")))
		AddScenePoint(ALookTarget::StaticClass());
	else if (ParseCommand(&Command, TEXT("ADDMOVE")))
		AddMoveToCamera();
	else if (ParseCommand(&Command, TEXT("TAKEPOINT")))
		TakePointToCamera();
	else if (ParseCommand(&Command, TEXT("SPLIT")))
		SplitWay(GSceneMarks.ClickedShare);
	else if (ParseCommand(&Command, TEXT("SELECTPOINT")))
	{
		const UMatAction* const Action = GetCurrentScene() ? GMatineeTools.GetCurrentAction() : NULL;
		if (Action && Action->IntPoint)
		{
			SelectNone(Level, 0);
			SelectActor(Level, Action->IntPoint);
		}
	}
	else
		return 0;
	return 1;
	unguard;
}

/*-----------------------------------------------------------------------------
	FScenePlayer.
-----------------------------------------------------------------------------*/

static FRange* FindRange(UMatSubAction* Step)
{
	if (USubActionFOV* const Fov = Cast<USubActionFOV>(Step))
		return &Fov->FOV;
	if (USubActionGameSpeed* const Game = Cast<USubActionGameSpeed>(Step))
		return &Game->GameSpeed;
	if (USubActionSceneSpeed* const Speed = Cast<USubActionSceneSpeed>(Step))
		return &Speed->SceneSpeed;
	return NULL;
}

void FScenePlayer::Begin(UViewport* InView, ASceneManager* InScene)
{
	guard(FScenePlayer::Begin);
	View = InView;
	Scene = InScene;
	Time = 0.f;
	LastShare = -1.f;
	Dilation = 1.f;
	Starts.clear();

	APlayerController* const Camera = View->Actor;
	Camera->FovAngle = Camera->DesiredFOV = 90.f;
	// The one of the class belongs to all of them.
	const APlayerController* const Default = (const APlayerController*)Camera->GetClass()->GetDefaultActor();
	if (!Camera->ScreenFlash || Camera->ScreenFlash == Default->ScreenFlash)
		Camera->ScreenFlash = CastChecked<UScreenFlash>(UObject::StaticConstructObject(UScreenFlash::StaticClass(), Camera));
	Camera->ScreenFlash->FlashScale = FVector(1, 1, 1);
	Camera->ScreenFlash->FlashFog = FVector(0, 0, 0);
	Camera->CameraEffects.Empty();
	const UMatAction* const First = Scene->GetAction(0);
	if (First && First->IntPoint)
	{
		Camera->Location = First->IntPoint->Location;
		Camera->Rotation = First->IntPoint->Rotation;
	}

	bPlaying = 1;
	View->bRenderCinematics = 0;
	Scene->Viewer = Scene->InterpActor = Camera;
	Scene->SceneStarted();
	Scene->bIsRunning = 0;				// The level would play it a second time.
	Scene->SetCurrentTime(0.f);
	bPlaying = 0;
	for (INT Index = 0; Index < Scene->SubActions.Num(); ++Index)
		if (FRange* const Range = FindRange(Scene->SubActions(Index)))
			if (!Range->Min)
				Starts.push_back({ Range, 0.f });
	Update();
	unguard;
}

void FScenePlayer::Update()
{
	guard(FScenePlayer::Update);
	ALevelInfo* const Info = Scene->Level;
	const FLOAT OldDilation = Info->TimeDilation;
	const FLOAT Share = Scene->TotalSceneTime > 0.f ? Time / Scene->TotalSceneTime : 1.f;
	bPlaying = 1;
	Info->TimeDilation = Dilation;
	Scene->Viewer = Scene->InterpActor = View->Actor;
	for (FStart& Start : Starts)
		Start.Range->Min = Start.Begin;

	// What ended since the last time gets its last value. In the game the steps see to that themselves.
	for (INT Index = 0; Index < Scene->SubActions.Num(); ++Index)
	{
		UMatSubAction* const Step = Scene->SubActions(Index);
		if (!Step || Step->PctEnding < LastShare || Step->PctEnding >= Share || (!FindRange(Step) && !Step->IsA(USubActionFade::StaticClass())))
			continue;
		Step->Status = SASTATUS_Running;
		Step->Update(Step->PctEnding, Scene);
	}
	Scene->UpdateViewerFromPct(Share);
	LastShare = Share;

	for (FStart& Start : Starts)
	{
		Start.Begin = Start.Range->Min;
		Start.Range->Min = 0.f;
	}
	Dilation = Info->TimeDilation;
	Info->TimeDilation = OldDilation;
	Scene->Viewer = Scene->InterpActor = NULL;
	bPlaying = 0;
	unguard;
}

void FScenePlayer::Step(FLOAT SceneSeconds)
{
	const FLOAT Seconds = SceneSeconds / Max(Scene->SceneSpeed, 0.01f);
	Scene->RotInterpolator.Tick(Seconds);
	// A player gets over a fade by itself, see ViewFlash in PlayerController. A step that still runs sets it anew.
	UScreenFlash* const Flash = View->Actor->ScreenFlash;
	const FLOAT Less = 0.6f * Min(Seconds, 0.1f);
	Flash->FlashScale.X = Min(Flash->FlashScale.X + Less, 1.f);
	for (INT Color = 0; Color < 3; ++Color)
		Flash->FlashFog.Component(Color) = Max(Flash->FlashFog.Component(Color) - Less, 0.f);
	Time += SceneSeconds;
	Update();
}

enum { STEPS_PER_SECOND = 30, MAX_STEPS = 3000 };

// What a moment looks like depends on all that was before it, so the scene runs there from its beginning.
void FScenePlayer::Seek(UViewport* InView, ASceneManager* InScene, FLOAT Seconds)
{
	guard(FScenePlayer::Seek);
	Begin(InView, InScene);
	const FLOAT End = Clamp(Seconds, 0.f, Scene->TotalSceneTime);
	const INT Count = Clamp(appCeil(End * STEPS_PER_SECOND), 1, (INT)MAX_STEPS);
	for (INT Index = 0; Index < Count && End > 0.f; ++Index)
		Step(End * (Index + 1) / Count - Time);
	unguard;
}

void FScenePlayer::Advance(FLOAT Seconds)
{
	guard(FScenePlayer::Advance);
	if (!Scene)
		return;
	for (FLOAT Rest = Min(Seconds, 0.25f); Rest > 0.f; Rest -= 1.f / STEPS_PER_SECOND)
	{
		const FLOAT Part = Min(Rest, 1.f / STEPS_PER_SECOND) * Dilation * Scene->SceneSpeed;
		Step(Min(Part, Max(Scene->TotalSceneTime - Time, 0.f)));
	}
	unguard;
}

void FScenePlayer::FindDirections(UViewport* InView, ASceneManager* InScene)
{
	guard(FScenePlayer::FindDirections);
	GSceneMarks.Directions.clear();
	Begin(InView, InScene);
	const INT Count = Clamp(appCeil(Scene->TotalSceneTime * STEPS_PER_SECOND), 1, (INT)MAX_STEPS);
	const INT Every = Max(Count / 200, STEPS_PER_SECOND / 6);
	for (INT Index = 0; Index <= Count; ++Index)
	{
		if (Index % Every == 0)
			GSceneMarks.Directions.push_back({ View->Actor->Location, View->Actor->Rotation });
		if (Scene->TotalSceneTime > 0.f && Index < Count)
			Step(Scene->TotalSceneTime * (Index + 1) / Count - Time);
	}
	unguard;
}

void FScenePlayer::Stop()
{
	guard(FScenePlayer::Stop);
	bPlaying = 1;
	CinematicPreview::Stop(GUnrealEd->Level);
	bPlaying = 0;
	Scene = NULL;
	Starts.clear();
	Time = 0.f;
	unguard;
}

/*-----------------------------------------------------------------------------
	The ways in the views.
-----------------------------------------------------------------------------*/

// The way to an action that is to be seen. To the first one there is none, unless it takes time to come from the last one.
static UBOOL HasWay(const ASceneManager* Scene, INT Index)
{
	const UMatAction* const Action = Scene->Actions(Index);
	return Action && Action->SampleLocations.Num() > 1 && (Index > 0 || Action->Duration > 0.f);
}

static UBOOL ShowsWays(const UViewport* View)
{
	return GSceneMarks.bShown && GSceneMarks.bWays && GMatineeTools.GetCurrent() && View->Actor && View->Actor->RendMap != REN_MeshView;
}

struct FHandle
{
	UMatAction*	Action;
	UBOOL		bLeaves;
	FVector		From, Place;
};

// Both ends of the curve that leads to the chosen action.
static std::vector<FHandle> FindHandles()
{
	std::vector<FHandle> Handles;
	UMatAction* const To = GMatineeTools.GetCurrentAction();
	if (!To || GMatineeTools.GetPathStyle(To) != PATHSTYLE_Bezier)
		return Handles;
	UMatAction* const From = GMatineeTools.GetPrevAction(GMatineeTools.GetCurrent(), To);
	if (From && From != To && From->IntPoint)
		Handles.push_back({ From, 1, From->IntPoint->Location, From->IntPoint->Location + From->StartControlPoint });
	if (To->IntPoint)
		Handles.push_back({ To, 0, To->IntPoint->Location, To->IntPoint->Location + To->EndControlPoint });
	return Handles;
}

void DrawSceneMarks(UViewport* View, FCameraSceneNode& Scene, FRenderInterface* RI)
{
	guard(DrawSceneMarks);
	if (!ShowsWays(View))
		return;
	ASceneManager* const Chosen = GetCurrentScene();
	if (!Chosen)
		return;
	{
		FLineBatcher Lines(RI);
		for (INT Index = 0; Index < Chosen->Actions.Num(); ++Index)
		{
			if (!HasWay(Chosen, Index))
				continue;
			const UMatAction* const Action = Chosen->Actions(Index);
			const FColor Color = Action == GMatineeTools.GetCurrentAction() ? FColor(255, 255, 128)
				: Action->Duration == 0.f ? FColor(160, 32, 160) : FColor(255, 255, 255);		// A cut.
			for (INT Place = 1; Place < Action->SampleLocations.Num(); ++Place)
				Lines.DrawLine(Action->SampleLocations(Place - 1), Action->SampleLocations(Place), Color);
		}
		if (GSceneMarks.bDirections)
			for (const FSceneMarks::FView& Look : GSceneMarks.Directions)
			{
				const FCoords Axes = GMath.UnitCoords / Look.Direction;
				const FVector Tip = Look.Place + Axes.XAxis * 48.f;
				Lines.DrawLine(Look.Place, Tip, FColor(90, 200, 255));
				Lines.DrawLine(Tip, Tip - Axes.XAxis * 12.f + Axes.YAxis * 6.f, FColor(90, 200, 255));
				Lines.DrawLine(Tip, Tip - Axes.XAxis * 12.f - Axes.YAxis * 6.f, FColor(90, 200, 255));
			}
	}

	FLineBatcher Lines(RI, 0);
	// The camera as a pyramid.
	const FCoords Axes = GMath.UnitCoords / GSceneMarks.Direction;
	const FLOAT Length = 64.f, Side = Length * appTan(Clamp(GSceneMarks.Angle, 5.f, 150.f) * PI / 360.f);
	FVector Corners[4];
	for (INT Corner = 0; Corner < 4; ++Corner)
	{
		Corners[Corner] = GSceneMarks.Place + Axes.XAxis * Length + Axes.YAxis * (Corner == 1 || Corner == 2 ? Side : -Side) + Axes.ZAxis * (Corner > 1 ? -Side : Side) * 0.5625f;
		Lines.DrawLine(GSceneMarks.Place, Corners[Corner], FColor(80, 230, 150));
	}
	for (INT Corner = 0; Corner < 4; ++Corner)
		Lines.DrawLine(Corners[Corner], Corners[(Corner + 1) % 4], FColor(80, 230, 150));

	for (const FHandle& Handle : FindHandles())
	{
		const UBOOL bChosen = Handle.Action == GSceneMarks.Handle && Handle.bLeaves == GSceneMarks.bLeaves;
		const FColor Color = bChosen ? FColor(128, 230, 128) : FColor(0, 255, 255);
		Lines.DrawLine(Handle.From, Handle.Place, Color);
		const FPlane Point = Scene.Project(Handle.Place);
		if (Point.W <= 0.f)
			continue;
		const FLOAT Width = 8.f / View->SizeX, Height = 8.f / View->SizeY;
		const auto GetPoint = [&](FLOAT X, FLOAT Y) { return Scene.Deproject(FPlane(Point.X + X * Width, Point.Y + Y * Height, Point.Z, Point.W)); };
		for (FLOAT Line = -1.f; Line <= 1.f; Line += 0.25f)
			Lines.DrawLine(GetPoint(-1.f, Line), GetPoint(1.f, Line), Color);
	}
	unguard;
}

// In pixels from the corner of the view. 0 behind the camera.
static UBOOL FindOnScreen(FCameraSceneNode& Scene, const UViewport* View, const FVector& Place, FVector& Result)
{
	const FPlane Point = Scene.Project(Place);
	Result = FVector((Point.X + 1.f) * View->SizeX / 2.f, (1.f - Point.Y) * View->SizeY / 2.f, 0.f);
	return Point.W > 0.f;
}

UBOOL ClickOnHandle(UUnrealEdEngine* Editor, UViewport* View, DWORD Buttons, INT X, INT Y)
{
	guard(ClickOnHandle);
	if (!ShowsWays(View) || !(Buttons & MOUSE_Left) || !GetCurrentScene())
		return 0;
	APlayerController* const Camera = View->Actor;
	FCameraSceneNode Scene(View, &View->RenderTarget, Camera, Camera->Location, Camera->Rotation, Camera->FovAngle);
	for (const FHandle& Handle : FindHandles())
	{
		FVector Place;
		if (!FindOnScreen(Scene, View, Handle.Place, Place) || Abs(Place.X - X) > 7.f || Abs(Place.Y - Y) > 7.f)
			continue;
		Editor->SelectNone(Editor->Level, 1);
		GSceneMarks.Handle = Handle.Action;
		GSceneMarks.bLeaves = Handle.bLeaves;
		return 1;
	}
	return 0;
	unguard;
}

UBOOL ClickOnWay(UUnrealEdEngine* Editor, UViewport* View, DWORD Buttons, INT X, INT Y)
{
	guard(ClickOnWay);
	ASceneManager* const Chosen = ShowsWays(View) ? GetCurrentScene() : NULL;
	if (!Chosen)
		return 0;
	APlayerController* const Camera = View->Actor;
	FCameraSceneNode Scene(View, &View->RenderTarget, Camera, Camera->Location, Camera->Rotation, Camera->FovAngle);
	const FVector Pointer(X, Y, 0);
	FLOAT Nearest = 6.f;
	UMatAction* Found = NULL;
	for (INT Index = 0; Index < Chosen->Actions.Num(); ++Index)
	{
		if (!HasWay(Chosen, Index))
			continue;
		const TArray<FVector>& Places = Chosen->Actions(Index)->SampleLocations;
		FVector Before, Now;
		UBOOL bBefore = FindOnScreen(Scene, View, Places(0), Before);
		for (INT Place = 1; Place < Places.Num(); ++Place)
		{
			const UBOOL bNow = FindOnScreen(Scene, View, Places(Place), Now);
			if (bBefore && bNow)
			{
				const FVector Way = Now - Before;
				const FLOAT Part = Clamp(((Pointer - Before) | Way) / Max(Way.SizeSquared(), 0.01f), 0.f, 1.f);
				const FLOAT Distance = (Before + Way * Part - Pointer).Size();
				if (Distance < Nearest)
				{
					Nearest = Distance;
					Found = Chosen->Actions(Index);
					GSceneMarks.ClickedShare = (Place - 1 + Part) / (Places.Num() - 1);
				}
			}
			Before = Now;
			bBefore = bNow;
		}
	}
	if (!Found)
		return 0;
	GMatineeTools.SetCurrentAction(Found);
	GSceneMarks.bClicked = 1;
	GSceneMarks.Handle = NULL;
	if (Buttons & MOUSE_Right)
		Editor->EdCallback(EDC_RtClickMatScene, 0, 0);
	return 1;
	unguard;
}

static UBOOL bHandleMoves = 0;

UBOOL DragHandle(UUnrealEdEngine* Editor, const FVector& Delta)
{
	guard(DragHandle);
	UMatAction* const Action = GSceneMarks.Handle;
	ASceneManager* const Scene = Action && GSceneMarks.bShown ? GetCurrentScene() : NULL;
	if (!Scene || !GSceneMarks.Handle)
		return 0;
	static FVector Wanted;
	FVector& Offset = GSceneMarks.bLeaves ? Action->StartControlPoint : Action->EndControlPoint;
	FVector& Other = GSceneMarks.bLeaves ? Action->EndControlPoint : Action->StartControlPoint;
	if (!bHandleMoves)
	{
		bHandleMoves = 1;
		Editor->Trans->Begin(TEXT("Move Curve"));
		Action->Modify();
		Wanted = Offset;
	}
	Wanted += Delta;
	const FVector Base = Action->IntPoint ? Action->IntPoint->Location : FVector(0, 0, 0);
	FVector Place = Base + Wanted;
	Editor->Constraints.Snap(Place, FVector(0, 0, 0));
	Offset = Place - Base;
	if (Action->bSmoothCorner)
		Other = Offset * -1.f;
	Scene->PreparePath();
	GSceneMarks.bStale = 1;
	Editor->EdCallback(EDC_RedrawAllViewports, 0, 0);
	return 1;
	unguard;
}

UBOOL EndHandleDrag(UUnrealEdEngine* Editor)
{
	if (!bHandleMoves)
		return 0;
	bHandleMoves = 0;
	Editor->Trans->End();
	return 1;
}
