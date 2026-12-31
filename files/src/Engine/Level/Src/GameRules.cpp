// Functions that scripts call for a game type: how near its rules are to the usual ones, messages, players who come and go.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"
#include "UnNet.h"
#include "NativeBinding.h"

/*-----------------------------------------------------------------------------
	Rules. ServerRules.ini has a section for each class of rules. In it stand the values of the settings for a game type, or
	for all of them ("Global"): numbers and ranges like 1,4-6,10-
-----------------------------------------------------------------------------*/

#define RULES_FILE TEXT("ServerRules.ini")

static const TCHAR* const RuleSections[] = { TEXT("Pure"), TEXT("Modified"), TEXT("Non-standard") };		// EValueClassification.

// A range without a first or a last number has no end there.
static bool IsInRange(const FString& Range, INT Value)
{
	const INT Dash = Range.InStr(TEXT("-"));
	if (Dash < 0)
		return Value == appAtoi(*Range);
	const FString First = Range.Left(Dash), Last = Range.Mid(Dash + 1);
	return (First == TEXT("") || Value >= appAtoi(*First)) && (Last == TEXT("") || Value <= appAtoi(*Last));
}

UBOOL AGameInfo::HasPropValue(EValueClassification Rules, const FString& Path, INT Value) const
{
	guard(AGameInfo::HasPropValue);
	FString Setting;
	if (!GConfig->GetString(RuleSections[Rules], *Path, Setting, RULES_FILE))
		return 0;
	TArray<FString> Ranges;
	Setting.ParseIntoArray(TEXT(","), &Ranges);
	for (INT Index = 0; Index < Ranges.Num(); ++Index)
		if (IsInRange(Ranges(Index), Value))
			return 1;
	return 0;
	unguard;
}

EValueClassification AGameInfo::GetPropertyClassification(const FString& Setting, INT Value) const
{
	const FString Paths[] = { FString(GetClass()->GetName()) + TEXT(".") + Setting, FString(TEXT("Global.")) + Setting };
	for (const FString& Path : Paths)
		for (INT Rules = VC_Nonstandard; Rules > VC_Pure; --Rules)
			if (HasPropValue((EValueClassification)Rules, Path, Value))
				return (EValueClassification)Rules;
	return VC_Pure;
}

// Takes the mutators that do not count out of the list.
EValueClassification AGameInfo::GetMutatorClassification(TArray<FString>& Mutators) const
{
	guard(AGameInfo::GetMutatorClassification);
	TArray<FString> Listed[VC_MAX];
	const FString Paths[] = { FString(GetClass()->GetName()) + TEXT(".Mutators"), TEXT("Global.Mutators") };
	for (INT Rules = VC_Pure; Mutators.Num() && Rules < VC_MAX; ++Rules)
		for (const FString& Path : Paths)
		{
			TArray<FString> Names;
			GConfig->GetArray(RuleSections[Rules], *Path, Names, RULES_FILE);
			for (INT Index = 0; Index < Names.Num(); ++Index)
				Listed[Rules].AddItem(Names(Index));
		}

	EValueClassification Result = VC_Pure;
	for (INT Index = Mutators.Num() - 1; Index >= 0; --Index)
	{
		if (Listed[VC_Pure].FindItemIndex(Mutators(Index)) != INDEX_NONE)
			Mutators.Remove(Index);
		else if (Listed[VC_Nonstandard].FindItemIndex(Mutators(Index)) != INDEX_NONE)
			Result = VC_Nonstandard;
		else if (Listed[VC_Modified].FindItemIndex(Mutators(Index)) != INDEX_NONE)
			Result = Max(Result, VC_Modified);
	}
	return Result;
	unguard;
}

// The worst of all its settings decides about a game.
EValueClassification AGameInfo::CalculatePurity() const
{
	guard(AGameInfo::CalculatePurity);
	// The mutators of the game type itself have no name for the player.
	const FString& NoName = AMutator::StaticClass()->GetDefaultObject<AMutator>()->FriendlyName;
	TArray<FString> Mutators;
	for (AMutator* Mutator = BaseMutator; Mutator; Mutator = Mutator->NextMutator)
		if (Mutator->GetClass() != AMutator::StaticClass() && Mutator->FriendlyName.Len() && Mutator->FriendlyName != NoName)
			new(Mutators) FString(Mutator->GetClass()->GetName());

	EValueClassification Result = GetMutatorClassification(Mutators);
	const struct { const TCHAR* Name; INT Value; } Settings[] =
	{
		{ TEXT("MutatorCount"), Mutators.Num() },
		{ TEXT("GoalScore"), GoalScore },
		{ TEXT("TimeLimit"), TimeLimit },
		{ TEXT("GameDifficulty"), (INT)GameDifficulty },
		{ TEXT("NumBots"), NumBots },
		{ TEXT("MaxPlayers"), MaxPlayers },
		{ TEXT("PrivateSlots"), NumReservedSlots },
		{ TEXT("AllowHandicap"), bAllowPlayerHandicaps ? 1 : 0 },
	};
	for (const auto& Setting : Settings)
		Result = Max(Result, GetPropertyClassification(Setting.Name, Setting.Value));
	return Result;
	unguard;
}

/*-----------------------------------------------------------------------------
	Functions of the scripts.
-----------------------------------------------------------------------------*/

static FString ReplaceFirst(const FString& Text, const TCHAR* Mark, const FString& Name)
{
	const INT Place = Text.InStr(Mark);
	return Place < 0 ? Text : Text.Left(Place) + Name + Text.Mid(Place + 2);
}

// Players who are still loading get told what else they have to load, or what they may forget.
static void TellLoadingClients(AGameInfo* Game, UClass* PawnClass, const TCHAR* Command)
{
	UNetDriver* const Driver = Game->XLevel->NetDriver;
	if (!Driver || !PawnClass)
		return;
	TArray<FString> Classes;
	PawnClass->GetDefaultObject<APawn>()->eventGetLoadClasses(Classes);
	for (INT Index = 0; Index < Driver->ClientConnections.Num(); ++Index)
	{
		UNetConnection* const Connection = Driver->ClientConnections(Index);
		if (!Connection->IsLoadingAssets())
			continue;
		Connection->Logf(TEXT("%s CLASS=%s"), Command, PawnClass->GetPathName());
		for (INT Other = 0; Other < Classes.Num(); ++Other)
			Connection->Logf(TEXT("%s CLASS=%s"), Command, *Classes(Other));
	}
}

namespace Natives
{

static BYTE GetRuleClassification(AGameInfo* Game, FString Setting, INT Value)
{
	return Game->GetPropertyClassification(Setting, Value);
}

static BYTE GetMutatorClassification(AGameInfo* Game, TArray<FString> Mutators)
{
	return Game->GetMutatorClassification(Mutators);
}

static BYTE CalculatePurity(AGameInfo* Game)
{
	return Game->CalculatePurity();
}

static FString GetNetworkNumber(AGameInfo* Game)
{
	return Game->XLevel->NetDriver ? Game->XLevel->NetDriver->LowLevelGetNetworkNumber() : FString();
}

static UBOOL PreServerTravel(AGameInfo* Game)
{
	if (Game->XLevel->NetDriver)
		Game->XLevel->NetDriver->PreServerTravel();
	return 1;
}

static void PendingPrecacheNewPlayer(AGameInfo* Game, AController* NewPlayer)
{
	if (NewPlayer && NewPlayer->PlayerReplicationInfo)
		TellLoadingClients(Game, NewPlayer->PlayerReplicationInfo->PawnClass, TEXT("LOAD"));
}

static void PendingUnloadPlayer(AGameInfo* Game, UClass* PawnClass)
{
	TellLoadingClients(Game, PawnClass, TEXT("UNLOAD"));
}

// Puts the names of the killer and of the victim into a message.
static FString ParseKillMessage(AGameInfo* Game, FString Killer, FString Victim, FString Message)
{
	return ReplaceFirst(ReplaceFirst(Message, TEXT("%k"), Killer), TEXT("%o"), Victim);
}

} // namespace Natives

SCRIPT_CODE(AGameInfo, GetRuleClassification)
SCRIPT_CODE(AGameInfo, GetMutatorClassification)
SCRIPT_CODE(AGameInfo, CalculatePurity)
SCRIPT_CODE(AGameInfo, GetNetworkNumber)
SCRIPT_CODE(AGameInfo, PreServerTravel)
SCRIPT_CODE(AGameInfo, PendingPrecacheNewPlayer)
SCRIPT_CODE(AGameInfo, PendingUnloadPlayer)
SCRIPT_CODE(AGameInfo, ParseKillMessage)
