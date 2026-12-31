// Counters and clocks of the engine: how long the parts of a frame take and how much they do. The console command STAT
// shows them, GRAPH draws them as curves, and a benchmark writes them into a table.
#pragma once

// GEngineStats.STATS_... is the number of a counter.
struct FEngineStats
{
	enum ECounter
	{
#define COUNTER(Name, Page, Section, Label, Unit) STATS_##Name,
#include "CounterList.h"
#undef COUNTER
		STATS_Count
	};
};
ENGINE_API extern const FEngineStats GEngineStats;

class ENGINE_API FStats
{
public:
	// Of the frame that runs, and of the one before.
	DWORD& DWORDStats(INT Counter)					{ return Current[Counter]; }
	DWORD DWORDOldStats(INT Counter) const			{ return Last[Counter]; }

	// "Section Label", INDEX_NONE if there is none of this name.
	static INT Find(const TCHAR* Name);
	static FString NameOf(INT Counter);
	// Milliseconds for a clock, the number itself for all others.
	static FLOAT ValueOf(INT Counter, DWORD Count);

	void Clear();									// A new frame begins.
	void Render(class UViewport* Viewport, class UEngine* Engine);
	// The clocks that took longer than this.
	void RenderSlowest(class UViewport* Viewport, FLOAT Milliseconds);
	// One line of the table of a benchmark: the names, or what the frame needed so far.
	FString TableRow(UBOOL bNames) const;

private:
	DWORD	Current[FEngineStats::STATS_Count];
	DWORD	Last[FEngineStats::STATS_Count];
	FLOAT	Average[FEngineStats::STATS_Count];		// Of those that are smoothed.
	INT		NumAveraged;
	FLOAT	FrameTime;								// Smoothed, in seconds.

	void CountConnections(const class UNetDriver* Driver);
};
ENGINE_API extern FStats GStats;

// Curves of some counters.
class ENGINE_API FStatGraph
{
public:
	FStatGraph();

	UBOOL Exec(const TCHAR* Cmd, FOutputDevice& Ar);
	void Render(class UViewport* Viewport);
	void Reset();									// Forgets what was measured.

private:
	enum { MAX_CURVES = 16, HISTORY = 256 };
	struct FCurve
	{
		INT		Counter;
		FLOAT	Values[HISTORY];					// A ring, Next is the oldest.
		INT		Next;
		FLOAT	Highest;
	};

	FCurve	Curves[MAX_CURVES];
	INT		NumCurves;
	UBOOL	bVisible, bNames, bSameScale;
	FLOAT	X, Y, Width, Height;					// From the lower left corner.
	INT		NumShown;								// How many values fit into the width.
	BYTE	Brightness;								// What is left of the picture behind it.
	TCHAR	Filter[64];

	UBOOL IsShown(const FCurve& Curve) const;
};
ENGINE_API extern FStatGraph GStatGraph;
