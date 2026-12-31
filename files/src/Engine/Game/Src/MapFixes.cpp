// Mistakes of single maps, put right in memory. The files stay as they are.

#include "Engine.h"
#include "GameParts.h"

static UBOOL IsNamed(const UObject* Object, const TCHAR* Name)
{
	return appStricmp(Object->GetName(), Name) == 0;
}

// Parts of the map that low detail would leave out, and that hide a hole.
static const struct { const TCHAR *Map, *Actor; } AlwaysVisible[] =
{
	{ TEXT("CTF-Turmoil"), TEXT("StaticMeshActor247") },
	{ TEXT("CTF-Turmoil"), TEXT("StaticMeshActor259") },
	{ TEXT("CTF-Turmoil"), TEXT("StaticMeshActor267") },
	{ TEXT("CTF-Turmoil"), TEXT("StaticMeshActor268") },
	{ TEXT("DM-AcidRain"), TEXT("StaticMeshActor19") },
	{ TEXT("DM-AcidRain"), TEXT("StaticMeshActor102") },
};

void FixMap(ULevel* Level)
{
	guard(FixMap);
	debugf(TEXT("Level is %s %s"), Level->GetFullName(), Level->GetOuter()->GetName());
	for (INT Index = 0; Index < Level->Actors.Num(); ++Index)
	{
		AActor* const Actor = Level->Actors(Index);
		if (!Actor)
			continue;
		if (Actor->IsAMover() && Actor->Physics != PHYS_MovingBrush)
			Actor->setPhysics(PHYS_MovingBrush);
		for (const auto& Part : AlwaysVisible)
			if (IsNamed(Level->GetOuter(), Part.Map) && IsNamed(Actor, Part.Actor))
				Actor->DetailLevel = DM_Low;
	}
	unguard;
}

// Behind the blue flag players fell through the ground.
static void CloseHole(ULevel* Level)
{
	const FVector Location(5154.88f, -70097.86f, 3101.f);
	UClass* const Blocker = LoadClass<AKeypoint>(NULL, TEXT("Gameplay.BlockAll"), NULL, 0, NULL);
	GIgnoreStaticFlag = 1;			// It is made for maps, not for a running game.
	AActor* const Actor = Level->SpawnActor(Blocker, NAME_None, Location, FRotator(0, 0, 0), NULL, IGNORE_SPAWN_Collision | IGNORE_SPAWN_DetailLevel, 0, NULL, NULL);
	GIgnoreStaticFlag = 0;
	if (Actor)
		Actor->SetCollisionSize(768.f, 1024.f);
}

void FixStartedMap(ULevel* Level, const TCHAR* GameClass)
{
	guard(FixStartedMap);
	const TCHAR* const Map = Level->GetOuter()->GetName();
	if (appStricmp(Map, TEXT("CTF-TotalControl")) == 0)
		CloseHole(Level);

	// Goals of Overdose stand in the way of other games.
	if (appStrnicmp(Map, TEXT("OD-"), 3) != 0 || appStricmp(GameClass, TEXT("UCGameplay.UCOverflowGame")) == 0)
		return;
	for (INT Index = 0; Index < Level->Actors.Num(); ++Index)
	{
		AActor* const Actor = Level->Actors(Index);
		if (Actor && (IsNamed(Actor->GetClass(), TEXT("OverflowGoalBase")) || IsNamed(Actor->GetClass(), TEXT("UCFX_OverflowGoal_Green"))
			|| IsNamed(Actor->GetClass(), TEXT("UCFX_OverflowGoal_White"))))
			Level->DestroyActor(Actor, 1, 1, 1);
	}
	unguard;
}

// Seven Overdose maps are good Deathmatch maps too. Later lists of the game offer them, those on the disc do not.
void AddDeathmatchMaps()
{
	guard(AddDeathmatchMaps);
	static const struct { const TCHAR* Name; INT Players, MaxPlayers; } NewMaps[] =
	{
		{ TEXT("OD-Cancer"),	4, 8 },
		{ TEXT("OD-Echo"),		4, 6 },
		{ TEXT("OD-Falls"),		4, 6 },
		{ TEXT("OD-Obelisk"),	4, 6 },
		{ TEXT("OD-Overflow"),	6, 8 },
		{ TEXT("OD-Prism"),		4, 8 },
		{ TEXT("OD-Zenith"),	4, 8 },
	};
	static const TCHAR *const MapFile = TEXT("Maplists.ini"), *const TypeFile = TEXT("Gametypes.ini"), *const Type = TEXT("UCGameplay.UCDeathMatch");

	// A mod with lists of its own knows what it wants.
	if (GFileManager->FileSize(*appModFile(MapFile)) >= 0 || GFileManager->FileSize(*appModFile(TypeFile)) >= 0)
		return;
	TArray<FString> Maps, Data;
	if (!GConfig->GetArray(TEXT("DM_Full"), TEXT("Maps"), Maps, MapFile) || !GConfig->GetArray(Type, TEXT("LevelData"), Data, TypeFile))
		return;

	const INT OldMaps = Maps.Num(), OldData = Data.Num();
	for (const auto& New : NewMaps)
	{
		if (GFileManager->FileSize(*FString::Printf(TEXT("..") PATH_SEPARATOR TEXT("Maps") PATH_SEPARATOR TEXT("%s.unr"), New.Name)) < 0)
			continue;

		// The list is sorted by what follows the prefix.
		UBOOL bKnown = 0;
		INT Place = Maps.Num();
		for (INT Index = Maps.Num() - 1; Index >= 0; --Index)
		{
			bKnown |= Maps(Index) == New.Name;
			if (appStricmp(*Maps(Index).Mid(3), New.Name + 3) > 0)
				Place = Index;
		}
		if (!bKnown)
		{
			Maps.InsertZeroed(Place);
			Maps(Place) = New.Name;
		}

		const FString Quoted = FString::Printf(TEXT("\"%s\""), New.Name);
		UBOOL bHasData = 0;
		for (INT Index = 0; Index < Data.Num(); ++Index)
			bHasData |= appStrfind(*Data(Index), *Quoted) != NULL;
		if (!bHasData)
			new(Data) FString(FString::Printf(TEXT("(Name=%s,RecommendedPlayers=%i,MaxPlayers=%i)"), *Quoted, New.Players, New.MaxPlayers));
	}
	if (Maps.Num() > OldMaps)
		GConfig->SetArray(TEXT("DM_Full"), TEXT("Maps"), Maps, MapFile);
	if (Data.Num() > OldData)
		GConfig->SetArray(Type, TEXT("LevelData"), Data, TypeFile);
	unguard;
}
