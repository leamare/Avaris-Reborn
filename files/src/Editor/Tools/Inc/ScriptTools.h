// The scripts of classes for the windows of the editor: where their texts are, what is declared in them, and how
// they are compiled while the map is open.
#pragma once

#include <string>
#include <vector>

#include "EditorTools.h"

// Where a .uc file is. Files next to the game come before those of the folders in the settings.
UNREALED_API UBOOL FindScriptFile(const TCHAR* Package, const TCHAR* Class, FString& Path);
// Where the editor writes it. That is always next to the game.
UNREALED_API FString ScriptFileToWrite(const TCHAR* Package, const TCHAR* Class);

UNREALED_API FString DescribeField(const UField* Field);		// Its declaration in one line.
// What a package tells of a class without its text.
UNREALED_API FString DescribeClass(UClass* Class);

// Something that the compiler does not like. Line counts from 0 and is -1 if it is not known.
struct FScriptProblem
{
	UClass*		Class = NULL;
	INT			Line = -1;
	UBOOL		bError = 0, bInDefaults = 0;
	FString		Text;
};

// What a change of a script can do to others.
enum EScriptChange
{
	CHANGE_Code,			// Only what functions do.
	CHANGE_Declarations,	// Classes that extend it have to be compiled as well.
	CHANGE_Variables		// Objects of it cannot stay.
};

struct FChangedScript
{
	UClass*			Class;
	FString			Text;
	EScriptChange	Change;
};

// Compiles and, if that fails, leaves the classes as they were. Load and save the map around it if NeedsNewObjects says so.
UNREALED_API UBOOL CompileChangedScripts(std::vector<FChangedScript>& Scripts, std::vector<FScriptProblem>& Problems);
UNREALED_API UBOOL NeedsNewObjects(const std::vector<FChangedScript>& Scripts);

// Where the statements of a function or of a state are in its code. Lines count from 0.
struct FStatements
{
	struct FPlace
	{
		INT Offset, Line;
	};
	FString				Path;			// "Engine.Pawn.Jump".
	INT					CodeSize;
	std::vector<FPlace>	Places;			// By offset.
};
// For this text of a class that compiles. The class stays as it is.
UNREALED_API UBOOL FindStatements(UClass* Class, const FString& Text, std::vector<FStatements>& Result);

UNREALED_API UClass* NewScriptClass(const TCHAR* Package, const TCHAR* Name, UClass* Parent);
// The package goes to the folder System, and into the list of those that the editor loads.
UNREALED_API UBOOL SaveScriptPackage(UPackage* Package);
