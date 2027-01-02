// Shows in the editor how the pawns of a scene move.
//
// OpenUT2k4 by GloriousEggroll and contributors (https://github.com/GloriousEggroll/OpenUT2k4, MIT License)
// was used as closest reference implementation.
#include "Engine.h"
#include "CinematicPreview.h"

namespace
{

// An animation, and when a trigger of the scene starts it.
struct FCue
{
	FLOAT	Start;
	FName	Sequence;
	FLOAT	Rate, FirstFrame;
};

struct FPlayer
{
	AActor*			Pawn;			// Is drawn as a wireframe meanwhile.
	AActor*			Double;
	UMesh*			Mesh;
	TArray<FCue>	Cues;
};

TArray<FPlayer>	Players;
ASceneManager*	Shown = NULL;

ULodMeshInstance* GetInstance(AActor* Actor)
{
	return (ULodMeshInstance*)Actor->Mesh->MeshGetInstance(Actor);
}

UBOOL IsIn(ULevel* Level, AActor* Actor)
{
	return Level->Actors.FindItemIndex(Actor) != INDEX_NONE;
}

// When the scene sends the event. Without a trigger it counts as sent at the beginning.
FLOAT FindTime(ASceneManager* Scene, FName Event)
{
	FLOAT Time = 0;
	for (INT Index = 0; Index < Scene->SubActions.Num(); ++Index)
	{
		const USubActionTrigger* const Trigger = Cast<USubActionTrigger>(Scene->SubActions(Index));
		if (Trigger && Trigger->EventName == Event)
			Time = Trigger->PctStarting;
	}
	return Time;
}

// The list of actions of a scripted sequence. Only an animation that waits for an event can be placed in time, and only until
// the sequence waits for a timer.
void ReadCues(ASceneManager* Scene, AActor* Sequence, TArray<FCue>& Cues)
{
	FArray* List = NULL;
	INT ElementSize = 0;
	if (!Sequence->FindArrayProperty(TEXT("Actions"), &List, &ElementSize) || ElementSize != sizeof(UObject*))
		return;

	FName Event = NAME_None;
	FCue Cue = { 0, NAME_None, 0, 0 };
	for (INT Index = 0; Index < List->Num(); ++Index)
	{
		UObject* const Action = ((UObject**)List->GetData())[Index];
		if (!Action)
			continue;
		const FString Kind = Action->GetClass()->GetName();
		if (Kind == TEXT("Action_WAITFORTIMER"))
			return;
		if (Kind == TEXT("Action_WAITFOREVENT"))
			Action->FindFNameProperty(TEXT("ExternalEvent"), &Event);
		if (Kind != TEXT("Action_PLAYANIM") || Event == NAME_None)
			continue;
		Action->FindFNameProperty(TEXT("BaseAnim"), &Cue.Sequence);
		Action->FindFloatProperty(TEXT("AnimRate"), &Cue.Rate);
		Action->FindFloatProperty(TEXT("StartFrame"), &Cue.FirstFrame);
		if (Cue.Sequence == NAME_None)
			continue;
		Cue.Start = FindTime(Scene, Event);
		Cues.AddItem(Cue);
		Event = NAME_None;
	}
}

AActor* SpawnDouble(ULevel* Level, AActor* Pawn)
{
	// The editor does not save actors of this class with the level.
	AActor* const Double = Level->SpawnActor(AMatDemoActor::StaticClass());
	if (!Double)
		return NULL;
	Double->Mesh = Pawn->Mesh;
	Double->DrawType = Pawn->DrawType;
	Double->DrawScale = Pawn->DrawScale;
	Double->DrawScale3D = Pawn->DrawScale3D;
	Double->AmbientGlow = Pawn->AmbientGlow;
	Double->Rotation = Pawn->Rotation;
	Level->FarMoveActor(Double, Pawn->Location);
	return Double;
}

void Clear(ULevel* Level)
{
	for (INT Index = 0; Index < Players.Num(); ++Index)
	{
		const FPlayer& Player = Players(Index);
		if (IsIn(Level, Player.Double))
		{
			Player.Double->bHiddenEd = 1;
			Level->EditorDestroyActor(Player.Double);
		}
		if (IsIn(Level, Player.Pawn) && Player.Pawn->Mesh && Player.Pawn->Mesh->IsA(ULodMesh::StaticClass()))
			GetInstance(Player.Pawn)->bForceWireframe = 0;
	}
	Players.Empty();
	Shown = NULL;
}

void Build(ASceneManager* Scene)
{
	ULevel* const Level = Scene->GetLevel();
	TArray<AActor*> Pawns, Sequences;
	for (INT Index = 0; Index < Level->Actors.Num(); ++Index)
	{
		AActor* const Actor = Level->Actors(Index);
		if (!Actor || Actor->bDeleteMe)
			continue;
		const APawn* const Pawn = Cast<APawn>(Actor);
		if (Pawn && Pawn->AIScriptTag != NAME_None && Pawn->Mesh && Pawn->Mesh->IsA(ULodMesh::StaticClass()))
			Pawns.AddItem(Actor);
		else if (Actor->IsA(AAIScript::StaticClass()) && FString(Actor->GetClass()->GetName()) == TEXT("UnrealScriptedSequence"))
			Sequences.AddItem(Actor);
	}

	for (INT Index = 0; Index < Pawns.Num(); ++Index)
	{
		TArray<FCue> Cues;
		for (INT Script = 0; Script < Sequences.Num(); ++Script)
			if (Sequences(Script)->Tag == ((APawn*)Pawns(Index))->AIScriptTag)
				ReadCues(Scene, Sequences(Script), Cues);
		AActor* const Double = Cues.Num() ? SpawnDouble(Level, Pawns(Index)) : NULL;
		if (!Double)
			continue;
		FPlayer& Player = Players(Players.AddZeroed());
		Player.Pawn = Pawns(Index);
		Player.Double = Double;
		Player.Mesh = Pawns(Index)->Mesh;
		Player.Cues = Cues;
		GetInstance(Player.Pawn)->bForceWireframe = 1;
	}
	Shown = Scene;
}

// The level can be changed or replaced at any time.
UBOOL IsUpToDate(ASceneManager* Scene)
{
	if (Shown != Scene)
		return 0;
	for (INT Index = 0; Index < Players.Num(); ++Index)
	{
		const FPlayer& Player = Players(Index);
		if (!IsIn(Scene->GetLevel(), Player.Pawn) || !IsIn(Scene->GetLevel(), Player.Double) || Player.Pawn->Mesh != Player.Mesh)
			return 0;
	}
	return 1;
}

// The latest animation at this time, or the pose of the mesh before the first one. After its end the last frame stays.
void Pose(const FPlayer& Player, FLOAT ScenePct, FLOAT TotalTime)
{
	const FCue* Latest = NULL;
	for (INT Index = 0; Index < Player.Cues.Num(); ++Index)
		if (Player.Cues(Index).Start < ScenePct && (!Latest || Player.Cues(Index).Start > Latest->Start))
			Latest = &Player.Cues(Index);

	ULodMeshInstance* const Instance = GetInstance(Player.Double);
	if (Player.Mesh->IsA(USkeletalMesh::StaticClass()))
		((USkeletalMeshInstance*)Instance)->bForceRefpose = !Latest;
	if (!Latest)
		return;

	const HMeshAnim Sequence = Instance->GetAnimNamed(Latest->Sequence);
	const FLOAT Frames = Sequence ? Instance->AnimGetFrameCount(Sequence) : 1.f;
	const FLOAT Rate = Latest->Rate * (Sequence ? Instance->AnimGetRate(Sequence) : 1.f);
	const FLOAT Frame = Latest->FirstFrame + (ScenePct - Latest->Start) * TotalTime * Rate;
	Instance->PlayAnim(0, Latest->Sequence, 0, 0, 0);
	Instance->FreezeAnimAt(Frame <= Max(Frames, Latest->FirstFrame) ? Frame : Frames - 1.f, 0);
}

}

void CinematicPreview::Stop(ULevel* Level)
{
	guard(CinematicPreview::Stop);
	if (Shown)
		Clear(Level);
	unguard;
}

void CinematicPreview::Update(ASceneManager* Scene, FLOAT ScenePct)
{
	guard(CinematicPreview::Update);
	if (!IsUpToDate(Scene))
	{
		Clear(Scene->GetLevel());
		Build(Scene);
	}
	for (INT Index = 0; Index < Players.Num(); ++Index)
		Pose(Players(Index), ScenePct, Scene->TotalSceneTime);
	unguard;
}
