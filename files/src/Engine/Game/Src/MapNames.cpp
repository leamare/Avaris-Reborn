// Lists of maps, classes and downloaded files for the scripts.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"
#include "FConfigCacheIni.h"
#include "NativeBinding.h"
#include "ScriptTrust.h"

// The last part of a path.
static FString GetFileName(const FString& Path)
{
	INT Start = Path.Len();
	while (Start > 0 && Path[Start - 1] != '/' && Path[Start - 1] != '\\' && Path[Start - 1] != ':')
		--Start;
	return Path.Mid(Start);
}

static TArray<FString> FindMaps(const FString& Prefix)
{
	const FString AllMaps = FString(TEXT("*.")) + FURL::DefaultMapExt;
	TArray<FString> Maps;
	for (INT Index = 0; Index < GSys->Paths.Num(); ++Index)
	{
		const FString& Path = GSys->Paths(Index);
		const INT Place = Path.InStr(AllMaps);
		if (Place < 0)
			continue;
		const TArray<FString> Files = GFileManager->FindFiles(*(Path.Left(Place) + Prefix + AllMaps), 1, 0);
		for (INT File = 0; File < Files.Num(); ++File)
			Maps.AddUniqueItem(GetFileName(Files(File)));
	}
	return Maps;
}

// Classes that the translations list as children of this one.
static UBOOL FindRegisteredClass(const FString& BaseClass, INT Index, FRegistryObjectInfo& Found)
{
	TArray<FRegistryObjectInfo> List;
	UObject::GetRegistryObjects(List, UClass::StaticClass(), FindObjectChecked<UClass>(ANY_PACKAGE, *BaseClass), 0);
	if (!List.IsValidIndex(Index))
		return 0;
	Found = List(Index);
	return 1;
}

static FString GetCacheList()
{
	return GSys->CachePath + PATH_SEPARATOR + TEXT("cache.ini");
}

namespace Natives
{

static FString GetURLMap(AActor* Actor)
{
	return Actor->GetLevel()->URL.Map;
}

// The map that is Direction places behind the given one. The first one if that is unknown.
static FString GetMapName(AActor* Actor, FString Prefix, FString MapName, INT Direction)
{
	const TArray<FString> Maps = FindMaps(Prefix);
	if (!Maps.Num())
		return FString();
	for (INT Index = 0; Index < Maps.Num(); ++Index)
		if (appStrcmp(*Maps(Index), *MapName) == 0)
		{
			const INT Next = Index + Direction;
			return Maps(Next < 0 ? Maps.Num() - 1 : Next >= Maps.Num() ? 0 : Next);
		}
	return Maps(0);
}

static FString GetNextInt(AActor* Actor, FString ClassName, INT Index)
{
	FRegistryObjectInfo Info;
	FindRegisteredClass(ClassName, Index, Info);
	return Info.Object;
}

static void GetNextIntDesc(AActor* Actor, FString ClassName, INT Index, FString& Entry, FString& Description)
{
	FRegistryObjectInfo Info;
	FindRegisteredClass(ClassName, Index, Info);
	Entry = Info.Object;
	Description = Info.Description;
}

// A package that came from a server. The list has its number and the name it had there.
static UBOOL GetCacheEntry(AActor* Actor, INT Number, FString& Guid, FString& Filename)
{
	Guid = Filename = TEXT("");
	FConfigCacheIni List;
	if (TMultiMap<FName, FString>* const Files = List.GetSectionPrivate(TEXT("Cache"), 0, 1, *GetCacheList()))
		for (TMultiMap<FName, FString>::TIterator It(*Files); It; ++It)
			if (It.Value().Len() && Number-- == 0)
			{
				Guid = *It.Key();
				Filename = It.Value();
				return 1;
			}
	return 0;
}

// Puts such a package to the others of its kind.
static UBOOL MoveCacheEntry(AActor* Actor, FString Guid, Script::Optional<FString> NewFilename, FFrame& Stack)
{
	// From there on it would be a package like all others.
	if (IsScriptOfServer(Stack))
		return 0;
	FConfigCacheIni List;
	TCHAR OldName[256];
	if (!List.GetString(TEXT("Cache"), *Guid, OldName, ARRAY_COUNT(OldName), *GetCacheList()))
		return 0;
	const FString Name = GetFileName(NewFilename.Value.Len() ? NewFilename.Value : FString(OldName));
	const INT Dot = Name.InStr(TEXT("."), 1);
	if (Dot < 0)
	{
		debugf(TEXT("MoveCacheEntry: No extension: %s"), *Name);
		return 0;
	}

	const FString Extension = Name.Mid(Dot), Source = GSys->CachePath + PATH_SEPARATOR + Guid + GSys->CacheExt;
	for (INT Index = 0; Index < GSys->Paths.Num(); ++Index)
	{
		const FString& Path = GSys->Paths(Index);
		if (Path.Right(Extension.Len()) != Extension)
			continue;
		const FString Target = Path.Left(Path.Len() - GetFileName(Path).Len()) + Name;
		if (GFileManager->FileSize(*Target) >= 0)
		{
			debugf(TEXT("MoveCacheEntry: %s exists already"), *Target);
			return 0;
		}
		debugf(TEXT("MoveCacheEntry: %s -> %s"), *Source, *Target);
		if (!GFileManager->Move(*Target, *Source))
			return 0;
		List.SetString(TEXT("Cache"), *Guid, TEXT(""), *GetCacheList());
		return 1;
	}
	return 0;
}

}

SCRIPT_CODE(AActor, GetURLMap)
SCRIPT_CODE(AActor, GetMapName)
SCRIPT_CODE(AActor, GetNextInt)
SCRIPT_CODE(AActor, GetNextIntDesc)
SCRIPT_CODE(AActor, GetCacheEntry)
SCRIPT_CODE(AActor, MoveCacheEntry)
