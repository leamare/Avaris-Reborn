// What a server tells the clients about the actors of the engine. Each list names the members that a client has to know,
// under the conditions that the replication blocks of the scripts give. Only what the client does not know yet is sent.
//
// UE2NetActors.cpp of OpenUT2k4 by GloriousEggroll and contributors (https://github.com/GloriousEggroll/OpenUT2k4,
// MIT License) was used as closest reference implementation.

#include "Engine.h"
#include "ChangeList.h"

typedef TMap<_WORD, TArray<BYTE>*> FRecentMap;

/*-----------------------------------------------------------------------------
	The values that a new client starts from.
-----------------------------------------------------------------------------*/

// The channel owns the copy and gives it free.
void AActor::AddToRecentMap(UProperty* Property, BYTE* Default, FRecentMap& RecentMap)
{
	guardSlow(AActor::AddToRecentMap);
	if (!(Property->PropertyFlags & CPF_Net))
		return;

	// Up to 32 flags share one place.
	UBoolProperty* const Flag = Cast<UBoolProperty>(Property, CLASS_IsAUBoolProperty);
	TArray<BYTE>** const Shared = Flag ? RecentMap.Find(Property->Offset) : NULL;
	const INT Size = Property->GetSize();
	TArray<BYTE>* const Copy = Shared ? *Shared : NEW TArray<BYTE>(Size);
	BYTE* const Value = &(*Copy)(0);
	if (!Shared)
	{
		if (Property->PropertyFlags & CPF_NeedCtorLink)
		{
			appMemzero(Value, Size);
			Property->CopyCompleteValue(Value, Default + Property->Offset);
		}
		else
		{
			appMemcpy(Value, Default + Property->Offset, Size);
		}
		RecentMap.Add(Property->Offset, Copy);
	}

	// The client may have another configuration, so its value is not known.
	if (Property->PropertyFlags & CPF_Config)
	{
		if (Flag)
			*(BITFIELD*)Value &= ~Flag->BitMask;
		else if (!(Property->PropertyFlags & CPF_NeedCtorLink))
			appMemzero(Value, Size);
		else
			Property->ClearValue(Value);
	}
	unguardSlow;
}

static void AddAll(AActor* Actor, FRecentMap& RecentMap)
{
	UClass* const Class = Actor->GetClass();
	for (UProperty* Property = Class->PropertyLink; Property; Property = Property->PropertyLinkNext)
		Actor->AddToRecentMap(Property, &Class->Defaults(0), RecentMap);
}

void AddOwnToRecentMap(AActor* Actor, FRecentMap& RecentMap, std::initializer_list<UProperty*> OfActor)
{
	UClass* const Class = Actor->GetClass();
	for (UProperty* const Property : OfActor)
		Actor->AddToRecentMap(Property, &Class->Defaults(0), RecentMap);
	for (UProperty* Property = Class->PropertyLink; Property && Property->GetOuter() != AActor::StaticClass(); Property = Property->PropertyLinkNext)
		Actor->AddToRecentMap(Property, &Class->Defaults(0), RecentMap);
}

void AActor::CreateRecentMap(FRecentMap& RecentMap)
{
	guard(AActor::CreateRecentMap);
	AddAll(this, RecentMap);
	unguard;
}

void AReplicationInfo::CreateRecentMap(FRecentMap& RecentMap)
{
	guard(AReplicationInfo::CreateRecentMap);
	if (bSkipActorPropertyReplication)
		AddOwnToRecentMap(this, RecentMap, { LISTED(AActor, Owner) });
	else
		AddAll(this, RecentMap);
	unguard;
}

void APickup::CreateRecentMap(FRecentMap& RecentMap)
{
	guard(APickup::CreateRecentMap);
	if (bOnlyReplicateHidden)
		AddOwnToRecentMap(this, RecentMap, { LISTED(AActor, bHidden), LISTED(AActor, Rotation) });
	else
		AddAll(this, RecentMap);
	unguard;
}

void AProjectile::CreateRecentMap(FRecentMap& RecentMap)
{
	guard(AProjectile::CreateRecentMap);
	AddOwnToRecentMap(this, RecentMap, { LISTED(AActor, Rotation), LISTED(AActor, Velocity), LISTED(AActor, Physics), LISTED(AActor, DrawScale),
		LISTED(AActor, DrawType), LISTED(AActor, Instigator), LISTED(AActor, LightType) });
	unguard;
}

// A script changed a member that clients may have to know.
void AActor::NetDirty(UProperty* Property)
{
	if (!Property || !(Property->PropertyFlags & CPF_Net))
		return;
	bNetDirty = 1;
	if (bImmediatelyReplicateWhenDirty)
		NetUpdateTime = Level ? Level->TimeSeconds - 1.f : -1.f;
}

// How urgent the actor is, compared with the others that wait.
FLOAT AActor::GetNetPriority(FVector& ViewPos, FVector& ViewDir, AActor* Sent, FLOAT Time, FLOAT Lag)
{
	const FLOAT Waited = NetPriority * Time;
	return bAlwaysRelevant ? Waited * ::Min(NetUpdateFrequency * 0.1f, 1.f) : Waited;
}

/*-----------------------------------------------------------------------------
	All actors.
-----------------------------------------------------------------------------*/

INT* AActor::GetOptimizedRepList(BYTE* Defaults, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel)
{
	guard(AActor::GetOptimizedRepList);
	if (bSkipActorPropertyReplication && !bNetInitial)
		return Ptr;

	FChangeList List(this, Map, Channel, Ptr);
	const bool bShowsMesh = IsDTMesh() || DrawType == DT_StaticMesh;

	if (bReplicateMovement && RemoteRole == ROLE_AutonomousProxy)
	{
		// The client moves it itself.
		if (bNetInitial)
		{
			if (bShowsMesh)
				VALUE(AActor, Rotation);
			VALUE(AActor, GravityScale);
		}
	}
	else if (bReplicateMovement)
	{
		// Who has left a base is sent with the place, because the client knew only the distance to the base.
		const bool bWasBased = List.Sent<AActor*>(LISTED(AActor, Base)) != NULL;
		const bool bHasLeftBase = !bCompressedPosition && !Base && bWasBased;
		if (bHasLeftBase)
			List.Add(LISTED(AActor, Location));
		VALUE(AActor, Base);
		FLAG(AActor, bOnlyDrawIfAttached);

		if (Base && !Base->bWorldGeometry)
		{
			VALUE(AActor, RelativeLocation);
			VALUE(AActor, RelativeRotation);
			VALUE(AActor, AttachmentBone);
			if (!bCompressedPosition && !bWasBased)
				VALUE(AActor, Location);
		}
		else if (!bCompressedPosition && (RemoteRole < ROLE_SimulatedProxy || bNetInitial || bUpdateSimulatedPosition))
		{
			// The first packet has the place at its start.
			if (!bNetInitial && !bHasLeftBase)
				VALUE(AActor, Location);
			if (bShowsMesh && !(bNetInitial && bNetInitialRotation))
				VALUE(AActor, Rotation);
		}
		if (Physics == PHYS_Rotating)
		{
			FLAG(AActor, bFixedRotationDir);
			FLAG(AActor, bRotateToDesired);
			VALUE(AActor, RotationRate);
			VALUE(AActor, DesiredRotation);
		}

		// One that the client simulates needs its speed only from time to time, the others while they fall.
		const bool bSimulated = RemoteRole == ROLE_SimulatedProxy;
		const bool bFull = bSimulated && !bCompressedPosition && (bNetInitial || bUpdateSimulatedPosition);
		if (bFull || bNetInitial || !bSimulated)
			VALUE(AActor, Physics);
		if (bFull || (!bSimulated && Physics == PHYS_Falling))
			VALUE(AActor, Velocity);
		if (bFull || (bSimulated ? bNetInitial : Physics == PHYS_Falling))
			VALUE(AActor, GravityScale);
	}

	if (bNetDirty)
	{
		if (bReplicateDrawAttributes)
		{
			// DrawScale3D is missing because a vector is rounded on the way.
			VALUE(AActor, DrawScale);
			VALUE(AActor, DrawType);
			FLAG(AActor, bOnlyOwnerSee);
			VALUE(AActor, Texture);
		}
		FLAG(AActor, bCollideActors);
		FLAG(AActor, bCollideWorld);
		VALUE(AActor, Style);
		if (bReplicatePrePivot && bShowsMesh)
			VALUE(AActor, PrePivot);
		if (bCollideActors || bCollideWorld)
		{
			FLAG(AActor, bProjTarget);
			FLAG(AActor, bBlockActors);
			FLAG(AActor, bBlockPlayers);
			VALUE(AActor, CollisionRadius);
			VALUE(AActor, CollisionHeight);
		}
		if (!bSkipActorPropertyReplication)
		{
			// A client may never get to know these two. The actor would then be sent as new again and again.
			VALUE(AActor, Owner);
			if (bReplicateInstigator)
				VALUE(AActor, Instigator);
		}
		if (IsDTMesh())
		{
			VALUE(AActor, AmbientGlow);
			FLAG(AActor, bUnlit);
			if (!bNoRepMesh)
				VALUE(AActor, Mesh);
		}
		else if (DrawType == DT_StaticMesh)
		{
			VALUE(AActor, StaticMesh);
		}
		VALUE(AActor, LightType);
	}

	FLAG(AActor, bHidden);
	VALUE(AActor, Role);
	if (!bClientDemoRecording || !bTearOff)
		VALUE(AActor, RemoteRole);
	FLAG(AActor, bNetOwner);
	FLAG(AActor, bTearOff);
	FLAG(AActor, bHardAttach);
	return List.End;
	unguard;
}

/*-----------------------------------------------------------------------------
	Pawns and controllers.
-----------------------------------------------------------------------------*/

INT* APawn::GetOptimizedRepList(BYTE* Defaults, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel)
{
	guard(APawn::GetOptimizedRepList);
	FChangeList List(this, Map, Channel, Ptr);
	if (bNetOwner && !bSkipActorPropertyReplication && bNetDirty)
		VALUE(APawn, Inventory);

	bCompressedPosition = 0;
	if (!bNetOwner || bDemoRecording)
	{
		const FLOAT Now = Level->TimeSeconds;
		const bool bFree = Base ? Base->bWorldGeometry : List.Sent<AActor*>(LISTED(AActor, Base)) == NULL;
		if (bUseCompressedPosition && !bFree)
		{
			// The base carries the pawn on the client as well.
			VALUE(AActor, Rotation);
		}
		else if (bUseCompressedPosition)
		{
			// Place, rotation and speed together in a few bytes. Who does not change the speed is sent once per second.
			const bool bNewVelocity = Velocity != List.Sent<FVector>(LISTED(AActor, Velocity));
			if (bNewVelocity || (Now - LastLocTime > 1.f && Physics == PHYS_Walking))
			{
				LastLocTime = Now;
				bCompressedPosition = 1;
				PawnPosition.Location = Location;
				PawnPosition.Rotation = Rotation;
				if (bNewVelocity)
					PawnPosition.Velocity = Velocity;
				else	// A new value each time, or the client would not notice it.
					PawnPosition.Velocity = FVector(0, 0, PawnPosition.Velocity == FVector(0, 0, -1) ? -2.f : -1.f);
				List.Add(LISTED(APawn, PawnPosition));
				List.MarkSent(LISTED(AActor, Location), Location);
				List.MarkSent(LISTED(AActor, Rotation), Rotation);
				List.MarkSent(LISTED(AActor, Velocity), PawnPosition.Velocity);
			}
		}

		// The rest follows ten times per second.
		if (!bTearOff && !bNetOwner && Now - Channel->LastFullUpdateTime < 0.09f)
		{
			VALUE(APawn, PlayerReplicationInfo);
			return List.End;
		}
	}
	Channel->LastFullUpdateTime = Level->TimeSeconds;

	List.End = Super::GetOptimizedRepList(Defaults, Retire, List.End, Map, Channel);
	if (bNetDirty)
	{
		if (bNetInitial)
		{
			VALUE(APawn, MaxHealthAmount);
			VALUE(APawn, SuperHealthAmount);
		}
		VALUE(APawn, PlayerReplicationInfo);
		VALUE(APawn, Health);
		FLAG(APawn, bIsStunned);
		FLAG(APawn, bStunLocked);
		VALUE(APawn, StunDuration);
		FLAG(APawn, bIsShielded);
		FLAG(APawn, bShieldFailed);
		FLAG(APawn, bShieldBroken);
		FLAG(APawn, bIsLockable);
		FLAG(APawn, bUseDesiredPrePivot);
		FLAG(APawn, bLockBreakable);
		VALUE(APawn, RepAdrenaline);
		if ((bNetOwner || List.Sent<AController*>(LISTED(APawn, Controller))) && (!Controller || Map->CanSerializeObject(Controller)))
			VALUE(APawn, Controller);
		if (bNetOwner)
		{
			VALUE(APawn, GroundSpeed);
			VALUE(APawn, AirSpeed);
			VALUE(APawn, AccelRate);
			VALUE(APawn, JumpZ);
			VALUE(APawn, AirControl);
			VALUE(APawn, CurrentSceneManager);
			VALUE(APawn, ExplosiveAmmoAmount);
			VALUE(APawn, EnergyAmmoAmount);
			VALUE(APawn, StunMeter);
		}
		FLAG(APawn, bAdrenalineEnabled);
		FLAG(APawn, bDrawAdrenalineOnHUD);
		VALUE(APawn, HitDamageType);
		FLAG(APawn, bSimulateGravity);
		if (bTearOff)
			VALUE(APawn, TearOffMomentum);
	}
	if (!bNetOwner)
		VALUE(APawn, SpinePitch);
	return List.End;
	unguard;
}

INT* AController::GetOptimizedRepList(BYTE* Defaults, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel)
{
	guard(AController::GetOptimizedRepList);
	FChangeList List(this, Map, Channel, Super::GetOptimizedRepList(Defaults, Retire, Ptr, Map, Channel));
	if (bNetDirty)
	{
		VALUE(AController, PlayerReplicationInfo);
		VALUE(AController, Pawn);
		if (bNetOwner)
		{
			VALUE(AController, PawnClass);
			VALUE(AController, Enemy);
			VALUE(AController, Target);
			FLAG(AController, bInfiniteAmmo);
			if (bNetInitial)
				FLAG(AController, bLockingAllowed);
		}
	}
	if (bDemoRecording)
	{
		VALUE(AActor, Rotation);
		if (!bNetDirty)
			VALUE(AController, Pawn);
		if (RemoteRole == ROLE_AutonomousProxy)
			VALUE(AActor, Location);
	}
	return List.End;
	unguard;
}

INT* APlayerController::GetOptimizedRepList(BYTE* Defaults, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel)
{
	guard(APlayerController::GetOptimizedRepList);
	FChangeList List(this, Map, Channel, Super::GetOptimizedRepList(Defaults, Retire, Ptr, Map, Channel));
	if (bNetOwner && bNetDirty)
	{
		VALUE(APlayerController, CameraType);
		FLAG(APlayerController, bFirstPersonOnly);
		FLAG(APlayerController, bThirdPersonOnly);
	}
	if (bNetOwner && bNetInitial)
		VALUE(APlayerController, NetGamepadID);
	return List.End;
	unguard;
}

/*-----------------------------------------------------------------------------
	Parts of the level.
-----------------------------------------------------------------------------*/

INT* AMover::GetOptimizedRepList(BYTE* Defaults, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel)
{
	guard(AMover::GetOptimizedRepList);
	FChangeList List(this, Map, Channel, Super::GetOptimizedRepList(Defaults, Retire, Ptr, Map, Channel));
	if (bNetDirty)
	{
		VALUE(AMover, SimOldPos);
		VALUE(AMover, SimOldRotPitch);
		VALUE(AMover, SimOldRotYaw);
		VALUE(AMover, SimOldRotRoll);
		VALUE(AMover, SimInterpolate);
		VALUE(AMover, RealPosition);
		VALUE(AMover, RealRotation);
	}
	VALUE(AActor, Velocity);
	return List.End;
	unguard;
}

INT* APhysicsVolume::GetOptimizedRepList(BYTE* Defaults, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel)
{
	guard(APhysicsVolume::GetOptimizedRepList);
	FChangeList List(this, Map, Channel, Super::GetOptimizedRepList(Defaults, Retire, Ptr, Map, Channel));
	if (!bSkipActorPropertyReplication || bNetInitial)
	{
		VALUE(AActor, Location);
		VALUE(AActor, Rotation);
		VALUE(AActor, Base);
		if (Base && !Base->bWorldGeometry)
		{
			VALUE(AActor, RelativeLocation);
			VALUE(AActor, RelativeRotation);
			VALUE(AActor, AttachmentBone);
		}
	}
	if (bNetDirty)
		VALUE(APhysicsVolume, Gravity);
	return List.End;
	unguard;
}

INT* ALevelInfo::GetOptimizedRepList(BYTE* Defaults, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel)
{
	guard(ALevelInfo::GetOptimizedRepList);
	FChangeList List(this, Map, Channel, Super::GetOptimizedRepList(Defaults, Retire, Ptr, Map, Channel));
	if (bNetDirty)
	{
		VALUE(ALevelInfo, Pauser);
		VALUE(ALevelInfo, TimeDilation);
		VALUE(ALevelInfo, DefaultGravity);
		VALUE(ALevelInfo, GRI);
	}
	if (bNetInitial)
		VALUE(ALevelInfo, DetailMode);
	return List.End;
	unguard;
}

/*-----------------------------------------------------------------------------
	Facts about the game and its players.
-----------------------------------------------------------------------------*/

INT* AReplicationInfo::GetOptimizedRepList(BYTE* Defaults, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel)
{
	return bSkipActorPropertyReplication ? Ptr : Super::GetOptimizedRepList(Defaults, Retire, Ptr, Map, Channel);
}

INT* APlayerReplicationInfo::GetOptimizedRepList(BYTE* Defaults, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel)
{
	guard(APlayerReplicationInfo::GetOptimizedRepList);
	FChangeList List(this, Map, Channel, Super::GetOptimizedRepList(Defaults, Retire, Ptr, Map, Channel));
	if (!bNetDirty)
		return List.End;

	VALUE(APlayerReplicationInfo, Score);
	VALUE(APlayerReplicationInfo, Deaths);
	FLAG(APlayerReplicationInfo, bHasFlag);
	VALUE(APlayerReplicationInfo, PlayerSkill);
	if (!bNetOwner || bDemoRecording)
	{
		VALUE(APlayerReplicationInfo, Ping);
		VALUES(APlayerReplicationInfo, XUID);
		VALUE(APlayerReplicationInfo, GamerTag);
	}
	VALUE(APlayerReplicationInfo, PlayerVolume);
	VALUE(APlayerReplicationInfo, PlayerZone);
	VALUE(APlayerReplicationInfo, TeamSwitches);
	VALUE(APlayerReplicationInfo, PlayerID);
	VALUE(APlayerReplicationInfo, PlayerName);
	VALUE(APlayerReplicationInfo, Team);
	VALUE(APlayerReplicationInfo, TeamID);
	VALUE(APlayerReplicationInfo, VoiceType);
	FLAG(APlayerReplicationInfo, bIsFemale);
	FLAG(APlayerReplicationInfo, bIsSpectator);
	FLAG(APlayerReplicationInfo, bOnlySpectator);
	FLAG(APlayerReplicationInfo, bWaitingPlayer);
	FLAG(APlayerReplicationInfo, bDead);
	FLAG(APlayerReplicationInfo, bReadyToPlay);
	FLAG(APlayerReplicationInfo, bOutOfLives);
	VALUE(APlayerReplicationInfo, replicatedLocation);
	VALUE(APlayerReplicationInfo, replicatedRotation);
	VALUE(APlayerReplicationInfo, Handicap);
	if (bNetInitial)
	{
		FLAG(APlayerReplicationInfo, bBot);
		VALUE(APlayerReplicationInfo, StartTime);
		FLAG(APlayerReplicationInfo, bDedicatedServerSpectator);
		VALUE(APlayerReplicationInfo, ExtraPRI);
		VALUE(APlayerReplicationInfo, EnergyWeaponClassName);
		VALUE(APlayerReplicationInfo, ExplosiveWeaponClassName);
		if (bNetOwner)
			VALUE(AActor, Owner);
	}
	VALUE(APlayerReplicationInfo, NumLives);
	VALUE(APlayerReplicationInfo, PawnClass);
	FLAG(APlayerReplicationInfo, bDoneLoading);
	if (bNetOwner)
		VALUE(APlayerReplicationInfo, RespawnDelay);
	return List.End;
	unguard;
}

INT* AExtraPlayerReplicationInfo::GetOptimizedRepList(BYTE* Defaults, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel)
{
	guard(AExtraPlayerReplicationInfo::GetOptimizedRepList);
	FChangeList List(this, Map, Channel, Super::GetOptimizedRepList(Defaults, Retire, Ptr, Map, Channel));
	if (bNetInitial)
	{
		VALUE(AExtraPlayerReplicationInfo, NextExtraPRI);
		if (bNetOwner)
			VALUE(AActor, Owner);
	}
	return List.End;
	unguard;
}

INT* AGameReplicationInfo::GetOptimizedRepList(BYTE* Defaults, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel)
{
	guard(AGameReplicationInfo::GetOptimizedRepList);
	FChangeList List(this, Map, Channel, Super::GetOptimizedRepList(Defaults, Retire, Ptr, Map, Channel));
	if (!bNetDirty)
		return List.End;

	VALUE(AGameReplicationInfo, RemainingMinute);
	FLAG(AGameReplicationInfo, bStopCountDown);
	FLAG(AGameReplicationInfo, bMatchHasBegun);
	FLAG(AGameReplicationInfo, bStartedCountDown);
	FLAG(AGameReplicationInfo, bJoinable);
	FLAG(AGameReplicationInfo, bInvitable);
	VALUE(AGameReplicationInfo, Winner);
	VALUE(AGameReplicationInfo, MatchID);
	VALUES(AGameReplicationInfo, CarriedObjectState);
	VALUES(AGameReplicationInfo, Teams);
	FLAG(AGameReplicationInfo, bGameEnded);
	if (!bMatchHasBegun)
		FLAG(AGameReplicationInfo, bMatchFull);
	if (bNetInitial)
	{
		VALUE(AGameReplicationInfo, GameClass);
		FLAG(AGameReplicationInfo, bTeamGame);
		VALUE(AGameReplicationInfo, ElapsedTime);
		VALUE(AGameReplicationInfo, ServerName);
		VALUE(AGameReplicationInfo, ShortName);
		VALUE(AGameReplicationInfo, AdminName);
		VALUE(AGameReplicationInfo, AdminEmail);
		VALUE(AGameReplicationInfo, ServerRegion);
		VALUE(AGameReplicationInfo, MOTDLine1);
		VALUE(AGameReplicationInfo, MOTDLine2);
		VALUE(AGameReplicationInfo, MOTDLine3);
		VALUE(AGameReplicationInfo, MOTDLine4);
		VALUE(AGameReplicationInfo, GoalScore);
		VALUE(AGameReplicationInfo, TimeLimit);
		VALUE(AGameReplicationInfo, MaxLives);
		FLAG(AGameReplicationInfo, bDedicatedServer);
		FLAG(AGameReplicationInfo, bAllowHandicap);
		FLAG(AGameReplicationInfo, bHasRaceWeapons);
		FLAG(AGameReplicationInfo, bHasMeleeWeapons);
	}
	return List.End;
	unguard;
}

INT* ATeamInfo::GetOptimizedRepList(BYTE* Defaults, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel)
{
	guard(ATeamInfo::GetOptimizedRepList);
	FChangeList List(this, Map, Channel, Super::GetOptimizedRepList(Defaults, Retire, Ptr, Map, Channel));
	if (bNetDirty)
	{
		VALUE(ATeamInfo, Score);
		VALUE(ATeamInfo, HomeBase);
	}
	if (bNetInitial)
	{
		VALUE(ATeamInfo, TeamName);
		VALUE(ATeamInfo, TeamIndex);
		VALUE(ATeamInfo, TeamIcon);
	}
	return List.End;
	unguard;
}

/*-----------------------------------------------------------------------------
	Things: pickups, weapons, projectiles.
-----------------------------------------------------------------------------*/

// The list of a pickup is decided when it appears, because CreateRecentMap prepares only what the list needs.
void APickup::execSetOnlyReplicateHidden(FFrame& Stack, RESULT_DECL)
{
	guard(APickup::execSetOnlyReplicateHidden);
	Script::Detail::Invoke(this, &APickup::ReplicateOnlyHidden, Stack, Result);
	unguardexec;
}

void APickup::ReplicateOnlyHidden(UBOOL bNewValue)
{
	if (SpawnedTime == Level->TimeSeconds)
		bOnlyReplicateHidden = bNewValue;
	else
		debugf(NAME_Warning, TEXT("%s: SetOnlyReplicateHidden() works only in the moment when the pickup is spawned"), GetName());
}

INT* APickup::GetOptimizedRepList(BYTE* Defaults, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel)
{
	guard(APickup::GetOptimizedRepList);
	FChangeList List(this, Map, Channel, Ptr);
	if (bOnlyReplicateHidden)
	{
		FLAG(AActor, bHidden);
		if (bNetInitial)
			VALUE(AActor, Rotation);
		return List.End;
	}
	if (bNetOwner && !bSkipActorPropertyReplication && bNetDirty)
		VALUE(APickup, Inventory);
	return Super::GetOptimizedRepList(Defaults, Retire, List.End, Map, Channel);
	unguard;
}

INT* AInventory::GetOptimizedRepList(BYTE* Defaults, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel)
{
	guard(AInventory::GetOptimizedRepList);
	FChangeList List(this, Map, Channel, Super::GetOptimizedRepList(Defaults, Retire, Ptr, Map, Channel));
	if (bNetOwner && bNetDirty)
	{
		if (!bSkipActorPropertyReplication)
			VALUE(AInventory, Inventory);
		VALUE(AInventory, ThirdPersonActor);
		VALUE(AInventory, ThirdPersonActorDual);
		VALUE(AInventory, Charge);
	}
	return List.End;
	unguard;
}

INT* AWeapon::GetOptimizedRepList(BYTE* Defaults, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel)
{
	guard(AWeapon::GetOptimizedRepList);
	FChangeList List(this, Map, Channel, Super::GetOptimizedRepList(Defaults, Retire, Ptr, Map, Channel));
	if (bNetOwner && bNetDirty)
		VALUE(AWeapon, AmmoAmount);
	return List.End;
	unguard;
}

INT* AAmmunition::GetOptimizedRepList(BYTE* Defaults, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel)
{
	guard(AAmmunition::GetOptimizedRepList);
	FChangeList List(this, Map, Channel, Super::GetOptimizedRepList(Defaults, Retire, Ptr, Map, Channel));
	if (bNetOwner && bNetDirty)
		VALUE(AAmmunition, AmmoAmount);
	return List.End;
	unguard;
}

INT* ACarriedObject::GetOptimizedRepList(BYTE* Defaults, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel)
{
	guard(ACarriedObject::GetOptimizedRepList);
	FChangeList List(this, Map, Channel, Super::GetOptimizedRepList(Defaults, Retire, Ptr, Map, Channel));
	if (bNetDirty)
	{
		VALUE(ACarriedObject, Holder);
		FLAG(ACarriedObject, bHome);
		FLAG(ACarriedObject, bHeld);
		VALUE(ACarriedObject, HolderPRI);
	}
	return List.End;
	unguard;
}

INT* AWeaponAttachment::GetOptimizedRepList(BYTE* Defaults, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel)
{
	guard(AWeaponAttachment::GetOptimizedRepList);
	FChangeList List(this, Map, Channel, Super::GetOptimizedRepList(Defaults, Retire, Ptr, Map, Channel));
	// The owner sees their own shots without the server.
	if (bNetDirty && (bReplicateToAll || !bNetOwner || bDemoRecording || bRepClientDemo))
	{
		VALUE(AWeaponAttachment, FlashCount);
		VALUE(AWeaponAttachment, FiringMode);
		FLAG(AWeaponAttachment, bPendingDestroy);
	}
	return List.End;
	unguard;
}

// Without the list of AActor: a projectile flies on the client as it does on the server.
INT* AProjectile::GetOptimizedRepList(BYTE* Defaults, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel)
{
	guard(AProjectile::GetOptimizedRepList);
	FChangeList List(this, Map, Channel, Ptr);
	if (bNetInitial)
		VALUE(AActor, Rotation);
	if (bNetInitial || bUpdateSimulatedPosition)
		VALUE(AActor, Velocity);
	if (bNetInitial || bAlwaysRepPhysic)
		VALUE(AActor, Physics);
	if (bReplicateDrawAttributes)
	{
		VALUE(AActor, DrawScale);
		VALUE(AActor, DrawType);
	}
	if (bNetDirty)
		FLAG(AProjectile, bIgnoreMe);
	VALUE(AActor, Instigator);
	VALUE(AActor, LightType);
	return List.End;
	unguard;
}
