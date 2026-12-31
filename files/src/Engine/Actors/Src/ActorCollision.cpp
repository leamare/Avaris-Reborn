// Which actors stop each other, which only touch, and who is hit by a search.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"

/*-----------------------------------------------------------------------------
	Settings.
-----------------------------------------------------------------------------*/

void AActor::SetCollision(UBOOL bNewCollideActors, UBOOL bNewBlockActors, UBOOL bNewBlockPlayers)
{
	guard(AActor::SetCollision);
	const UBOOL bOldCollideActors = bCollideActors;
	if (bOldCollideActors == bNewCollideActors && (UBOOL)bBlockActors == bNewBlockActors && (UBOOL)bBlockPlayers == bNewBlockPlayers)
		return;

	// The base has to look after its attachments only if they collide with something.
	if (Base)
	{
		if (bOldCollideActors && !bCollideWorld && !bNewCollideActors && Base->NumAttachedWithCollision > 0)
			--Base->NumAttachedWithCollision;
		else if (!bOldCollideActors && bNewCollideActors)
			++Base->NumAttachedWithCollision;
	}

	FCollisionHashBase* const Hash = GetLevel()->Hash;
	if (bOldCollideActors && Hash)
		Hash->RemoveActor(this);
	if (bOldCollideActors && !bNewCollideActors)
	{
		for (INT Index = 0; Index < Touching.Num(); )
		{
			if (Touching(Index))
				Touching(Index)->EndTouch(this, 0);		// Takes it out of the list.
			else
				++Index;
		}
	}

	bCollideActors	= bNewCollideActors;
	bBlockActors	= bNewBlockActors;
	bBlockPlayers	= bNewBlockPlayers;
	if (bCollideActors && Hash)
		Hash->AddActor(this);
	if (bNewCollideActors && !bOldCollideActors)
		TouchSurroundings();
	bNetDirty = 1;
	unguard;
}

// Everything in which the actor stands at this moment is touched.
void AActor::TouchSurroundings()
{
	FCollisionHashBase* const Hash = GetLevel()->Hash;
	if (!Hash)
		return;

	// The search can return an actor twice, and an event can end the touch that it was called for. So this keeps its own
	// list, or an actor could be touched again and again.
	TArray<AActor*> Done;
	FMemMark Mark(GMem);
	for (FCheckResult* Hit = Hash->ActorEncroachmentCheck(GMem, this, Location, Rotation, TRACE_AllColliding, 0); Hit; Hit = Hit->GetNext())
	{
		AActor* const Other = Hit->Actor;
		if (Other == this || Other == Level || Other->IsJoinedTo(this) || IsBlockedBy(Other) || Done.FindItemIndex(Other) != INDEX_NONE)
			continue;
		Done.AddItem(Other);
		BeginTouch(Other);
	}
	Mark.Pop();
}

/*-----------------------------------------------------------------------------
	Touches.
-----------------------------------------------------------------------------*/

// Returns whether the touch still exists after the event.
static bool TouchOneSide(AActor* Actor, AActor* Other)
{
	if (Actor->Touching.FindItemIndex(Other) != INDEX_NONE)
		return true;
	Actor->Touching.AddItem(Other);
	Actor->eventTouch(Other);
	return Actor->Touching.FindItemIndex(Other) != INDEX_NONE;
}

// Both sides know about it. If the first one ends the touch at once, the other never hears of it.
void AActor::BeginTouch(AActor* Other)
{
	guard(AActor::BeginTouch);
	check(Other && Other != this);
	if (TouchOneSide(this, Other))
		TouchOneSide(Other, this);
	unguard;
}

// An actor that is being destroyed is not told, but the other one is.
void AActor::EndTouch(AActor* Other, UBOOL bNoNotifySelf)
{
	guard(AActor::EndTouch);
	check(Other && Other != this);
	if (!bNoNotifySelf && Touching.FindItemIndex(Other) != INDEX_NONE)
		eventUnTouch(Other);
	Touching.RemoveItem(Other);

	if (Other->Touching.FindItemIndex(this) != INDEX_NONE)
	{
		Other->eventUnTouch(this);
		Other->Touching.RemoveItem(this);
	}
	unguard;
}

/*-----------------------------------------------------------------------------
	Overlapping and blocking.
-----------------------------------------------------------------------------*/

// The exact shape counts for these, in this order. All others are boxes.
static bool IsProjector(AActor* Actor)			{ return Actor->IsA(AProjector::StaticClass()) != 0; }
static bool IsVolumeOrWater(AActor* Actor)		{ return Actor->IsVolumeBrush() || Actor->IsA(AFluidSurfaceInfo::StaticClass()); }
static bool IsPusher(AActor* Actor)				{ return Actor->IsEncroacher() != 0; }

// Whether two actors are in the same place. For the end of touches and for movers that push something away.
UBOOL AActor::IsOverlapping(AActor* Other, FCheckResult* Hit)
{
	guardSlow(AActor::IsOverlapping);
	// These can not be compared, or do not mind each other.
	if (this == Other || Other == Level || (IsBrush() && Other->IsBrush()) || (IsEncroacher() && Other->IsEncroacher())
	||	IsJoinedTo(Other) || Other->IsJoinedTo(this))
		return 0;
	if ((bOnlyAffectPawns && !Other->IsAPawn()) || (Other->bOnlyAffectPawns && !IsAPawn()))
		return 0;
	if (!bBlockNonZeroExtentTraces || !Other->bBlockNonZeroExtentTraces)
		return 0;

	AActor* Shape = NULL;
	for (bool (* const IsExact)(AActor*) : { IsProjector, IsVolumeOrWater, IsPusher })
	{
		Shape = IsExact(this) ? this : IsExact(Other) ? Other : NULL;
		if (Shape)
			break;
	}
	if (!Shape)
	{
		FMemMark Mark(GMem);
		UBOOL bFound = 0;
		for (FCheckResult* Found = GetLevel()->MultiPointCheck(GMem, Location, GetCylinderExtent(), 0, GetLevel()->GetLevelInfo(), 1); Found && !bFound; Found = Found->GetNext())
			bFound = Found->Actor == Other;
		Mark.Pop();
		return bFound;
	}

	FCheckResult Unused;
	AActor* const Box = Shape == this ? Other : this;
	UPrimitive* const Primitive = Box->GetPrimitive();
	return !Shape->GetPrimitive()->PointCheck(Hit ? *Hit : Unused, Shape, Primitive->GetEncroachCenter(Box), Primitive->GetEncroachExtent(Box), 0);
	unguardSlow;
}

// Whether two actors stop each other. It is the same from both sides.
UBOOL AActor::IsBlockedBy(const AActor* Other, DWORD TraceFlags) const
{
	if (Other->bWorldGeometry)
		return bCollideWorld;
	if ((IsEncroacher() && Other->bIgnoreEncroachers) || (Other->IsEncroacher() && bIgnoreEncroachers))
		return 0;

	// Brushes and movers belong to the world. They distinguish only players from the rest.
	if (Other->IsBrush() || Other->IsEncroacher())
	{
		if (TraceFlags & TRACE_Camera)
			return Other->bBlockCamera;
		return bCollideWorld && (GetPlayerPawn() ? Other->bBlockPlayers : Other->bBlockActors);
	}
	if (IsBrush() || IsEncroacher())
	{
		if (IsMovingBrush() && ((AActor*)Other)->IsAPlayerController())
			return 0;
		return Other->bCollideWorld && (Other->GetPlayerPawn() ? bBlockPlayers : bBlockActors);
	}

	// A projectile hits what a player would hit.
	const bool bAsPlayer = GetPlayerPawn() || ((AActor*)this)->IsAProjectile();
	const bool bOtherAsPlayer = Other->GetPlayerPawn() || ((AActor*)Other)->IsAProjectile();
	return (bAsPlayer ? Other->bBlockPlayers : Other->bBlockActors) && (bOtherAsPlayer ? bBlockPlayers : bBlockActors);
}

/*-----------------------------------------------------------------------------
	Searches.
-----------------------------------------------------------------------------*/

// Whether a search for other actors, not for the world itself, may hit this one.
static UBOOL IsWanted(AActor* Actor, AActor* Source, DWORD TraceFlags)
{
	if (TraceFlags & TRACE_OnlyProjActor)
		return Actor->bProjTarget || (Actor->bBlockActors && Actor->bBlockPlayers);
	if (TraceFlags & TRACE_Blocking)
		return Source && Source->IsBlockedBy(Actor, TraceFlags);
	return 1;
}

UBOOL AActor::ShouldTrace(AActor* SourceActor, DWORD TraceFlags)
{
	if ((TraceFlags & TRACE_ShadowCast) && !bShadowCast && Level && this != Level)
		return 0;
	if (SourceActor && SourceActor->bOnlyAffectPawns)
		return 0;		// A pawn has its own version of this function.
	if (TraceFlags & TRACE_Camera)
		return bBlockCamera;
	if (bOnlyAffectPawns && SourceActor && !SourceActor->IsAPawn())
		return 0;
	if (TraceFlags & TRACE_AcceptProjectors)
		return bAcceptsProjectors;
	if ((TraceFlags & TRACE_Corona) && ((StaticMesh && DrawType == DT_StaticMesh) || (Mesh && IsDTMesh())))
		return 1;
	if (TraceFlags & TRACE_ShadowCast)
		return bShadowCast;
	if (bWorldGeometry)
		return (TraceFlags & TRACE_LevelGeometry) != 0;
	return (TraceFlags & TRACE_Others) && IsWanted(this, SourceActor, TraceFlags);
}

UBOOL AVolume::ShouldTrace(AActor* SourceActor, DWORD TraceFlags)
{
	if ((TraceFlags & TRACE_ShadowCast) && !bShadowCast)
		return 0;
	if (SourceActor && SourceActor->bOnlyAffectPawns)
		return 0;
	if (TraceFlags & TRACE_Camera)
		return bBlockCamera;
	if (bOnlyAffectPawns && SourceActor && !SourceActor->IsAPawn())
		return 0;
	if (bIgnoreProjectiles && SourceActor && SourceActor->IsAProjectile())
		return 0;
	if (bWorldGeometry && (TraceFlags & TRACE_LevelGeometry))
		return 1;
	return (TraceFlags & TRACE_Volumes) && IsWanted(this, SourceActor, TraceFlags);
}

// For movements that throw something so that it lands at a certain place.
void AActor::execSuggestFallVelocity(FFrame& Stack, RESULT_DECL)
{
	guard(AActor::execSuggestFallVelocity);
	Script::Detail::Invoke(this, &AActor::ThrowVelocity, Stack, Result);
	unguardexec;
}

FVector AActor::ThrowVelocity(FVector Destination, FVector Start, FLOAT MaxZ, FLOAT MaxXYSpeed, Script::Optional<FLOAT> GravScale)
{
	return SuggestFallVelocity(Destination, Start, MaxXYSpeed, 0.f, MaxZ, MaxXYSpeed, GravScale.Or(GravityScale));
}
