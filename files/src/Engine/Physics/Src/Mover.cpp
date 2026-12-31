// Doors, lifts and other parts of the level that move between key positions.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"
#include "Movement.h"

IMPLEMENT_CLASS(AMover);

/*-----------------------------------------------------------------------------
	Movement.
-----------------------------------------------------------------------------*/

// Anti-portals hide what is behind them. They only fit while the mover is closed.
void AMover::ShowAntiPortals(EDrawType DrawType)
{
	for (INT Index = 0; Index < AntiPortals.Num(); ++Index)
		if (AntiPortals(Index) && AntiPortals(Index)->DrawType != DrawType)
			AntiPortals(Index)->SetDrawType(DrawType);
}

void AMover::MoveBetweenKeys(FLOAT DeltaSeconds)
{
	guard(AMover::MoveBetweenKeys);
	if (DeltaSeconds <= 0.f)
		return;
	const FVector OldLocation = Location;
	const INT Key = Min<INT>(KeyNum, ARRAY_COUNT(KeyPos) - 1);
	if (bInterpolating)
		ShowAntiPortals(DT_None);

	// Reaching a key may start the way to the next one.
	for (FLOAT TimeLeft = DeltaSeconds; bInterpolating && TimeLeft > 0.f; )
	{
		FLOAT Alpha = PhysAlpha + TimeLeft * PhysRate;
		if (Alpha > 1.f)
		{
			TimeLeft *= (Alpha - 1.f) / (Alpha - PhysAlpha);
			Alpha = 1.f;
		}
		else
			TimeLeft = 0.f;

		const FLOAT Part = MoverGlideType == MV_GlideByTime ? 3.f * Alpha * Alpha - 2.f * Alpha * Alpha * Alpha : Alpha;
		const FVector Target = OldPos + ((BasePos + KeyPos[Key]) - OldPos) * Part;
		const FRotator Turned = OldRot + ((BaseRot + KeyRot[Key]) - OldRot) * Part;
		FCheckResult Hit(1.f);
		if (!GetLevel()->MoveActor(this, Target - Location, Turned, Hit))
		{
			// Something is in the way. It tries again, unless only the last step is missing.
			if (PhysAlpha >= 1.f)
				break;
			continue;
		}
		PhysAlpha = Alpha;
		if (Alpha == 1.f)
		{
			bInterpolating = 0;
			eventKeyFrameReached();
			if (Key == 0)
				ShowAntiPortals(DT_AntiPortal);
		}
	}
	Velocity = (Location - OldLocation) / DeltaSeconds;
	unguard;
}

/*-----------------------------------------------------------------------------
	Editor.
-----------------------------------------------------------------------------*/

void AMover::Spawned()
{
	Super::Spawned();
	BasePos = Location;
	BaseRot = Rotation;
}

void AMover::PostLoad()
{
	guard(AMover::PostLoad);
	AActor::PostLoad();

	// Values that no mover has, so that the first comparison finds a change.
	SavedPos = FVector(-12345, -12345, -12345);
	SavedRot = FRotator(123, 456, 789);

	// Old maps have wrong links between the polygons of a mover. Each stands for itself.
	if (Brush && Brush->Polys)
		for (INT Index = 0; Index < Brush->Polys->Element.Num(); ++Index)
			Brush->Polys->Element(Index).iLink = Index;
	unguard;
}

// Moved by hand: at key 0 the whole mover, else only the position of this key.
void AMover::PostEditMove()
{
	guard(AMover::PostEditMove);
	Super::PostEditMove();
	if (KeyNum == 0)
	{
		BasePos = Location - OldPos;
		BaseRot = Rotation - OldRot;
	}
	else
	{
		OldPos = KeyPos[KeyNum] = Location - (BasePos + KeyPos[0]);
		OldRot = KeyRot[KeyNum] = Rotation - (BaseRot + KeyRot[0]);
	}
	Location = BasePos + KeyPos[KeyNum];
	unguard;
}

// Shows another key if its number was changed.
void AMover::PostEditChange()
{
	guard(AMover::PostEditChange);
	Super::PostEditChange();
	KeyNum = Min<INT>(KeyNum, ARRAY_COUNT(KeyPos) - 1);
	BasePos = Location - OldPos;
	BaseRot = Rotation - OldRot;
	OldPos = KeyPos[KeyNum];
	OldRot = KeyRot[KeyNum];
	Location = BasePos + OldPos;
	Rotation = BaseRot + OldRot;
	PostEditMove();
	unguard;
}

/*-----------------------------------------------------------------------------
	Building of the light. Movers can cast their shadows and get their light at different keys.
-----------------------------------------------------------------------------*/

void AMover::StandAtKey(INT Key)
{
	FCollisionHashBase* const Hash = bCollideActors ? GetLevel()->Hash : NULL;
	if (Hash)
		Hash->RemoveActor(this);
	Location = BasePos + KeyPos[Key];
	Rotation = BaseRot + KeyRot[Key];
	if (Hash)
		Hash->AddActor(this);
}

void AMover::SetWorldRaytraceKey()
{
	if (WorldRaytraceKey == 255)
		return;
	WorldRaytraceKey = Min<INT>(WorldRaytraceKey, ARRAY_COUNT(KeyPos) - 1);
	StandAtKey(WorldRaytraceKey);
}

void AMover::SetBrushRaytraceKey()
{
	BrushRaytraceKey = Min<INT>(BrushRaytraceKey, ARRAY_COUNT(KeyPos) - 1);
	StandAtKey(BrushRaytraceKey);
}

void AMover::PreRaytrace()
{
	Super::PreRaytrace();
	SavedPos = FVector(0,0,0);
	SavedRot = FRotator(0,0,0);
	SetWorldRaytraceKey();
}

void AMover::PostRaytrace()
{
	Super::PostRaytrace();
	StandAtKey(KeyNum);
	SavedPos = FVector(0,0,0);
	SavedRot = FRotator(0,0,0);
}
