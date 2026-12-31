// UE2NetActors.cpp of OpenUT2k4 by GloriousEggroll and contributors (https://github.com/GloriousEggroll/OpenUT2k4,
// MIT License) was used as closest reference implementation.

// What a server tells the clients about the actors of the game: each list names the members that the client has to know
// under the conditions that the replication blocks of the scripts give.
#include "UCGameplay.h"
#include "ChangeList.h"

INT* AUCPlayerController::GetOptimizedRepList(BYTE* Defaults, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel)
{
	FChangeList List(this, Map, Channel, Super::GetOptimizedRepList(Defaults, Retire, Ptr, Map, Channel));
	if (bNetDirty)
	{
		FLAG(AUCPlayerController, bIsLocked);
		VALUE(AUCPlayerController, MasterHijackKey);
	}
	if (bNetOwner)
		FLAG(AUCPlayerController, bForceFaceEnemy);
	return List.End;
}

INT* AUCPawn::GetOptimizedRepList(BYTE* Defaults, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel)
{
	FChangeList List(this, Map, Channel, Super::GetOptimizedRepList(Defaults, Retire, Ptr, Map, Channel));
	if (bTearOff)
		FLAG(AUCPawn, bWasWalking);
	if (bNetInitial || bNetDirty)
	{
		VALUE(AUCPawn, FullBodyID);
		VALUE(AUCPawn, UpperBodyID);
		VALUE(AUCPawn, FullBodyCnt);
		VALUE(AUCPawn, UpperBodyCnt);
		VALUE(AUCPawn, WeaponAnimType);
	}
	if (bNetDirty)
	{
		VALUE(AUCPawn, DamageFlashCount);
		FLAG(AUCPawn, bInstantDeRes);
		if (bNetOwner)
		{
			VALUE(AUCPawn, MeleeWeapon);
			VALUE(AUCPawn, MaxMultiJump);
			VALUE(AUCPawn, MultiJumpBoost);
			VALUE(AUCPawn, MultiJumpRemaining);
			VALUE(AUCPawn, PickupNotifier);
			VALUE(AUCPawn, CurrentCombo);
			VALUE(AUCPawn, ExtraMultiJumpAdrenCost);
		}
		VALUE(AUCPawn, Shield);
		FLAG(AUCPawn, bIronSpirit);
		FLAG(AUCPawn, bInvis);
		FLAG(AUCPawn, bComboShield);
		FLAG(AUCPawn, bUDamage);
		FLAG(AUCPawn, bQuakeRun);
		FLAG(AUCPawn, bWraith);
		FLAG(AUCPawn, bSilent);
		FLAG(AUCPawn, bDisplacement);
		FLAG(AUCPawn, bNimble);
		FLAG(AUCPawn, bMeleeSetPhysicsNone);
		FLAG(AUCPawn, bSpawnProtection);
		FLAG(AUCPawn, bAllowMeleeJumpAttack);
	}
	return List.End;
}

INT* AUCProjectile::GetOptimizedRepList(BYTE* Defaults, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel)
{
	FChangeList List(this, Map, Channel, Super::GetOptimizedRepList(Defaults, Retire, Ptr, Map, Channel));
	if (bNetDirty)
	{
		FLAG(AUCProjectile, bExploded);
		FLAG(AUCProjectile, bHomeToTarget);
		FLAG(AUCProjectile, bHomeToLocation);
		FLAG(AUCProjectile, bCanHitInstigator);
		if (bExploded)
			FLAG(AUCProjectile, bEMPExplode);
		if (bHomeToTarget)
			VALUE(AUCProjectile, HomeTarget);
		if (bHomeToLocation)
			VALUE(AUCProjectile, HomeLocation);
		if (bHomeToTarget || bHomeToLocation)
			VALUE(AUCProjectile, HomeAccelScale);
	}
	return List.End;
}

// Without the list of AActor: only the owner of a combo gets it, and nothing but what is named here.
INT* AUCCombo::GetOptimizedRepList(BYTE* Defaults, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel)
{
	FChangeList List(this, Map, Channel, Ptr);
	if (bNetDirty && bNetOwner)
	{
		if (bNetInitial)
		{
			VALUE(AActor, Owner);
			VALUE(AActor, Instigator);
		}
		VALUE(AUCCombo, NextCombo);
		VALUE(AUCCombo, Duration);
		VALUE(AUCCombo, TotalDuration);
		FLAG(AUCCombo, bHasFlag);
	}
	return List.End;
}

// The members that the list above can name, with the values that a new client starts from.
void AUCCombo::CreateRecentMap(TMap<_WORD, TArray<BYTE>*>& RecentMap)
{
	AddOwnToRecentMap(this, RecentMap, { LISTED(AActor, Owner), LISTED(AActor, Instigator) });
}

// Continues the list of AInventory. What AWeapon would add is not sent for these weapons.
INT* AUCWeapon::GetOptimizedRepList(BYTE* Defaults, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel)
{
	FChangeList List(this, Map, Channel, AInventory::GetOptimizedRepList(Defaults, Retire, Ptr, Map, Channel));
	if (bNetDirty && bNetOwner)
	{
		FLAG(AUCWeapon, bDidComboFlag);
		VALUE(AUCWeapon, KnockBackDirX);
		VALUE(AUCWeapon, KnockBackDirY);
		FLAG(AUCWeapon, bComboAvailable);
		FLAG(AUCWeapon, bReadyToFire);
		FLAG(AUCWeapon, bAllowAltFire);
	}
	return List.End;
}

INT* AUCWeaponAttachment::GetOptimizedRepList(BYTE* Defaults, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel)
{
	FChangeList List(this, Map, Channel, Super::GetOptimizedRepList(Defaults, Retire, Ptr, Map, Channel));
	if (bReplicateFXVars && bNetDirty && (!bNetOwner || bReplicateToAll))
	{
		VALUE(AUCWeaponAttachment, FX_Actor);
		VALUE(AUCWeaponAttachment, FX_Location);
		VALUE(AUCWeaponAttachment, FX_Normal);
	}
	return List.End;
}
