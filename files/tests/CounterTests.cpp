// The counters of the engine, and the table of a benchmark.
#include "Engine.h"
#include "FConfigCacheIni.h"
#include "Messages.h"
#include "SystemFiles.h"
#include <initializer_list>
#include <stdio.h>
#include <unistd.h>

extern "C" { TCHAR GPackage[] = TEXT("CounterTests"); }

static INT Failures = 0;
#define CHECK(Condition) do { if (!(Condition)) { printf("line %d: %s\n", __LINE__, #Condition); ++Failures; } } while (0)

class FLines : public FOutputDevice
{
public:
	INT Num = 0;
	void Serialize(const TCHAR*, EName) override { ++Num; }
};

static TArray<FString> Columns(const FString& Row)
{
	TArray<FString> Result;
	CHECK(Row.Right(1) == TEXT("\n"));
	Row.Left(Row.Len() - 1).ParseIntoArray(TEXT(","), &Result);
	return Result;
}

int main()
{
	static FSystemFileManager Files;
	static FConsoleErrors Errors;
	static FConsoleMessages Messages;
	GIsStarted = 1;
	appInit(TEXT("Avaris"), TEXT("Test -NOHOMEDIR"), GNull, &Errors, &Messages, &Files, FConfigCacheIni::Factory, 0);

	// Every counter has its own name.
	for (INT i = 0; i < FEngineStats::STATS_Count; ++i)
		CHECK(FStats::Find(*FStats::NameOf(i)) == i);
	CHECK(FStats::Find(TEXT("Frame Render")) == GEngineStats.STATS_Frame_RenderCycles);
	CHECK(FStats::Find(TEXT("Nothing")) == INDEX_NONE);

	// The table has a column for each.
	GStats.Clear();
	GStats.DWORDStats(GEngineStats.STATS_BSP_Nodes) = 17;
	GStats.DWORDStats(GEngineStats.STATS_Frame_TotalCycles) = appRound(0.02 / GSecondsPerCycle);
	const TArray<FString> Names = Columns(GStats.TableRow(1)), Values = Columns(GStats.TableRow(0));
	CHECK(Names.Num() == FEngineStats::STATS_Count && Values.Num() == Names.Num());
	CHECK(Names(GEngineStats.STATS_BSP_Nodes) == TEXT("BSP Nodes") && Values(GEngineStats.STATS_BSP_Nodes) == TEXT("17"));
	CHECK(Abs(appAtof(*Values(GEngineStats.STATS_Frame_TotalCycles)) - 20.f) < 0.1f);

	// A new frame begins with zeros, the last one stays readable.
	GStats.Clear();
	CHECK(GStats.DWORDStats(GEngineStats.STATS_BSP_Nodes) == 0 && GStats.DWORDOldStats(GEngineStats.STATS_BSP_Nodes) == 17);

	FLines Lines;
	CHECK(!GStatGraph.Exec(TEXT("STAT FPS"), Lines));
	CHECK(GStatGraph.Exec(TEXT("GRAPH ADDSTAT=\"Frame Render\""), Lines) && !Lines.Num);
	CHECK(GStatGraph.Exec(TEXT("GRAPH ADDSTAT=Nothing"), Lines) && Lines.Num == 1);

	printf(Failures ? "%d failures\n" : "passed\n", Failures);
	fflush(NULL);
	_exit(Failures != 0);
}
