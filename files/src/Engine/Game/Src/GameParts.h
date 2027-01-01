// Parts of the game's engine that do not need its class.
#pragma once

// Mistakes of single maps that are put right in memory: before the actors start, and when they have.
void FixMap(ULevel* Level);
void FixStartedMap(ULevel* Level, const TCHAR* GameClass);

// Adds the maps that are in the directories to the lists of the games.
void AddFoundMaps();
const TCHAR* GetGameOfMap(const FString& Map);		// From the start of its name, NULL for an unknown one.

// Actors come to life in the order that the scripts expect. Everything is sorted for the network and for ticking then.
void BeginPlay(ULevel* Level, const FURL& URL, const FString& Options);
void SortActors(ULevel* Level);

// Files of saved games. The maps on the way back ("hub stack") belong to a saved game too.
FString GetSavedGame(INT Position);
FString GetHubMap(INT Depth);
void LoadHubMaps(INT Position, INT Count);

// Lists of objects and their memory. Level is cleaned up before, so that destroyed actors do not count.
UBOOL ExecObjectCommand(const TCHAR* Cmd, FOutputDevice& Ar, ULevel* Level);
