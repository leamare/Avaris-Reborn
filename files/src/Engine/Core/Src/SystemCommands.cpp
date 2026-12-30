// The settings of the system and its console commands.
#include "CorePrivate.h"
#include "FConfigCacheIni.h"

#include <algorithm>
#include <time.h>
#ifndef _WIN32
#include <unistd.h>
#endif
#include <sys/stat.h>

IMPLEMENT_CLASS(USystem);

USystem::USystem()
:	SavePath(E_NoInit), CachePath(E_NoInit), CacheExt(E_NoInit), Paths(E_NoInit), Suppress(E_NoInit)
{}

void USystem::StaticConstructor()
{
	guard(USystem::StaticConstructor);
	UClass* Class = GetClass();
	new(Class, TEXT("PurgeCacheDays"), RF_Public) UIntProperty(CPP_PROPERTY(PurgeCacheDays), TEXT("Options"), CPF_Config);
	new(Class, TEXT("SavePath"), RF_Public) UStrProperty(CPP_PROPERTY(SavePath), TEXT("Options"), CPF_Config);
	new(Class, TEXT("CachePath"), RF_Public) UStrProperty(CPP_PROPERTY(CachePath), TEXT("Options"), CPF_Config);
	new(Class, TEXT("CacheExt"), RF_Public) UStrProperty(CPP_PROPERTY(CacheExt), TEXT("Options"), CPF_Config);
	UArrayProperty* PathList = new(Class, TEXT("Paths"), RF_Public) UArrayProperty(CPP_PROPERTY(Paths), TEXT("Options"), CPF_Config);
	PathList->Inner = new(PathList, TEXT("StrProperty0"), RF_Public) UStrProperty;
	UArrayProperty* SuppressList = new(Class, TEXT("Suppress"), RF_Public) UArrayProperty(CPP_PROPERTY(Suppress), TEXT("Options"), CPF_Config);
	SuppressList->Inner = new(SuppressList, TEXT("NameProperty0"), RF_Public) UNameProperty;
	unguard;
}

/*-----------------------------------------------------------------------------
	Commands.
-----------------------------------------------------------------------------*/

static bool ComesBefore(const FString& A, const FString& B)
{
	return appStricmp(*A, *B) < 0;
}

static void ShowMemory(FOutputDevice& Ar)
{
	QWORD Used = 0, Free = 0, Total = 0;
#ifdef _WIN32
	MEMORYSTATUSEX Status;
	Status.dwLength = sizeof(Status);
	GlobalMemoryStatusEx(&Status);
	Free = Status.ullAvailPhys;
	Total = Status.ullTotalPhys;
	Used = Status.ullTotalVirtual - Status.ullAvailVirtual;
#else
	const QWORD Page = sysconf(_SC_PAGESIZE);
	Free = sysconf(_SC_AVPHYS_PAGES) * Page;
	Total = sysconf(_SC_PHYS_PAGES) * Page;
	if (FILE* File = fopen("/proc/self/statm", "r"))
	{
		unsigned long long Size, Resident;
		if (fscanf(File, "%llu %llu", &Size, &Resident) == 2)
			Used = Resident * Page;
		fclose(File);
	}
#endif
	Ar.Logf(TEXT("Memory: %i MB used by the game, %i MB of %i MB free"), (INT)(Used >> 20), (INT)(Free >> 20), (INT)(Total >> 20));
}

static void ShowFiles(const TCHAR* Pattern, FOutputDevice& Ar)
{
	for (INT Directories = 1; Directories >= 0; --Directories)
	{
		TArray<FString> Names = GFileManager->FindFiles(Pattern, !Directories, Directories);
		if (Names.Num())
			std::sort(&Names(0), &Names(0) + Names.Num(), ComesBefore);
		for (INT i = 0; i < Names.Num(); ++i)
			Ar.Logf(Directories ? TEXT("[%s]") : TEXT("%s"), *Names(i));
	}
}

// The newest names. All of them go into a file.
static void ShowNames(INT Count, FOutputDevice& Ar)
{
	for (INT i = Max(0, FName::GetMaxNames() - Count); i < FName::GetMaxNames(); ++i)
		if (FName((EName)i).IsValid())
			Ar.Logf(TEXT("%i: %s"), i, *FName((EName)i));
}

static void SaveNames(const TCHAR* Options, FOutputDevice& Ar)
{
	TArray<FString> Names;
	for (INT i = 0; i < FName::GetMaxNames(); ++i)
		new(Names) FString(FName((EName)i).IsValid() ? *FName((EName)i) : TEXT("None"));
	UBOOL Sorted = 0;
	ParseUBOOL(Options, TEXT("AlphaSort="), Sorted);
	if (Sorted)
		std::sort(&Names(0), &Names(0) + Names.Num(), ComesBefore);

	static INT Files = 0;
	const FString Filename = FString::Printf(TEXT("%i-Names.log"), Files++);
	if (FArchive* File = GFileManager->CreateFileWriter(*Filename))
	{
		for (INT i = 0; i < Names.Num(); ++i)
		{
			FString Line = Names(i) + LINE_TERMINATOR;
			File->Serialize((void*)*Line, Line.Len());
		}
		delete File;
		Ar.Logf(TEXT("%i names are in %s"), Names.Num(), *Filename);
	}
}

static volatile INT Depth = 0;
static INT FillStack(INT Level)
{
	volatile BYTE Part[256];
	Part[Level & 255] = Level;
	Depth = Level;
	return FillStack(Level + 1) + Part[Level & 255];
}

// Ways to crash, to see what is reported then.
static UBOOL CrashCommand(const TCHAR* Cmd, FOutputDevice& Ar)
{
	if (ParseCommand(&Cmd, TEXT("CRASH")))
		appErrorf(TEXT("%s"), TEXT("Crashed at your request"));
	else if (ParseCommand(&Cmd, TEXT("GPF")))
	{
		Ar.Log(TEXT("Writing where nothing is"));
		*(volatile INT*)NULL = 123;
	}
	else if (ParseCommand(&Cmd, TEXT("RECURSE")))
	{
		Ar.Log(TEXT("Filling the stack"));
		FillStack(0);
	}
	else
		return 0;
	return 1;
}

UBOOL USystem::Exec(const TCHAR* Cmd, FOutputDevice& Ar)
{
	if (ParseCommand(&Cmd, TEXT("EXIT")) || ParseCommand(&Cmd, TEXT("QUIT")))
	{
		// The editor asks before it ends.
		if (!GIsEditor)
		{
			Ar.Log(TEXT("Closing by request"));
			appRequestExit(0);
		}
	}
	else if (ParseCommand(&Cmd, TEXT("RELAUNCH")))
	{
		if (!appRequestRelaunch(*(FString(GIsUCC ? TEXT("server ") : TEXT("")) + Cmd)))
			Ar.Log(TEXT("The options are too long."));
	}
	else if (ParseCommand(&Cmd, TEXT("MEMSTAT")))
		ShowMemory(Ar);
	else if (ParseCommand(&Cmd, TEXT("CONFIGHASH")))
		GConfig->Dump(Ar);
	else if (ParseCommand(&Cmd, TEXT("DIR")))
		ShowFiles(Cmd, Ar);
	else if (ParseCommand(&Cmd, TEXT("NAMEHASH")))
		FName::DisplayHash(Ar);
	else if (ParseCommand(&Cmd, TEXT("VIEWNAMES")))
	{
		INT Count = 0;
		Parse(Cmd, TEXT("NUM="), Count);
		ShowNames(Count, Ar);
	}
	else if (ParseCommand(&Cmd, TEXT("DUMPNAMES")))
		SaveNames(Cmd, Ar);
	else if (ParseCommand(&Cmd, TEXT("DEBUG")))
		return CrashCommand(Cmd, Ar);
	else
		return 0;
	return 1;
}

/*-----------------------------------------------------------------------------
	Downloaded files.
-----------------------------------------------------------------------------*/

static void DeleteFromCache(const TCHAR* Pattern, INT OlderThanDays)
{
	const TArray<FString> Names = GFileManager->FindFiles(*(GSys->CachePath * Pattern), 1, 0);
	for (INT i = 0; i < Names.Num(); ++i)
	{
		const FString Filename = GSys->CachePath * Names(i);
		struct stat Info;
		if (OlderThanDays >= 0 && (stat(*GFileManager->ResolvePath(*Filename), &Info) != 0 || (time(NULL) - Info.st_mtime) / 86400 <= OlderThanDays))
			continue;
		debugf(TEXT("Deleting %s from the downloaded files"), *Filename);
		GFileManager->Delete(*Filename);
	}
}

// Deletes what was not finished, and what was not used for PurgeCacheDays days. 0 keeps everything.
void appCleanFileCache()
{
	guard(appCleanFileCache);
	DeleteFromCache(TEXT("*.tmp"), -1);
	if (GSys->PurgeCacheDays)
		DeleteFromCache(*(FString(TEXT("*")) + GSys->CacheExt), GSys->PurgeCacheDays);
	unguard;
}
