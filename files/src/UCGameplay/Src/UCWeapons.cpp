// Starting point: ArenaWeapon.cpp of OpenUT2k4 by GloriousEggroll (https://github.com/GloriousEggroll/OpenUT2k4, MIT License).
// The systems of Unreal Championship 2 were written anew for Avaris Reborn, no code was copied.

// Weapons, what the other players see of them, and projectiles.
#include "UCGameplay.h"

IMPLEMENT_CLASS(AUCCombo);
IMPLEMENT_CLASS(AUCProjectile);
IMPLEMENT_CLASS(AUCWeapon);
IMPLEMENT_CLASS(AUCWeap_Melee);
IMPLEMENT_CLASS(AUCWeaponAttachment);

// What is known about an animation of the weapon. Rate and frame do not matter: the list has the length at normal speed.
FAnimInfo AUCWeapon::GetAnimInfo(FName Sequence, Script::Optional<FLOAT> Rate, Script::Optional<FLOAT> CurrentFrame)
{
	for (INT Index = 0; Index < AnimList.Num(); ++Index)
		if (AnimList(Index).Anim == Sequence)
			return AnimList(Index);

	FAnimInfo Nothing;
	appMemzero(&Nothing, sizeof(Nothing));
	return Nothing;
}
SCRIPT_BODY(AUCWeapon, GetAnimInfo)

// =====================================================================================================================
//  Weapon in the hands of a pawn
// =====================================================================================================================

UBOOL AUCWeaponAttachment::Tick(FLOAT DeltaSeconds, ELevelTick TickType)
{
	if (!Super::Tick(DeltaSeconds, TickType))
		return 0;
	AUCPawn* const Holder = Cast<AUCPawn>(Instigator);
	if (!Holder || (AlphaTimer <= 0.f && Holder->IsLocallyControlled()))
		return 1;

	const AUCWeaponAttachment* const Normal = GetClass()->GetDefaultObject<AUCWeaponAttachment>();

	// Like the pawn the weapon becomes larger with the distance, so that it can still be seen.
	UClient* const Client = UEngine::GEngine->Client;
	if (Level->bUseDynamicDrawScale && Client && Client->Viewports.Num() == 1)
	{
		const APlayerController* const Player = Client->Viewports(0)->Actor;
		FLOAT Scale = Normal->DrawScale;
		if (Player && !Player->bInterpolating && Player->ViewTarget && Player->ViewTarget != Holder)
		{
			const FLOAT Distance = (Holder->Location - Player->ViewTarget->Location).Size();
			if (Distance >= StartScaleDistance)
			{
				const FLOAT Part = (Distance - StartScaleDistance) / (EndScaleDistance - StartScaleDistance) * Player->FovAngle / Player->DefaultFOV;
				Scale += Scale * (MaxDistanceScaling - 1.f) * Min(Part, 1.f);
			}
		}
		Scale *= Holder->WeaponAttachmentScale;

		if (Scale != DrawScale)
		{
			SetDrawScale(Scale);
			if (ExtraEffect)
				ExtraEffect->SetDrawScale(Scale);
			if (FX_Emitter)
			{
				FX_Emitter->SetDrawScale(Scale);
				if (AActor* const Carrier = FX_Emitter->Base)
				{
					// The effect stays at the same spot of the larger weapon.
					FX_Emitter->RelativeLocation = Normal->FX_RelativeLoc * (Scale / Holder->DrawScale);
					const FVector Place = Carrier->Location + FX_Emitter->RelativeLocation.TransformVectorBy(GMath.UnitCoords * Carrier->Rotation);
					GetLevel()->FarMoveActor(FX_Emitter, Place, 0, 0, 1);
				}
			}
		}
	}

	// A weapon that is drawn fades in, one that is put away fades out.
	if (AlphaTimer > 0.f)
	{
		AlphaTimer -= DeltaSeconds;
		if (!Holder->AlphaActors.IsValidIndex(AlphaActorIndex) || Holder->AlphaActors(AlphaActorIndex).AlphaActor != this)
			AlphaActorIndex = Holder->GetAlphaActorIdx(this);
		if (AlphaActorIndex >= 0)
		{
			FAlphaActorInfo& Info = Holder->AlphaActors(AlphaActorIndex);
			const UBOOL bGoesOn = AlphaTimer > 0.f;
			const FLOAT Left = AlphaTimer / Normal->AlphaTimer;
			Info.bForceAlpha = bGoesOn;
			Info.ForceAlpha = bGoesOn ? Clamp<INT>(appTrunc((bPendingDestroy ? Left : 1.f - Left) * 255.f), 1, 255) : 255;
			Holder->ApplyAlphaSkins();
		}
	}
	return 1;
}

// =====================================================================================================================
//  Projectiles
// =====================================================================================================================

// The explosion of a projectile comes to a client as a flag; the client has to play it.
static UBOOL bHadExploded = 0;

void AUCProjectile::PreNetReceive()
{
	bHadExploded = bExploded;
	Super::PreNetReceive();
}

void AUCProjectile::PostNetReceive()
{
	Super::PostNetReceive();
	if (bExploded && !bHadExploded)
		eventExplode(Location, Velocity.SafeNormal(), NULL);
}

// A perfect homing projectile flies straight to the place. Others are pulled to the place where the target will be, but
// only sideways, so that they neither speed up nor brake.
void AUCProjectile::SteerTo(const FVector& Place, const FVector& PlaceAhead)
{
	if (bPerfectHome)
	{
		Velocity = (Place - Location).SafeNormal() * Speed;
		if (bUpdateSimulatedPosition)
			bNetDirty = 1;
	}
	else if (!Velocity.IsZero())
	{
		Acceleration = (PlaceAhead - Location).SafeNormal() * HomeAccelScale;
		Acceleration -= Acceleration.ProjectOnTo(Velocity);
	}
}

UBOOL AUCProjectile::Tick(FLOAT DeltaSeconds, ELevelTick TickType)
{
	const UBOOL bTicked = Super::Tick(DeltaSeconds, TickType);
	if (!bTicked || bDeleteMe || bExploded)
		return bTicked;

	if (bHomeToTarget && HomeTarget)
	{
		if (HomeTarget->IsAPawn() && ((APawn*)HomeTarget)->Health <= 0)
		{
			bHomeToTarget = 0;
			bNetDirty = 1;
		}
		else
			SteerTo(HomeTarget->Location, HomeTarget->Location + HomeTarget->Velocity * HomeLeadPct);
	}
	if (bHomeToLocation)
		SteerTo(HomeLocation, HomeLocation);

	const FVector Stay(0.f, 0.f, 0.f);
	if (bRotationByVelocity && Physics != PHYS_None)
	{
		FCheckResult Hit(1.f);
		FRotator Turn = (bRotationInverted ? Velocity : -Velocity).Rotation();
		Turn.Roll += Rotation.Roll;
		GetLevel()->MoveActor(this, Stay, Turn, Hit);
	}
	if (bTrailRotationByVelocity)
	{
		for (INT Index = 0; Index < TrailEmitter.Num(); ++Index)
		{
			FCheckResult Hit(1.f);
			if (TrailEmitter(Index))
				GetLevel()->MoveActor(TrailEmitter(Index), Stay, Velocity.Rotation(), Hit);
		}
	}

	// The one who reflected the projectile may have a combo that shows in its trail.
	if (Level->NetMode != NM_DedicatedServer && !bTrailsDelayed && ReflectCount != OldReflectCount)
	{
		OldReflectCount = ReflectCount;
		if (const AUCPawn* const Sender = Cast<AUCPawn>(Instigator))
		{
			if (Sender->bUDamage)
				eventSpawnExtraFX(UDamageTrailEmitterClass);
			else if (Sender->bVampire)
				eventSpawnExtraFX(VampireTrailEmitterClass);
		}
	}
	return 1;
}
