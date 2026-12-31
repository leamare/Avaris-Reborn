// Counting, and the table of a benchmark.
#include "Engine.h"
#include "CounterTable.h"

const FEngineStats GEngineStats = {};
FStats GStats;

const FCounterInfo GCounters[FEngineStats::STATS_Count] =
{
#define COUNTER(Name, Page, Section, Label, Unit) { STATPAGE_##Page, TEXT(Section), TEXT(Label), STATUNIT_##Unit },
#include "CounterList.h"
#undef COUNTER
};

INT FStats::Find(const TCHAR* Name)
{
	for (INT i = 0; i < FEngineStats::STATS_Count; ++i)
		if (NameOf(i) == Name)
			return i;
	return INDEX_NONE;
}

FString FStats::NameOf(INT Counter)
{
	return FString(GCounters[Counter].Section) + TEXT(" ") + GCounters[Counter].Label;
}

FLOAT FStats::ValueOf(INT Counter, DWORD Count)
{
	return GCounters[Counter].IsTime() ? FLOAT(Count * GSecondsPerCycle * 1000.0) : FLOAT(Count);
}

void FStats::Clear()
{
	appMemcpy(Last, Current, sizeof(Last));
	appMemzero(Current, sizeof(Current));

	NumAveraged = Min(NumAveraged + 1, 40);
	for (INT i = 0; i < FEngineStats::STATS_Count; ++i)
		if (GCounters[i].Unit == STATUNIT_SMOOTH)
			Average[i] += (Last[i] - Average[i]) / NumAveraged;
}

FString FStats::TableRow(UBOOL bNames) const
{
	FString Row;
	for (INT i = 0; i < FEngineStats::STATS_Count; ++i)
	{
		if (i)
			Row += TEXT(",");
		if (bNames)
			Row += NameOf(i);
		else if (GCounters[i].IsTime())
			Row += FString::Printf(TEXT("%f"), ValueOf(i, Current[i]));
		else
			Row += FString::Printf(TEXT("%u"), Current[i]);
	}
	return Row + TEXT("\n");
}
