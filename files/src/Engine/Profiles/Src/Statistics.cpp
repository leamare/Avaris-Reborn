// The statistics of a player: where each number is and how the numbers of a match are added to those of a profile.
#include "Engine.h"

IMPLEMENT_CLASS(UPlayerStats);
IMPLEMENT_CLASS(UPlayerStatCache);
IMPLEMENT_CLASS(UStatsQuery);
IMPLEMENT_CLASS(UStatsWrite);

// The order of the statistics is that of the enumerations in PlayerStats.uc. Whole numbers come first, then fractions. There
// is a sign for each of them, how a match changes it: + is added, < and > keep the lower and the higher one, = is the latest.
struct FStatGroup
{
	INT				First;		// Where the group begins.
	INT				Entries;	// Of how many things.
	INT				PerTable;	// Of how many in one table.
	INT				Whole;
	INT				Fractions;
	const TCHAR*	Rules;

	INT Size() const		{ return Whole + Fractions; }
};

enum { TABLE_Size = 64, TABLES_Common = 19, TABLES_Challenges = 200 };

// Profiles on disk depend on this.
static const FStatGroup Groups[UPlayerStats::GROUP_Count] =
{
	{ 0,							1,		1,	27,	0,	TEXT("+++>>++++++++++++++++++++++") },
	{ 27,							37,		37,	1,	0,	TEXT("+") },
	{ TABLE_Size,					70,		6,	7,	3,	TEXT("++++++><<>") },
	{ TABLE_Size * 13,				30,		12,	4,	1,	TEXT("+++++") },
	{ TABLE_Size * 16,				15,		5,	11,	1,	TEXT("++++++++++++") },
	{ TABLE_Size * TABLES_Common,	TABLES_Challenges, 1, 3, 2, TEXT(">>=<=") },
};

static INT PlaceIn(const FStatGroup& Group, INT Entry)
{
	return Group.First + Entry / Group.PerTable * TABLE_Size + Entry % Group.PerTable * Group.Size();
}

template<class T> static T Read(const INT& Slot)
{
	T Value;
	appMemcpy(&Value, &Slot, sizeof(Value));
	return Value;
}
template<class T> static void Write(INT& Slot, T Value)
{
	appMemcpy(&Slot, &Value, sizeof(Value));
}

// 0 means that there is no number yet.
template<class T> static void MergeNumber(INT& Slot, INT From, TCHAR Rule)
{
	const T New = Read<T>(From), Old = Read<T>(Slot);
	if (New == 0)
		return;
	if (Rule == '+')
		Write<T>(Slot, Old + New);
	else if (Rule == '=' || Old == 0)
		Write<T>(Slot, New);
	else
		Write<T>(Slot, Rule == '<' ? Min(Old, New) : Max(Old, New));
}

/*-----------------------------------------------------------------------------
	UPlayerStats.
-----------------------------------------------------------------------------*/

void UPlayerStats::Initialize()
{
	ResetValues();
}
SCRIPT_NATIVE(UPlayerStats, Initialize)

void UPlayerStats::ResetValues()
{
	const INT Count = TABLE_Size * (bMultiPlayer ? TABLES_Common : TABLES_Common + TABLES_Challenges);
	StatsCache.Empty(Count);
	StatsCache.AddZeroed(Count);
}
SCRIPT_NATIVE(UPlayerStats, ResetValues)

const TArrayNoInit<FName>& UPlayerStats::NamesOf(INT Group) const
{
	switch (Group)
	{
		case GROUP_Combo:		return ComboNames;
		case GROUP_Map:			return MapNames;
		case GROUP_Character:	return CharNames;
		case GROUP_Weapon:		return WeaponNames;
		default:				return RungNames;
	}
}

INT UPlayerStats::EntriesOf(INT Group) const
{
	return Group == GROUP_General ? 1 : Min(NamesOf(Group).Num(), Groups[Group].Entries);
}

INT UPlayerStats::PlaceOf(INT Group, FName Name, INT Stat, UBOOL Fraction) const
{
	const FStatGroup& Of = Groups[Group];
	const INT Entry = NamesOf(Group).FindItemIndex(Name);
	if (Entry == INDEX_NONE)
	{
		// Players make maps of their own, but not these.
		if (Group == GROUP_Combo || Group == GROUP_Challenge)
			debugf(TEXT("No statistics for the %s %s"), Group == GROUP_Combo ? TEXT("combo") : TEXT("challenge"), *Name);
		return INDEX_NONE;
	}
	if (Entry >= Of.Entries || Stat >= (Fraction ? Of.Fractions : Of.Whole))
		return INDEX_NONE;
	const INT Place = PlaceIn(Of, Entry) + (Fraction ? Of.Whole : 0) + Stat;
	return StatsCache.IsValidIndex(Place) ? Place : INDEX_NONE;
}

template<INT Group, class T> T UPlayerStats::Get(FName Name, BYTE Stat) const
{
	const INT Place = PlaceOf(Group, Name, Stat, std::is_same<T, FLOAT>::value);
	return Place != INDEX_NONE ? Read<T>(StatsCache(Place)) : T(0);
}

template<INT Group, class T> void UPlayerStats::Set(FName Name, BYTE Stat, T Value, Script::Optional<UBOOL> Additive)
{
	// Combos count even when nothing else does.
	if (!bRecording && Group != GROUP_Combo)
		return;
	const INT Place = PlaceOf(Group, Name, Stat, std::is_same<T, FLOAT>::value);
	if (Place != INDEX_NONE)
		Write<T>(StatsCache(Place), Additive.Or(0) ? Read<T>(StatsCache(Place)) + Value : Value);
}

#define STATISTIC(Function, Method, Group, Type) \
	IMPLEMENT_FUNCTION(UPlayerStats, INDEX_NONE, exec##Function) \
	void UPlayerStats::exec##Function(FFrame& Stack, RESULT_DECL) \
	{ \
		guard(UPlayerStats::exec##Function); \
		Script::Detail::Invoke(this, &UPlayerStats::Method<UPlayerStats::Group, Type>, Stack, Result); \
		unguardexec; \
	}
STATISTIC(GetIntStatByCombo,		Get, GROUP_Combo,		INT)
STATISTIC(SetIntStatByCombo,		Set, GROUP_Combo,		INT)
STATISTIC(GetIntStatByMap,			Get, GROUP_Map,			INT)
STATISTIC(SetIntStatByMap,			Set, GROUP_Map,			INT)
STATISTIC(GetFloatStatByMap,		Get, GROUP_Map,			FLOAT)
STATISTIC(SetFloatStatByMap,		Set, GROUP_Map,			FLOAT)
STATISTIC(GetIntStatByCharacter,	Get, GROUP_Character,	INT)
STATISTIC(SetIntStatByCharacter,	Set, GROUP_Character,	INT)
STATISTIC(GetFloatStatByCharacter,	Get, GROUP_Character,	FLOAT)
STATISTIC(SetFloatStatByCharacter,	Set, GROUP_Character,	FLOAT)
STATISTIC(GetIntStatByWeapon,		Get, GROUP_Weapon,		INT)
STATISTIC(SetIntStatByWeapon,		Set, GROUP_Weapon,		INT)
STATISTIC(GetFloatStatByWeapon,		Get, GROUP_Weapon,		FLOAT)
STATISTIC(SetFloatStatByWeapon,		Set, GROUP_Weapon,		FLOAT)
STATISTIC(GetIntStatByRung,			Get, GROUP_Challenge,	INT)
STATISTIC(SetIntStatByRung,			Set, GROUP_Challenge,	INT)
STATISTIC(GetFloatStatByRung,		Get, GROUP_Challenge,	FLOAT)
STATISTIC(SetFloatStatByRung,		Set, GROUP_Challenge,	FLOAT)
#undef STATISTIC

INT UPlayerStats::GetIntStat(BYTE Stat) const
{
	return Stat < Groups[GROUP_General].Whole && StatsCache.Num() ? StatsCache(Stat) : 0;
}
SCRIPT_NATIVE(UPlayerStats, GetIntStat)

void UPlayerStats::SetIntStat(BYTE Stat, INT Value, UBOOL Additive)
{
	if (bRecording && Stat < Groups[GROUP_General].Whole && StatsCache.Num())
		StatsCache(Stat) = Additive ? StatsCache(Stat) + Value : Value;
}
SCRIPT_NATIVE(UPlayerStats, SetIntStat)

// Records count even when nothing else does.
void UPlayerStats::SetIntStatIfHigher(BYTE Stat, INT Value)
{
	if (Stat < Groups[GROUP_General].Whole && StatsCache.Num())
		StatsCache(Stat) = Max(StatsCache(Stat), Value);
}
SCRIPT_NATIVE(UPlayerStats, SetIntStatIfHigher)

void UPlayerStats::AddWeaponTime(FName Weapon, FLOAT Seconds)
{
	Set<GROUP_Weapon, FLOAT>(Weapon, 0, Seconds, Script::Optional<UBOOL>(1));
}

void UPlayerStats::Merge(const UPlayerStats& Session, UBOOL Challenges)
{
	guard(UPlayerStats::Merge);
	for (INT Group = 0; Group < GROUP_Count; ++Group)
	{
		if ((Group == GROUP_Challenge) != (Challenges != 0) || (!bRecording && Group != GROUP_Combo))
			continue;
		const FStatGroup& Of = Groups[Group];
		for (INT Entry = 0; Entry < EntriesOf(Group); ++Entry)
		{
			const INT Place = PlaceIn(Of, Entry);
			if (Place + Of.Size() > Min(StatsCache.Num(), Session.StatsCache.Num()))
				break;
			for (INT Stat = 0; Stat < Of.Size(); ++Stat)
				if (Stat < Of.Whole)
					MergeNumber<INT>(StatsCache(Place + Stat), Session.StatsCache(Place + Stat), Of.Rules[Stat]);
				else
					MergeNumber<FLOAT>(StatsCache(Place + Stat), Session.StatsCache(Place + Stat), Of.Rules[Stat]);
		}
	}
	unguard;
}

// The numbers go to the log.
FString UPlayerStats::PrintTable(INT Table)
{
	if (Table >= 0 && Table < StatsCache.Num() / TABLE_Size)
		for (INT i = Table * TABLE_Size; i < (Table + 1) * TABLE_Size; ++i)
			debugf(NAME_DevPer, TEXT("%4i: %i or %f"), i, StatsCache(i), Read<FLOAT>(StatsCache(i)));
	return FString::Printf(TEXT("Table %d:\n"), Table);
}
SCRIPT_NATIVE(UPlayerStats, PrintTable)

void UPlayerStats::LogNumbers() const
{
	for (INT Group = 0; Group < GROUP_Count; ++Group)
	{
		const FStatGroup& Of = Groups[Group];
		for (INT Entry = 0; Entry < EntriesOf(Group); ++Entry)
			for (INT Stat = 0; Stat < Of.Size(); ++Stat)
			{
				const INT Place = PlaceIn(Of, Entry) + Stat;
				if (!StatsCache.IsValidIndex(Place) || !StatsCache(Place))
					continue;
				const TCHAR* const Name = Group == GROUP_General ? TEXT("General") : *NamesOf(Group)(Entry);
				if (Stat < Of.Whole)
					debugf(TEXT("%s %i = %i"), Name, Stat, StatsCache(Place));
				else
					debugf(TEXT("%s time %i = %f"), Name, Stat - Of.Whole, Read<FLOAT>(StatsCache(Place)));
			}
	}
}

/*-----------------------------------------------------------------------------
	UPlayerStatCache.
-----------------------------------------------------------------------------*/

// The names of everything that has a number.
void UPlayerStatCache::execGetQueriedStats(FFrame& Stack, RESULT_DECL)
{
	guard(UPlayerStatCache::execGetQueriedStats);
	P_GET_TARRAY_REF(Maps, FName);
	P_GET_TARRAY_REF(Characters, FName);
	P_GET_TARRAY_REF(Weapons, FName);
	P_GET_TARRAY_REF(Combos, FName);
	P_FINISH;

	const struct { INT Group; TArray<FName>* Found; } Lists[] =
		{ { GROUP_Map, Maps }, { GROUP_Character, Characters }, { GROUP_Weapon, Weapons }, { GROUP_Combo, Combos } };
	for (const auto& List : Lists)
	{
		List.Found->Empty();
		const FStatGroup& Of = Groups[List.Group];
		for (INT Entry = 0; Entry < EntriesOf(List.Group); ++Entry)
		{
			const INT Place = PlaceIn(Of, Entry);
			INT Used = 0;
			for (INT i = Place; i < Min(Place + Of.Size(), StatsCache.Num()); ++i)
				Used |= StatsCache(i);
			if (Used)
				List.Found->AddItem(NamesOf(List.Group)(Entry));
		}
	}
	*(UBOOL*)Result = 1;
	unguardexec;
}

/*-----------------------------------------------------------------------------
	The online service.
-----------------------------------------------------------------------------*/

SCRIPT_NATIVE(UStatsQuery, AddGeneralStats)
SCRIPT_NATIVE(UStatsQuery, AddMap)
SCRIPT_NATIVE(UStatsQuery, AddWeapon)
SCRIPT_NATIVE(UStatsQuery, AddCharacter)
SCRIPT_NATIVE(UStatsQuery, AddCombo)
SCRIPT_NATIVE(UStatsQuery, Submit)
SCRIPT_NATIVE(UStatsQuery, HasPendingData)
SCRIPT_NATIVE(UStatsWrite, AddUser)
SCRIPT_NATIVE(UStatsWrite, Submit)
