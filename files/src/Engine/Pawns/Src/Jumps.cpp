// How fast something has to jump to land at a given place.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"
#include "NativeBinding.h"
#include "Controllers.h"

// XYSpeed: the speed over ground that is wanted, BaseZ and BaseZ + JumpZ: the limits for the speed upwards.
// GravScale: 0 for that of the actor itself.
FVector AActor::SuggestFallVelocity(const FVector& Dest, const FVector& Start, FLOAT XYSpeed, FLOAT BaseZ, FLOAT JumpZ, FLOAT MaxXYSpeed, FLOAT GravScale)
{
	guard(AActor::SuggestFallVelocity);
	const FVector Way = Dest - Start;
	const FLOAT Height = Way.Z, Distance = Way.Size2D();
	if (Distance == 0.f || XYSpeed == 0.f)
		return FVector(0, 0, Max(BaseZ, JumpZ));
	const FVector Direction = FVector(Way.X, Way.Y, 0.f) / Distance;

	const FLOAT Gravity = (PhysicsVolume->Gravity * (GravScale == 0.f ? GravityScale : GravScale)).Z;
	if (Gravity >= 0)
		return Direction * XYSpeed;
	const FLOAT UsualGravity = ((APhysicsVolume*)PhysicsVolume->GetClass()->GetDefaultActor())->Gravity.Z;
	const FLOAT HalfGravity = 0.5f * Gravity;

	// Height = Speed * Time + HalfGravity * Time²
	FLOAT Time = Distance / XYSpeed;
	if (Height < 0.f && Gravity > UsualGravity)
		Time -= appSqrt(Height / HalfGravity);
	FLOAT Up = Height / Time - HalfGravity * Time;
	if (Height > 0.f && Gravity <= UsualGravity)
		Up += 50.f;		// To be sure to get over the edge.

	if (Up < BaseZ)
	{
		// It will be in the air for longer than it has to: goes slower.
		Time = Max((-BaseZ + appSqrt(BaseZ * BaseZ + 4.f * HalfGravity * Height)) / (2.f * HalfGravity), 0.05f);
		XYSpeed = Min(MaxXYSpeed, Distance / Time);
		Up = BaseZ;
	}
	else if (Up > BaseZ + JumpZ)
	{
		XYSpeed *= (BaseZ + JumpZ) / Up;
		Up = BaseZ + JumpZ;
	}
	return FVector(Direction.X * XYSpeed, Direction.Y * XYSpeed, Up);
	unguard;
}

// A pawn runs as fast as it can and jumps not at all, with half of its strength or with all of it.
FVector APawn::SuggestJumpVelocity(const FVector& Dest, FLOAT XYSpeed, FLOAT BaseZ)
{
	guard(APawn::SuggestJumpVelocity);
	// For the editor the jump must not be higher than necessary, because the path keeps the height.
	if (GIsEditor)
		return SuggestFallVelocity(Dest, Location, XYSpeed, BaseZ, JumpZ, GroundSpeed);

	const FVector Way = Dest - Location;
	const FLOAT Height = Way.Z, Distance = Way.Size2D(), Gravity = GetGravity().Z;
	if (Distance == 0.f)
		return FVector(0, 0, Max(BaseZ, JumpZ));
	const FVector Direction = FVector(Way.X, Way.Y, 0.f) / Distance;
	if (Gravity >= 0)
		return Direction * GroundSpeed;
	const FLOAT HalfGravity = 0.5f * Gravity;

	const FLOAT ShortestTime = Distance / GroundSpeed;
	FLOAT Up = Height / ShortestTime - HalfGravity * ShortestTime;
	if (Up > BaseZ)
		Up = Up > BaseZ + 0.5f * JumpZ ? BaseZ + JumpZ : BaseZ + 0.5f * JumpZ;
	else
		Up = BaseZ;

	const FLOAT Root = Up * Up + 4.f * Height * HalfGravity;
	if (Root >= 0.f)
		XYSpeed = Min(GroundSpeed, Distance / ((-Up - appSqrt(Root)) / (2.f * HalfGravity)));
	return FVector(Direction.X * XYSpeed, Direction.Y * XYSpeed, Up);
	unguard;
}

// The recommendation for a bot that jumps to its destination.
FVector AController::EAdjustJump(FLOAT BaseZ, FLOAT XYSpeed)
{
	return Pawn ? Pawn->SuggestJumpVelocity(Destination, XYSpeed, BaseZ) : FVector(0,0,0);
}
SCRIPT_BODY(AController, EAdjustJump)
