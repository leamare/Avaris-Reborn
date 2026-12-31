// Lines of #exec in scripts: they bring files into the package of the class.
#include "CompilerPrivate.h"

FString GetFileTitle(const FString& Path)
{
	INT Start = Path.Len();
	while (Start && (*Path)[Start - 1] != '/' && (*Path)[Start - 1] != '\\')
		--Start;
	const FString Name = Path.Mid(Start);
	const INT Dot = Name.InStr(TEXT("."));
	return Dot >= 0 ? Name.Left(Dot) : Name;
}

static void LoadPackageOf(const TCHAR* Line, FFeedbackContext* Warn)
{
	FString Filename, Name;
	if (!Parse(Line, TEXT("FILE="), Filename))
	{
		Warn->Logf(NAME_Error, TEXT("#exec: there is no FILE= for a package"));
		return;
	}
	UPackage* const Package = Parse(Line, TEXT("PACKAGE="), Name) ? UObject::CreatePackage(NULL, *Name) : NULL;
	UObject::LoadPackage(Package, *Filename, 0);
}

// "NEW Class File=File Name=Name", with the class of the object or of its factory.
static void MakeObject(const TCHAR* Line, UPackage* Package, FFeedbackContext* Warn)
{
	const TCHAR* const Start = Line;
	DWORD Flags = RF_Public | RF_Standalone;
	if (ParseCommand(&Line, TEXT("PUBLIC")))
		Flags = RF_Public;
	else if (ParseCommand(&Line, TEXT("PRIVATE")))
		Flags = 0;
	else
		ParseCommand(&Line, TEXT("STANDALONE"));

	const FString ClassName = ParseToken(Line, 0);
	UClass* Class = FindObject<UClass>(ANY_PACKAGE, *ClassName);
	if (!Class)
	{
		Warn->Logf(NAME_Error, TEXT("#exec: there is no class %s"), *ClassName);
		return;
	}
	UFactory* Factory = NULL;
	if (Class->IsChildOf(UFactory::StaticClass()))
	{
		Factory = ConstructObject<UFactory>(Class);
		Class = Factory->SupportedClass;
	}
	FString Filename, Name, PackageName;
	Parse(Line, TEXT("FILE="), Filename);
	if (!Parse(Line, TEXT("NAME="), Name))
		Name = GetFileTitle(Filename);
	if (Parse(Line, TEXT("PACKAGE="), PackageName))
		Package = UObject::CreatePackage(NULL, *PackageName);
	if (!UFactory::StaticImportObject(NULL, Class, Package, *Name, Flags, *Filename, NULL, Factory, Line, Warn))
		Warn->Logf(NAME_Error, TEXT("#exec: can't make the object of \"%s\""), Start);
}

void RunScriptExec(const TCHAR* Line, UPackage* Package, FFeedbackContext* Warn, FCompilerHost* Host)
{
	guard(RunScriptExec);
	const TCHAR* Rest = Line;
	if (ParseCommand(&Rest, TEXT("OBJ")) && ParseCommand(&Rest, TEXT("LOAD")))
		LoadPackageOf(Rest, Warn);
	else if (Rest = Line, ParseCommand(&Rest, TEXT("TEXTURE")) && ParseCommand(&Rest, TEXT("IMPORT")))
		ImportScriptTexture(Rest, Package, Warn);
	else if (Host && Host->Exec(Line, Package, *Warn))
		return;
	else if (Rest = Line, ParseCommand(&Rest, TEXT("NEW")))
		MakeObject(Rest, Package, Warn);
	else
		Warn->Logf(NAME_Warning, TEXT("#exec: unknown command \"%s\""), Line);
	unguardf((TEXT("(%s)"), Line));
}
