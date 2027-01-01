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

// =====================================================================================================================
//  Lists of maps
// =====================================================================================================================

struct FFoundMap
{
	FString	Name;
	INT		Players, MaxPlayers;
};

static UBOOL HasPrefix(const FString& Map, const TCHAR* Prefix)
{
	const INT Length = appStrlen(Prefix);
	return appStrnicmp(*Map, Prefix, Length) == 0 && Map[Length] == '-';
}

const TCHAR* GetGameOfMap(const FString& Map)
{
	static const struct { const TCHAR *Prefix, *GameClass; } Games[] =
	{
		{ TEXT("DM"),	TEXT("UCGameplay.UCDeathMatch") },
		{ TEXT("TDM"),	TEXT("UCGameplay.UCTeamGame") },
		{ TEXT("NS"),	TEXT("UCGameplay.NaliSlaughterGame") },
		{ TEXT("SV"),	TEXT("UCGameplay.UCSurvivalGame") },
		{ TEXT("CTF"),	TEXT("UCGameplay.CTFGame") },
		{ TEXT("OD"),	TEXT("UCGameplay.UCOverflowGame") },
	};
	for (const auto& Game : Games)
		if (HasPrefix(Map, Game.Prefix))
			return Game.GameClass;
	return NULL;
}

// Every map in the directories of maps, also in those of a mod.
static TArray<FFoundMap> FindMaps()
{
	const FString AnyMap = TEXT("*.unr");
	TArray<FFoundMap> Maps;
	for (INT Index = 0; Index < GSys->Paths.Num(); ++Index)
	{
		const INT Folder = GSys->Paths(Index).InStr(*AnyMap);
		if (Folder == INDEX_NONE)
			continue;
		const TArray<FString> Files = GFileManager->FindFiles(*(GSys->Paths(Index).Left(Folder) + AnyMap), 1, 0);
		for (INT File = 0; File < Files.Num(); ++File)
		{
			FFoundMap& Map = Maps(Maps.AddZeroed());
			Map.Name = Files(File).LeftChop(AnyMap.Len() - 1);
			Map.Players = 4;
			Map.MaxPlayers = 8;
		}
	}
	return Maps;
}

static UBOOL IsListed(const TArray<FString>& Names, const FString& Name)
{
	for (INT Index = 0; Index < Names.Num(); ++Index)
		if (appStricmp(*Names(Index), *Name) == 0)
			return 1;
	return 0;
}

static void AddToList(const TCHAR* Game, const TCHAR* Kind, const FString& Map)
{
	static const TCHAR* const MapFile = TEXT("Maplists.ini");
	const FString List = FString(Game) + Kind;
	TArray<FString> Names;
	GConfig->GetArray(*List, TEXT("Maps"), Names, MapFile);
	if (IsListed(Names, Map))
		return;
	new(Names) FString(Map);
	GConfig->SetArray(*List, TEXT("Maps"), Names, MapFile);
}

// Adds to what the .ini files list, so that they only have to say what is not known from the name of a file. The menu shows
// the lists by size, the full one is what the others are chosen from.
static void AddToLists(const TArray<FFoundMap>& Maps, const TCHAR* Game, const TCHAR* Prefix)
{
	TArray<FString> Known;
	GConfig->GetArray(*(FString(Game) + TEXT("_Full")), TEXT("Maps"), Known, TEXT("Maplists.ini"));
	for (INT Index = 0; Index < Maps.Num(); ++Index)
	{
		const FFoundMap& Map = Maps(Index);
		if (!HasPrefix(Map.Name, Prefix) || IsListed(Known, Map.Name))
			continue;
		AddToList(Game, TEXT("_Full"), Map.Name);
		AddToList(Game, Map.Players < 4 ? TEXT("_Small") : Map.Players < 6 ? TEXT("_Medium") : TEXT("_Large"), Map.Name);
	}
}

// How many players a map is made for. What the .ini files say about it comes first.
static void SetPlayerCounts(TArray<FFoundMap>& Maps, const TCHAR* GameClass, const TCHAR* Prefix)
{
	static const TCHAR* const TypeFile = TEXT("Gametypes.ini");
	TArray<FString> Lines;
	GConfig->GetArray(GameClass, TEXT("LevelData"), Lines, TypeFile);
	const INT Known = Lines.Num();
	for (INT Index = 0; Index < Maps.Num(); ++Index)
	{
		FFoundMap& Map = Maps(Index);
		if (!HasPrefix(Map.Name, Prefix))
			continue;
		const FString Quoted = FString::Printf(TEXT("\"%s\""), *Map.Name);
		INT Line = 0;
		while (Line < Known && !appStrfind(*Lines(Line), *Quoted))
			++Line;
		if (Line < Known)
			Parse(*Lines(Line), TEXT("RecommendedPlayers="), Map.Players);
		else
			new(Lines) FString(FString::Printf(TEXT("(Name=%s,RecommendedPlayers=%i,MaxPlayers=%i)"), *Quoted, Map.Players, Map.MaxPlayers));
	}
	if (Lines.Num() > Known)
		GConfig->SetArray(GameClass, TEXT("LevelData"), Lines, TypeFile);
}

void AddFoundMaps()
{
	guard(AddFoundMaps);
	TArray<FFoundMap> Maps = FindMaps();

	static const struct { const TCHAR *GameClass, *Prefix; } Games[] =
	{
		{ TEXT("UCGameplay.UCDeathMatch"),		TEXT("DM") },
		{ TEXT("UCGameplay.UCDeathMatch"),		TEXT("TDM") },
		{ TEXT("UCGameplay.UCDeathMatch"),		TEXT("NS") },
		{ TEXT("UCGameplay.UCSurvivalGame"),	TEXT("DM") },
		{ TEXT("UCGameplay.UCSurvivalGame"),	TEXT("SV") },
		{ TEXT("UCGameplay.CTFGame"),			TEXT("CTF") },
		{ TEXT("UCGameplay.UCOverflowGame"),	TEXT("OD") },
	};
	for (const auto& Entry : Games)
		SetPlayerCounts(Maps, Entry.GameClass, Entry.Prefix);

	// The maps for deathmatch are also those of the games that only change its rules.
	static const struct { const TCHAR *Game, *Prefix; } Lists[] =
	{
		{ TEXT("DM"),	TEXT("DM") },
		{ TEXT("TDM"),	TEXT("DM") },	{ TEXT("TDM"),	TEXT("TDM") },
		{ TEXT("NS"),	TEXT("DM") },	{ TEXT("NS"),	TEXT("NS") },
		{ TEXT("SV"),	TEXT("DM") },	{ TEXT("SV"),	TEXT("SV") },
		{ TEXT("CTF"),	TEXT("CTF") },
		{ TEXT("OD"),	TEXT("OD") },
	};
	for (const auto& Entry : Lists)
		AddToLists(Maps, Entry.Game, Entry.Prefix);

	// Maps of Overdose that are good for deathmatch too. A mod with lists of its own knows what it wants.
	static const struct { const TCHAR* Name; INT Players, MaxPlayers; } Overdose[] =
	{
		{ TEXT("OD-Cancer"),	4, 8 },
		{ TEXT("OD-Echo"),		4, 6 },
		{ TEXT("OD-Falls"),		4, 6 },
		{ TEXT("OD-Obelisk"),	4, 6 },
		{ TEXT("OD-Overflow"),	6, 8 },
		{ TEXT("OD-Prism"),		4, 8 },
		{ TEXT("OD-Zenith"),	4, 8 },
	};
	if (GFileManager->FileSize(*appModFile(TEXT("Maplists.ini"))) >= 0 || GFileManager->FileSize(*appModFile(TEXT("Gametypes.ini"))) >= 0)
		return;
	TArray<FFoundMap> Shared;
	for (const auto& Map : Overdose)
		for (INT Index = 0; Index < Maps.Num(); ++Index)
			if (appStricmp(*Maps(Index).Name, Map.Name) == 0)
			{
				FFoundMap& Entry = Shared(Shared.AddZeroed());
				Entry.Name = Map.Name;
				Entry.Players = Map.Players;
				Entry.MaxPlayers = Map.MaxPlayers;
				break;
			}
	SetPlayerCounts(Shared, TEXT("UCGameplay.UCDeathMatch"), TEXT("OD"));
	AddToLists(Shared, TEXT("DM"), TEXT("OD"));
	unguard;
}
