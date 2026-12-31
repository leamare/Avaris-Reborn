// What the editor does when it rebuilds a level.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"

ENGINE_API FRebuildTools GRebuildTools;

namespace
{
	const TCHAR* const File = TEXT("UnrealEd.ini");
	const TCHAR* const Section = TEXT("Rebuild Configs");
}

void FRebuildOptions::Init()
{
	BspOpt = BSP_Optimal;
	Options = REBUILD_Default;
	Balance = 15;
	PortalBias = 70;
	LightmapFormat = TEXF_DXT3;
	DitherLightmaps = 0;
	SaveOutLightmaps = 0;
	ReportErrors = 1;
}

void FRebuildTools::Init()
{
	guard(FRebuildTools::Init);

	Options.Empty();
	new(Options) FRebuildOptions;
	*GetCurrent() = Options(0);

	INT NumConfigs = 0;
	GConfig->GetInt(Section, TEXT("NumItems"), NumConfigs, File);
	for (INT i = 0; i < NumConfigs; i++)
	{
		FString Line;
		TArray<FString> Fields;
		if (!GConfig->GetString(Section, *FString::Printf(TEXT("Config%d"), i), Line, File) || Line.ParseIntoArray(TEXT(","), &Fields) != 6)
			continue;
		FRebuildOptions* const Saved = Save(Fields(0));
		Saved->Balance = appAtoi(*Fields(1));
		Saved->BspOpt = (EBspOptimization)appAtoi(*Fields(2));
		Saved->Options = appAtoi(*Fields(3));
		Saved->PortalBias = appAtoi(*Fields(4));
		Saved->LightmapFormat = appAtoi(*Fields(5));
	}

	unguard;
}

void FRebuildTools::Shutdown()
{
	guard(FRebuildTools::Shutdown);

	GConfig->EmptySection(Section, File);
	GConfig->SetInt(Section, TEXT("NumItems"), Options.Num(), File);
	for (INT i = 0; i < Options.Num(); i++)
	{
		const FRebuildOptions& Saved = Options(i);
		GConfig->SetString(Section, *FString::Printf(TEXT("Config%d"), i), *FString::Printf(TEXT("%s,%d,%d,%d,%d,%d"),
			*Saved.Name, Saved.Balance, (INT)Saved.BspOpt, (INT)Saved.Options, Saved.PortalBias, Saved.LightmapFormat), File);
	}
	delete Current;
	Current = NULL;

	unguard;
}

FRebuildOptions* FRebuildTools::GetCurrent()
{
	if (!Current)
		Current = new FRebuildOptions;
	return Current;
}

void FRebuildTools::SetCurrent(const FString& Name)
{
	FRebuildOptions* const Saved = GetFromName(Name);
	check(Saved);
	*GetCurrent() = *Saved;
}

INT FRebuildTools::GetIdxFromName(const FString& Name)
{
	for (INT i = 0; i < Options.Num(); i++)
		if (Options(i).Name == Name)
			return i;
	return INDEX_NONE;
}

FRebuildOptions* FRebuildTools::GetFromName(const FString& Name)
{
	const INT Index = GetIdxFromName(Name);
	return Index == INDEX_NONE ? NULL : &Options(Index);
}

FRebuildOptions* FRebuildTools::Save(const FString& Name)
{
	FRebuildOptions* Saved = GetFromName(Name);
	if (!Saved)
		Saved = new(Options) FRebuildOptions;
	*Saved = *GetCurrent();
	Saved->Name = Name;
	return Saved;
}

void FRebuildTools::Delete(const FString& Name)
{
	const INT Index = GetIdxFromName(Name);
	if (Index != INDEX_NONE)
		Options.Remove(Index);
}
