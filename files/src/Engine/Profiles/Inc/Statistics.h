// What a player has done, counted for each map, character, weapon, combo and challenge.
#pragma once

#include "NativeBinding.h"

#pragma pack(push, 4)

// All numbers are in one array, which the profile keeps. It is divided into tables of 64 numbers, and nothing extends over the
// end of a table. The settings (Stats.ini) have the names, the place of a name there is the place of its numbers.
class ENGINE_API UPlayerStats : public UObject
{
	DECLARE_CLASS(UPlayerStats, UObject, CLASS_Config, Engine)
	NO_DEFAULT_CONSTRUCTOR(UPlayerStats)

public:
	// As in the script.
	BITFIELD				bMultiPlayer:1;		// Without the challenges, which take most of the room.
	BITFIELD				bRecording:1;
	TArrayNoInit<FName>		MapNames;
	TArrayNoInit<FName>		CharNames;
	TArrayNoInit<FName>		WeaponNames;
	TArrayNoInit<FName>		ComboNames;
	TArrayNoInit<FName>		RungNames;
	TArrayNoInit<INT>		StatsCache;			// Fractions are in it bit by bit.
	FLiveUser				User;

	enum EGroup { GROUP_General, GROUP_Combo, GROUP_Map, GROUP_Character, GROUP_Weapon, GROUP_Challenge, GROUP_Count };

	void Initialize();
	void ResetValues();
	// Adds what happened in a match: either only the challenges or everything else.
	void Merge(const UPlayerStats& Session, UBOOL Challenges);

	void SetIntStat(BYTE Stat, INT Value, UBOOL Additive);
	void SetIntStatIfHigher(BYTE Stat, INT Value);
	INT GetIntStat(BYTE Stat) const;
	void AddWeaponTime(FName Weapon, FLOAT Seconds);
	FString PrintTable(INT Table);
	void LogNumbers() const;			// All that are not 0.

	DECLARE_FUNCTION(execInitialize)
	DECLARE_FUNCTION(execResetValues)
	DECLARE_FUNCTION(execSetIntStat)
	DECLARE_FUNCTION(execSetIntStatIfHigher)
	DECLARE_FUNCTION(execGetIntStat)
	DECLARE_FUNCTION(execPrintTable)
	DECLARE_FUNCTION(execSetIntStatByCombo)
	DECLARE_FUNCTION(execGetIntStatByCombo)
	DECLARE_FUNCTION(execSetIntStatByMap)
	DECLARE_FUNCTION(execGetIntStatByMap)
	DECLARE_FUNCTION(execSetFloatStatByMap)
	DECLARE_FUNCTION(execGetFloatStatByMap)
	DECLARE_FUNCTION(execSetIntStatByCharacter)
	DECLARE_FUNCTION(execGetIntStatByCharacter)
	DECLARE_FUNCTION(execSetFloatStatByCharacter)
	DECLARE_FUNCTION(execGetFloatStatByCharacter)
	DECLARE_FUNCTION(execSetIntStatByWeapon)
	DECLARE_FUNCTION(execGetIntStatByWeapon)
	DECLARE_FUNCTION(execSetFloatStatByWeapon)
	DECLARE_FUNCTION(execGetFloatStatByWeapon)
	DECLARE_FUNCTION(execSetIntStatByRung)
	DECLARE_FUNCTION(execGetIntStatByRung)
	DECLARE_FUNCTION(execSetFloatStatByRung)
	DECLARE_FUNCTION(execGetFloatStatByRung)

protected:
	const TArrayNoInit<FName>& NamesOf(INT Group) const;
	INT EntriesOf(INT Group) const;

private:
	// The number of a statistic of a thing with this name. Unknown ones are 0 and are not kept.
	template<INT Group, class T> T Get(FName Name, BYTE Stat) const;
	template<INT Group, class T> void Set(FName Name, BYTE Stat, T Value, Script::Optional<UBOOL> Additive);
	INT PlaceOf(INT Group, FName Name, INT Stat, UBOOL Fraction) const;
};

// The online service of the console had these numbers of everybody. There is none, so questions stay without an answer and
// nothing is sent, but scripts have the classes.
struct FPlayerQuerySpec
{
	INT						StatSpecCount;
	class UPlayerStatCache*	DestPlayerStat;
};

class ENGINE_API UStatsQuery : public UObject
{
	DECLARE_CLASS(UStatsQuery, UObject, CLASS_Config, Engine)
	NO_DEFAULT_CONSTRUCTOR(UStatsQuery)

	TArrayNoInit<INT>				PendingStatSpecs;
	TArrayNoInit<FPlayerQuerySpec>	QuerySpecs;
	UBOOL							bQueryInProgress;
	FScriptDelegate					__OnQueryCompleted__Delegate;

	void AddGeneralStats() {}
	void AddMap(FName Name) {}
	void AddWeapon(FName Name) {}
	void AddCharacter(FName Name) {}
	void AddCombo(FName Name) {}
	void Submit() {}
	UBOOL HasPendingData()		{ return 0; }

	DECLARE_FUNCTION(execAddGeneralStats)
	DECLARE_FUNCTION(execAddMap)
	DECLARE_FUNCTION(execAddWeapon)
	DECLARE_FUNCTION(execAddCharacter)
	DECLARE_FUNCTION(execAddCombo)
	DECLARE_FUNCTION(execSubmit)
	DECLARE_FUNCTION(execHasPendingData)
};

class ENGINE_API UStatsWrite : public UObject
{
	DECLARE_CLASS(UStatsWrite, UObject, CLASS_Config, Engine)
	NO_DEFAULT_CONSTRUCTOR(UStatsWrite)

	TArrayNoInit<INT>	StatProcs;

	void AddUser(UPlayerStats* Stats, UBOOL SinglePlayer) {}
	void Submit() {}

	DECLARE_FUNCTION(execAddUser)
	DECLARE_FUNCTION(execSubmit)
};

#pragma pack(pop)
