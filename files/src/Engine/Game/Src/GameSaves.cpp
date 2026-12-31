// Saved games. A level is written as a package of its own.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"
#include "GameParts.h"

FString GetSavedGame(INT Position)
{
	return FString::Printf(TEXT("%s") PATH_SEPARATOR TEXT("Save%i.usa"), *GSys->SavePath, Position);
}

// Of the running game.
FString GetHubMap(INT Depth)
{
	return FString::Printf(TEXT("%s") PATH_SEPARATOR TEXT("Game%i.usa"), *GSys->SavePath, Depth);
}

static FString GetSavedHubMap(INT Position, INT Depth)
{
	return FString::Printf(TEXT("%s") PATH_SEPARATOR TEXT("Save%i%i.usa"), *GSys->SavePath, Position, Depth);
}

// Copies Count maps, and removes what an older game has left behind them.
template<class FFrom, class FTo> static void CopyHubMaps(INT Count, FFrom From, FTo To)
{
	INT Depth = 0;
	for (; Depth < Count; ++Depth)
		GFileManager->Copy(*From(Depth), *To(Depth));
	for (; GFileManager->FileSize(*To(Depth)) > 0; ++Depth)
		GFileManager->Delete(*To(Depth));
}

void LoadHubMaps(INT Position, INT Count)
{
	CopyHubMaps(Count, [=](INT Depth) { return GetSavedHubMap(Position, Depth); }, GetHubMap);
}

void UGameEngine::SaveGame(INT Position)
{
	guard(UGameEngine::SaveGame);
	ALevelInfo* const Info = GLevel->GetLevelInfo();
	GFileManager->MakeDirectory(*GSys->SavePath, 0);
	Info->LevelAction = LEVACT_Saving;
	PaintProgress();
	GWarn->BeginSlowTask(LocalizeProgress(TEXT("Saving"), TEXT("Engine")), 1);

	GLevel->CleanupDestroyed(1);
	if (SavePackage(GLevel->GetOuter(), GLevel, 0, *GetSavedGame(Position), GLog))
		CopyHubMaps(Info->HubStackLevel, GetHubMap, [=](INT Depth) { return GetSavedHubMap(Position, Depth); });

	// Movers have to find their place anew.
	for (INT Index = 0; Index < GLevel->Actors.Num(); ++Index)
		if (AMover* const Mover = Cast<AMover>(GLevel->Actors(Index)))
			Mover->SavedPos = FVector(-1, -1, -1);

	GWarn->EndSlowTask();
	Info->LevelAction = LEVACT_None;
	GCache.Flush();
	unguard;
}
