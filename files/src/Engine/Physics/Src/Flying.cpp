// Pawns that fly, and projectiles.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"
#include "Movement.h"

using namespace Movement;

void APawn::MoveFlying(FLOAT DeltaSeconds)
{
	guard(APawn::MoveFlying);
	if (bCollideWorld && IsOutsideWorld(this))
	{
		if (!Controller || !Controller->bIsPlayer)
		{
			debugf(TEXT("%s flew out of the world!"), GetName());
			GetLevel()->DestroyActor(this);
		}
		return;
	}

	Accelerate(Acceleration.IsZero() ? Acceleration : Acceleration.SafeNormal(), DeltaSeconds, AirSpeed, 0.5f * PhysicsVolume->FluidFriction, 1, 0);

	FVector Start = Location;
	bJustTeleported = 0;
	FVector Wind = PhysicsVolume->ZoneVelocity;
	if (!IsHumanControlled() && Wind.SizeSquared() <= 90000)
		Wind = FVector(0,0,0);
	const FVector Delta = (Velocity + Wind) * DeltaSeconds;
	FCheckResult Hit(1.f);
	Push(this, Delta, Hit);
	if (Hit.Time < 1.f)
	{
		Floor = Hit.Normal;
		const FVector Down = DownFor(this);
		const FVector Direction = Delta.SafeNormal();
		if (IsAcrossStair(Hit.Normal, Down | Velocity.SafeNormal()))
		{
			// The height of the stair is no speed.
			const FLOAT OldHeight = Location.Z;
			ClimbStair(Down, Direction, Delta * (1.f - Hit.Time), Hit);
			Start.Z = Location.Z + (Start.Z - OldHeight);
		}
		else
		{
			WallHit(Hit.Normal, Hit.Actor);
			const FVector FirstWall = Hit.Normal;
			FVector Slide = Along(Delta, FirstWall) * (1.f - Hit.Time);
			if ((Slide | Delta) >= 0)
			{
				Push(this, Slide, Hit);
				if (Hit.Time < 1.f)
				{
					WallHit(Hit.Normal, Hit.Actor);
					TwoWallAdjust(Direction, Slide, Hit.Normal, FirstWall, Hit.Time);
					Push(this, Slide, Hit);
				}
			}
		}
	}
	else
		Floor = FVector(0,0,1);

	if (!bJustTeleported && !bNoVelocityUpdate)
		Velocity = (Location - Start) / DeltaSeconds;
	bNoVelocityUpdate = 0;
	unguard;
}

/*-----------------------------------------------------------------------------
	Projectiles.
-----------------------------------------------------------------------------*/

UBOOL AActor::ShrinkToPoint(AActor* Obstacle)
{
	return 0;
}

// Some projectiles are thick for pawns, but fly as a point through what stops only thick things.
UBOOL AProjectile::ShrinkToPoint(AActor* Obstacle)
{
	if (!bSwitchToZeroCollision || (CollisionHeight == 0.f && CollisionRadius == 0.f))
		return 0;
	const AStaticMeshActor* const Mesh = Cast<AStaticMeshActor>(Obstacle);
	if (Obstacle->bBlockZeroExtentTraces && (!Mesh || !Mesh->bExactProjectileCollision))
		return 0;
	SetCollisionSize(0.f, 0.f);
	ZeroCollider = Obstacle;
	return 1;
}

void AActor::RestoreSize()
{
}

// Thick again as soon as it is out of the obstacle.
void AProjectile::RestoreSize()
{
	if (!ZeroCollider || Touching.FindItemIndex(ZeroCollider) != INDEX_NONE)
		return;
	ZeroCollider = NULL;
	const AActor* const Default = GetClass()->GetDefaultActor();
	SetCollisionSize(Default->CollisionRadius, Default->CollisionHeight);
}

void AActor::LimitProjectileSpeed()
{
	if (!Acceleration.IsZero() && Velocity.SizeSquared() > Acceleration.SizeSquared())
	{
		Velocity = Velocity.SafeNormal();
		Velocity *= Acceleration.Size();
	}
}

void AProjectile::LimitProjectileSpeed()
{
	LimitLength(Velocity, MaxSpeed);
}

void AActor::MoveAsProjectile(FLOAT DeltaSeconds)
{
	guard(AActor::MoveAsProjectile);
	if (Location.Z < KillHeight(this, 1))
	{
		eventFellOutOfWorld(Region.Zone->KillZType);
		return;
	}
	if (IsOutsideWorld(this))
	{
		GetLevel()->DestroyActor(this);
		return;
	}

	bJustTeleported = 0;
	if (bCollideActors)
		RestoreSize();

	FLOAT TimeLeft = DeltaSeconds;
	for (INT Steps = 1, NumBounces = 0; TimeLeft > 0.f; ++Steps)
	{
		if (!Acceleration.IsZero())
		{
			Velocity += Acceleration * TimeLeft;
			LimitProjectileSpeed();
		}

		// Always the way of a whole frame, also after a bounce. The projectiles of the game are made for that.
		const FLOAT StepTime = TimeLeft;
		TimeLeft = 0.f;
		FCheckResult Hit(1.f);
		Push(this, Velocity * DeltaSeconds, Hit);
		if (Hit.Time >= 1.f || bDeleteMe || bJustTeleported)
			return;

		if (ShrinkToPoint(Hit.Actor))
		{
			TimeLeft = StepTime * (1.f - Hit.Time);
			continue;
		}
		eventHitWall(Hit.Normal, Hit.Actor);
		if (bBounce)
		{
			if (NumBounces++ < 2)
				TimeLeft = StepTime * (1.f - Hit.Time);
			if (Physics == PHYS_Falling)
				MoveFalling(TimeLeft, Steps);
		}
	}
	unguard;
}
