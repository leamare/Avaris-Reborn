// "ucc make": a package of each folder with scripts that has none yet.
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "CompilerPrivate.h"

#include <algorithm>

#include "PackageFiles.h"
#include "UnMods.h"

static bool IsFileBefore(const FString& A, const FString& B)
{
	return appStricmp(*A, *B) < 0;
}

static void SetPackageFlag(UPackage* Package, const FString& Settings, const TCHAR* Key, DWORD Flag)
{
	UBOOL Value = 0;
	Package->PackageFlags &= ~Flag;
	if (GConfig->GetBool(TEXT("Flags"), Key, Value, *Settings) && Value)
		Package->PackageFlags |= Flag;
}

// Gives all classes of a folder their text. Returns whether that worked.
static UBOOL ImportFolder(UPackage* Package, const FString& Folder, FFeedbackContext* Warn)
{
	const FString Pattern = Folder * TEXT("*.uc");
	TArray<FString> Found = GFileManager->FindFiles(*Pattern, 1, 0);
	std::vector<FString> Files(Found.begin(), Found.end());
	std::sort(Files.begin(), Files.end(), IsFileBefore);
	if (Files.empty())
	{
		Warn->Logf(NAME_Error, TEXT("Can't find files matching %s"), *Pattern);
		return 0;
	}
	UBOOL Succeeded = 1;
	for (size_t i = 0; i < Files.size(); ++i)
	{
		FString Text;
		if (!appLoadFileToString(Text, *(Folder * Files[i])))
		{
			Warn->Logf(NAME_Error, TEXT("Can't read %s"), *(Folder * Files[i]));
			Succeeded = 0;
		}
		else if (!ImportScriptClass(Package, *Files[i].LeftChop(3), Text, RF_Public | RF_Standalone, Warn))
			Succeeded = 0;
	}

	for (TObjectIterator<UClass> It; It; ++It)
	{
		UClass* const Super = It->GetSuperClass();
		if (It->ScriptText && Super && !Super->ScriptText)
		{
			Warn->Logf(NAME_Error, TEXT("Superclass %s of class %s not found"), Super->GetName(), It->GetName());
			Succeeded = 0;
		}
	}
	return Succeeded;
}

// Puts settings and translations into the default properties.
static void LoadSettings(UPackage* Package)
{
	static const TCHAR* const Fixed[] = { TEXT("Core"), TEXT("Editor"), TEXT("Engine"), TEXT("IpDrv"), TEXT("UnrealEd"), TEXT("UWeb") };
	UBOOL HasSettings = 1;
	for (INT i = 0; i < ARRAY_COUNT(Fixed); ++i)
		HasSettings &= appStricmp(Fixed[i], Package->GetName()) != 0;
	// A class that counts as loaded is no longer read for those that extend it, so the flags come last.
	DWORD Flags = CLASS_LocalizedLoaded;
	if (HasSettings)
	{
		Flags |= CLASS_ConfigLoaded;
		for (TObjectIterator<UClass> It; It; ++It)
			if (It->IsIn(Package))
				It->GetDefaultObject()->LoadConfig(1);
	}
	for (TObjectIterator<UClass> It; It; ++It)
		if (It->IsIn(Package))
			It->GetDefaultObject()->LoadLocalized();
	for (TObjectIterator<UClass> It; It; ++It)
		if (It->IsIn(Package))
			It->ClassFlags |= Flags;
}

// An older package whose numbers of names and objects the new one has to keep.
static ULinkerLoad* FindOldPackage(UPackage* Package)
{
	if (ParseParam(appCmdLine(), TEXT("NOCONFORM")))
		return NULL;
	const FString File = FString(TEXT("..")) * TEXT("GUIRes") * Package->GetName() + TEXT(".u");
	UObject::BeginLoad();
	ULinkerLoad* const Linker = UObject::GetPackageLinker(UObject::CreatePackage(NULL, *(FString(TEXT("_")) + Package->GetName() + TEXT("_OLD"))),
		*File, LOAD_NoWarn | LOAD_NoVerify, NULL, NULL);
	UObject::EndLoad();
	if (Linker)
	{
		debugf(TEXT("Conforming: %s"), Package->GetName());
		for (TObjectIterator<UClass> It; It; ++It)
			if (It->IsIn(Package))
				It->GetDefaultObject()->LoadConfig(1);
	}
	return Linker;
}

static UBOOL SaveScripts(UPackage* Package, const FString& Source)
{
	for (INT i = 0; i < FName::GetMaxNames(); ++i)
		if (FName::GetEntry(i))
			FName::GetEntry(i)->Flags &= ~RF_TagExp;
	for (TObjectIterator<UClass> It; It; ++It)
		It->ClearFlags(RF_TagImp | RF_TagExp);

	// The package goes to the folder that belongs to its sources.
	FString File = FString(Package->GetName()) + TEXT(".u");
	if (Source != FString(TEXT("..")) * Package->GetName())
		File = appModFile(*File);
	return UObject::SavePackage(Package, NULL, RF_Standalone, *File, GError, FindOldPackage(Package));
}

static UBOOL MakePackage(const TCHAR* Name, FFeedbackContext* Warn, FCompilerHost* Host)
{
	Warn->Log(TEXT("Analyzing..."));
	UPackage* const Package = UObject::CreatePackage(NULL, Name);
	const FString Source = appPackageSource(Name);
	const FString Settings = Source * TEXT("Classes") * Name + TEXT(".upkg");
	SetPackageFlag(Package, Settings, TEXT("AllowDownload"), PKG_AllowDownload);
	SetPackageFlag(Package, Settings, TEXT("ClientOptional"), PKG_ClientOptional);
	SetPackageFlag(Package, Settings, TEXT("ServerSideOnly"), PKG_ServerSideOnly);
	if (!ImportFolder(Package, Source * TEXT("Classes"), Warn))
		return 0;

	FCompileOptions Options;
	Options.RunExec = 1;
	Options.Host = Host;
	if (!CompileScripts(Options, Warn))
		return 0;
	if (ParseParam(appCmdLine(), TEXT("LOADCONFIGS")))
		LoadSettings(Package);
	return SaveScripts(Package, Source);
}

UBOOL MakePackages(const TArray<FString>& Packages, FFeedbackContext* Warn, FCompilerHost* Host)
{
	guard(MakePackages);
	const TCHAR* const Kind = FCompileOptions().DebugInfo ? TEXT("Debug") : TEXT("Release");
	FString Last;
	Parse(appCmdLine(), TEXT("ENDPKG="), Last);
	TArray<FString>& List = const_cast<TArray<FString>&>(Packages);
	for (INT i = 0; i < List.Num(); ++i)
	{
		const TCHAR* const Name = *List(i);
		Warn->Logf(NAME_Heading, TEXT("%s - %s"), Name, Kind);
		if (!UObject::LoadPackage(NULL, *(List(i) + TEXT(".u")), LOAD_NoWarn) && !MakePackage(Name, Warn, Host))
		{
			Warn->Log(TEXT("Compile aborted due to errors."));
			return 0;
		}
		if (Last == List(i))
			break;
	}
	return 1;
	unguard;
}
