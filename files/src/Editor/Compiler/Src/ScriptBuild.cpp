// Decides which classes have to be compiled, and does so in an order in which each one finds what it needs.
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "CompilerPrivate.h"

#include <algorithm>

/*-----------------------------------------------------------------------------
	The compiler of one class.
-----------------------------------------------------------------------------*/

FClassCompiler::FClassCompiler(FScriptBuild& InBuild, UClass* InClass)
	: Class(InClass), InDefaults(0), Build(InBuild), Warn(InBuild.Warn), Pos(0), ErrorLine(1), HasFunctions(0), Node(InClass)
	, Function(NULL), State(NULL), Block(NULL), HasReturnValue(0), HasEffect(0), EffectResult(NULL), WantsIterator(0), SkipMarks(0) {}

// Editors of text jump to the place if a message starts with it.
FString FClassCompiler::GetContext()
{
	FString Folder = appBaseDir();
	if (Folder.Right(1) == PATH_SEPARATOR)
		Folder = Folder.LeftChop(1);
	while (Folder.Len() && Folder.Right(1) != PATH_SEPARATOR)
		Folder = Folder.LeftChop(1);
	const FString File = FString::Printf(TEXT("%s%s\\Classes\\%s.uc"), *Folder, Class->GetOuter()->GetName(), Class->GetName());
	return InDefaults ? File + TEXT("(1) : defaultproperties") : File + FString::Printf(TEXT("(%i)"), ErrorLine);
}

/*-----------------------------------------------------------------------------
	All of them.
-----------------------------------------------------------------------------*/

FCompileOptions::FCompileOptions()
	: Base(UObject::StaticClass()), Subclasses(1), All(0), RunExec(0)
	, DebugInfo(ParseParam(appCmdLine(), TEXT("DEBUG")))
	, LineNumbers(ParseParam(appCmdLine(), TEXT("lineinfo")))
	, Strict(ParseParam(appCmdLine(), TEXT("STRICT")))
	, Silent(ParseParam(appCmdLine(), TEXT("SILENTBUILD")))
	, Results(NULL), Host(NULL) {}

FScriptBuild::FScriptBuild(const FCompileOptions& InOptions, FFeedbackContext* InWarn)
	: Options(InOptions), Warn(InWarn), Lines(0), Errors(0), Current(NULL) {}

FScriptBuild::~FScriptBuild()
{
	for (std::map<UClass*, FWork>::iterator It = Work.begin(); It != Work.end(); ++It)
		delete It->second.Compiler;
}

class FScriptBuild::FScope
{
public:
	// #exec names files from the folder of the package. Everything else is found from where the program runs.
	FScope(FScriptBuild& InBuild, FClassCompiler* Compiler, UBOOL IsInSources = 0)
		: Build(InBuild), Outer(InBuild.Current), Folder(GFileManager->GetDefaultDirectory())
	{
		Build.Current = Compiler;
		Build.Warn->SetContext(Compiler);
		if (IsInSources)
			GFileManager->SetDefaultDirectory(*appPackageSource(Compiler->Class->GetOuter()->GetName()));
	}
	~FScope()
	{
		Build.Current = Outer;
		Build.Warn->SetContext(Outer);
		GFileManager->SetDefaultDirectory(*Folder);
	}

private:
	FScriptBuild&			Build;
	FClassCompiler* const	Outer;
	const FString			Folder;
};

// The packages of the game only have empty texts. Such classes stay what they are.
static UBOOL HasSource(UClass* Class)
{
	return Class->ScriptText && Class->ScriptText->Text.Len() > 1;
}

static bool IsNameBefore(UClass* A, UClass* B)
{
	const INT Order = appStricmp(A->GetName(), B->GetName());
	return Order ? Order < 0 : appStricmp(A->GetPathName(), *FString(B->GetPathName())) < 0;
}

// Always in the same order, so that the same source gives the same package.
void FScriptBuild::FindClasses()
{
	for (TObjectIterator<UClass> It; It; ++It)
		if (*It == Options.Base || (Options.Subclasses && It->IsChildOf(Options.Base)))
			Classes.push_back(*It);
	std::sort(Classes.begin(), Classes.end(), IsNameBefore);
	for (size_t i = 0; i < Classes.size(); ++i)
	{
		FWork New;
		New.Compiler = HasSource(Classes[i]) ? new FClassCompiler(*this, Classes[i]) : NULL;
		New.Declaration = New.Code = New.Defaults = PROGRESS_None;
		Work[Classes[i]] = New;
	}
}

void FScriptBuild::FindChanges()
{
	// Somebody may have typed since the last time.
	for (size_t i = 0; i < Classes.size(); ++i)
		Classes[i]->ScriptTextCRC = 0;
	for (size_t i = 0; i < Classes.size(); ++i)
	{
		UClass* const Class = Classes[i];
		if (HasSource(Class) && (Options.All || !Class->Dependencies.Num() || Class->GetScriptTextCRC() != Class->Dependencies(0).ScriptTextCRC))
			Class->ClassFlags &= ~(CLASS_Parsed | CLASS_Compiled);
	}
	for (size_t i = 0; i < Classes.size(); ++i)
	{
		UClass* const Class = Classes[i];
		if (!HasSource(Class))
			continue;
		for (UClass* Super = Class->GetSuperClass(); Super; Super = Super->GetSuperClass())
			if (HasSource(Super) && !(Super->ClassFlags & CLASS_Parsed))
				Class->ClassFlags &= ~(CLASS_Parsed | CLASS_Compiled);
	}
	for (size_t i = 0; i < Classes.size(); ++i)
	{
		UClass* const Class = Classes[i];
		if (!HasSource(Class))
			continue;
		for (INT Other = 1; Other < Class->Dependencies.Num(); ++Other)
			if (!(Class->Dependencies(Other).Class->ClassFlags & CLASS_Parsed))
				Class->ClassFlags &= ~CLASS_Compiled;

		// Code needs the text of the class again.
		FWork& ClassWork = Work[Class];
		if (!(Class->ClassFlags & CLASS_Compiled))
			ClassWork.Declaration = ClassWork.Code = ClassWork.Defaults = PROGRESS_Waiting;
		else if (Class->ClassFlags & CLASS_NeedsDefProps)
			ClassWork.Defaults = PROGRESS_Waiting;
	}

	// The layout of a class may change, so that all that extend it have to follow.
	for (UBOOL Changed = 1; Changed; )
	{
		Changed = 0;
		for (size_t i = 0; i < Classes.size(); ++i)
		{
			FWork& ClassWork = Work[Classes[i]];
			UClass* const Super = Classes[i]->GetSuperClass();
			if (!ClassWork.Compiler || ClassWork.Code != PROGRESS_None || !Super || !Work.count(Super) || Work[Super].Code == PROGRESS_None)
				continue;
			ClassWork.Declaration = ClassWork.Code = ClassWork.Defaults = PROGRESS_Waiting;
			Changed = 1;
		}
	}
	for (size_t i = 0; i < Classes.size(); ++i)
		if (Work[Classes[i]].Code != PROGRESS_None)
		{
			ExportDefaults(Classes[i]);
			if (Options.Host)
				Options.Host->BeforeChange(Classes[i]);
			Classes[i]->ClassFlags &= ~(CLASS_Parsed | CLASS_Compiled);
		}
}

// The default properties of a class that was loaded are only there as values.
void FScriptBuild::ExportDefaults(UClass* Class)
{
	if (!Class->Defaults.Num() || Class->DefaultPropText.Len())
		return;
	UClass* const Super = Class->GetSuperClass();
	FStringOutputDevice Text;
	UObject::ExportProperties(Text, Class, Class->GetDefaultsSafe(0), 0, Super, Super ? (BYTE*)Super->GetDefaultObject() : NULL);
	Class->DefaultPropText = Text;
}

void FScriptBuild::AddResult(const FString& Text)
{
	if (!Options.Silent)
		debugf(TEXT("%s"), *Text);
	if (Options.Results)
		Options.Results->Log(Text + TEXT("\r\n"));
}

void FScriptBuild::Report(UClass* Class, INT Line, const TCHAR* Message)
{
	++Errors;
	Warn->Logf(NAME_Error, TEXT("%s"), Message);
	if (Options.Results)
		Options.Results->Logf(TEXT("Error in %s, Line %i: %s\r\n"), Class->GetName(), Line, Message);
}

UBOOL FScriptBuild::Run()
{
	if (Options.Results)
		Options.Results->Text.Empty();
	FindClasses();
	FindChanges();
	const INT OldErrors = Warn->ErrorCount;
	for (size_t i = 0; i < Classes.size(); ++i)
		Declare(Classes[i]);
	for (size_t i = 0; i < Classes.size() && !Errors; ++i)
		Generate(Classes[i]);
	for (size_t i = 0; i < Classes.size() && !Errors; ++i)
		ImportDefaults(Classes[i]);
	MarkFullDefaults();

	const UBOOL Succeeded = !Errors && Warn->ErrorCount == OldErrors;
	if (Succeeded)
		AddResult(Lines ? FString::Printf(TEXT("Success: Compiled %i line(s)."), Lines) : FString(TEXT("Success: Everything is up to date")));
	for (size_t i = 0; i < Classes.size(); ++i)
		Classes[i]->DefaultPropText = TEXT("");
	return Succeeded;
}

void FScriptBuild::Need(UClass* Class)
{
	if (Class && Work.count(Class))
		Declare(Class);
}

// Two classes can need each other. The second one then takes the first one as it is so far.
void FScriptBuild::Declare(UClass* Class)
{
	FWork& ClassWork = Work[Class];
	if (ClassWork.Declaration != PROGRESS_Waiting)
		return;
	ClassWork.Declaration = PROGRESS_Busy;
	FClassCompiler& Compiler = *ClassWork.Compiler;
	Need(Class->GetSuperClass());
	const FScope Scope(*this, &Compiler, 1);
	try
	{
		for (INT i = 0; i < Class->DependentOn.Num(); ++i)
		{
			UClass* const Other = FindObject<UClass>(ANY_PACKAGE, *Class->DependentOn(i));
			if (!Other)
				appThrowf(TEXT("Unknown class %s"), *Class->DependentOn(i));
			Need(Other);
		}
		if (!Options.Silent)
			Warn->Logf(NAME_Log, TEXT("Parsing %s"), Class->GetName());
		for (UClass* Super = Class->GetSuperClass(); Super; Super = Super->GetSuperClass())
			if (HasSource(Super) && !(Super->ClassFlags & CLASS_Parsed))
				appThrowf(TEXT("'%s' can't be compiled: Parent class '%s' has errors"), Class->GetName(), Super->GetName());
		Compiler.Declare();
		Class->ClassFlags |= CLASS_Parsed;
		Lines += Compiler.GetLineCount();
	}
	catch (const TCHAR* Message)
	{
		Report(Class, Compiler.GetLine(), Message);
		Class->Script.Empty();
		Class->Dependencies.Empty();
	}
	Class->Bind();
	ClassWork.Declaration = PROGRESS_None;
}

// What clients and servers send of a function is the same as in the class below, so that one is first.
void FScriptBuild::Generate(UClass* Class)
{
	FWork& ClassWork = Work[Class];
	if (ClassWork.Code != PROGRESS_Waiting)
		return;
	ClassWork.Code = PROGRESS_Busy;
	if (Class->GetSuperClass() && Work.count(Class->GetSuperClass()))
		Generate(Class->GetSuperClass());
	const FScope Scope(*this, ClassWork.Compiler);
	if (!Options.Silent)
		Warn->Logf(NAME_Log, TEXT("Compiling %s"), Class->GetName());
	if (ClassWork.Compiler->GenerateCode())
		Class->ClassFlags |= CLASS_Compiled | CLASS_NeedsDefProps;
	else
	{
		Class->ClassFlags &= ~(CLASS_Parsed | CLASS_Compiled);
		Class->Script.Empty();
		Class->Dependencies.Empty();
	}
	Class->Bind();
	ClassWork.Code = PROGRESS_None;
}

// Objects in the default properties start with those of their own class.
void FScriptBuild::ImportDefaults(UClass* Class)
{
	FWork& ClassWork = Work[Class];
	if (ClassWork.Defaults == PROGRESS_None)
		return;
	if (ClassWork.Defaults == PROGRESS_Busy)
	{
		Report(Class, 1, *FString::Printf(TEXT("The default properties of %s need themselves"), Class->GetName()));
		return;
	}
	ClassWork.Defaults = PROGRESS_Busy;
	if (Class->GetSuperClass() && Work.count(Class->GetSuperClass()))
		ImportDefaults(Class->GetSuperClass());
	const TCHAR* Text = *Class->DefaultPropText;
	FString Line;
	while (ParseLine(&Text, Line))
	{
		const TCHAR* Start = *Line;
		UClass* Other;
		if (ReadBegin(&Start, TEXT("Object")) && ParseObject<UClass>(Start, TEXT("Class="), Other, ANY_PACKAGE) && Work.count(Other))
			ImportDefaults(Other);
	}

	const FScope Scope(*this, ClassWork.Compiler);
	if (!Options.Silent)
		Warn->Logf(NAME_Log, TEXT("Importing Defaults for %s"), Class->GetName());
	ClassWork.Compiler->InDefaults = 1;
	Class->GetDefaultObject()->InitClassDefaultObject(Class, 1);
	ImportPropertyText(Class, Class->GetDefaultsSafe(0), NULL, *Class->DefaultPropText, Class->GetOuter(), Warn, 0, Options.Host, 1);
	ClassWork.Compiler->InDefaults = 0;
	Class->ClassFlags &= ~CLASS_NeedsDefProps;
	ClassWork.Defaults = PROGRESS_None;
}

// Packages only keep what differs from the class below, except where a script asks for the default values.
void FScriptBuild::MarkFullDefaults()
{
	for (size_t i = 0; i < Classes.size(); ++i)
		for (UClass* Base = Classes[i]; Base; Base = Base->GetSuperClass())
			if (Base->ClassFlags & CLASS_FullDefaultsBase)
				Classes[i]->ClassFlags |= CLASS_FullDefaults;
}

UBOOL CompileScripts(const FCompileOptions& Options, FFeedbackContext* Warn)
{
	guard(CompileScripts);
	return FScriptBuild(Options, Warn).Run();
	unguard;
}

UBOOL AreScriptsUpToDate(UClass* Class, FOutputDevice& Out)
{
	guard(AreScriptsUpToDate);
	const TCHAR* Problem = NULL;
	FString Name = Class->GetName();
	if (!Class->Dependencies.Num())
		return 1;
	if (!(Class->ClassFlags & CLASS_Parsed))
		Problem = TEXT("unparsed");
	else if (!(Class->ClassFlags & CLASS_Compiled))
		Problem = TEXT("uncompiled");
	for (INT i = 0; i < Class->Dependencies.Num() && !Problem; ++i)
	{
		Class->Dependencies(i).Class->ScriptTextCRC = 0;
		if (!Class->Dependencies(i).IsUpToDate())
		{
			if (i)
				Name = Name + TEXT("'s dependency ") + Class->Dependencies(i).Class->GetName();
			Problem = TEXT("out of date");
		}
	}
	if (Problem)
	{
		Out.Logf(TEXT("Class %s is %s"), *Name, Problem);
		return 0;
	}
	for (TObjectIterator<UClass> It; It; ++It)
		if (It->GetSuperClass() == Class && !AreScriptsUpToDate(*It, Out))
			return 0;
	return 1;
	unguardf((TEXT("(%s)"), Class->GetName()));
}
