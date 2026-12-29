// Starting point: UScriptGUI.cpp of OpenUT2k4 by GloriousEggroll (https://github.com/GloriousEggroll/OpenUT2k4, MIT License).
// The systems of Unreal Championship 2 were written anew for Avaris Reborn, no code was copied.

// Makes the module known to the scripts. Holds the native functions of the small classes.
#include "GUI.h"
#include "UnPlayerStats.h"

#define NATIVE_PACKAGE		GUI
#define NATIVE_CLASSES		"GUIClasses.h"
#define NATIVE_NAME(name)	GUI_##name
#include "NativePackage.h"

IMPLEMENT_CLASS(UProfilePreview);
IMPLEMENT_CLASS(UPropertyManagerBase);
IMPLEMENT_CLASS(UStatsManager);
IMPLEMENT_CLASS(UXboxLiveInterface);

// Reads a profile without giving it to a player.
UBOOL UProfilePreview::LoadProfileValues(FString ProfileName)
{
	guard(UProfilePreview::LoadProfileValues);
	check(!thePlayerController);
	if (Stats)
		Stats->ResetValues();
	else
	{
		Stats = CastChecked<UPlayerStats>(StaticConstructObject(UPlayerStats::StaticClass()));
		Stats->Initialize();
	}
	if (!LoadProfile(ProfileName))
		return 0;
	eventSetProfileName(ProfileName);
	return 1;
	unguard;
}
SCRIPT_BODY(UProfilePreview, LoadProfileValues)

/*-----------------------------------------------------------------------------
	The online service of the console: there are neither servers nor ladders.
-----------------------------------------------------------------------------*/

INT UXboxLiveInterface::GetNdx(FString IP)							{ return INDEX_NONE; }
FString UXboxLiveInterface::GetSessionID(INT Index)					{ return FString(); }
FString UXboxLiveInterface::GetExchangeKey(INT Index)				{ return FString(); }
FString UXboxLiveInterface::GetHostAddr(INT Index)					{ return FString(); }
void UXboxLiveInterface::UpdateServerListInfo(UBOOL bStartQuery)	{}
void UXboxLiveInterface::ClearQueryResults()						{}
void UXboxLiveInterface::StartExtraInfoQuery(FString SessionID)		{}
SCRIPT_BODY(UXboxLiveInterface, GetNdx)
SCRIPT_BODY(UXboxLiveInterface, GetSessionID)
SCRIPT_BODY(UXboxLiveInterface, GetExchangeKey)
SCRIPT_BODY(UXboxLiveInterface, GetHostAddr)
SCRIPT_BODY(UXboxLiveInterface, UpdateServerListInfo)
SCRIPT_BODY(UXboxLiveInterface, ClearQueryResults)
SCRIPT_BODY(UXboxLiveInterface, StartExtraInfoQuery)

UStatsManager* UStatsManager::GetInstance()
{
	static UStatsManager* const Only = []
	{
		UObject* Made = StaticConstructObject(StaticClass(), GetTransientPackage(), NAME_None, RF_Public | RF_Standalone | RF_Native);
		Made->AddToRoot();
		return CastChecked<UStatsManager>(Made);
	}();
	return Only;
}
void UStatsManager::BeginLadderQuery(TArray<FName> RungNames, INT LadderIndex)	{}
void UStatsManager::BeginRungQuery(FName RungName, INT LadderIndex)				{}
SCRIPT_BODY(UStatsManager, GetInstance)
SCRIPT_BODY(UStatsManager, BeginLadderQuery)
SCRIPT_BODY(UStatsManager, BeginRungQuery)
