// The settings and the progress of a player.
#include "Engine.h"
#include "SavedGames.h"
#include "ScriptTrust.h"

IMPLEMENT_CLASS(UPlayerProfile);
IMPLEMENT_CLASS(UGameStartInfoBase);

enum { PROFILE_Changed = 1 };		// In DirtyMask, next to UCONST_kTransientProfile.

static ULoadSaveManager* GetSavedGames()
{
	return Cast<ULoadSaveManager>(GLoadSaveManager);
}

void UPlayerProfile::Serialize(FArchive& Ar)
{
	guard(UPlayerProfile::Serialize);
	Super::Serialize(Ar);
	if (Stats && (Ar.IsLoading() || Ar.IsSaving()))
		Stats->Serialize(Ar);
	unguard;
}

void UPlayerProfile::Destroy()
{
	guard(UPlayerProfile::Destroy);
	delete Stats;
	Stats = NULL;
	Super::Destroy();
	unguard;
}

UBOOL UPlayerProfile::LoadProfile(const FString& Name)
{
	guard(UPlayerProfile::LoadProfile);
	ULoadSaveManager* const Saved = GetSavedGames();
	if (!Saved || !Saved->LoadGameObject(Name, this))
	{
		debugf(NAME_Warning, TEXT("The profile \"%s\" cannot be loaded"), *Name);
		return 0;
	}
	DirtyMask &= ~(PROFILE_Changed | UCONST_kTransientProfile);
	return 1;
	unguard;
}

UBOOL UPlayerProfile::SaveProfile()
{
	guard(UPlayerProfile::SaveProfile);
	if ((DirtyMask & (PROFILE_Changed | UCONST_kTransientProfile)) == PROFILE_Changed)
	{
		ULoadSaveManager* const Saved = GetSavedGames();
		if (!Saved || !Saved->SaveGameObject(ProfileName, this))
			return 0;
	}
	DirtyMask &= ~PROFILE_Changed;
	return 1;
	unguard;
}
SCRIPT_BODY(UPlayerProfile, SaveProfile)

UBOOL UPlayerProfile::ListProfiles(TArray<FString>& Names)
{
	ULoadSaveManager* const Saved = GetSavedGames();
	return Saved && Saved->ListGameObjects(Names);
}
SCRIPT_BODY(UPlayerProfile, ListProfiles)

UBOOL UPlayerProfile::DeleteProfile(const FString& Name, FFrame& Stack)
{
	if (IsScriptOfServer(Stack))
		return 0;
	ULoadSaveManager* const Saved = GetSavedGames();
	return Saved && Saved->DeleteGameObject(Name);
}
SCRIPT_BODY(UPlayerProfile, DeleteProfile)

SCRIPT_BODY(UPlayerProfile, SpaceAvailable)

void UPlayerProfile::MergeStats(UPlayerStats* Session, UBOOL Challenges)
{
	if (Stats && Session)
	{
		Stats->Merge(*Session, Challenges);
		DirtyMask |= PROFILE_Changed;
	}
}
SCRIPT_BODY(UPlayerProfile, MergeStats)
