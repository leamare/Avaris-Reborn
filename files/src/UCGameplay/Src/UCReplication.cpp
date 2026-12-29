// Starting point: UE2NetActors.cpp of OpenUT2k4 by GloriousEggroll (https://github.com/GloriousEggroll/OpenUT2k4, MIT License).
// The systems of Unreal Championship 2 were written anew for Avaris Reborn, no code was copied.

// What a server tells the clients about the actors of the game: each list names the members that the client has to know
// under the conditions that the replication blocks of the scripts give.
#include "UCGameplay.h"
#include "UnNet.h"

namespace
{

// Collects the members whose value is not the one that the client got last.
class FChangeList
{
public:
	FChangeList(AActor* InActor, UPackageMap* InMap, UActorChannel* InChannel, INT* InEnd)
	:	End(InEnd), Actor(InActor), Map(InMap), Channel(InChannel)
	{}

	template<class T> void Check(UProperty* Property, const T& Value)
	{
		if (Differs(*(const T*)Sent(Property), Value))
			*End++ = Property->RepIndex;
	}
	void CheckFlag(UProperty* Property, UBOOL bValue)
	{
		const UBOOL bSent = (*(const BITFIELD*)Sent(Property) & ((UBoolProperty*)Property)->BitMask) != 0;
		if (bSent != bValue)
			*End++ = Property->RepIndex;
	}

	INT* End;

private:
	const BYTE* Sent(UProperty* Property) const
	{
		const BYTE* Value = Channel->GetMapValueAddr(Property->Offset, Actor->bNetTemporary);
		return Value ? Value : Actor->GetClass()->GetDefaultsSafe(Property->Offset);
	}

	// Bit by bit, because the client has to get the exact number.
	template<class T> UBOOL Differs(const T& Sent, const T& Value) const	{ return appMemcmp(&Sent, &Value, sizeof(T)) != 0; }

	template<class T> UBOOL Differs(T* const& Sent, T* const& Value) const
	{
		if (Map->CanSerializeObject(Value))
			return Sent != Value;
		// The client does not know this object yet. It gets nothing for now, and the actor stays on the list.
		Channel->bActorMustStayDirty = 1;
		return Sent != NULL;
	}

	AActor*			Actor;
	UPackageMap*	Map;
	UActorChannel*	Channel;
};

} // namespace

#define LISTED(cls, member) \
	([]{ static UProperty* const Property = FindObjectChecked<UProperty>(cls::StaticClass(), TEXT(#member)); return Property; }())
#define VALUE(cls, member)	List.Check(LISTED(cls, member), member)
#define FLAG(cls, member)	List.CheckFlag(LISTED(cls, member), member)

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
	UObject* Fresh = StaticConstructObject(GetClass());
	AddToRecentMap(LISTED(AActor, Owner), (BYTE*)Fresh, RecentMap);
	AddToRecentMap(LISTED(AActor, Instigator), (BYTE*)Fresh, RecentMap);
	for (UProperty* Property = GetClass()->PropertyLink; Property && Property->GetOuter() != AActor::StaticClass(); Property = Property->PropertyLinkNext)
		AddToRecentMap(Property, (BYTE*)Fresh, RecentMap);
	delete Fresh;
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
