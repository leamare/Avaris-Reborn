// The scenes of combos: a scene that is spawned next to a fighter and goes along with them.
//
// OpenUT2k4 by GloriousEggroll and contributors (https://github.com/GloriousEggroll/OpenUT2k4, MIT License)
// was used as closest reference implementation.
#include "Engine.h"
#include "NativeBinding.h"

IMPLEMENT_CLASS(AUCComboSceneManager);
IMPLEMENT_CLASS(AUCCameraActor);

SCRIPT_BODY(AUCComboSceneManager, ReleaseObjects)
SCRIPT_BODY(AUCComboSceneManager, BuildInterpolationPointSamples)

// The scene made its actions itself, so nobody else has them.
void AUCComboSceneManager::ReleaseObjects()
{
	for (INT Index = 0; Index < Actions.Num(); ++Index)
	{
		UMatAction* const Action = Actions(Index);
		if (!Action)
			continue;
		for (INT StepIndex = 0; StepIndex < Action->SubActions.Num(); ++StepIndex)
			delete Action->SubActions(StepIndex);
		Action->SubActions.Empty();
		delete Action;
	}
	Actions.Empty();
	SubActions.Empty();
	CurrentAction = NULL;
}

void AUCComboSceneManager::BuildInterpolationPointSamples()
{
	PreparePath();
}

// The camera can look at the scene itself, so that has to stay with the fighter.
UBOOL AUCComboSceneManager::Tick(FLOAT DeltaTime, ELevelTick TickType)
{
	guard(AUCComboSceneManager::Tick);
	const UBOOL bTicked = Super::Tick(DeltaTime, TickType);
	if (bIsRunning && !bDeleteMe && MoveRelativeTo && !MoveRelativeTo->bDeleteMe)
		GetLevel()->FarMoveActor(this, MoveRelativeTo->Location, 0, 1, 1);
	return bTicked;
	unguard;
}

void AUCComboSceneManager::UpdateViewerLocation(FLOAT ScenePct)
{
	guard(AUCComboSceneManager::UpdateViewerLocation);

	FVector Place = GetLocation(&CurrentAction->SampleLocations, ScenePct);
	if (MoveRelativeTo && Affect == AFFECT_ViewportCamera)
	{
		TotalPositionChange += LastPosition - MoveRelativeTo->Location;
		LastPosition = MoveRelativeTo->Location;
		Place += TotalPositionChange;
	}
	if (!InterpActor)
		return;

	// Walls stop the camera.
	FCheckResult Hit(1.f);
	const FRotator Straight(0, 0, 0);
	if (!GetLevel()->MoveActor(InterpActor, Place - InterpActor->Location, Straight, Hit))
		GetLevel()->MoveActor(InterpActor, Hit.Location - InterpActor->Location, Straight, Hit);

	// Nobody sees a pawn from inside.
	AActor* const Owner = InterpActor->Owner;
	if (Owner && Owner->IsAPlayerController() && ((APlayerController*)Owner)->LocalPlayerController())
		for (APawn* Pawn = GetLevel()->GetLevelInfo()->PawnList; Pawn; Pawn = Pawn->NextPawn)
		{
			const FVector Away = InterpActor->Location - Pawn->Location;
			Pawn->bNoRender = Square(Away.Z) < Square(Pawn->CollisionHeight * Pawn->CameraNoRenderScale)
				&& Away.SizeSquared2D() < Square(Pawn->CollisionRadius * Pawn->CameraNoRenderScale);
		}

	unguard;
}

// Places are kept as distances from the scene. Its points and what the camera looks at are spawned from them later.
void AUCComboSceneManager::CopySceneManager(ASceneManager* Scene)
{
	guard(AUCComboSceneManager::CopySceneManager);

	Affect			= Scene->Affect;
	bLooping		= Scene->bLooping;
	bCinematicView	= Scene->bCinematicView;
	PlayerScriptTag	= Scene->PlayerScriptTag;
	NextSceneTag	= Scene->NextSceneTag;

	for (INT Index = 0; Index < Scene->Actions.Num(); ++Index)
	{
		UMatAction* const Action = Scene->Actions(Index);
		if (!Action)
			continue;
		if (Action->IntPoint)
		{
			UMatAction* const Copy = (UMatAction*)StaticConstructObject(Action->GetClass(), GetOuter(), NAME_None, 0, Action);
			Copy->IntPoint = NULL;
			Actions.AddItem(Copy);

			FRelativePositionRotation& Point = IPSpawnPositions(IPSpawnPositions.AddZeroed());
			Point.RelativeLocation = Action->IntPoint->Location - Location;
			Point.RelativeRotation = Action->IntPoint->Rotation - Rotation;
		}

		for (INT StepIndex = 0; StepIndex < Action->SubActions.Num(); ++StepIndex)
		{
			const USubActionOrientation* const Turn = Cast<USubActionOrientation>(Action->SubActions(StepIndex));
			AActor* const Target = Turn && Turn->CamOrientation.bLookAtByTag ? Turn->CamOrientation.LookAt : NULL;
			if (!Target || Target->Tag == NAME_None)
				continue;
			UBOOL bKnown = 0;
			for (INT Known = 0; Known < ActorSpawnPositions.Num(); ++Known)
				bKnown |= ActorSpawnPositions(Known).ActorTag == Target->Tag;
			if (bKnown)
				continue;
			FRelativePositionRotation& Spawned = ActorSpawnPositions(ActorSpawnPositions.AddZeroed());
			Spawned.ActorClass = Target->GetClass();
			Spawned.ActorTag = Target->Tag;
			Spawned.RelativeLocation = Target->Location - Location;
			Spawned.RelativeRotation = Target->Rotation - Rotation;
		}
	}
	if (!Actions.Num())
		debugf(NAME_Warning, TEXT("The scene %s has no action with a point"), Scene->GetName());

	unguard;
}
