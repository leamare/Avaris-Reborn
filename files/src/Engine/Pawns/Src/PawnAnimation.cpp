// The legs of a pawn: blends the animations for the directions in which it moves and turns. Clients do the same for the
// pawns of others, so nothing about it has to be sent.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"
#include "Controllers.h"

// Channels of the skeleton. The scripts keep the others for themselves.
enum EMovementChannel
{
	CHANNEL_TurnRight	= 2,
	CHANNEL_TurnLeft	= 3,
	CHANNEL_Move		= 4,		// Forward, back, left, right: in the order of MovementAnims.
	CHANNEL_OldMove		= 8,		// The same four, fading out after a change of the animations.
	CHANNEL_End			= 12,

	NUM_Directions		= 4,
};

// Moves the weights of some channels to zero. Channels without a weight are stopped.
void APawn::FadeOut(INT First, INT Last, FLOAT Step)
{
	guard(APawn::FadeOut);
	USkeletalMeshInstance* const Instance = Cast<USkeletalMeshInstance>(MeshInstance);
	UBOOL bAllGone = 1;
	for (INT Channel = First; Channel < Last; ++Channel)
		if (Instance->GetBlendAlpha(Channel) > 0.f)
		{
			bAllGone = 0;
			UpdateBlendAlpha(Channel, 0.f, Step);
		}
	for (INT Channel = First; bAllGone && Channel < Last; ++Channel)
	{
		SetAnimRate(Channel, 0.f);
		SetAnimFrame(Channel, 0.f);
	}
	unguard;
}

// The animations may come from another set than those of the last body.
void APawn::BindMovementChannels(USkeletalMeshInstance* Instance)
{
	guard(APawn::BindMovementChannels);
	bResetMovementChannelBinding = 0;
	for (INT Direction = 0; Direction < NUM_Directions; ++Direction)
	{
		const UMeshAnimation* const Set = Instance->FindAnimObjectForSequence(MovementAnims[Direction]);
		if (!Set || !Instance->OurActor)
			continue;
		INT Found = 0;
		for (INT Index = Instance->AnimLinkups.Num() - 1; Index >= 0; --Index)
			if (Instance->AnimLinkups(Index).Anim == Set)
				Found = Index;
		Instance->OurActor->SetMeshAnimIndex(CHANNEL_Move + Direction, Found);
	}
	eventChangeAnimation();
	unguard;
}

// Lets all of them play without a weight.
void APawn::StartMovementChannels()
{
	guard(APawn::StartMovementChannels);
	bInitializeAnimation = 1;
	if (TurnRightAnim != NAME_None)
		PlayAnim(CHANNEL_TurnRight, TurnRightAnim, 1.f, 0.1f, 1);
	if (TurnLeftAnim != NAME_None)
		PlayAnim(CHANNEL_TurnLeft, TurnLeftAnim, 1.f, 0.1f, 1);
	for (INT Direction = 0; Direction < NUM_Directions; ++Direction)
		PlayAnim(CHANNEL_Move + Direction, MovementAnims[Direction], 1.f, 0.1f, 1);
	for (INT Channel = CHANNEL_TurnRight; Channel < CHANNEL_End; ++Channel)
	{
		EnableChannelNotify(Channel, 0);
		SetBlendAlpha(Channel, 0.f);
	}
	EnableChannelNotify(CHANNEL_Move, 1);		// One of them is enough for the sound of the steps.
	unguard;
}

void APawn::AnimateTakeOffAndLanding(FLOAT DeltaSeconds)
{
	guard(APawn::AnimateTakeOffAndLanding);
	if (Physics == PHYS_Walking)
		eventPlayLandingAnimation(Velocity.Z);
	else if (bWasOnGround && Velocity.Z > 0)
		eventPlayJump();
	else if (Physics != PHYS_None && OldPhysics != PHYS_None)
		eventPlayFalling();
	UpdateAnimation(DeltaSeconds);		// Now, because what is attached to the pawn copies it in this frame.
	unguard;
}

// On the spot.
void APawn::AnimateTurning(FLOAT DeltaSeconds, FLOAT Step)
{
	guard(APawn::AnimateTurning);
	Rotation.Yaw &= 65535;
	if (Rotation.Yaw - OldRotYaw > 32768)
		OldRotYaw += 65536;
	else if (OldRotYaw - Rotation.Yaw > 32768)
		OldRotYaw -= 65536;
	const FLOAT TurnRate = FLOAT(Rotation.Yaw - OldRotYaw) / DeltaSeconds;
	OldRotYaw = Rotation.Yaw;
	if (Physics != PHYS_Walking || Role <= ROLE_SimulatedProxy)
		return;

	auto Turn = [&](INT Channel, FName Animation, UBOOL bTurns)
	{
		if (!bTurns || Animation == NAME_None)
		{
			FadeOut(Channel, Channel + 1, Step);
			return;
		}
		SetAnimSequence(Channel, Animation);
		UpdateBlendAlpha(Channel, 1.f, Step);
		ScaleAnimRate(Channel, Abs(TurnRate) / 16384.f);
	};
	Turn(CHANNEL_TurnRight, TurnRightAnim, TurnRate > 1000.f);
	Turn(CHANNEL_TurnLeft, TurnLeftAnim, TurnRate < -1000.f);
	unguard;
}

void APawn::AnimateMoving(USkeletalMeshInstance* Instance, FLOAT Step)
{
	guard(APawn::AnimateMoving);
	FVector Look = Rotation.Vector();
	if (Physics == PHYS_Walking)
		Look.Z = 0.f;
	Look = Look.SafeNormal();
	const FVector Left = (Look ^ FVector(0, 0, 1)).SafeNormal(), Moving = Acceleration.SafeNormal();
	const FLOAT Forward = Look | Moving, Aside = Left | Moving;

	// Forward and back have the full weight as soon as there is a bit of it, the animation for the side is laid over it.
	FLOAT ForwardWeight = 0.f, AsideWeight = Aside * Aside;
	if (Forward * Forward > 0.f)
	{
		ForwardWeight = 1.f;
		if (AsideWeight > 0.1f)
			AsideWeight += (Forward > 0.f ? ForwardStrafeBias : BackwardStrafeBias) * (1.f - AsideWeight);
	}

	// All of them play at one rate, that of the main direction. It follows the speed of the pawn.
	FLOAT FrameRate = 0.f;
	if (Forward != 0.f)
		FrameRate = Instance->GetAnimRateOnChannel(CHANNEL_Move + (Forward > 0.f ? 0 : 2));
	if (Aside != 0.f)
		FrameRate += Instance->GetAnimRateOnChannel(CHANNEL_Move + (Aside > 0.f ? 1 : 3));
	if (Forward != 0.f && Aside != 0.f)
		FrameRate *= 0.5f;
	const FLOAT Rate = GetMaxSpeed() / BaseMovementRate * FrameRate;

	for (INT Direction = 0; Direction < NUM_Directions; ++Direction)
	{
		const INT Channel = CHANNEL_Move + Direction, OldChannel = CHANNEL_OldMove + Direction;
		if (MovementAnims[Direction] == Instance->GetAnimSequence(Channel))
			continue;
		if (Instance->GetBlendAlpha(OldChannel) < Instance->GetBlendAlpha(Channel))
			CopyAnimation(Channel, OldChannel);
		SetAnimSequence(Channel, MovementAnims[Direction]);
	}

	const FLOAT Weights[NUM_Directions] =
	{
		Forward >= 0.f ? ForwardWeight : 0.f, Forward >= 0.f ? 0.f : ForwardWeight,
		Aside >= 0.f ? AsideWeight : 0.f, Aside >= 0.f ? 0.f : AsideWeight,
	};
	for (INT Channel = CHANNEL_Move; Channel < CHANNEL_End; ++Channel)
		UpdateBlendAlpha(Channel, Channel < CHANNEL_OldMove ? Weights[Channel - CHANNEL_Move] : 0.f, Step);

	// The feet have to come down together.
	for (INT Channel = CHANNEL_Move; Channel < CHANNEL_End; ++Channel)
		ScaleAnimRate(Channel, Rate / Instance->GetAnimRateOnChannel(Channel));
	const FLOAT Frame = Instance->GetAnimFrame(CHANNEL_Move);
	for (INT Channel = CHANNEL_Move + 1; Channel < CHANNEL_End; ++Channel)
		SetAnimFrame(Channel, Frame);
	unguard;
}

void APawn::UpdateMovementAnimation(FLOAT DeltaSeconds)
{
	guard(APawn::UpdateMovementAnimation);
	if (bAdjustSpinePitch)
		UpdatePawnSpinePitch(DeltaSeconds);		// Also on a server: shots start from there.
	if (Level->NetMode == NM_DedicatedServer)
		return;
	Mesh->MeshGetInstance(this);
	USkeletalMeshInstance* const Instance = Cast<USkeletalMeshInstance>(MeshInstance);
	if (!Instance)
		return;
	if (bResetMovementChannelBinding)
		BindMovementChannels(Instance);
	if (!bInitializeAnimation)
		StartMovementChannels();

	const FLOAT Step = DeltaSeconds / BlendChangeTime;
	if (bTearOff)
	{
		// The server has let go of it: it is dead.
		if (!bPlayedDeath)
			eventPlayDying(HitDamageType);
		FadeOut(CHANNEL_TurnRight, CHANNEL_End, Step);
		return;
	}

	if ((OldPhysics == PHYS_Falling) != (Physics == PHYS_Falling))
		AnimateTakeOffAndLanding(DeltaSeconds);
	if (bPhysicsAnimUpdate && Physics != OldPhysics && Physics != PHYS_Falling)
		eventChangeAnimation();
	const UBOOL bTakenOver = !bPhysicsAnimUpdate;		// By one of the events.
	OldPhysics = Physics;
	bWasOnGround = Physics == PHYS_Walking;
	if (bTakenOver)
		return;

	if (Physics == PHYS_Falling || MovementBlendStartTime > Level->TimeSeconds)
		FadeOut(CHANNEL_TurnRight, CHANNEL_End, Step);
	else if (Acceleration.IsZero())
	{
		if (!OldAcceleration.IsZero())
			eventChangeAnimation();
		FadeOut(CHANNEL_Move, CHANNEL_End, Step);
		AnimateTurning(DeltaSeconds, Step);
	}
	else
	{
		FadeOut(CHANNEL_TurnRight, CHANNEL_TurnLeft + 1, Step);
		AnimateMoving(Instance, Step);
	}
	unguard;
}

void APawn::UpdatePawnSpinePitch(FLOAT)
{
}
