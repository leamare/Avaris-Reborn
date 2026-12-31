// What CounterList.h says about each counter.
#pragma once

enum EStatPage
{
	STATPAGE_RENDER,
	STATPAGE_GAME,
	STATPAGE_CANVAS,
	STATPAGE_NET,
};

enum EStatUnit
{
	STATUNIT_NUMBER,
	STATUNIT_MSEC,		// Counted in processor cycles.
	STATUNIT_SMOOTH,	// The same.
	STATUNIT_IN,
};

struct FCounterInfo
{
	EStatPage		Page;
	const TCHAR*	Section;
	const TCHAR*	Label;
	EStatUnit		Unit;

	UBOOL IsTime() const { return Unit == STATUNIT_MSEC || Unit == STATUNIT_SMOOTH; }
};
extern const FCounterInfo GCounters[FEngineStats::STATS_Count];
