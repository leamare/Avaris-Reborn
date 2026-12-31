// What an actor does in a frame, by its kind of physics.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"
#include "Movement.h"

using namespace Movement;

#define COUNT_PHYSICS_TIME()	FUNC_CLOCK(PhysicsTime, GStats.DWORDStats(GEngineStats.STATS_Game_PhysicsCycles))

/*-----------------------------------------------------------------------------
	Script functions.
-----------------------------------------------------------------------------*/

void AActor::execSetPhysics(FFrame& Stack, RESULT_DECL)
{
	P_GET_BYTE(NewPhysics);
	P_FINISH;
	setPhysics(NewPhysics);
}

void AActor::execMoveSmooth(FFrame& Stack, RESULT_DECL)
{
	P_GET_VECTOR(Delta);
	P_FINISH;
	bJustTeleported = 0;
	*(UBOOL*)Result = moveSmooth(Delta);
}

void AActor::execAutonomousPhysics(FFrame& Stack, RESULT_DECL)
{
	P_GET_FLOAT(DeltaSeconds);
	P_FINISH;

	// The other side gets the acceleration with one digit behind the point.
	Acceleration.X = 0.1f * appTrunc(10 * Acceleration.X);
	Acceleration.Y = 0.1f * appTrunc(10 * Acceleration.Y);
	Acceleration.Z = 0.1f * appTrunc(10 * Acceleration.Z);
	if (Physics != PHYS_None)
		performPhysics(DeltaSeconds);
}

/*-----------------------------------------------------------------------------
	Change of the physics.
-----------------------------------------------------------------------------*/

void AActor::FindBase()
{
	FCheckResult Hit(1.f);
	Trace(this, Hit, Location, Location + FVector(0,0,-8), TRACE_AllBlocking, GetCylinderExtent());
	if (Base != Hit.Actor)
		SetBase(Hit.Actor, Hit.Normal);
}

void AActor::setPhysics(BYTE NewPhysics, AActor* NewFloor, const FVector& NewFloorV)
{
	guard(AActor::setPhysics);
	if (Physics == NewPhysics)
		return;
	COUNT_PHYSICS_TIME();
	Physics = NewPhysics;

	const UBOOL Rests = Physics == PHYS_None || Physics == PHYS_Rotating;
	if (Rests || Physics == PHYS_Walking || Physics == PHYS_RootMotion)
	{
		if (!NewFloor)
			FindBase();
		else if (Base != NewFloor)
			SetBase(NewFloor, NewFloorV);
	}
	else if (Base)
		SetBase(NULL);

	// The events above may have chosen another one.
	if (Physics == PHYS_None || Physics == PHYS_Rotating)
		Velocity = Acceleration = FVector(0,0,0);
	if (PhysicsVolume)
		PhysicsVolume->eventPhysicsChangedFor(this);
	unguard;
}

void APawn::setPhysics(BYTE NewPhysics, AActor* NewFloor, const FVector& NewFloorV)
{
	if (NewPhysics != PHYS_Falling)
		bPreLanded = 0;
	else if (Physics != PHYS_Falling)
		FallStartTime = Level->TimeSeconds;
	Super::setPhysics(NewPhysics, NewFloor, NewFloorV);
}

/*-----------------------------------------------------------------------------
	One frame.
-----------------------------------------------------------------------------*/

void AActor::FinishTouch()
{
	if (PendingTouch)
		PendingTouch->eventPostTouch(this);

	// The event may have emptied the list.
	if (AActor* const Done = PendingTouch)
	{
		PendingTouch = Done->PendingTouch;
		Done->PendingTouch = NULL;
	}
}

void AActor::performPhysics(FLOAT DeltaSeconds)
{
	guard(AActor::performPhysics);

	// Nobody sees whether it turns.
	if (Physics == PHYS_Rotating && !bInterpolating && !bAlwaysRotate && Level->TimeSeconds - LastRenderTime > 1.f)
		return;
	COUNT_PHYSICS_TIME();

	switch (Physics)
	{
		case PHYS_Projectile:	MoveAsProjectile(DeltaSeconds); break;
		case PHYS_Falling:		MoveFalling(DeltaSeconds, 0); break;
		case PHYS_RootMotion:	MoveByAnimation(DeltaSeconds); break;
	}
	if (!bInterpolating && !RotationRate.IsZero())
		TurnByRate(DeltaSeconds);
	FinishTouch();
	unguard;
}

void AMover::performPhysics(FLOAT DeltaSeconds)
{
	guard(AMover::performPhysics);
	COUNT_PHYSICS_TIME();

	switch (Physics)
	{
		case PHYS_Projectile:	MoveAsProjectile(DeltaSeconds); break;
		case PHYS_Falling:		MoveFalling(DeltaSeconds, 0); break;
		case PHYS_MovingBrush:	MoveBetweenKeys(DeltaSeconds); break;
	}
	if (bOnlyDirtyReplication && Physics != PHYS_Rotating && Physics != PHYS_MovingBrush && Physics != PHYS_None)
		bNetDirty = 1;

	const UBOOL IsUnseen = Physics == PHYS_Rotating && bNoAIRelevance && Level->TimeSeconds - LastRenderTime >= 2.f;
	if (!bInterpolating && !IsUnseen && !RotationRate.IsZero())
		TurnByRate(DeltaSeconds);
	FinishTouch();
	unguard;
}

void APawn::performPhysics(FLOAT DeltaSeconds)
{
	guard(APawn::performPhysics);
	COUNT_PHYSICS_TIME();

	const BYTE KillType = Region.Zone->KillZType;
	if (Location.Z < KillHeight(this, Physics != PHYS_Walking) && (Controller || KillType != KILLZ_Suicide))
	{
		eventFellOutOfWorld(KillType);
		if (bDeleteMe)
			return;
	}
	if (bCollideWorld && IsOutsideWorld(this))
	{
		debugf(TEXT("%s fell out of the world!"), GetName());
		eventFellOutOfWorld(KILLZ_None);
		return;
	}

	const FVector OldVelocity = Velocity;
	OldZ = Location.Z;
	MoveByPhysics(DeltaSeconds, 0);
	bSimulateGravity = Physics == PHYS_Falling || Physics == PHYS_Walking;

	if (Controller)
	{
		Controller->MoveTimer -= DeltaSeconds;
		const UBOOL IsBody = Physics == PHYS_Karma || Physics == PHYS_KarmaRagDoll;
		if (!bInterpolating && !IsBody && (Rotation != DesiredRotation || RotationRate.Roll > 0 || IsHumanControlled()))
			TurnPawn(DeltaSeconds, OldVelocity);
	}

	OldAcceleration = Acceleration;
	AvgPhysicsTime = 0.8f * AvgPhysicsTime + 0.2f * DeltaSeconds;
	FinishTouch();
	unguard;
}

// The rest of a frame. The physics may change several times in one frame, so this calls itself through the movements.
void APawn::MoveByPhysics(FLOAT DeltaSeconds, INT Steps)
{
	if (DeltaSeconds < 0.0003f || Steps >= MaxSteps)
		return;
	switch (Physics)
	{
		case PHYS_Walking:		MoveWalking(DeltaSeconds, Steps); break;
		case PHYS_Falling:		MoveFalling(DeltaSeconds, Steps); break;
		case PHYS_Projectile:	MoveAsProjectile(DeltaSeconds); break;
		case PHYS_Flying:		MoveFlying(DeltaSeconds); break;
		case PHYS_RootMotion:	MoveByAnimation(DeltaSeconds); break;
	}
}

// The meshes of the game have no movement of their own, so the actor stays where it is.
void AActor::MoveByAnimation(FLOAT DeltaSeconds)
{
	USkeletalMesh* const Skeletal = Cast<USkeletalMesh>(Mesh);
	if (Skeletal)
		Skeletal->MeshGetInstance(this);
	if (!Skeletal || !Cast<USkeletalMeshInstance>(MeshInstance))
		Velocity = Acceleration = FVector(0,0,0);
	else if (!bJustTeleported)
		Velocity = FVector(0,0,0);
}

/*-----------------------------------------------------------------------------
	Values.
-----------------------------------------------------------------------------*/

FLOAT AActor::GetMaxSpeed()
{
	return 0.f;
}

FVector AActor::GetGravity()
{
	return PhysicsVolume->Gravity * GravityScale;
}

// Time until a thrown actor comes down to a height, -1 if a trace is wanted and finds no ground.
FLOAT AActor::GetLandingTime(FVector BaseLocation, FVector LandLocation, FVector Vel, UBOOL bTrace)
{
	if (bTrace)
	{
		FCheckResult Ground(1.f);
		if (Trace(this, Ground, BaseLocation, LandLocation, TRACE_World | TRACE_StopAtFirstHit, GetCylinderExtent()))
			return -1.f;
		LandLocation.Z = Ground.Location.Z;
	}

	const FLOAT Gravity = GetGravity().Z;
	FLOAT Height = BaseLocation.Z - LandLocation.Z;
	if (Gravity == 0.f)
		return Vel.Z != 0.f && Height / Vel.Z <= 0.f ? -Height / Vel.Z : -1.f;

	// First up to the highest point, then down from there.
	FLOAT RiseTime = 0.f;
	FLOAT Speed = Vel.Z;
	if (Speed > 0)
	{
		RiseTime = -Speed / Gravity;
		BaseLocation.Z = BaseLocation.Z + Speed * RiseTime + 0.5 * Gravity * RiseTime * RiseTime;
		Height = BaseLocation.Z - LandLocation.Z;
		Speed = 0.f;
	}
	const FLOAT Root = Speed * Speed - 2.f * Gravity * Height;
	return Root < 0.f ? RiseTime : RiseTime + (-Speed - appSqrt(Root)) / Gravity;
}

INT AVolume::Encompasses(FVector Point)
{
	FCheckResult Hit(1.f);
	return Brush && !Brush->PointCheck(Hit, this, Point, FVector(0,0,0), 0);
}
