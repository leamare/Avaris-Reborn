// The language, and what the translations say about the content of packages: menus can list game types,
// languages and drivers without loading them.
#include "CorePrivate.h"

/*-----------------------------------------------------------------------------
	Language.
-----------------------------------------------------------------------------*/

static const TCHAR* const DefaultLanguage = TEXT("int");
static TCHAR Language[64] = TEXT("int");
static TCHAR LanguageFolder[96] = TEXT("Localization\\int\\");

const TCHAR* UObject::GetLanguage()							{ return Language; }
const TCHAR* UObject::GetLocalizationFolder()				{ return LanguageFolder; }
const TCHAR* UObject::GetDefaultLocalizationFolder()		{ return TEXT("Localization\\int\\"); }

void UObject::SetLanguage(const TCHAR* NewLanguage)
{
	guard(UObject::SetLanguage);
	if (!appStricmp(NewLanguage, Language))
		return;
	appStrncpy(Language, NewLanguage, ARRAY_COUNT(Language));
	appSprintf(LanguageFolder, TEXT("Localization\\%s\\"), Language);

	const auto Translate = [](TCHAR* Word, const TCHAR* Key) { appStrcpy(Word, LocalizeGeneral(Key, TEXT("Core"))); };
	Translate(GNone, TEXT("None"));
	Translate(GTrue, TEXT("True"));
	Translate(GFalse, TEXT("False"));
	Translate(GYes, TEXT("Yes"));
	Translate(GNo, TEXT("No"));
	for (FObjectIterator It; It; ++It)
		It->LanguageChange();
	unguard;
}

/*-----------------------------------------------------------------------------
	The sections [Public] of all translations.
-----------------------------------------------------------------------------*/

static TArray<FRegistryObjectInfo>	Registered;
static TArray<FPreferencesInfo>		Preferences;
static FString						RegistryLanguage;	// Empty if nothing has been read.

void appForgetRegistry()
{
	Registered.Empty();
	Preferences.Empty();
	RegistryLanguage.Empty();
}

// Object=(Name=Engine.GameInfo,Class=Class,MetaClass=...) or Preferences=(Caption=...,Parent=...)
static void ReadLine(const FName& Kind, FString Line)
{
	if (Line.Left(1) == TEXT("("))
		Line = Line.Mid(1);
	if (Line.Right(1) == TEXT(")"))
		Line = Line.LeftChop(1);
	const TCHAR* const Text = *Line;
	if (!appStricmp(*Kind, TEXT("Object")))
	{
		FRegistryObjectInfo& Info = *new(Registered) FRegistryObjectInfo;
		Parse(Text, TEXT("Name="), Info.Object);
		Parse(Text, TEXT("Class="), Info.Class);
		Parse(Text, TEXT("MetaClass="), Info.MetaClass);
		Parse(Text, TEXT("Description="), Info.Description);
		Parse(Text, TEXT("Autodetect="), Info.Autodetect);
	}
	else if (!appStricmp(*Kind, TEXT("Preferences")))
	{
		FPreferencesInfo& Info = *new(Preferences) FPreferencesInfo;
		Parse(Text, TEXT("Caption="), Info.Caption);
		Parse(Text, TEXT("Parent="), Info.ParentCaption);
		Parse(Text, TEXT("Class="), Info.Class);
		Parse(Text, TEXT("Category="), Info.Category);
		ParseUBOOL(Text, TEXT("Immediate="), Info.Immediate);
		Info.Category.SetFlags(RF_Native);		// The list is not looked through for names in use.
	}
}

static void ReadRegistry(UBOOL Force)
{
	guard(ReadRegistry);
	if (!Force && RegistryLanguage == Language)
		return;
	appForgetRegistry();
	RegistryLanguage = Language;

	const FString Pattern = FString(UObject::GetDefaultLocalizationFolder()) + TEXT("*.int");
	TArray<FString> Files = GFileManager->FindFiles(*Pattern, 1, 0);
	if (GModName[0])
	{
		// Files that both have are read together.
		const TArray<FString> ModFiles = GFileManager->FindFiles(*appModFile(*Pattern), 1, 0);
		for (INT i = 0; i < ModFiles.Num(); ++i)
			Files.AddUniqueItem(ModFiles(i));
	}
	for (INT i = 0; i < Files.Num(); ++i)
	{
		const FString Package = Files(i).LeftChop(4);
		const auto Find = [&Package](const TCHAR* Folder, const TCHAR* Extension)
		{
			return GConfig->GetSectionPrivate(TEXT("Public"), 0, 1, *(FString(Folder) + Package + TEXT(".") + Extension));
		};
		TMultiMap<FName, FString>* Lines = Find(LanguageFolder, Language);
		if (!Lines && appStricmp(Language, DefaultLanguage))
			Lines = Find(UObject::GetDefaultLocalizationFolder(), DefaultLanguage);
		if (Lines)
			for (TMultiMap<FName, FString>::TIterator It(*Lines); It; ++It)
				ReadLine(It.Key(), It.Value());
	}

	// Each folder is a language.
	const TArray<FString> Folders = GFileManager->FindFiles(TEXT("Localization\\*"), 0, 1);
	for (INT i = 0; i < Folders.Num(); ++i)
	{
		FRegistryObjectInfo& Info = *new(Registered) FRegistryObjectInfo;
		Info.Object = Folders(i);
		Info.Class = TEXT("Class");
		Info.MetaClass = ULanguage::StaticClass()->GetPathName();
	}
	unguard;
}

void UObject::GetRegistryObjects(TArray<FRegistryObjectInfo>& Results, UClass* InClass, UClass* MetaClass, UBOOL ForceRefresh)
{
	guard(UObject::GetRegistryObjects);
	check(InClass);
	check(InClass != UClass::StaticClass() || MetaClass);
	ReadRegistry(ForceRefresh);
	const FString Wanted = MetaClass ? MetaClass->GetPathName() : TEXT("");
	for (INT i = 0; i < Registered.Num(); ++i)
		if (Registered(i).Class == InClass->GetName() && Registered(i).MetaClass == Wanted)
			new(Results) FRegistryObjectInfo(Registered(i));
	unguard;
}

void UObject::GetPreferences(TArray<FPreferencesInfo>& Results, const TCHAR* ParentCaption, UBOOL ForceRefresh)
{
	guard(UObject::GetPreferences);
	ReadRegistry(ForceRefresh);
	Results.Empty();
	for (INT i = 0; i < Preferences.Num(); ++i)
		if (Preferences(i).ParentCaption == ParentCaption)
			new(Results) FPreferencesInfo(Preferences(i));
	unguard;
}
