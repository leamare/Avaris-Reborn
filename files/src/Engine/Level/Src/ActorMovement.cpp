// Moving and placing of actors: what stops them, what they take along and whom they touch.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"

/*-----------------------------------------------------------------------------
	Places with enough room.
-----------------------------------------------------------------------------*/

// For a box of which a flat slice at Location fits: moves it away from the floor or the ceiling.
// bKeepTrying: not even the slice fits.
UBOOL ULevel::CheckSlice(FVector& Location, FVector Extent, INT& bKeepTrying)
{
	guardSlow(ULevel::CheckSlice);
	FCheckResult Hit(1.f);
	const FVector Slice(Extent.X, Extent.Y, 1.f);
	const FVector Down(0, 0, Extent.Z);
	bKeepTrying = EncroachingWorldGeometry(Hit, Location, Slice, 0, GetLevelInfo());
	if (bKeepTrying)
		return 0;

	SingleLineCheck(Hit, NULL, Location - 2.f * Down, Location, TRACE_World, Slice);
	const FVector Sideways(Hit.Normal.X, Hit.Normal.Y, 0);
	const UBOOL bCeiling = !Hit.Actor || Hit.Time > 0.5f;
	if (!Hit.Actor)
		Location = Location - Down;
	else if (bCeiling)
		Location = Location - (2.f * Hit.Time - 1.f) * Down + FVector(0, 0, 1);
	else
		Location = Location + (0.5f - Hit.Time) * 2.f * Down + FVector(0, 0, 1);

	if (EncroachingWorldGeometry(Hit, Location, Extent, 0, GetLevelInfo()))
	{
		// Away from a slope.
		Location = Location + Sideways * Extent.X;
		return !EncroachingWorldGeometry(Hit, Location, Extent, 0, GetLevelInfo());
	}
	if (bCeiling)
	{
		// Up again, as near to the ceiling as possible.
		SingleLineCheck(Hit, NULL, Location + Down, Location, TRACE_World, Extent);
		if (Hit.Actor)
			Location = Hit.Location;
	}
	return 1;
	unguardSlow;
}

// Looks for room for a box near Location, which has to be inside of the level. Changes Location to that place.
UBOOL ULevel::FindSpot(FVector Extent, FVector& Location)
{
	guard(ULevel::FindSpot);
	FCheckResult Hit(1.f);
	if (!EncroachingWorldGeometry(Hit, Location, Extent, 0, GetLevelInfo()))
		return 1;
	if (Extent == FVector(0, 0, 0))
		return 0;

	const FVector Start = Location;
	INT bKeepTrying = 1;
	if (CheckSlice(Location, Extent, bKeepTrying))
		return 1;
	if (!bKeepTrying)
		return 0;

	// Which quarters are free? Two of them show the way out of a wall, one the way out of a corner.
	Location = Start;
	const FVector Quarter(0.5f * Extent.X, 0.5f * Extent.Y, 1.f);
	INT NumFree = 0;
	for (INT X = -1; X < 2; X += 2)
		for (INT Y = -1; Y < 2 && NumFree < 2; Y += 2)
		{
			const FVector Offset(0.55f * Extent.X * X, 0.55f * Extent.Y * Y, 0);
			if (EncroachingWorldGeometry(Hit, Start + Offset, Quarter, 0, GetLevelInfo()))
				continue;
			++NumFree;
			Location += GIsEditor ? 1.1f * Offset : Offset;
		}
	if (NumFree == 0)
		return 0;
	if (NumFree == 1)
		Location = 2.f * Location - Start;

	SingleLineCheck(Hit, NULL, Location, Start, TRACE_World);
	if (Hit.Actor || EncroachingWorldGeometry(Hit, Location, Extent, 0, GetLevelInfo()))
		return 0;

	// Back to the wanted place as far as possible.
	SingleLineCheck(Hit, NULL, Start + 0.2f * (Start - Location), Location, TRACE_World, Extent);
	if (Hit.Actor)
		Location = Hit.Location;
	return 1;
	unguard;
}

/*-----------------------------------------------------------------------------
	Turning of attached actors.
-----------------------------------------------------------------------------*/

namespace
{

struct FTurn
{
	FCoords		From, To;
	FRotator	Change;

	FTurn(const FRotator& Old, const FRotator& New)
	:	From	(GMath.UnitCoords / Old)
	,	To		(GMath.UnitCoords / New)
	,	Change	(ReduceAngle(New.Pitch) - ReduceAngle(Old.Pitch), ReduceAngle(New.Yaw) - ReduceAngle(Old.Yaw), ReduceAngle(New.Roll) - ReduceAngle(Old.Roll))
	{}

	// The way of somebody who stands on the turning actor.
	FVector WayOf(const AActor* Passenger) const
	{
		const FVector& Place = Passenger->RelativeLocation;
		if (Place.IsZero())
			return FVector(0, 0, 0);
		return To.XAxis * (From.XAxis | Place) + To.YAxis * (From.YAxis | Place) + To.ZAxis * (From.ZAxis | Place) - Place;
	}
};

}

// Bones move the actors that hang on them.
static UBOOL StandsOnBase(const AActor* Actor)
{
	return Actor && Actor->AttachmentBone == NAME_None;
}

static UBOOL HasPassengers(const AActor* Actor)
{
	for (INT Index = 0; Index < Actor->Attached.Num(); ++Index)
		if (StandsOnBase(Actor->Attached(Index)))
			return 1;
	return 0;
}

static void MovePassenger(ULevel* Level, AActor* Passenger, const FVector& Delta, const FRotator& Rotation)
{
	FCheckResult Hit(1.f);
	Level->MoveActor(Passenger, Delta, Rotation, Hit, 0, 0, 1);
}

// A pawn keeps upright, and its player looks where the pawn looks.
static FRotator TurnPassenger(AActor* Passenger, const FRotator& Change)
{
	FRotator Rotation = Passenger->Rotation + Change;
	if (Passenger->IsAPawn())
	{
		Rotation.Roll = Passenger->Rotation.Roll;
		if (AController* const Controller = ((APawn*)Passenger)->Controller)
		{
			const INT Roll = Controller->Rotation.Roll;
			Controller->Rotation += Change;
			Controller->Rotation.Roll = Roll;
		}
	}
	return Rotation;
}

static void UpdateRelativePlace(AActor* Actor, UBOOL bTurned)
{
	if (Actor->bOnlyDrawIfAttached || Actor->bHardAttach)
		return;
	if (Actor->Base && Actor->AttachmentBone == NAME_None)
		Actor->RelativeLocation = Actor->Location - Actor->Base->Location;
	if (bTurned)
		Actor->UpdateRelativeRotation();
}

/*-----------------------------------------------------------------------------
	A step.
-----------------------------------------------------------------------------*/

static DWORD ObstacleFlags(AActor* Actor, UBOOL bIgnorePawns)
{
	DWORD Flags = 0;
	if (Actor->bCollideActors)
	{
		Flags |= TRACE_Others | TRACE_Volumes;
		if (!bIgnorePawns)
			Flags |= Actor->bBulletLineTrace ? TRACE_Pawns | TRACE_BulletTrace : TRACE_Pawns;
	}
	if (Actor->bCollideWorld)
		Flags |= TRACE_World;
	if (Actor->IsAPlayerController())
		Flags |= TRACE_IgnoreExtent | TRACE_Camera;
	if (Actor->IsAProjectile())
		Flags |= TRACE_Weapon;
	return Flags;
}

static UBOOL IsInside(AActor* Actor, AActor* Other)
{
	FCheckResult Hit(1.f);
	return Other->IsVolumeBrush()
		? !Other->GetPrimitive()->PointCheck(Hit, Other, Actor->Location, Actor->GetCylinderExtent(), 0)
		: !Actor->GetPrimitive()->PointCheck(Hit, Actor, Other->Location, Other->GetCylinderExtent(), 0);
}

static void EndOldTouches(AActor* Actor)
{
	for (INT Index = 0; Index < Actor->Touching.Num(); )
	{
		AActor* const Other = Actor->Touching(Index);
		if (Other && !Actor->IsOverlapping(Other))
			Actor->EndTouch(Other, 0);
		else
			++Index;
	}
}

// Moves the attached actors after their base. Returns false if one of them is in the way of the base and the base respects that.
// Then all are at their old places again.
static UBOOL TakeAlong(ULevel* Level, AActor* Actor, const FVector& Delta, const FRotator& OldRotation, UBOOL bNoFail)
{
	const UBOOL bTurned = OldRotation != Actor->Rotation;
	const FTurn Turn(OldRotation, Actor->Rotation);
	for (INT Index = 0; Index < Actor->Attached.Num(); ++Index)
	{
		AActor* const Other = Actor->Attached(Index);
		if (!Other)
			continue;
		const FVector OldLocation = Other->Location;
		if (Other->bHardAttach && !Other->bBlockActors && !Other->bBlockPlayers)
		{
			const FMatrix World = FMatrix(Other->RelativeLocation, Other->RelativeRotation) * (FRotationMatrix(Actor->Rotation) * FTranslationMatrix(Actor->Location));
			MovePassenger(Level, Other, World.GetOrigin() - Other->Location, (GMath.UnitCoords * World.Coords()).OrthoRotation());
		}
		else if (StandsOnBase(Other))
		{
			const FRotator Rotation = bTurned ? TurnPassenger(Other, Turn.Change) : Other->Rotation;
			MovePassenger(Level, Other, bTurned ? Delta + Turn.WayOf(Other) : Delta, Rotation);
		}

		if (bNoFail || !Other->IsBlockedBy(Actor) || !IsInside(Actor, Other) || !Actor->eventEncroachingOn(Other))
			continue;
		Actor->Location -= Delta;
		Actor->Rotation = OldRotation;
		if (Actor->bCollideActors && Level->Hash)
			Level->Hash->AddActor(Actor);
		MovePassenger(Level, Other, OldLocation - Other->Location, Other->Rotation);
		for (INT Moved = Min(Index, Actor->Attached.Num()) - 1; Moved >= 0; --Moved)
			if (AActor* const Passenger = Moved < Actor->Attached.Num() ? Actor->Attached(Moved) : NULL)
				MovePassenger(Level, Passenger, -1.f * Delta, Passenger->Rotation);
		return 0;
	}
	return 1;
}

// Moves an actor by Delta or until something stops it, and tells everybody concerned. Returns 0 if it could not move at all.
// Hit is what stopped it, with the part of the way it could go; it stays as it was if there was nothing to test.
// bTest: without events. bIgnoreBases: its base and what stands on it do not stop it. bNoFail: goes through everything.
UBOOL ULevel::MoveActor(AActor* Actor, const FVector& Delta, const FRotator& NewRotation, FCheckResult& Hit, UBOOL bTest, UBOOL bIgnorePawns, UBOOL bIgnoreBases, UBOOL bNoFail)
{
	guard(ULevel::MoveActor);
	FUNC_CLOCK(MoveCyc, GStats.DWORDStats(GEngineStats.STATS_Game_MoveCycles));
	check(Actor);
	if ((Actor->bStatic || !Actor->bMovable) && !GIsEditor)
		return 0;

	// Cylinders can turn without touching anybody.
	const UBOOL bStays = Delta.IsZero();
	const UBOOL bPassengers = HasPassengers(Actor);
	if (bStays && NewRotation == Actor->Rotation)
		return 1;
	if (bStays && !bPassengers && Actor->GetPrimitive()->UseCylinderCollision(Actor))
	{
		Actor->Rotation = NewRotation;
		if (!bTest)
		{
			Actor->UpdateRelativeRotation();
			Actor->ClearRenderData();
		}
		return 1;
	}
	if (!bPassengers && !Actor->bCollideActors && !Actor->bCollideWorld)
	{
		const UBOOL bTurned = NewRotation != Actor->Rotation;
		Actor->Location += Delta;
		if (!bTest)
			Actor->ClearRenderData();
		Actor->Rotation = NewRotation;
		if (!bTest && bTurned)
			Actor->UpdateRelativeRotation();
		return 1;
	}

	const FRotator OldRotation = Actor->Rotation;
	Actor->Rotation = NewRotation;
	if (bStays && Actor->NumAttachedWithHardAttach == 0 && Actor->NumAttachedWithCollision == 0
		&& (Actor->bUseCylinderCollision || Actor->GetPrimitive()->UseCylinderCollision(Actor)))
	{
		const FTurn Turn(OldRotation, NewRotation);
		for (INT Index = 0; Index < Actor->Attached.Num(); ++Index)
			if (StandsOnBase(Actor->Attached(Index)))
			{
				AActor* const Passenger = Actor->Attached(Index);
				MovePassenger(this, Passenger, Turn.WayOf(Passenger), Passenger->Rotation + Turn.Change);
			}
		return 1;
	}

	STAT_INC(GStats.DWORDStats(GEngineStats.STATS_Game_NumMoves));
	FMemMark Mark(GMem);
	Hit = FCheckResult(1.f);

	// Actors keep this distance from everything, so that they do not get stuck by rounding.
	const FLOAT Distance = 2.f;
	const FLOAT Length = Delta.IsNearlyZero() ? 0.f : Delta.Size();
	const FVector Direction = Length != 0.f ? Delta / Length : Delta;
	const FVector TestDelta = Delta + Distance * Direction;

	const UBOOL bTrace = (Actor->bCollideActors || Actor->bCollideWorld) && !Actor->IsEncroacher() && Length != 0.f;
	FCheckResult* FirstHit = NULL;
	UBOOL bMayTouch = 0;
	if (bTrace)
	{
		const DWORD Flags = ObstacleFlags(Actor, bIgnorePawns);
		FirstHit = MultiLineCheck(GMem, Actor->Location + TestDelta, Actor->Location, Actor->GetCylinderExtent(), Actor->bCollideWorld ? GetLevelInfo() : NULL, Flags, Actor);
		if (Actor->bCollideWorld || Actor->bBlockActors || Actor->bBlockPlayers)
			for (FCheckResult* Test = FirstHit; Test; Test = Test->GetNext())
			{
				if ((bIgnoreBases && Actor->IsBasedOn(Test->Actor)) || Test->Actor->IsBasedOn(Actor))
					continue;
				bMayTouch = 1;
				if (Actor->IsBlockedBy(Test->Actor, Flags))
				{
					Hit = *Test;
					break;
				}
			}
	}

	FVector FinalDelta = Delta;
	if (Hit.Time < 1.f && !bNoFail)
	{
		const FLOAT FreeLength = (Length + Distance) * Hit.Time;
		if (FreeLength <= Distance)
		{
			// It has turned all the same.
			Hit.Time = 0.f;
			Mark.Pop();
			return 0;
		}
		FinalDelta = TestDelta * Hit.Time - Distance * Direction;
		Hit.Time = (FreeLength - Distance) / Length;
	}

	// Movers ask those in their way.
	if (!bTest && !bNoFail && Actor->IsEncroacher() && CheckEncroachment(Actor, Actor->Location + FinalDelta, NewRotation, !bTrace))
	{
		Mark.Pop();
		return 0;
	}

	if (Actor->bCollideActors && Hash)
		Hash->RemoveActor(Actor);
	Actor->Location += FinalDelta;
	if (!bTest && Actor->Attached.Num() > 0 && !TakeAlong(this, Actor, FinalDelta, OldRotation, bNoFail))
	{
		Mark.Pop();
		return 0;
	}
	if (!bTest)
		UpdateRelativePlace(Actor, OldRotation != Actor->Rotation);
	if (Actor->bCollideActors && Hash)
		Hash->AddActor(Actor);

	if (!bTest)
	{
		if (Hit.Actor && !Hit.Actor->bWorldGeometry && !Actor->IsBasedOn(Hit.Actor))
		{
			Hit.Actor->NotifyBump(Actor);
			Actor->NotifyBump(Hit.Actor);
		}
		if (bMayTouch || !Actor->bBlockActors || !Actor->bBlockPlayers)
			for (FCheckResult* Test = FirstHit; Test && Test->Time < Hit.Time; Test = Test->GetNext())
				if (!(bIgnoreBases && Actor->IsJoinedTo(Test->Actor)) && !Actor->IsBlockedBy(Test->Actor) && Actor != Test->Actor)
					Actor->BeginTouch(Test->Actor);
		EndOldTouches(Actor);
	}
	Actor->SetZone(bTest, 0);
	Mark.Pop();
	if (!bTest)
		Actor->ClearRenderData();
	return Hit.Time > 0.f;
	unguardf((TEXT("%s "), Actor->GetName()));
}

/*-----------------------------------------------------------------------------
	A jump to another place: teleporters, starting points, placing in the editor.
-----------------------------------------------------------------------------*/

// Returns 0 if there is no room. bTest: without events. bNoCheck: whether there is room or not.
UBOOL ULevel::FarMoveActor(AActor* Actor, const FVector& DestLocation, UBOOL bTest, UBOOL bNoCheck, UBOOL bAttachedMove)
{
	guard(ULevel::FarMoveActor);
	check(Actor);
	if ((Actor->bStatic || !Actor->bMovable) && !GIsEditor)
		return 0;
	if (bTest && Actor->Location == DestLocation)
		return 1;
	if (Actor->bCollideActors && Hash)
		Hash->RemoveActor(Actor);

	const FVector OldLocation = Actor->Location;
	FVector NewLocation = DestLocation;
	UBOOL bFits = 1;
	if (!bNoCheck && (Actor->bCollideWorld || (Actor->bCollideWhenPlacing && GetLevelInfo()->NetMode != NM_Client)))
		bFits = FindSpot(Actor->GetCylinderExtent(), NewLocation);
	if (bFits && !bTest && !bNoCheck)
		bFits = !CheckEncroachment(Actor, NewLocation, Actor->Rotation, 1);

	// One of the events has moved it somewhere else.
	if (!bTest && Actor->Location != OldLocation)
		return bFits;

	if (bFits)
	{
		if (!bTest)
		{
			Actor->bJustTeleported = true;
			if (!bAttachedMove)
				Actor->SetBase(NULL);
			for (INT Index = 0; Index < Actor->Attached.Num(); ++Index)
				if (StandsOnBase(Actor->Attached(Index)))
				{
					AActor* const Passenger = Actor->Attached(Index);
					FarMoveActor(Passenger, NewLocation + Passenger->Location - Actor->Location, 0, bNoCheck, 1);
				}
		}
		// Events may have put it back.
		if (Actor->IsInOctree())
			Hash->RemoveActor(Actor);
		Actor->Location = NewLocation;
	}
	if (Actor->bCollideActors && Hash)
		Hash->AddActor(Actor);
	if (bFits)
	{
		Actor->SetZone(bTest, 0);
		Actor->UpdateAttachments();
	}
	if (!bTest)
		Actor->ClearRenderData();
	return bFits;
	unguard;
}

/*-----------------------------------------------------------------------------
	Actors that push others away.
-----------------------------------------------------------------------------*/

// Tries to move Other out of the way of a mover. Returns true if it is still in the way.
static UBOOL PushAway(ULevel* Level, AActor* Mover, AActor* Other, const FVector& NewLocation, const FRotator& NewRotation, const FMatrix& OldToLocal, const FMatrix& NewToWorld)
{
	FVector Way = NewLocation - Mover->Location;
	if (NewRotation != Mover->Rotation)
	{
		// The edge that pushes may be farther outside than the middle of the actor.
		const FVector Place = OldToLocal.TransformFVector(Other->Location);
		Way += 1.5f * (NewToWorld.TransformFVector(Place) - Other->Location);
	}
	Other->moveSmooth(Way);

	const FVector OldLocation = Mover->Location;
	const FRotator OldRotation = Mover->Rotation;
	Mover->Location = NewLocation;
	Mover->Rotation = NewRotation;
	const UBOOL bStillInside = IsInside(Mover, Other);
	Mover->Rotation = OldRotation;

	// Not farther than needed.
	if (!bStillInside && Way.SizeSquared() > 4.f)
	{
		FCheckResult Hit(1.f);
		Level->MoveActor(Other, -0.5f * Way, Other->Rotation, Hit);
	}
	Mover->Location = OldLocation;
	return bStillInside;
}

// What happens to the others if Actor comes to this place. Returns 1 if it must not.
UBOOL ULevel::CheckEncroachment(AActor* Actor, FVector TestLocation, FRotator TestRotation, UBOOL bTouchNotify)
{
	guard(ULevel::CheckEncroachment);
	check(Actor);
	const UBOOL bPushes = Actor->IsEncroacher();
	if (!Actor->bCollideActors && !Actor->bBlockActors && !Actor->bBlockPlayers && !bPushes)
		return 0;

	FMatrix OldToLocal, NewToWorld;
	if (bPushes)
	{
		OldToLocal = Actor->WorldToLocal();
		const FVector OldLocation = Actor->Location;
		const FRotator OldRotation = Actor->Rotation;
		Actor->Location = TestLocation;
		Actor->Rotation = TestRotation;
		NewToWorld = Actor->LocalToWorld();
		Actor->Location = OldLocation;
		Actor->Rotation = OldRotation;
	}

	FMemMark Mark(GMem);
	FCheckResult* const FirstHit = Hash ? Hash->ActorEncroachmentCheck(GMem, Actor, TestLocation, TestRotation, TRACE_AllColliding, 0) : NULL;
	for (FCheckResult* Test = FirstHit; Test; Test = Test->GetNext())
	{
		AActor* const Other = Test->Actor;
		if (Other == Actor || Other == GetLevelInfo() || Other->IsJoinedTo(Actor) || !Actor->IsBlockedBy(Other))
			continue;
		const UBOOL bInTheWay = !Actor->IsEncroacher() || Other->IsEncroacher()
			|| PushAway(this, Actor, Other, TestLocation, TestRotation, OldToLocal, NewToWorld);
		if (bInTheWay && Actor->eventEncroachingOn(Other))
		{
			Mark.Pop();
			return 1;
		}
		Actor->eventRanInto(Other);
	}

	if (bTouchNotify)
		EndOldTouches(Actor);
	for (FCheckResult* Test = FirstHit; Test; Test = Test->GetNext())
	{
		AActor* const Other = Test->Actor;
		if (Other == Actor || Other == GetLevelInfo() || Other->IsJoinedTo(Actor))
			continue;
		if (Actor->IsBlockedBy(Other))
			Other->eventEncroachedBy(Actor);
		else if (bTouchNotify)
			Actor->BeginTouch(Other);
	}
	Mark.Pop();
	return 0;
	unguard;
}

/*-----------------------------------------------------------------------------
	Answers of the actors.
-----------------------------------------------------------------------------*/

void AActor::NotifyBump(AActor* Other)
{
	eventBump(Other);
}

void APawn::NotifyBump(AActor* Other)
{
	guardSlow(APawn::NotifyBump);
	if (!Controller || !Controller->eventNotifyBump(Other))
		eventBump(Other);
	unguardSlow;
}

// Moves the actors on the bones that cannot wait until this one is drawn, such as emitters.
void AActor::UpdateAttachments()
{
	guardSlow(AActor::UpdateAttachments);
	if (!Mesh || !Attached.Num() || bDeleteMe)
		return;
	GetActorRenderData();
	USkeletalMesh* const Skeleton = Cast<USkeletalMesh>(Mesh);
	USkeletalMeshInstance* const Instance = Skeleton ? (USkeletalMeshInstance*)MeshInstance : NULL;
	if (!Instance || !Instance->SpaceBases.Num())
		return;

	UBOOL bBonesReady = 0;
	for (INT Index = 0; Index < Attached.Num(); ++Index)
	{
		AActor* const Other = Attached(Index);
		if (!Other || Other->bDeleteMe || !Other->bForceUpdateWhenAttached || Other->AttachmentBone == NAME_None)
			continue;
		if (!bBonesReady)
		{
			INT NumVertices;
			Instance->GetFrame(this, NULL, NULL, 0, NumVertices, GF_BonesOnly);
			bBonesReady = 1;
		}
		Skeleton->SetAttachmentLocation(this, Other);
	}
	unguardSlow;
}

// Starts the sound of the actor.
void AActor::PostBeginPlay()
{
	guard(AActor::PostBeginPlay);
	if (AmbientSoundCue == NAME_None || bStatic || !GetLevel()->Engine->Audio)
		return;
	const FName Cue = AmbientSoundCue;
	AmbientSoundCue = NAME_None;		// Otherwise it would count as playing.
	PlayAmbientSoundCue(Cue);
	unguard;
}
