// The command line tool: starts the engine without a game and runs one commandlet, such as the script compiler.
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>

#include "Engine.h"

#include "FConfigCacheIni.h"
#include "Messages.h"
#include "ScriptCompiler.h"
#include "SystemFiles.h"
#ifdef _WIN32
#else
#include <errno.h>
#include <sys/stat.h>
#endif

extern "C" { TCHAR GPackage[64] = TEXT("UCC"); }

// What Core gets from the program.
static FLogFile Log;
static FConsoleErrors Error;
static FConsoleMessages Warn;
static FSystemFileManager FileManager;
#ifdef _WIN32
#endif

static INT Compare(FString& First, FString& Second)
{
	return appStricmp(*First, *Second);
}

static FString Pad(FString Text, INT Length)
{
	while (Text.Len() < Length)
		Text += TEXT(" ");
	return Text;
}

static void ShowBanner()
{
	Warn.Log(TEXT("======================================="));
	Warn.Log(TEXT("ucc: tools for the packages of the game"));
	Warn.Log(TEXT("======================================="));
	Warn.Log(TEXT(""));
}

static UClass* LoadCommandlet(const TCHAR* Name, DWORD Flags = 0)
{
	return UObject::StaticLoadClass(UCommandlet::StaticClass(), NULL, Name, NULL, Flags | LOAD_NoWarn | LOAD_Quiet, NULL);
}

// Name is that of a class, with or without its package and the word "Commandlet" at the end.
static UClass* FindCommandlet(const FString& Name, const TArray<FRegistryObjectInfo>& Known)
{
	guard(FindCommandlet);
	const FString LongName = Name + TEXT("Commandlet");
	if (UClass* Class = LoadCommandlet(*Name))
		return Class;
	if (UClass* Class = LoadCommandlet(*LongName))
		return Class;
	for (INT Index = 0; Index < Known.Num(); ++Index)
	{
		const FString& Path = Known(Index).Object;
		const FString ClassName = Path.Mid(Path.InStr(TEXT("."), 1) + 1);
		if (ClassName == Name || ClassName == LongName)
			return LoadCommandlet(*Path);
	}
	return NULL;
	unguard;
}

/*-----------------------------------------------------------------------------
	"make" is no commandlet: it makes the packages that those come from.
-----------------------------------------------------------------------------*/

#define MAKE_COMMAND TEXT("make")

static void DescribeMake()
{
	static const TCHAR* const Lines[] =
	{
		TEXT("Usage:"),
		TEXT("   ucc make -option..."),
		TEXT(""),
		TEXT("Compiles the scripts of all packages in the list EditPackages that have no .u file."),
		TEXT(""),
		TEXT("Parameters:"),
		TEXT("   PACKAGE=Name     One more package, after those of the list"),
		TEXT("   ENDPKG=Name      The last package to look at"),
		TEXT("   DEBUG            Marks for a debugger"),
		TEXT("   LINEINFO         Numbers of lines in the code"),
		TEXT("   STRICT           More warnings"),
		TEXT("   SILENTBUILD      No line for each class"),
		TEXT("   LOADCONFIGS      Settings and translations go into the default properties"),
		TEXT("   NOCONFORM        Ignores the older packages in GUIRes"),
		TEXT("   NOPREPROCESS     Leaves out the macros"),
		TEXT("   INTERMEDIATE     Writes the scripts behind the macros to PreProcessedFiles"),
	};
	for (const TCHAR* Line : Lines)
		Warn.Log(Line);
}

// Returns whether there were no errors. Warnings do not count, or a package with some would never be ready.
static UBOOL RunMake()
{
	guard(RunMake);
	GLazyLoad = 1;
	GIsRequestingExit = 1;		// Ctrl+C ends it at once.

	// The editor knows how to import more kinds of files, if it is there.
	UObject::StaticLoadClass(UObject::StaticClass(), NULL, TEXT("ini:Engine.Engine.EditorEngine"), NULL, LOAD_NoWarn | LOAD_Quiet | LOAD_DisallowFiles, NULL);

	TArray<FString> Packages;
	GConfig->GetArray(TEXT("Editor.EditorEngine"), TEXT("EditPackages"), Packages);
	FString More;
	if (Parse(appCmdLine(), TEXT("PACKAGE="), More))
		Packages.AddUniqueItem(More);
	const UBOOL Succeeded = MakePackages(Packages, &Warn) && !Warn.ErrorCount;
	warnf(TEXT("%s - %d error(s), %d warning(s)"), Succeeded ? TEXT("Success") : TEXT("Failure"), Warn.ErrorCount, Warn.WarningCount);
	return Succeeded;
	unguard;
}

static void ListCommandlets(const TArray<FRegistryObjectInfo>& Known)
{
	guard(ListCommandlets);
	TArray<FString> Lines;
	new(Lines) FString(TEXT("   ucc help <command>        Get help on a command"));
	new(Lines) FString(TEXT("   ucc make                  Compile scripts to packages"));
	for (INT Index = 0; Index < Known.Num(); ++Index)
		if (UClass* Class = LoadCommandlet(*Known(Index).Object))
		{
			const UCommandlet* Default = (UCommandlet*)Class->GetDefaultObject();
			FString Command = Default->HelpCmd;
			if (!Command.Len())		// Not every class describes itself.
			{
				Command = Class->GetName();
				if (Command.Right(10) == TEXT("Commandlet"))
					Command = Command.LeftChop(10);
				Command = Command.Locs();
			}
			new(Lines) FString(FString(TEXT("   ucc ")) + Pad(Command, 21) + TEXT(" ") + Default->HelpOneLiner);
		}
	Sort(&Lines(0), Lines.Num());

	Warn.Log(TEXT("Usage:"));
	Warn.Log(TEXT("   ucc <command> <parameters>"));
	Warn.Log(TEXT(""));
	Warn.Log(TEXT("Commands for \"ucc\":"));
	for (INT Index = 0; Index < Lines.Num(); ++Index)
		Warn.Log(Lines(Index));
	unguard;
}

// A heading and the lines below it, after an empty line unless it is the first part.
static void PrintPart(const TCHAR* Heading, const TArray<FString>& Lines, UBOOL bFirst = 0)
{
	if (Lines.Num() == 0)
		return;
	if (!bFirst)
		Warn.Log(TEXT(""));
	Warn.Log(Heading);
	for (INT Index = 0; Index < Lines.Num(); ++Index)
		Warn.Log(FString(TEXT("   ")) + Lines(Index));
}

static void DescribeCommandlet(const UCommandlet* Help)
{
	guard(DescribeCommandlet);
	TArray<FString> Usage, Parameters, Link;
	if (Help->HelpUsage.Len() > 0)
		new(Usage) FString(FString(TEXT("ucc ")) + Help->HelpUsage);
	for (INT Index = 0; Index < ARRAY_COUNT(Help->HelpParm) && Help->HelpParm[Index].Len() > 0; ++Index)
		new(Parameters) FString(Pad(Help->HelpParm[Index], 16) + TEXT(" ") + Help->HelpDesc[Index]);
	if (Help->HelpWebLink.Len() > 0)
		new(Link) FString(Help->HelpWebLink);

	PrintPart(TEXT("Usage:"), Usage, 1);
	PrintPart(TEXT("Parameters:"), Parameters);
	PrintPart(TEXT("For more info, see"), Link);
	unguard;
}

// Shows on the screen what goes only to the log otherwise. The log file gets it either way.
static void ShowLog(UBOOL bOnScreen)
{
	Warn.AuxOut = bOnScreen ? &Log : NULL;
	GLog = bOnScreen ? (FOutputDevice*)&Warn : &Log;
}

static void RunCommandlet(UClass* Class)
{
	guard(RunCommandlet);
	const UCommandlet* Settings = (UCommandlet*)Class->GetDefaultObject();
	const UBOOL bOnScreen = Settings->LogToStdout;
	if (bOnScreen)
		ShowLog(1);
	if (Settings->ShowBanner)
		ShowBanner();

	// A commandlet says which part of the engine it wants to be.
	GLazyLoad = Settings->LazyLoad;
	GIsEditor = Settings->IsEditor;
	GIsServer = Settings->IsServer;
	GIsClient = Settings->IsClient;

	debugf(TEXT("Executing %s"), Class->GetFullName());
	const TCHAR* const Parameters = appCmdLine();
	UCommandlet* Task = ConstructObject<UCommandlet>(Class);
	Task->InitExecution();
	Task->ParseParms(Parameters);
	Task->Main(Parameters);
	if (Task->ShowErrorCount)
		warnf(TEXT("%s - %d error(s), %d warning(s)"), Warn.ErrorCount ? TEXT("Failure") : TEXT("Success"), Warn.ErrorCount, Warn.WarningCount);
	if (bOnScreen)
		ShowLog(0);
	unguard;
}

// Returns whether a command ran without errors, and a commandlet also without warnings.
static UBOOL Run(FString Command, const TCHAR* Parameters)
{
	guard(Run);
	appInit(TEXT("Avaris"), Parameters, &Log, &Error, &Warn, &FileManager, FConfigCacheIni::Factory, 1);
	UObject::SetLanguage(TEXT("int"));

	TArray<FRegistryObjectInfo> Known;
	UObject::GetRegistryObjects(Known, UClass::StaticClass(), UCommandlet::StaticClass(), 0);
	GIsClient = GIsServer = GIsEditor = GIsScriptable = GIsUCC = 1;
	GLazyLoad = 0;

	if (Command == TEXT(""))
	{
		ShowBanner();
		Warn.Log(TEXT("Use \"ucc help\" for help"));
		return 0;
	}

	const UBOOL Help = Command == TEXT("help");
	if (Help)
	{
		ShowBanner();
		// The texts are those of the default objects, which the editor does not translate.
		LoadCommandlet(TEXT("Core.Commandlet"), LOAD_NoFail);
		GIsEditor = 0;
		const TCHAR* Rest = appCmdLine();
		if (!ParseToken(Rest, Command, 0))
		{
			ListCommandlets(Known);
			return 0;
		}
	}

	if (Command == MAKE_COMMAND)
	{
		if (!Help)
			return RunMake();
		DescribeMake();
		return 0;
	}

	UClass* Class = FindCommandlet(Command, Known);
	if (!Class)
	{
		if (!Help)
			ShowBanner();
		Warn.Logf(TEXT("Commandlet %s not found"), *Command);
		return 0;
	}
	if (Help)
	{
		DescribeCommandlet((UCommandlet*)Class->GetDefaultObject());
		return 0;
	}
	RunCommandlet(Class);
	return !Warn.ErrorCount && !Warn.WarningCount;
	unguard;
}

// Windows has taken the quotes off an argument with spaces, the commandlets need them.
static FString QuoteArgument(const TCHAR* Argument)
{
#ifdef _WIN32
	const FString Text = Argument;
	if (Text.InStr(TEXT(" ")) != -1 && Text.InStr(TEXT("\"")) == -1)
	{
		const INT Sign = Text.InStr(TEXT("="));
		const INT Value = Sign < Text.InStr(TEXT(" ")) ? Sign + 1 : 0;
		return Text.Left(Value) + TEXT("\"") + Text.Mid(Value) + TEXT("\"");
	}
#endif
	return Argument;
}

int main(int argc, char* argv[])
{
	setvbuf(stdout, NULL, _IONBF, 0);
	setvbuf(stderr, NULL, _IONBF, 0);

	TCHAR Parameters[4096] = TEXT("");		// As long as the command line of Core.
	for (int Index = 2; Index < argc; ++Index)
	{
		const FString Argument = QuoteArgument(appFromAnsi(argv[Index]));
		if (appStrlen(Parameters) + Argument.Len() + 2 > ARRAY_COUNT(Parameters))
		{
			fprintf(stderr, "The command line is too long.\n");
			return 1;
		}
		if (Index > 2)
			appStrcat(Parameters, TEXT(" "));
		appStrcat(Parameters, *Argument);
	}

	GIsStarted = 1;
#ifndef _WIN32
	strcpy(GModule, "ucc");		// Names the log and the configuration.
#endif

	UBOOL Succeeded = 0;
	bool Failed = false;
#ifdef _DEBUG
	Succeeded = Run(argc > 1 ? appFromAnsi(argv[1]) : TEXT(""), Parameters);
	appPreExit();
#else
	try
	{
		GIsGuarded = 1;
		Succeeded = Run(argc > 1 ? appFromAnsi(argv[1]) : TEXT(""), Parameters);
		appPreExit();
		GIsGuarded = 0;
	}
	catch (...)
	{
		Failed = true;
		GIsGuarded = 0;
		Error.HandleError();
	}
#endif
	appExit();
	GIsStarted = 0;
	if (Failed)
	{
		// The class objects are not in a state to be destroyed after an error.
		fflush(NULL);
		_Exit(1);
	}
	return Succeeded ? 0 : 1;
}
