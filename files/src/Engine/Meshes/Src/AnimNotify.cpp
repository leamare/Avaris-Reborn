// What happens at certain moments of a movement: effects, calls of scripts, parts of a cinematic.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "Engine.h"

IMPLEMENT_CLASS(UAnimNotify);
IMPLEMENT_CLASS(UAnimNotify_Effect);
IMPLEMENT_CLASS(UAnimNotify_DestroyEffect);
IMPLEMENT_CLASS(UAnimNotify_Sound);
IMPLEMENT_CLASS(UAnimNotify_Script);
IMPLEMENT_CLASS(UAnimNotify_Scripted);
IMPLEMENT_CLASS(UAnimNotify_MatSubAction);

void UAnimNotify::PostEditChange()
{
	++Revision;
}

void UAnimNotify_Effect::Notify(UMeshInstance* Instance, AActor* Owner)
{
	guard(UAnimNotify_Effect::Notify);
	if (!EffectClass)
		return;
	USkeletalMeshInstance* const Skeleton = Cast<USkeletalMeshInstance>(Instance);
	const UBOOL bAttach = Attach && Skeleton && Bone != NAME_None;
	FVector Location = Owner->Location;
	FRotator Rotation = Owner->Rotation;
	if (Bone == NAME_None || (Skeleton && !Attach))
	{
		// Relative to the actor, or to where the bone is now.
		FCoords Base = GMath.UnitCoords * Owner->Rotation;
		if (Bone != NAME_None)
		{
			const FCoords Coords = Skeleton->GetBoneCoords(Skeleton->MatchRefBone(Bone));
			Location = Coords.Origin;
			Base = Coords.Inverse();
		}
		Location += OffsetLocation.TransformVectorBy(Base);
		Rotation = (GMath.UnitCoords / OffsetRotation * Base).OrthoRotation();
	}
	AActor* const Effect = Owner->GetLevel()->SpawnActor(EffectClass, NAME_None, Location, Rotation, NULL,
		GIsEditor ? IGNORE_SPAWN_Collision : 0, 0, Owner);
	if (!Effect)
		return;
	if (Tag != NAME_None)
		Effect->Tag = Tag;
	Effect->DrawScale = DrawScale;
	Effect->DrawScale3D = DrawScale3D;
	if (bAttach)
	{
		Owner->AttachToBone(Effect, Bone);
		Effect->RelativeLocation = OffsetLocation;
		Effect->RelativeRotation = OffsetRotation;
	}
	// The browser removes it when the movement starts again.
	if (GIsEditor)
		LastSpawnedEffect = Effect;
	unguard;
}

void UAnimNotify_DestroyEffect::Notify(UMeshInstance* Instance, AActor* Owner)
{
	guard(UAnimNotify_DestroyEffect::Notify);
	if (DestroyTag == NAME_None)
		return;
	ULevel* const Level = Owner->GetLevel();
	for (INT Index = Level->Actors.Num() - 1; Index >= 0; --Index)
	{
		AActor* const Actor = Level->Actors.IsValidIndex(Index) ? Level->Actors(Index) : NULL;
		if (!Actor || Actor->Owner != Owner || Actor->Tag != DestroyTag)
			continue;
		AEmitter* const Emitter = bExpireParticles ? Cast<AEmitter>(Actor) : NULL;
		if (Emitter)
			Emitter->Kill();
		else
			Level->DestroyActor(Actor);
	}
	unguard;
}

// The sounds of UC2 are played by scripts, no movement has one of these.
void UAnimNotify_Sound::Notify(UMeshInstance* Instance, AActor* Owner)
{
	if (GIsEditor && Sound != NAME_None)
		debugf(TEXT("%s: %s is not played"), GetName(), *Sound);
}

void UAnimNotify_Script::Notify(UMeshInstance* Instance, AActor* Owner)
{
	guard(UAnimNotify_Script::Notify);
	if (NotifyName == NAME_None)
		return;
	if (GIsEditor)
	{
		debugf(TEXT("%s: %s is only called in the game"), GetName(), *NotifyName);
		return;
	}
	UFunction* const Function = Owner->FindFunction(NotifyName);
	if (!Function)
		return;
	if (!(Function->FunctionFlags & FUNC_Delegate))
	{
		Owner->ProcessEvent(Function, NULL);
		return;
	}
	UDelegateProperty* const Property = FindField<UDelegateProperty>(Owner->GetClass(), *FString::Printf(TEXT("__%s__Delegate"), *NotifyName));
	if (Property)
		Owner->ProcessDelegate(NotifyName, (FScriptDelegate*)((BYTE*)Owner + Property->Offset), NULL);
	unguard;
}

void UAnimNotify_Scripted::Notify(UMeshInstance* Instance, AActor* Owner)
{
	guard(UAnimNotify_Scripted::Notify);
	if (GIsEditor)
		debugf(TEXT("%s is only called in the game"), GetName());
	else
		eventNotify(Owner);
	unguard;
}

// Joins the cinematic that is running.
void UAnimNotify_MatSubAction::Notify(UMeshInstance* Instance, AActor* Owner)
{
	guard(UAnimNotify_MatSubAction::Notify);
	if (GIsEditor || !SubAction)
		return;
	const TTransArray<AActor*>& Actors = Owner->GetLevel()->Actors;
	for (INT Index = 0; Index < Actors.Num(); ++Index)
	{
		ASceneManager* const Scene = Actors(Index) && !Actors(Index)->bDeleteMe ? Cast<ASceneManager>(Actors(Index)) : NULL;
		if (!Scene || !Scene->bIsRunning)
			continue;
		Scene->SubActions.AddItem(SubAction);
		SubAction->PctStarting = Scene->CurrentTime / Scene->TotalSceneTime;
		SubAction->PctEnding = (Scene->CurrentTime + SubAction->Duration) / Scene->TotalSceneTime;
		SubAction->PctDuration = SubAction->PctEnding - SubAction->PctStarting;
		SubAction->Status = SASTATUS_Running;
		return;
	}
	debugf(TEXT("%s: no scene is running for %s"), GetName(), SubAction->GetName());
	unguard;
}
