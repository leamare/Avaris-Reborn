// Plays a filmed scene.
//
// OpenUT2k4 by GloriousEggroll and contributors (https://github.com/GloriousEggroll/OpenUT2k4, MIT License)
// was used as closest reference implementation.
#include "Engine.h"
#include "CinematicPreview.h"
#include "NativeBinding.h"

IMPLEMENT_CLASS(ASceneManager);
IMPLEMENT_CLASS(ALookTarget);
IMPLEMENT_CLASS(AMatDemoActor);

SCRIPT_BODY(ASceneManager, GetTotalSceneTime)

// A share is never quite 0, so that what begins with the scene has begun.
static const FLOAT kFirstShare = 0.0001f;

void ASceneManager::PostBeginPlay()
{
	guard(ASceneManager::PostBeginPlay);
	Super::PostBeginPlay();
	PreparePath();
	unguard;
}

void ASceneManager::PostEditChange()
{
	guard(ASceneManager::PostEditChange);
	Super::PostEditChange();
	PreparePath();
	unguard;
}

void ASceneManager::CheckForErrors()
{
	guard(ASceneManager::CheckForErrors);
	for (INT Index = 0; Index < Actions.Num(); ++Index)
		if (!Actions(Index) || !Actions(Index)->IntPoint)
			GWarn->MapCheck_Add(MCTYPE_ERROR, this, TEXT("Action found with NULL InterpolationPoint"));
	unguard;
}

FLOAT ASceneManager::GetTotalSceneTime()
{
	FLOAT Seconds = 0;
	for (INT Index = 0; Index < Actions.Num(); ++Index)
		if (Actions(Index))
			Seconds += Actions(Index)->Duration;
	return Seconds;
}

// A scene that takes no time is over as soon as its clock runs.
FLOAT ASceneManager::ShareOfScene(FLOAT Seconds) const
{
	if (TotalSceneTime > 0)
		return Seconds / TotalSceneTime;
	return Seconds > 0 ? 2.f : 0.f;
}

// What the scene moves. Without anything else that is who watches it.
AActor* ASceneManager::FindMoved()
{
	if (!InterpActor)
		InterpActor = Viewer;
	return InterpActor;
}

void ASceneManager::SetSceneStartTime()
{
	guard(ASceneManager::SetSceneStartTime);

	TotalSceneTime = GetTotalSceneTime();
	if (!GIsEditor)
		CurrentTime = 0;

	SubActions.Empty();
	FLOAT Begin = 0;
	for (INT Index = 0; Index < Actions.Num(); ++Index)
	{
		UMatAction* const Action = Actions(Index);
		if (!Action)
			continue;
		Action->PctStarting = ShareOfScene(Begin);
		Action->PctEnding = ShareOfScene(Begin + Action->Duration);
		Action->PctDuration = Action->PctEnding - Action->PctStarting;

		for (INT StepIndex = 0; StepIndex < Action->SubActions.Num(); ++StepIndex)
		{
			UMatSubAction* const Step = Action->SubActions(StepIndex);
			if (!Step)
				continue;
			Step->Status = SASTATUS_Waiting;
			Step->PctStarting = ShareOfScene(Begin + Step->Delay);
			Step->PctEnding = ShareOfScene(Begin + Step->Delay + Step->Duration);
			Step->PctDuration = Step->PctEnding - Step->PctStarting;

			if (USubActionOrientation* const Turn = Cast<USubActionOrientation>(Step))
			{
				FOrientation& Orientation = Turn->CamOrientation;
				Orientation.MA = appPointerIndex(Step);
				Orientation.PctInStart = Step->PctStarting;
				Orientation.PctInDuration = ShareOfScene(Orientation.EaseInTime);
				Orientation.PctInEnd = Orientation.PctInStart + Orientation.PctInDuration;
			}
			SubActions.AddItem(Step);
		}
		Begin += Action->Duration;
	}

	unguard;
}

// The scene of a cinematic view is drawn with bars above and below.
void ASceneManager::ShowCinematicView(UBOOL bShow)
{
	APlayerController* const Player = Cast<APlayerController>(Viewer);
	if (UViewport* const Viewport = bCinematicView && Player ? Cast<UViewport>(Player->Player) : NULL)
		Viewport->bRenderCinematics = bShow;
}

// A combo hides the pawns that the camera is in.
void ASceneManager::ShowPawns()
{
	AActor* const Owner = InterpActor ? InterpActor->Owner : NULL;
	if (Owner && Owner->IsAPlayerController() && ((APlayerController*)Owner)->LocalPlayerController())
		for (APawn* Pawn = GetLevel()->GetLevelInfo()->PawnList; Pawn; Pawn = Pawn->NextPawn)
			Pawn->bNoRender = 0;
}

void ASceneManager::SceneStarted()
{
	guard(ASceneManager::SceneStarted);

	bIsRunning = 1;
	SetSceneStartTime();
	eventSceneStarted();

	SceneSpeed = 1.f;
	CurrentAction = NULL;
	FOrientation None;
	None.CamOrientation = CAMORIENT_None;
	None.bLookAtByTag = 0;
	None.LookAtTag = NAME_None;
	None.PctInStart = None.PctInEnd = None.PctInDuration = 0;
	ChangeOrientation(None);
	ShowCinematicView(1);

	unguard;
}

void ASceneManager::SceneEnded()
{
	guard(ASceneManager::SceneEnded);

	bIsRunning = bIsSceneStarted = 0;
	PrevOrientation.MA = 0;
	ShowPawns();
	eventSceneEnded();
	SampleLocations.Empty();
	ShowCinematicView(0);

	unguard;
}

UBOOL ASceneManager::Tick(FLOAT DeltaTime, ELevelTick TickType)
{
	guard(ASceneManager::Tick);
	FUNC_CLOCK(MatTick, GStats.DWORDStats(GEngineStats.STATS_Matinee_TickCycles));

	const UBOOL bTicked = Super::Tick(DeltaTime, TickType);
	if (!bIsRunning)
		return bTicked;

	if (!bIsSceneStarted)
	{
		// The script of SceneStarted sets bIsSceneStarted.
		SceneStarted();
		AActor* const Moved = FindMoved();
		UMatAction* const First = GetAction(0);
		if (Moved && Moved->bInterpolating && First && First->IntPoint)
		{
			// A player starts from where their camera is.
			if (Moved->IsAPlayerController())
				GetLevel()->FarMoveActor(Moved, ((APlayerController*)Moved)->CurrentCameraLocation, 0, 1, 1);
			FCheckResult Hit(1.f);
			GetLevel()->MoveActor(Moved, First->IntPoint->Location - Moved->Location, First->IntPoint->Rotation, Hit);
		}
	}
	else
	{
		RotInterpolator.Tick(DeltaTime);
		CurrentTime += DeltaTime * SceneSpeed;
	}

	PctSceneComplete = ShareOfScene(CurrentTime);
	if (PctSceneComplete > 1.f)
	{
		// The last steps end, too.
		UpdateViewerFromPct(PctSceneComplete);
		SceneEnded();
		const FName Next = NextSceneTag != NAME_None ? NextSceneTag : bLooping ? Tag : FName(NAME_None);
		if (Next != NAME_None)
			eventTriggerEvent(Next, Viewer, OldPawn, 0);
	}
	else if (InterpActor && InterpActor->bInterpolating)
	{
		const FVector From = InterpActor->Location;
		UpdateViewerFromPct(PctSceneComplete);
		if (DeltaTime > 0 && InterpActor)
			InterpActor->Velocity = (InterpActor->Location - From) / DeltaTime;
	}
	return 1;

	unguard;
}

UMatAction* ASceneManager::FindAction(FLOAT ScenePct)
{
	UMatAction* Last = NULL;
	for (INT Index = 0; Index < Actions.Num(); ++Index)
		if (Actions(Index))
		{
			Last = Actions(Index);
			if (Last->PctEnding >= ScenePct)
				break;
		}
	return Last;
}

void ASceneManager::UpdateViewerFromPct(FLOAT ScenePct)
{
	guard(ASceneManager::UpdateViewerFromPct);

	ScenePct = Clamp(ScenePct, kFirstShare, 100.f);

	// When the scene is over the camera stays, only the action and the steps still learn about it.
	const UBOOL bGoesOn = GIsEditor || ScenePct <= 1.f;

	if (CurrentAction)
		CurrentAction->Update(ScenePct, this);
	if (bGoesOn)
	{
		CurrentAction = FindAction(ScenePct);
		if (CurrentAction)
			UpdateViewerLocation(ScenePct);
	}

	CameraShake = FVector(0, 0, 0);
	if (GIsEditor)
		RefreshSteps(ScenePct);
	for (INT Index = 0; Index < SubActions.Num(); ++Index)
		if (SubActions(Index) && SubActions(Index)->Status != SASTATUS_Expired)
			SubActions(Index)->Update(ScenePct, this);

	if (bGoesOn && CurrentAction)
		UpdateViewerRotation(ScenePct);
	if (GIsEditor)
		CinematicPreview::Update(this, ScenePct);

	unguard;
}

// The editor can jump to any time, so the steps cannot count on having been updated before.
void ASceneManager::RefreshSteps(FLOAT ScenePct)
{
	for (INT Index = 0; Index < Actions.Num(); ++Index)
		for (INT StepIndex = 0; Actions(Index) && StepIndex < Actions(Index)->SubActions.Num(); ++StepIndex)
			if (UMatSubAction* const Step = Actions(Index)->SubActions(StepIndex))
				Step->Status = ScenePct < Step->PctStarting ? SASTATUS_Waiting
					: ScenePct > Step->PctEnding ? SASTATUS_Expired : SASTATUS_Running;
}

void ASceneManager::SetCurrentTime(FLOAT Seconds)
{
	CurrentTime = Seconds;
	PrevOrientation.MA = 0;
	RefreshSteps(ShareOfScene(Seconds));
}
