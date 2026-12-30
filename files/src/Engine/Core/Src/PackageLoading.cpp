// Package of SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
//
// Finds packages and the objects in them by name, and finishes objects when all that was asked for is there.
#include "CorePrivate.h"

/*-----------------------------------------------------------------------------
	Names of packages and objects.
-----------------------------------------------------------------------------*/

// Takes the packages and groups off a name like Package.Group.Object. OutName has room for 1024 letters. "ini:Section.Key"
// and "usr:Section.Key" stand for a name in the settings.
UBOOL UObject::ResolveName(UObject*& InPackage, const TCHAR* InName, TCHAR* OutName, UBOOL Create, UBOOL Throw)
{
	guard(UObject::ResolveName);
	check(InName && OutName);
	enum { MaxName = 1024 };
	appStrncpy(OutName, InName, MaxName);

	const UBOOL System = !appStrnicmp(OutName, TEXT("ini:"), 4), User = !appStrnicmp(OutName, TEXT("usr:"), 4);
	if (System || User)
	{
		const FString Setting = OutName + 4;
		const INT KeyDot = Setting.InStr(TEXT("."), 1);
		if (KeyDot >= 0 && !GConfig->GetString(*Setting.Left(KeyDot), *Setting.Mid(KeyDot + 1), OutName, MaxName,
			System ? TEXT("System") : TEXT("User")))
		{
			if (Throw)
				appThrowf(LocalizeError(TEXT("ConfigNotFound"), TEXT("Core")), InName);
			return 0;
		}
	}
	if (!appStrchr(OutName, '.'))
		return 1;

	const FString Name = OutName;
	INT Start = 0;
	for (INT i = 0; i < Name.Len(); ++i)
	{
		if ((*Name)[i] != '.')
			continue;
		const FString Part = Name.Mid(Start, i - Start);
		Start = i + 1;
		if (Create)
		{
			InPackage = CreatePackage(InPackage, *Part);
			continue;
		}
		// Objects can be in other objects as well.
		UObject* Found = FindObject<UPackage>(InPackage, *Part);
		if (!Found)
			Found = FindObject<UObject>(InPackage, *Part);
		if (!Found)
			return 0;
		InPackage = Found;
	}
	appStrcpy(OutName, *Name + Start);
	return 1;
	unguard;
}

UPackage* UObject::CreatePackage(UObject* InOuter, const TCHAR* InName)
{
	guard(UObject::CreatePackage);
	TCHAR Name[1024];
	ResolveName(InOuter, InName, Name, 1, 0);
	UPackage* const Found = FindObject<UPackage>(InOuter, Name);
	return Found ? Found : new(InOuter, Name, RF_Public) UPackage;
	unguard;
}

/*-----------------------------------------------------------------------------
	Loading.
-----------------------------------------------------------------------------*/

// What could not be loaded is written to the log, thrown, fatal or shown, as the flags say.
void UObject::SafeLoadError(DWORD LoadFlags, const TCHAR* Error, const TCHAR* Format, ...)
{
	TCHAR Text[4096];
	GET_VARARGS(Text, ARRAY_COUNT(Text), Format, Format);
	Text[ARRAY_COUNT(Text) - 1] = 0;
	guard(UObject::SafeLoadError);
	if (!(LoadFlags & LOAD_Quiet))
		debugf(NAME_Warning, TEXT("%s"), Text);
	if (LoadFlags & LOAD_Throw)
		appThrowf(TEXT("%s"), *FString(Error));		// A copy, for it may be the text that is thrown again.
	if (LoadFlags & LOAD_NoFail)
		appErrorf(TEXT("%s"), Text);
	if (!(LoadFlags & LOAD_NoWarn))
		warnf(TEXT("%s"), Text);
	unguard;
}

ULinkerLoad* UObject::GetLoader(INT Index)
{
	return (ULinkerLoad*)GObjLoaders(Index);
}

void UObject::SetLinker(ULinkerLoad* InLinker, INT InLinkerIndex)
{
	if (_Linker)
		_Linker->ExportMap(_LinkerIndex)._Object = NULL;
	_Linker = InLinker;
	_LinkerIndex = InLinkerIndex;
}

void UObject::VerifyLinker(ULinkerLoad* Linker)
{
	Linker->Verify();
}

// "../Maps/DM-Azure.unr" is the file of DM-Azure.
static FString PackageOfFile(const TCHAR* Filename)
{
	const TCHAR* Start = Filename;
	for (const TCHAR* Letter = Filename; *Letter; ++Letter)
		if (*Letter == '/' || *Letter == '\\' || *Letter == ':')
			Start = Letter + 1;
	const FString Name = Start;
	const INT Dot = Name.InStr(TEXT("."));
	return Dot >= 0 ? Name.Left(Dot) : Name;
}

// The reader for a package, a file or both. A file for another package is read in place of the package's own.
ULinkerLoad* UObject::GetPackageLinker(UObject* InOuter, const TCHAR* InFilename, DWORD LoadFlags, UPackageMap* Sandbox, FGuid* CompatibleGuid)
{
	guard(UObject::GetPackageLinker);
	check(GObjBeginLoadCount);
	const auto FindOpen = [](UObject* Package) -> ULinkerLoad*
	{
		for (INT i = 0; Package && i < GObjLoaders.Num(); ++i)
			if (GetLoader(i)->LinkerRoot == Package)
				return GetLoader(i);
		return NULL;
	};
	ULinkerLoad* Result = FindOpen(InOuter);
	try
	{
		TCHAR Path[256] = TEXT("");
		if (!Result && InFilename)
		{
			if (!appFindPackageFile(InFilename, CompatibleGuid, Path))
				appThrowf(LocalizeError(TEXT("FileNotFound"), TEXT("Core")), InFilename);
			UPackage* const Package = CreatePackage(NULL, *PackageOfFile(InFilename));
			if (!InOuter)
			{
				InOuter = Package;
				Result = FindOpen(InOuter);
			}
			else if (InOuter != Package)
			{
				debugf(TEXT("New File, Existing Package (%s, %s)"), InOuter->GetFullName(), Package->GetFullName());
				ResetLoaders(InOuter, 0, 1);
			}
		}
		else if (!Result)
		{
			if (!InOuter)
				appThrowf(TEXT("%s"), LocalizeError(TEXT("PackageResolveFailed"), TEXT("Core")));
			if (!appFindPackageFile(InOuter->GetName(), CompatibleGuid, Path))
			{
				// Its classes may be in a module only.
				UPackage* const Package = Cast<UPackage>(InOuter);
				if (LoadFlags & LOAD_AllowDll && Package && Package->DllHandle)
					return NULL;
				appThrowf(LocalizeError(TEXT("PackageNotFound"), TEXT("Core")), InOuter->GetName());
			}
		}
		if (Sandbox && !Sandbox->SupportsPackage(InOuter))
			appThrowf(LocalizeError(TEXT("Sandbox"), TEXT("Core")), InOuter->GetName());
		if (!Result)
		{
			Result = new ULinkerLoad(InOuter, Path, LoadFlags);
			if (GIsEditor && !GIsUCC)
				Result->LoadAllObjects();		// The editor shows everything that there is.
		}
		if (CompatibleGuid && Result->Summary.Guid != *CompatibleGuid)
			appThrowf(LocalizeError(TEXT("PackageVersion"), TEXT("Core")), InOuter->GetName());
	}
	catch (const TCHAR* Error)
	{
		const FString Reason = Error;
		const FString Name = InFilename ? InFilename : InOuter ? InOuter->GetName() : TEXT("NULL");
		if (GIsEditor && !GIsUCC)
		{
			// It is in the list of what is missing.
			EdLoadErrorf(FEdLoadError::TYPE_FILE, TEXT("%s"), InFilename ? InFilename : InOuter ? InOuter->GetPathName() : TEXT("NULL"));
			debugf(LocalizeError(TEXT("FailedLoad"), TEXT("Core")), *Name, *Reason);
		}
		else
			SafeLoadError(LoadFlags, *Reason, LocalizeError(TEXT("FailedLoad"), TEXT("Core")), *Name, *Reason);
	}
	return Result;
	unguard;
}

UObject* UObject::StaticLoadObject(UClass* ObjectClass, UObject* InOuter, const TCHAR* InName, const TCHAR* Filename, DWORD LoadFlags, UPackageMap* Sandbox)
{
	guard(UObject::StaticLoadObject);
	check(ObjectClass && InName);
	UObject* Result = NULL;
	BeginLoad();
	debugf(NAME_DevLoad, TEXT("Loading Object Class=%s Name=%s Outer=%s"), ObjectClass->GetFullName(), InName,
		InOuter ? InOuter->GetFullName() : TEXT(""));
	try
	{
		TCHAR Name[1024];
		ResolveName(InOuter, InName, Name, 1, 1);
		UObject* Package = InOuter;
		while (Package && Package->GetOuter())
			Package = Package->GetOuter();

		ULinkerLoad* Linker = NULL;
		if (!(LoadFlags & LOAD_DisallowFiles))
			Linker = GetPackageLinker(Package, Filename, LoadFlags | LOAD_Throw | LOAD_AllowDll, Sandbox, NULL);
		if (Linker)
			Result = Linker->Create(ObjectClass, Name, LoadFlags, 0);
		if (!Result)
			Result = StaticFindObjectFast(ObjectClass, InOuter, Name);
		if (!Result)
		{
			const FString Outer = InOuter ? InOuter->GetPathName() : TEXT("None");
			const FString Reason = FString::Printf(LocalizeError(TEXT("ObjectNotFound"), TEXT("Core")), ObjectClass->GetName(), *Outer, Name);
			if (!(LoadFlags & LOAD_NoRemap))
				appThrowf(TEXT("%s"), *Reason);
			SafeLoadError(LoadFlags, *Reason, LocalizeError(TEXT("FailedLoadObject"), TEXT("Core")), ObjectClass->GetName(), *Outer, Name, *Reason);
		}
		EndLoad();
	}
	catch (const TCHAR* Error)
	{
		const FString Reason = Error;
		EndLoad();
		if (InOuter && !(LoadFlags & LOAD_NoRemap) && !Filename)
		{
			// Packages that were renamed or taken apart.
			TArray<FName> Others;
			GObjPackageRemap->MultiFind(InOuter->GetFName(), Others);
			for (INT i = 0; i < Others.Num(); ++i)
			{
				InOuter = CreatePackage(NULL, *Others(i));
				Result = StaticLoadObject(ObjectClass, InOuter, InName, Filename, LoadFlags | LOAD_NoRemap, Sandbox);
				if (Result)
					return Result;
			}
		}
		SafeLoadError(LoadFlags, *Reason, LocalizeError(TEXT("FailedLoadObject"), TEXT("Core")), ObjectClass->GetName(),
			InOuter ? InOuter->GetPathName() : TEXT("None"), InName, *Reason);
	}
	return Result;
	unguardf((TEXT("(%s %s.%s %s)"), ObjectClass->GetPathName(), InOuter ? InOuter->GetPathName() : TEXT("None"), InName, Filename ? Filename : TEXT("NULL")));
}

UClass* UObject::StaticLoadClass(UClass* BaseClass, UObject* InOuter, const TCHAR* InName, const TCHAR* Filename, DWORD LoadFlags, UPackageMap* Sandbox)
{
	guard(UObject::StaticLoadClass);
	check(BaseClass);
	try
	{
		UClass* const Class = LoadObject<UClass>(InOuter, InName, Filename, LoadFlags | LOAD_Throw, Sandbox);
		if (Class && !Class->IsChildOf(BaseClass))
			appThrowf(LocalizeError(TEXT("LoadClassMismatch"), TEXT("Core")), Class->GetFullName(), BaseClass->GetFullName());
		return Class;
	}
	catch (const TCHAR* Error)
	{
		const FString Reason = Error;
		SafeLoadError(LoadFlags, *Reason, TEXT("%s"), *Reason);
		return NULL;
	}
	unguard;
}

UObject* UObject::LoadPackage(UObject* InOuter, const TCHAR* Filename, DWORD LoadFlags)
{
	guard(UObject::LoadPackage);
	if (Filename ? !*Filename : !InOuter)
		return NULL;
	UObject* Result = NULL;
	BeginLoad();
	try
	{
		ULinkerLoad* const Linker = GetPackageLinker(InOuter, Filename ? Filename : InOuter->GetName(), LoadFlags | LOAD_Throw, NULL, NULL);
		if (Linker)
		{
			if (!(LoadFlags & LOAD_Verify))
				Linker->LoadAllObjects();
			Result = Linker->LinkerRoot;
		}
		EndLoad();
	}
	catch (const TCHAR* Error)
	{
		const FString Reason = Error;
		EndLoad();
		SafeLoadError(LoadFlags, *Reason, LocalizeError(TEXT("FailedLoadPackage"), TEXT("Core")), *Reason);
		Result = NULL;
	}
	return Result;
	unguard;
}

/*-----------------------------------------------------------------------------
	The end of loading.
-----------------------------------------------------------------------------*/

// Between the two, objects are made but have no data yet, and must not be destroyed. The last EndLoad gives it to them.
void UObject::BeginLoad()
{
	guard(UObject::BeginLoad);
	if (++GObjBeginLoadCount > 1)
		return;
	check(!GAutoRegister);
	for (INT i = 0; i < GObjLoaders.Num(); ++i)
		check(GetLoader(i)->Success);
	unguard;
}

// File by file, in the order of the data.
static INT Compare(UObject* A, UObject* B)
{
	const ULinkerLoad *const LinkerA = A->GetLinker(), *const LinkerB = B->GetLinker();
	if (LinkerA != LinkerB)
		return (LinkerA ? (INT)LinkerA->GetIndex() : -1) - (LinkerB ? (INT)LinkerB->GetIndex() : -1);
	return LinkerA ? LinkerA->ExportMap(A->GetLinkerIndex()).SerialOffset - LinkerB->ExportMap(B->GetLinkerIndex()).SerialOffset : 0;
}

void UObject::EndLoad()
{
	guard(UObject::EndLoad);
	check(GObjBeginLoadCount > 0);
	if (GObjBeginLoadCount > 1)
	{
		--GObjBeginLoadCount;
		return;
	}
	try
	{
		// Data can need more objects, and so can the work after loading. The count stays above 0 for them.
		TArray<UObject*> Loaded;
		while (GObjLoaded.Num())
		{
			for (INT i = 0; i < GObjLoaded.Num(); ++i)
				Loaded.AddItem(GObjLoaded(i));
			GObjLoaded.Empty();
			Sort(&Loaded(0), Loaded.Num());
			for (INT i = 0; i < Loaded.Num(); ++i)
				if (Loaded(i)->GetFlags() & RF_NeedLoad)
				{
					check(Loaded(i)->GetLinker());
					Loaded(i)->GetLinker()->Preload(Loaded(i));
				}
			if (!GObjLoaded.Num())
				for (INT i = 0; i < Loaded.Num(); ++i)
					Loaded(i)->ConditionalPostLoad();
		}

		// The tables do not keep the imports, so those may be destroyed from now on. Native ones never are.
		for (INT i = 0; GImportCount && i < GObjLoaders.Num(); ++i)
		{
			TArray<FObjectImport>& Imports = GetLoader(i)->ImportMap;
			for (INT j = 0; j < Imports.Num(); ++j)
				if (Imports(j).XObject && !(Imports(j).XObject->GetFlags() & RF_Native))
					Imports(j).XObject = NULL;
		}
		GImportCount = 0;
	}
	catch (const TCHAR* Error)
	{
		appErrorf(TEXT("%s"), Error);
	}
	--GObjBeginLoadCount;
	unguard;
}

// Closes the file of a package, or all files without one. Its objects stay. With DynamicOnly the files stay open, but
// objects that are not kept from level to level are made anew when they are needed again.
void UObject::ResetLoaders(UObject* Package, UBOOL DynamicOnly, UBOOL ForceLazyLoad)
{
	guard(UObject::ResetLoaders);
	TArray<ULinkerLoad*> Chosen;
	for (INT i = GObjLoaders.Num() - 1; i >= 0; --i)
	{
		ULinkerLoad* const Linker = CastChecked<ULinkerLoad>(GetLoader(i));
		if (!Package || Linker->LinkerRoot == Package)
		{
			Chosen.AddItem(Linker);
			continue;
		}
		// The others have to look for it again.
		for (INT j = 0; j < Linker->ImportMap.Num(); ++j)
		{
			FObjectImport& Import = Linker->ImportMap(j);
			if (Import.SourceLinker && Import.SourceLinker->LinkerRoot == Package)
			{
				Import.SourceLinker = NULL;
				Import.SourceIndex = INDEX_NONE;
			}
		}
	}
	for (INT i = 0; i < Chosen.Num(); ++i)
	{
		ULinkerLoad* const Linker = Chosen(i);
		if (!DynamicOnly)
		{
			if (ForceLazyLoad)
				Linker->DetachAllLazyLoaders(1);
			continue;
		}
		for (INT j = 0; j < Linker->ExportMap.Num(); ++j)
			if (UObject* Object = Linker->ExportMap(j)._Object)
				if (!(Object->GetClass()->ClassFlags & CLASS_RuntimeStatic))
					Linker->DetachExport(j);
	}
	if (!DynamicOnly)
		for (INT i = 0; i < Chosen.Num(); ++i)
			delete Chosen(i);
	unguard;
}
