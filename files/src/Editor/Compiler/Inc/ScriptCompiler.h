// The compiler of the script language: from the text of classes to the code and the default properties in packages.
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#pragma once

// What the compiler asks of the program around it. The command line needs none of this, the editor does.
class FCompilerHost
{
public:
	virtual ~FCompilerHost() {}

	// A class with its members is about to change.
	virtual void BeforeChange(UClass* Class) {}

	// A statement on this line starts at this place in the code of a function or state. For debuggers.
	virtual void Statement(UStruct* Node, INT Place, INT Line) {}

	// A line of #exec that the compiler does not know. Package is that of the class.
	virtual UBOOL Exec(const TCHAR* Line, UPackage* Package, FOutputDevice& Out)		{ return 0; }

	// "Begin Brush" or "Begin StaticMesh" among properties. Moves Text behind the end of it.
	virtual UBOOL ImportPart(const TCHAR* Header, ULevel* Level, UObject* Outer, const TCHAR*& Text)	{ return 0; }
	virtual void FinishBrush(ABrush* Brush) {}
};

struct FCompileOptions
{
	UClass*			Base;			// This class, and
	UBOOL			Subclasses;		// all that extend it.
	UBOOL			All;			// Also those that have not changed.
	UBOOL			RunExec;		// Import what the #exec lines name.
	UBOOL			DebugInfo;		// Marks for a debugger.
	UBOOL			LineNumbers;	// Numbers of lines in the code.
	UBOOL			Strict;			// More warnings.
	UBOOL			Silent;			// No line for each class and at the end.
	UTextBuffer*	Results;		// Errors, or that there were none. May be NULL.
	FCompilerHost*	Host;			// May be NULL.

	FCompileOptions();				// Everything, with what the command line says.
};

// Makes a class of the text of a .uc file, or gives the class in C++ its text. NULL if that fails.
UClass* ImportScriptClass(UPackage* Package, const TCHAR* Name, const FString& Text, DWORD Flags, FFeedbackContext* Warn);

// More folders with packages in which included files are looked for.
extern TArray<FString> GScriptFolders;

// Gives a loaded class the text of a .uc file, for the next CompileScripts.
UBOOL SetClassScript(UClass* Class, const FString& Text, FFeedbackContext* Warn);

// Compiles the classes that need it. Returns whether there were no errors.
UBOOL CompileScripts(const FCompileOptions& Options, FFeedbackContext* Warn);

// Whether a class and those that extend it have the code of their text.
UBOOL AreScriptsUpToDate(UClass* Class, FOutputDevice& Out);

// Reads lines like "Name=Value" up to the end of the text or of the object, and returns where that is. Depth counts
// the objects inside of others. ClassDefaults says that this is a script, whose objects belong to the class.
const TCHAR* ImportPropertyText(UClass* Class, BYTE* Data, ULevel* Level, const TCHAR* Text, UObject* Outer,
	FFeedbackContext* Warn, INT Depth, FCompilerHost* Host, UBOOL ClassDefaults);

// "ucc make": all packages of the list in the settings that have no file. Returns whether there were no errors.
UBOOL MakePackages(const TArray<FString>& Packages, FFeedbackContext* Warn, FCompilerHost* Host = NULL);
