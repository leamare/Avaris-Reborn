// Starting point: ArenaCharacter.cpp of OpenUT2k4 by GloriousEggroll (https://github.com/GloriousEggroll/OpenUT2k4, MIT License).
// The systems of Unreal Championship 2 were written anew for Avaris Reborn, no code was copied.

// The pawn of a player or bot: how it looks, how it moves on the machines of the others, its adrenaline.
#include "UCGameplay.h"

IMPLEMENT_CLASS(AUCPawn);

template<class T> static T* NewObject(UClass* Class, UObject* Template = NULL)
{
	return (T*)UObject::StaticConstructObject(Class, UObject::GetTransientPackage(), NAME_None, RF_ScriptMask, Template);
}

// =====================================================================================================================
//  Skins of the pawn and of what it carries
// =====================================================================================================================

INT AUCPawn::GetAlphaActorIdx(AActor* Actor)
{
	for (INT Index = 0; Actor && Index < AlphaActors.Num(); ++Index)
		if (AlphaActors(Index).AlphaActor == Actor)
			return Index;
	return INDEX_NONE;
}
SCRIPT_BODY(AUCPawn, GetAlphaActorIdx)

// Takes the pawn itself or something that it carries on the list of the actors whose skins change with its state.
INT AUCPawn::AddAlphaActor(AActor* Actor, Script::Optional<UBOOL> UseTeamColor, Script::Optional<UBOOL> CopySkins)
{
	if (bPendingDelete || !Actor || Actor->bDeleteMe || !(Actor->IsDTMesh() || Actor->DrawType == DT_StaticMesh))
		return INDEX_NONE;

	INT Index = GetAlphaActorIdx(Actor);
	if (Index != INDEX_NONE)
	{
		AlphaActors(Index).bUseTeamColor = UseTeamColor.Or(0);
		return Index;
	}
	if (CopySkins.Or(1))
	{
		Actor->Skins.Empty();
		Actor->CopyMaterialsToSkins(0);
	}

	// Body and head get a skin shader that no other pawn uses, because its rim light changes.
	const UBOOL bIsBody = Actor == this, bIsHead = !bIsBody && bFlashHead && Actor == Head;
	UPSSkinShader* const Shader = Actor->Skins.Num() ? Cast<UPSSkinShader>(Actor->Skins(0)) : NULL;
	if (Shader && bIsBody)
	{
		if (!UniqueSkinShader)
			UniqueSkinShader = NewObject<UPSSkinShader>(Shader->GetClass(), Shader);
		SavedRimLight = Shader->RimLight;
		bBodyUseLightingForSpecular = Shader->bUseLightingForSpecular;
	}
	else if (Shader && bIsHead)
	{
		if (!UniqueHeadSkinShader)
			UniqueHeadSkinShader = NewObject<UPSSkinShader>(Shader->GetClass(), Shader);
		SavedHeadRimLight = UniqueHeadSkinShader->RimLight;
		bHeadUseLightingForSpecular = UniqueHeadSkinShader->bUseLightingForSpecular;
	}

	const INT SkinCount = Actor->Skins.Num();
	Index = AlphaActors.AddZeroed();
	FAlphaActorInfo& Info = AlphaActors(Index);
	Info.AlphaActor = Actor;
	Info.bUseTeamColor = UseTeamColor.Or(0);
	Info.BaseSkins.AddZeroed(SkinCount);
	Info.Modifiers.AddZeroed(SkinCount);
	Info.FinalBlends.AddZeroed(SkinCount);
	for (INT Skin = 0; Skin < SkinCount; ++Skin)
	{
		Info.Modifiers(Skin) = NewObject<UColorModifier>(UColorModifier::StaticClass());
		if (Skin == 0 && (bIsBody || bIsHead))
		{
			Info.BaseSkins(Skin) = bIsBody ? UniqueSkinShader : UniqueHeadSkinShader;
			continue;
		}
		Info.BaseSkins(Skin) = Actor->Skins(Skin);
		if (Actor->IsAWeaponAttachment())
		{
			UFinalBlend* const Blend = NewObject<UFinalBlend>(UFinalBlend::StaticClass());
			Blend->FrameBufferBlending = FB_AlphaBlend;
			Blend->ZWrite = 1;
			Blend->AlphaTest = 0;
			Info.FinalBlends(Skin) = Blend;
		}
	}
	return Index;
}
SCRIPT_BODY(AUCPawn, AddAlphaActor)

// Gives each actor on the list the skins for the present state of the pawn.
void AUCPawn::ApplyAlphaSkins()
{
	if (bDisableAlphaUpdates)
		return;

	// A combo that hides the pawn covers everything with one material.
	const UBOOL bCovered = bInvis || bWraith || bSilent || bDisplacement;
	UMaterial* const Cover = bInvis ? InvisMaterial : bWraith ? WraithMaterial : SilentMaterial;

	for (INT Index = 0; Index < AlphaActors.Num(); ++Index)
	{
		FAlphaActorInfo& Info = AlphaActors(Index);
		AActor* const Actor = Info.AlphaActor;
		if (!Actor || Actor->bDeleteMe)
		{
			// Takes the entry off the list.
			eventRemoveAlphaActor(Index--, 0);
			continue;
		}

		FColor Tint(255, 255, 255, Info.bForceAlpha ? Info.ForceAlpha : 255);
		if (Info.bUseTeamColor && PlayerReplicationInfo && PlayerReplicationInfo->Team)
		{
			ATeamInfo* const Team = PlayerReplicationInfo->Team;
			const BYTE Alpha = Tint.A;
			Tint = Team->TeamColors(Team->TeamIndex).TeamColor;
			Tint.A = Alpha;
		}

		const INT Known = Info.BaseSkins.Num();
		for (INT Skin = 0; Skin < Actor->Skins.Num(); ++Skin)
		{
			UMaterial*& Shown = Actor->Skins(Skin);
			if (bCovered)
			{
				Shown = Cover;
				continue;
			}
			if (Skin >= Known)
				continue;
			Shown = Info.BaseSkins(Skin);

			UColorModifier* const Modifier = Info.Modifiers(Skin);
			if (!Modifier || !(Info.bUseTeamColor || Info.bForceAlpha))
				continue;
			Modifier->Material = Shown;
			Modifier->Color = Tint;
			Modifier->AlphaBlend = Info.bForceAlpha;
			Shown = Modifier;
			if (UFinalBlend* const Blend = Info.bForceAlpha ? Info.FinalBlends(Skin) : NULL)
			{
				Blend->Material = Modifier;
				Shown = Blend;
			}
		}

		FDynamicActor* const Drawn = Actor->GetActorRenderData();
		check(Drawn);
		Drawn->NeedsSortUpdate = 1;
	}
}
SCRIPT_BODY(AUCPawn, ApplyAlphaSkins)

template<class T> static void DeleteMaterials(TArrayNoInit<T*>& Materials)
{
	for (INT Index = 0; Index < Materials.Num(); ++Index)
	{
		if (Materials(Index))
		{
			Materials(Index)->Material = NULL;
			delete Materials(Index);
		}
	}
	Materials.Empty();
}

static void DeleteShader(UPSSkinShader*& Shader)
{
	if (Shader)
		Shader->RimLight = NULL;
	delete Shader;
	Shader = NULL;
}

// The materials above belong to this pawn alone. Waiting for the garbage collector would cost memory in a long match.
void AUCPawn::PostScriptDestroyed()
{
	if (AlphaActors.Num())
	{
		for (INT Index = 0; Index < AlphaActors.Num(); ++Index)
			if (AlphaActors(Index).AlphaActor)
				AlphaActors(Index).AlphaActor->Skins.Empty();

		SavedRimLight = SavedHeadRimLight = NULL;
		DeleteShader(UniqueSkinShader);
		DeleteShader(UniqueHeadSkinShader);
		for (INT Index = 0; Index < AlphaActors.Num(); ++Index)
		{
			FAlphaActorInfo& Info = AlphaActors(Index);
			Info.AlphaActor = NULL;
			Info.BaseSkins.Empty();
			DeleteMaterials(Info.FinalBlends);
			DeleteMaterials(Info.Modifiers);
		}
		AlphaActors.Empty();
	}
	Skins.Empty();
	Super::PostScriptDestroyed();
}

void AUCPawn::ShowRimLight(UMaterial* Light)
{
	if (!UniqueSkinShader)
		return;
	UniqueSkinShader->RimLight = Light;
	UniqueSkinShader->bUseLightingForSpecular = 0;
	if (UniqueHeadSkinShader)
	{
		UniqueHeadSkinShader->RimLight = Light;
		UniqueHeadSkinShader->bUseLightingForSpecular = 0;
	}
}

void AUCPawn::RestoreRimLight()
{
	if (!UniqueSkinShader)
		return;
	UniqueSkinShader->RimLight = SavedRimLight;
	UniqueSkinShader->bUseLightingForSpecular = bBodyUseLightingForSpecular;
	if (UniqueHeadSkinShader)
	{
		UniqueHeadSkinShader->RimLight = SavedHeadRimLight;
		UniqueHeadSkinShader->bUseLightingForSpecular = bHeadUseLightingForSpecular;
	}
}

// Sets up the mesh the first time.
void AUCPawn::PrepareLook()
{
	if (bSetupMeshesAndSkins)
		return;
#if LIN_LOAD
	Level->eventDynamicLoadAssetsFor(GetClass());
	Level->WaitForDynamicLoadingComplete();
#endif
	eventSetupMeshesAndSkins();
	bSetupMeshesAndSkins = 1;
}

// Changes the look when a combo starts or ends and when the pawn is hit.
void AUCPawn::UpdateLook()
{
	UBOOL bChanged = 0;
	if (bUpdateAlphaActors && Level->NetMode != NM_DedicatedServer)
	{
		eventClientUpdateAlphaActors();
		bUpdateAlphaActors = 0;
		bChanged = 1;
	}
	const UBOOL bDamageLight = bUDamage != bOldUDamage;
	const UBOOL bFlash = DamageFlashCount != OldDamageFlashCount || bSpawnProtection != bOldSpawnProtection;
	bChanged |= bDamageLight || bFlash || bInvis != bOldInvis || bWraith != bOldWraith || bSilent != bOldSilent
		|| bDisplacement != bOldDisplacement || bComboShield != bOldComboShield;
	if (!bChanged)
		return;

	UBOOL bChooseLight = bDamageLight;
	if (bFlash)
	{
		const UBOOL bWasFlashing = bOldSpawnProtection || OldDamageFlashCount != 0;
		if (!bWasFlashing && AlphaActors.Num() && Health > 0)
			ShowRimLight(Health > MaxHealthAmount ? DamageFlashSuperSkin : DamageFlashSkin);
		else if (Health <= 0 || (DamageFlashCount == 0 && !bSpawnProtection))
			bChooseLight = 1;
	}
	if (bChooseLight)
	{
		if (bUDamage)
			ShowRimLight(UDamageMaterial);
		else
			RestoreRimLight();
	}
	ApplyAlphaSkins();

	// Shadows and marks on the skin would give away a pawn that nobody should see.
	const UBOOL bHides = bInvis || bDisplacement;
	if (PlayerShadow)
		PlayerShadow->bShadowActive = !bHides;
	if (bHides)
		Projectors.Empty();
	bAcceptsProjectors = !bHides;

	bOldInvis = bInvis;
	bOldUDamage = bUDamage;
	bOldComboShield = bComboShield;
	bOldWraith = bWraith;
	bOldSilent = bSilent;
	bOldDisplacement = bDisplacement;
	bOldSpawnProtection = bSpawnProtection;
	OldDamageFlashCount = DamageFlashCount;
}

// Draws the pawn larger when it is far away from the only player on this machine.
void AUCPawn::ScaleByDistance()
{
	UClient* const Client = UEngine::GEngine->Client;
	if (!Level->bUseDynamicDrawScale || !Client || Client->Viewports.Num() != 1)
		return;

	FLOAT Scale = GetClass()->GetDefaultActor()->DrawScale;
	const APlayerController* const Player = Client->Viewports(0)->Actor;
	if (Player && Player->ViewTarget && Player->ViewTarget != this)
	{
		const FLOAT Distance = (Location - Player->ViewTarget->Location).Size();
		if (Distance >= StartScaleDistance)
		{
			const FLOAT Part = (Distance - StartScaleDistance) / (EndScaleDistance - StartScaleDistance) * Player->FovAngle / Player->DefaultFOV;
			Scale += Scale * (MaxDistanceScaling - 1.f) * Min(Part, 1.f);
		}
	}
	if (Scale != DrawScale)
	{
		SetDrawScale(Scale);
		if (Head)
			Head->SetDrawScale(Scale);
	}
}

// =====================================================================================================================
//  Bones and rotation
// =====================================================================================================================

// SpinePitch goes over the network: 0 to 128 is looking up, 129 to 255 is looking down.
void AUCPawn::UpdatePawnSpinePitch(FLOAT DeltaTime)
{
	INT Pitch = 0;
	FLOAT Bend = 0.f;
	if (!Controller)
	{
		const UBOOL bDown = SpinePitch > 128;
		Bend = (bDown ? SpinePitch - 128 : SpinePitch) / 128.f;
		Pitch = appTrunc((bDown ? UCONST_CAMERA_MINPITCH_NORM : UCONST_CAMERA_MAXPITCH_NORM) * Bend);
	}
	else if (Health <= 0)
		SpinePitch = 0;
	else
	{
		if (IsHumanControlled())
			Pitch = Controller->Rotation.Pitch & 0xFFFF;
		else if (Controller->Enemy)
			Pitch = (Controller->Enemy->Location - Location).Rotation().Pitch & 0xFFFF;

		if (Pitch <= UCONST_CAMERA_MAXPITCH)
		{
			SpinePitch = Pitch / 128;
			Bend = SpinePitch / 128.f;
		}
		else if (Pitch >= UCONST_CAMERA_MINPITCH)
		{
			const BYTE Steps = (Pitch - UCONST_CAMERA_MINPITCH) / 128;
			SpinePitch = appTrunc(128.f + (1.f - Steps / 127.f) * 127.f);
			Bend = (SpinePitch - 128) / 128.f;
		}
		if (Pitch > 32767)
			Pitch -= 65536;
	}

	if (!Mesh || !Mesh->IsA(USkeletalMesh::StaticClass()))
		return;
	USkeletalMeshInstance* const Bones = (USkeletalMeshInstance*)Mesh->MeshGetInstance(this);
	if (!Bones)
		return;
	if (DebugSpinePitchAlpha != 0.f)
	{
		Bend = Min(Abs(DebugSpinePitchAlpha), 1.f);
		Pitch = DebugSpinePitchAlpha > 0.f ? 1 : -1;
	}

	// An animation of the whole body and the melee stance leave no room for it.
	const FLOAT Strength = FullBodyID != 0 || WeaponAnimType == WAT_Melee ? 0.f : 1.f;
	for (INT Index = 0; Index < RotateBoneByView.Num(); ++Index)
	{
		FRotateBoneByViewItem& Item = RotateBoneByView(Index);
		const UBOOL bForWeapon = WeaponAnimType == WAT_Melee || Item.WAT == WeaponAnimType;
		if (Item.BoneName == NAME_None || !bForWeapon || (Strength == 0.f && Item.Alpha == 0.f))
			continue;
		Item.Alpha += 0.1f * (Strength - Item.Alpha);
		Bones->SetBoneRotation(Item.BoneName, Item.Center + ((Pitch > 0 ? Item.Up : Item.Down) - Item.Center) * Bend, 0, Item.Alpha);
	}
}

void AUCPawn::TickSpecial(FLOAT DeltaSeconds)
{
	// Half of the way each time, the last bit at once.
	if (bUseDesiredPrePivot && PrePivot != DesiredPrePivot)
	{
		for (INT Axis = 0; Axis < 3; ++Axis)
		{
			const FLOAT Goal = DesiredPrePivot[Axis], Next = PrePivot[Axis] + 0.5f * (Goal - PrePivot[Axis]);
			PrePivot[Axis] = Abs(Next - Goal) < 0.5f ? Goal : Next;
		}
	}

	// Somebody watches this pawn: its turns come in steps over the network, which would shake the view.
	if (IsSpectatorTarget())
	{
		INT Yaw = Rotation.Yaw & 0xFFFF;
		if (Yaw > 32767)
			Yaw -= 65536;
		const INT Way = DesiredRotation.Yaw - Yaw;
		if (Way != 0)
		{
			FRotator Turn = DesiredRotation;
			if (Abs(Way) > 5 && Abs(Way) < MaxRotationInterp)
			{
				const INT Next = appTrunc(Yaw + Way * DeltaSeconds * 10.f);
				if (Abs(Next - Yaw) < Abs(Way))
					Turn.Yaw = Next;
			}
			FCheckResult Hit(1.f);
			GetLevel()->MoveActor(this, FVector(0.f, 0.f, 0.f), Turn, Hit);
		}
	}
	Super::TickSpecial(DeltaSeconds);
}

// =====================================================================================================================
//  Tick
// =====================================================================================================================

// The adrenaline goes to the clients as a byte. Nearly full and nearly empty count as full and empty.
void AUCPawn::ReplicateAdrenaline()
{
	if (Level->NetMode == NM_Client)
	{
		Adrenaline = ceil(RepAdrenaline / 255.f * AdrenalineMax);
		return;
	}
	const FLOAT Part = Adrenaline / AdrenalineMax;
	const BYTE Sent = Part > 0.98f ? 255 : Part < 0.02f ? 0 : appTrunc(Part * 255.f);
	if (Sent != RepAdrenaline)
	{
		RepAdrenaline = Sent;
		bNetDirty = 1;
	}
}

// Adrenaline comes back by itself as long as no combo runs that the player has started.
void AUCPawn::RegainAdrenaline(FLOAT DeltaSeconds)
{
	if (!bAdrenalineEnabled || Adrenaline >= AdrenalineMax || !Level->Game || Level->Game->bGameEnded)
		return;
	for (const AUCCombo* Combo = CurrentCombo; Combo; Combo = Combo->NextCombo)
		if (!Combo->bNegativeCombo && !Combo->bForced)
			return;

	Adrenaline += DeltaSeconds * fAdrenalineReturnRate;
	if (Adrenaline < AdrenalineMax)
		return;
	Adrenaline = AdrenalineMax;
	if (Role == ROLE_Authority && IsHumanControlled())
	{
		static const FName PlayAdrenalineFullCue(TEXT("PlayAdrenalineFullCue"));
		Controller->eventClientPlaySoundCue(Controller->AdrenalineFullCue, 0);
		Controller->SetFuncTimer(PlayAdrenalineFullCue, 30.f, 0);
	}
}

// Another machine controls this pawn, and it started to move in a special way. Returns whether the animation has to be
// set afterwards.
UBOOL AUCPawn::PlayRemoteMove()
{
	enum EMove { None, Jump, DoubleJump, Dodge, Flip, WallJump };
	static const struct { INT First, Last; EMove Move; } Moves[] =
	{
		{ UCONST_FBANIM_JUMP_Fwd,		UCONST_FBANIM_JUMP_Up,		Jump },
		{ UCONST_FBANIM_DBLJUMP_Fwd,	UCONST_FBANIM_DBLJUMP_Up,	DoubleJump },
		{ UCONST_FBANIM_DODGE_Fwd,		UCONST_FBANIM_DODGE_Rt,		Dodge },
		{ UCONST_FBANIM_FLIP_Fwd,		UCONST_FBANIM_FLIP_Rt,		Flip },
		{ UCONST_FBANIM_WALLJUMP_Fwd,	UCONST_FBANIM_WALLJUMP_Rt,	WallJump },
	};
	EMove Found = None;
	for (const auto& Entry : Moves)
		if (FullBodyID >= Entry.First && FullBodyID <= Entry.Last)
			Found = Entry.Move;

	switch (Found)
	{
		case DoubleJump:	eventPlayDoubleJump();		return 1;
		case Dodge:			eventPlayDodge();			return 1;
		case Flip:			eventPlayDoubleDodge(1);	return 1;
		case WallJump:		eventPlayDoubleDodge(0);	return 1;
		case Jump:
		{
			// The jump has no animation of its own here, only the sound.
			UAudioSubsystem* const Audio = GetLevel()->Engine->Audio;
			if (Audio && !bDisableActorSounds && !(Owner && Owner->bDisableActorSounds) && !(Instigator && Instigator->bDisableActorSounds))
				Audio->PlaySoundCue(this, JumpSound);
			return 0;
		}
		default:			return FullBodyID != UCONST_FBANIM_Death_HeadShot;
	}
}

// The counters grow with each new animation, so that the same one twice in a row is noticed as well.
void AUCPawn::UpdateNetAnimations()
{
	if (FullBodyCnt != OldFullBodyCnt)
	{
		const UBOOL bPlaysHere = IsLocallyControlled() || (Controller && Controller->IsA(AAIController::StaticClass()));
		if (bPlaysHere ? FullBodyID == UCONST_FBANIM_None || FullBodyID > UCONST_FBANIM_MELEE_ATTACK : PlayRemoteMove())
			eventSetFullBodyAnim(FullBodyID);
		OldFullBodyCnt = FullBodyCnt;
	}
	if (UpperBodyCnt != OldUpperBodyCnt && !(Controller && UpperBodyID == UCONST_UBANIM_REFLECT_Active))
		eventSetUpperBodyAnim(UpperBodyID);
	if (WeaponAnimType != OldWeaponAnimType)
		eventSetWeaponAnimType(WeaponAnimType);
}

UBOOL AUCPawn::Tick(FLOAT DeltaSeconds, ELevelTick TickType)
{
	const UBOOL bTicked = Super::Tick(DeltaSeconds, TickType);
	if (!bTicked || bDeleteMe || GIsEditor)
		return bTicked;

#ifndef FINAL_RELEASE
	if (bDebugHeadShots && Mesh && Mesh->IsA(USkeletalMesh::StaticClass()))
	{
		USkeletalMeshInstance* const Bones = (USkeletalMeshInstance*)Mesh->MeshGetInstance(this);
		const FCoords Bone = Bones->GetBoneCoords(Bones->MatchRefBone(HeadBone));
		const FVector Middle = Bone.Origin + Bone.XAxis * HeadOffset.X + Bone.YAxis * HeadOffset.Y + Bone.ZAxis * HeadOffset.Z;
		GTempLineBatcher->AddSphere(Middle, HeadRadius, FColor(255, 0, 0), 32);
	}
#endif

	bStepped = 0;
	if (Controller)
		OldController = Controller;
	if (Physics == PHYS_Walking)
		DamageByController = NULL;

	ReplicateAdrenaline();
	if (!IsLocallyControlled())
		ScaleByDistance();
	RegainAdrenaline(DeltaSeconds);

	// The rest needs to know what game it is.
	if (!Level->GRI)
		return 1;
	PrepareLook();
	UpdateLook();
	if (bIsShielded != bOldIsShielded)
	{
		if (Level->NetMode == NM_Client)
		{
			if (bIsShielded)
				eventShieldActive();
			else
				eventShieldInactive();
		}
		bOldIsShielded = bIsShielded;
	}
	if (Level->NetMode == NM_Client || Level->NetMode == NM_ListenServer)
		UpdateNetAnimations();
	return 1;
}
