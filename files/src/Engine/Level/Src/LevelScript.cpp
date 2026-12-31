// Functions that scripts call for a level: addresses, pause, navigation points, loading in the background.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"
#include "UnNet.h"
#include "NativeBinding.h"

void ALevelInfo::NotifyPauseChange(UBOOL bNowPaused)
{
	if (XLevel->Engine->Audio)
		XLevel->Engine->Audio->NotifyPauseChange(bNowPaused);
}

// Loads all that waits for it at once.
void ALevelInfo::WaitForDynamicLoadingComplete()
{
	while (DynamicLoadList.Num() || LoadingXPRs.Num())
	{
		GInitRunaway();
		eventDynamicLoadNext();
	}
}

namespace Natives
{

static void DetailChange(ALevelInfo* Info, BYTE NewDetailMode)
{
	Info->XLevel->DetailChange((EDetailMode)NewDetailMode);
}

static FString GetLocalURL(ALevelInfo* Info)
{
	return Info->XLevel->URL.String();
}

static FString GetAddressURL(ALevelInfo* Info)
{
	return FString::Printf(TEXT("%s:%i"), *Info->XLevel->URL.Host, Info->XLevel->URL.Port);
}

// An option of the player from the settings.
static FString GetDefaultURL(ALevelInfo* Info, FString Option)
{
	FURL URL;
	URL.LoadURLConfig(TEXT("DefaultPlayer"), TEXT("User"));
	return URL.GetOption(*(Option + TEXT("=")), TEXT(""));
}

static UBOOL IsDemoBuild(ALevelInfo* Info)
{
	return 0;
}

static UBOOL IsXBox(ALevelInfo* Info)
{
	return 0;
}

static UBOOL IsLinLoad(ALevelInfo* Info)
{
	return 0;
}

static void SetPauser(ALevelInfo* Info, APlayerReplicationInfo* NewPauser, Script::Optional<UBOOL> bNotify)
{
	const UBOOL bWasPaused = Info->Pauser != NULL;
	Info->Pauser = NewPauser;
	Info->bNetDirty = 1;
	if (bNotify.Or(1) && bWasPaused != (NewPauser != NULL))
		Info->NotifyPauseChange(NewPauser != NULL);
}

static ANavigationPoint* GetClosestNavigationPointTo(ALevelInfo* Info, FVector Location)
{
	ANavigationPoint* Closest = NULL;
	FLOAT Shortest = 0.f;
	for (ANavigationPoint* Point = Info->NavigationPointList; Point; Point = Point->nextNavigationPoint)
	{
		const FLOAT Distance = (Point->Location - Location).SizeSquared();
		if (!Closest || Distance < Shortest)
		{
			Closest = Point;
			Shortest = Distance;
		}
	}
	return Closest;
}

static void AllNavigationPoints(ALevelInfo* Info, UClass* Class, ANavigationPoint*& Found, FFrame& Stack)
{
	ANavigationPoint* Next = Info->NavigationPointList;
	Script::Loop(Stack, [&]() -> bool
	{
		while (Next && Class && !Next->IsA(Class))
			Next = Next->nextNavigationPoint;
		Found = Next;
		if (Next)
			Next = Next->nextNavigationPoint;
		return Found != NULL;
	});
}

/*-----------------------------------------------------------------------------
	Loading. The console copied files from the disc to its hard disk, had a movie in memory while it was loading, and kept the
	data of characters and maps in groups of files of its own. Here all of it is there from the start.
-----------------------------------------------------------------------------*/

static void BackgroundCacheFile(ALevelInfo* Info, FString Filename)
{}

static UBOOL IsCachingDone(ALevelInfo* Info)
{
	return 1;
}

static void LoadLoadingMovie(ALevelInfo* Info)
{
	Info->XLevel->StopAmbientSounds();
	Info->XLevel->CleanupDestroyed(1);
	UObject::FlushObjectPool();
}

static UBOOL IsLoadingMovieReady(ALevelInfo* Info)
{
	return 1;
}

static void LoadXPRGroup(ALevelInfo* Info, FString Group)
{}

static UBOOL IsXPRGroupLoaded(ALevelInfo* Info, FString Group)
{
	return 1;
}

static UBOOL WouldXPRGroupUnload(ALevelInfo* Info, FString Group)
{
	return 0;
}

static void UnloadXPRGroup(ALevelInfo* Info, FString Group)
{}

static void PostDynamicLoad(ALevelInfo* Info, UObject* Object)
{}

static void PreUnload(ALevelInfo* Info, UObject* Object)
{
	if (Object && !(Object->GetFlags() & (RF_Native | RF_TagPersist)))
		Info->XLevel->CleanupDestroyed(1);
}

static void PostUnload(ALevelInfo* Info, UObject* Object)
{}

static void DynamicLoadAll(ALevelInfo* Info)
{
	Info->WaitForDynamicLoadingComplete();
}

} // namespace Natives

SCRIPT_CODE(ALevelInfo, DetailChange)
SCRIPT_CODE(ALevelInfo, GetLocalURL)
SCRIPT_CODE(ALevelInfo, GetAddressURL)
SCRIPT_CODE(ALevelInfo, GetDefaultURL)
SCRIPT_CODE(ALevelInfo, IsDemoBuild)
SCRIPT_CODE(ALevelInfo, IsXBox)
SCRIPT_CODE(ALevelInfo, IsLinLoad)
SCRIPT_CODE(ALevelInfo, SetPauser)
SCRIPT_CODE(ALevelInfo, GetClosestNavigationPointTo)
SCRIPT_CODE(ALevelInfo, AllNavigationPoints)
SCRIPT_CODE(ALevelInfo, BackgroundCacheFile)
SCRIPT_CODE(ALevelInfo, IsCachingDone)
SCRIPT_CODE(ALevelInfo, LoadLoadingMovie)
SCRIPT_CODE(ALevelInfo, IsLoadingMovieReady)
SCRIPT_CODE(ALevelInfo, LoadXPRGroup)
SCRIPT_CODE(ALevelInfo, IsXPRGroupLoaded)
SCRIPT_CODE(ALevelInfo, WouldXPRGroupUnload)
SCRIPT_CODE(ALevelInfo, UnloadXPRGroup)
SCRIPT_CODE(ALevelInfo, PostDynamicLoad)
SCRIPT_CODE(ALevelInfo, PreUnload)
SCRIPT_CODE(ALevelInfo, PostUnload)
SCRIPT_CODE(ALevelInfo, DynamicLoadAll)
