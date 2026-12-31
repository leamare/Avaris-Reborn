// The zone and the volumes that an actor is in.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"

/*-----------------------------------------------------------------------------
	Zones: parts of the BSP tree between portals.
-----------------------------------------------------------------------------*/

// Returns true if the actor came into another zone. bTest: without telling anybody. bForceRefresh: as if it had been in none before.
static UBOOL FindZone(AActor* Actor, UBOOL bTest, UBOOL bForceRefresh)
{
	if (bForceRefresh)
		Actor->Region = FPointRegion(Actor->Level);
	const FPointRegion NewRegion = Actor->GetLevel()->Model->PointRegion(Actor->Level, Actor->Location);
	const UBOOL bIsOther = NewRegion.Zone != Actor->Region.Zone;
	if (bIsOther && !bTest)
	{
		Actor->Region.Zone->eventActorLeaving(Actor);
		Actor->eventZoneChange(NewRegion.Zone);
	}
	Actor->Region = NewRegion;
	if (bIsOther && !bTest)
		Actor->Region.Zone->eventActorEntered(Actor);
	return bIsOther;
}

void AActor::SetZone(UBOOL bTest, UBOOL bForceRefresh)
{
	guard(AActor::SetZone);
	if (bDeleteMe)
		return;
	FindZone(this, bTest, bForceRefresh);

	APhysicsVolume* const NewVolume = Level->GetPhysicsVolume(Location, this, bCollideActors && !bTest && !bForceRefresh);
	if (bTest || NewVolume == PhysicsVolume)
	{
		PhysicsVolume = NewVolume;
		return;
	}
	if (PhysicsVolume)
	{
		PhysicsVolume->eventActorLeavingVolume(this);
		eventPhysicsVolumeChange(NewVolume);
	}
	PhysicsVolume = NewVolume;
	PhysicsVolume->eventActorEnteredVolume(this);
	unguard;
}

// The head has a volume of its own: whoever stands in water can still breathe.
void APawn::SetZone(UBOOL bTest, UBOOL bForceRefresh)
{
	guard(APawn::SetZone);
	if (bDeleteMe)
		return;
	if (FindZone(this, bTest, bForceRefresh) && !bTest && GetLevel()->Engine->Audio && GetPlayerPawn())
		GetLevel()->Engine->Audio->NotifyZoneChange(Region.Zone);

	const UBOOL bUseTouch = bCollideActors && !bTest && !bForceRefresh;
	APhysicsVolume* const NewVolume = Level->GetPhysicsVolume(Location, this, bUseTouch);
	APhysicsVolume* const NewHeadVolume = Level->GetPhysicsVolume(Location + FVector(0, 0, BaseEyeHeight), this, bUseTouch);
	check(NewVolume && NewHeadVolume);
	if (NewVolume != PhysicsVolume)
	{
		if (!bTest)
		{
			if (PhysicsVolume)
			{
				PhysicsVolume->eventPawnLeavingVolume(this);
				eventPhysicsVolumeChange(NewVolume);
			}
			if (Controller)
				Controller->eventNotifyPhysicsVolumeChange(NewVolume);
		}
		PhysicsVolume = NewVolume;
		if (!bTest)
			PhysicsVolume->eventPawnEnteredVolume(this);
	}
	if (NewHeadVolume != HeadVolume)
	{
		if (!bTest && (!Controller || !Controller->eventNotifyHeadVolumeChange(NewHeadVolume)))
			eventHeadVolumeChange(NewHeadVolume);
		HeadVolume = NewHeadVolume;
	}
	unguard;
}

void APhysicsVolume::SetZone(UBOOL bTest, UBOOL bForceRefresh)
{
	guard(APhysicsVolume::SetZone);
	if (bDeleteMe)
		return;
	FindZone(this, bTest, bForceRefresh);
	PhysicsVolume = this;
	unguard;
}

void ALevelInfo::SetZone(UBOOL bTest, UBOOL bForceRefresh)
{
	if (!bDeleteMe)
		Region = FPointRegion(Level);
}

/*-----------------------------------------------------------------------------
	Volumes: the actors that begin a level are put into theirs without events.
-----------------------------------------------------------------------------*/

static void EnterAtStart(AActor* Actor, AVolume* Volume)
{
	const UBOOL bTouch = Actor->bCollideActors && Volume->bCollideActors;
	APhysicsVolume* const Physics = Cast<APhysicsVolume>(Volume);
	if (!(bTouch || Physics) || !Volume->Encompasses(Actor->Location))
		return;
	if (bTouch)
	{
		Volume->Touching.AddItem(Actor);
		Actor->Touching.AddItem(Volume);
	}
	if (Physics && Physics->Priority > Actor->PhysicsVolume->Priority)
		Actor->PhysicsVolume = Physics;
}

void AActor::SetVolumes(const TArray<AVolume*>& Volumes)
{
	guard(AActor::SetVolumes);
	for (INT Index = 0; Index < Volumes.Num(); ++Index)
		EnterAtStart(this, Volumes(Index));
	unguard;
}

void AActor::SetVolumes()
{
	guard(AActor::SetVolumes);
	for (INT Index = 0; Index < GetLevel()->Actors.Num(); ++Index)
		if (AVolume* const Volume = Cast<AVolume>(GetLevel()->Actors(Index)))
			EnterAtStart(this, Volume);
	unguard;
}

void AVolume::SetVolumes()
{
}

void ALevelInfo::SetVolumes()
{
}

// The volume of all places that are in no other one.
APhysicsVolume* ALevelInfo::GetDefaultPhysicsVolume()
{
	guard(ALevelInfo::GetDefaultPhysicsVolume);
	if (!PhysicsVolume)
	{
		PhysicsVolume = Cast<APhysicsVolume>(GetLevel()->SpawnActor(ADefaultPhysicsVolume::StaticClass()));
		check(PhysicsVolume);
		PhysicsVolume->Priority = -1000000;
		PhysicsVolume->bNoDelete = true;
	}
	return PhysicsVolume;
	unguard;
}

// The most important volume at a place. bUseTouch: only among those that the actor touches, which is quicker.
APhysicsVolume* ALevelInfo::GetPhysicsVolume(FVector Loc, AActor* A, UBOOL bUseTouch)
{
	guard(ALevelInfo::GetPhysicsVolume);
	APhysicsVolume* Best = Level->GetDefaultPhysicsVolume();

	// What hangs on a bone goes with its bearer.
	if (A && A->Base && A->AttachmentBone != NAME_None && Cast<USkeletalMesh>(A->Base->Mesh))
		return A->Base->PhysicsVolume ? A->Base->PhysicsVolume : Best;

	if (bUseTouch && A)
	{
		for (INT Index = 0; Index < A->Touching.Num(); ++Index)
		{
			APhysicsVolume* const Volume = Cast<APhysicsVolume>(A->Touching(Index));
			if (Volume && Volume->Priority > Best->Priority && Volume->Encompasses(Loc))
				Best = Volume;
		}
	}
	else if (GetLevel()->Hash)
	{
		FMemMark Mark(GMem);
		for (FCheckResult* Hit = GetLevel()->Hash->ActorPointCheck(GMem, Loc, FVector(0, 0, 0), TRACE_Volumes, 0, 0); Hit; Hit = Hit->GetNext())
		{
			APhysicsVolume* const Volume = Cast<APhysicsVolume>(Hit->Actor);
			if (Volume && Volume->Priority > Best->Priority)
				Best = Volume;
		}
		Mark.Pop();
	}
	return Best;
	unguard;
}

// The editor shows a new light of the zone at once.
void AZoneInfo::PostEditChange()
{
	guard(AZoneInfo::PostEditChange);
	Super::PostEditChange();
	if (!GIsEditor)
		return;
	AmbientVector = FGetHSV(AmbientHue, AmbientSaturation, AmbientBrightness);
	for (INT Index = 0; Index < XLevel->Actors.Num(); ++Index)
		if (AActor* const Actor = XLevel->Actors(Index))
			Actor->ClearRenderData();
	unguard;
}
