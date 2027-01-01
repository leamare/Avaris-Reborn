// Package of SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
//
// Reads packages: the tables at once, objects when somebody asks for them.
#include "CorePrivate.h"
#include "ScriptTrust.h"

IMPLEMENT_CLASS(ULinkerLoad);

/*-----------------------------------------------------------------------------
	Opening.
-----------------------------------------------------------------------------*/

ULinkerLoad::ULinkerLoad(UObject* InParent, const TCHAR* InFilename, DWORD InLoadFlags)
:	ULinker(InParent, InFilename), LoadFlags(InLoadFlags), Loader(NULL), Verified(0)
{
	guard(ULinkerLoad::ULinkerLoad);
	for (INT i = 0; i < GLoading.Linkers.Num(); ++i)
		if (GLoading.Linkers(i)->LinkerRoot == LinkerRoot)
			appThrowf(LocalizeError(TEXT("LinkerExists"), TEXT("Core")), LinkerRoot->GetName());
	GWarn->StatusUpdatef(0, 0, LocalizeProgress(TEXT("Loading"), TEXT("Core")), *Filename);

	ArIsLoading = ArIsPersistent = 1;
	ArForEdit = GIsEditor;
	ArForClient = ArForServer = 1;
	Loader = GFileManager->CreateFileReader(InFilename, 0, GError);
	if (!Loader)
		appThrowf(LocalizeError(TEXT("OpenFailed"), TEXT("Core")));
	try
	{
		ReadTables();
		// Packages can need each other, so this one has to be found while the others are opened.
		GLoading.Linkers.AddItem(this);
		if (!(LoadFlags & LOAD_NoVerify))
			Verify();
	}
	catch (const TCHAR*)
	{
		CloseFile();
		throw;
	}
	Success = 1;
	unguard;
}

void ULinkerLoad::CloseFile()
{
	GLoading.Linkers.RemoveItem(this);
	delete Loader;
	Loader = NULL;
}

void ULinkerLoad::Destroy()
{
	guard(ULinkerLoad::Destroy);
	debugf(TEXT("%1.1fms Unloading: %s"), appSeconds() * 1000.0, LinkerRoot->GetFullName());
	DetachAllLazyLoaders(0);
	for (INT i = 0; i < ExportMap.Num(); ++i)
		if (ExportMap(i)._Object)
			DetachExport(i);
	CloseFile();
	Super::Destroy();
	unguard;
}

void ULinkerLoad::Serialize(FArchive& Ar)
{
	guard(ULinkerLoad::Serialize);
	Super::Serialize(Ar);
	LazyLoaders.CountBytes(Ar);
	ExportHash.CountBytes(Ar);
	unguard;
}

/*-----------------------------------------------------------------------------
	Tables.
-----------------------------------------------------------------------------*/

static UBOOL IsDownload(const FString& Filename)
{
	const FString& Extension = GSys->CacheExt;
	return Extension.Len() && Filename.Len() > Extension.Len() && !appStricmp(*Filename.Right(Extension.Len()), *Extension);
}

void ULinkerLoad::ReadTables()
{
	guard(ULinkerLoad::ReadTables);
	*this << Summary;
	if (Summary.Tag != PACKAGE_FILE_TAG)
	{
		warnf(LocalizeError(TEXT("BinaryFormat"), TEXT("Core")), *Filename);
		appThrowf(TEXT("%s"), LocalizeError(TEXT("Aborted"), TEXT("Core")));
	}
	ArVer = Summary.GetFileVersion();
	ArLicenseeVer = Summary.GetFileVersionLicensee();
	Loader->SetVer(ArVer);
	Loader->SetLicenseeVer(ArLicenseeVer);
	if (UPackage* Package = Cast<UPackage>(LinkerRoot))
		Package->PackageFlags = (Summary.PackageFlags & ~PKG_FromServer) | (IsDownload(Filename) ? PKG_FromServer : 0);
	if (ArVer < PACKAGE_MIN_VERSION && !GWarn->YesNof(LocalizeQuery(TEXT("OldVersion"), TEXT("Core")), *Filename))
		appThrowf(TEXT("%s"), LocalizeError(TEXT("Aborted"), TEXT("Core")));
	CheckTable(Summary.NameCount, Summary.NameOffset);
	CheckTable(Summary.ImportCount, Summary.ImportOffset);
	CheckTable(Summary.ExportCount, Summary.ExportOffset);

	// Names that nobody here needs are left out.
	NameMap.Empty(Summary.NameCount);
	Seek(Summary.NameOffset);
	for (INT i = 0; i < Summary.NameCount; ++i)
	{
		FNameEntry Entry;
		*this << Entry;
		NameMap.AddItem(Entry.Flags & _ContextFlags ? FName(Entry.GetName()) : FName(NAME_None));
	}

	ImportMap.Empty(Summary.ImportCount);
	Seek(Summary.ImportOffset);
	for (INT i = 0; i < Summary.ImportCount; ++i)
		*this << *new(ImportMap) FObjectImport;

	ExportMap.Empty(Summary.ExportCount);
	Seek(Summary.ExportOffset);
	for (INT i = 0; i < Summary.ExportCount; ++i)
		*this << *new(ExportMap) FObjectExport;
	if (GIsEditor && LicenseeVer() == XBOX_PACKAGE_FORMAT)
		HideBlankExports();

	INT Places = 64;
	while (Places < Summary.ExportCount)
		Places *= 2;
	ExportHash.Add(Places);
	for (INT i = 0; i < Places; ++i)
		ExportHash(i) = INDEX_NONE;
	for (INT i = 0; i < Summary.ExportCount; ++i)
		AddToHash(i);
	unguard;
}

// Every entry takes some bytes, so a damaged file cannot ask for more than it has.
void ULinkerLoad::CheckTable(INT Count, INT Offset)
{
	if (Count < 0 || (Count > 0 && (Offset <= 0 || Offset >= TotalSize() || Count > TotalSize() - Offset)))
	{
		warnf(LocalizeError(TEXT("BinaryFormat"), TEXT("Core")), *Filename);
		appThrowf(TEXT("%s"), LocalizeError(TEXT("Aborted"), TEXT("Core")));
	}
}

// The maps of the disc have zeros for what only the editor needs: the brushes and the cameras. Such an object is never all
// zero otherwise. It is not made.
void ULinkerLoad::HideBlankExports()
{
	guard(ULinkerLoad::HideBlankExports);
	TArray<BYTE> Data;
	for (INT i = 0; i < ExportMap.Num(); ++i)
	{
		FObjectExport& Export = ExportMap(i);
		if (!(Export.ObjectFlags & RF_NotForClient) || Export.SerialSize <= 0)
			continue;
		Data.Empty(Export.SerialSize);
		Data.Add(Export.SerialSize);
		Seek(Export.SerialOffset);
		Serialize(&Data(0), Data.Num());
		INT Zeros = 0;
		while (Zeros < Data.Num() && !Data(Zeros))
			++Zeros;
		if (Zeros == Data.Num())
			Export.ObjectFlags &= ~RF_LoadContextFlags;
	}
	unguard;
}

FName ULinkerLoad::GetExportClassPackage(INT Index)
{
	const INT Class = ExportMap(Index).ClassIndex;
	if (Class == 0)
		return NAME_Core;
	if (Class > 0)
		return LinkerRoot->GetFName();
	return ImportMap(-ImportMap(-Class - 1).PackageIndex - 1).ObjectName;
}

FName ULinkerLoad::GetExportClassName(INT Index)
{
	const INT Class = ExportMap(Index).ClassIndex;
	return Class > 0 ? ExportMap(Class - 1).ObjectName : Class < 0 ? ImportMap(-Class - 1).ObjectName : FName(NAME_Class);
}

INT& ULinkerLoad::HashPlace(FName ObjectName, FName ClassName, FName ClassPackage)
{
	const DWORD Sum = ObjectName.GetIndex() + 7 * ClassName.GetIndex() + 31 * ClassPackage.GetIndex();
	return ExportHash(Sum & (ExportHash.Num() - 1));
}

// The newest comes first.
void ULinkerLoad::AddToHash(INT Index)
{
	INT& First = HashPlace(ExportMap(Index).ObjectName, GetExportClassName(Index), GetExportClassPackage(Index));
	ExportMap(Index)._iHashNext = First;
	First = Index;
}

/*-----------------------------------------------------------------------------
	Imports.
-----------------------------------------------------------------------------*/

void ULinkerLoad::MarkBrokenLinks(UBOOL Broken)
{
	if (UPackage* Package = Cast<UPackage>(LinkerRoot))
		Package->PackageFlags = Broken ? Package->PackageFlags | PKG_BrokenLinks : Package->PackageFlags & ~PKG_BrokenLinks;
}

void ULinkerLoad::Verify()
{
	guard(ULinkerLoad::Verify);
	if (Verified)
		return;
	MarkBrokenLinks(0);
	try
	{
		for (INT i = 0; i < Summary.ImportCount; ++i)
			VerifyImport(i);
	}
	catch (const TCHAR*)
	{
		GLoading.Linkers.RemoveItem(this);
		throw;
	}
	Verified = 1;
	unguard;
}

// The reader stops, unless it is a forgiving one: then the object is missing.
void ULinkerLoad::GiveUpImport(INT Index, UBOOL Private)
{
	const FString Name = GetImportFullName(Index);
	const TCHAR* const File = *ImportMap(Index).SourceLinker->Filename;
	if (!(LoadFlags & LOAD_Forgiving))
	{
		if (Private)
			appThrowf(LocalizeError(TEXT("FailedImportPrivate"), TEXT("Core")), *Name, File);
		appThrowf(LocalizeError(TEXT("FailedImport"), TEXT("Core")), *Name, File);
	}
	MarkBrokenLinks(1);
	debugf(TEXT("Broken import: %s (file %s)"), *Name, File);
}

void ULinkerLoad::VerifyImport(INT Index)
{
	guard(ULinkerLoad::VerifyImport);
	FObjectImport& Import = ImportMap(Index);
	if (Import.SourceLinker && Import.SourceIndex != INDEX_NONE)
		return;
	if (Import.ClassPackage == NAME_None || Import.ClassName == NAME_None || Import.ObjectName == NAME_None)
		return;		// Nobody here needs it.

	// The file, and what is around the object there.
	const FObjectImport* Outer = NULL;
	if (Import.PackageIndex == 0)
	{
		check(Import.ClassName == NAME_Package && Import.ClassPackage == NAME_Core);
		UPackage* const Package = CreatePackage(NULL, *Import.ObjectName);
		Import.SourceLinker = GetPackageLinker(Package, NULL, LOAD_Throw | (LoadFlags & LOAD_Propagate), NULL, NULL);
	}
	else
	{
		check(Import.PackageIndex < 0);
		const INT OuterIndex = -Import.PackageIndex - 1;
		VerifyImport(OuterIndex);
		Outer = &ImportMap(OuterIndex);
		Import.SourceLinker = Outer->SourceLinker;
	}
	ULinkerLoad* const Source = Import.SourceLinker;
	if (!Source)
		return;		// The editor goes on without the file.

	INT Found = Source->HashPlace(Import.ObjectName, Import.ClassName, Import.ClassPackage);
	for (; Found != INDEX_NONE; Found = Source->ExportMap(Found)._iHashNext)
	{
		const FObjectExport& Export = Source->ExportMap(Found);
		if (Export.ObjectName != Import.ObjectName || Source->GetExportClassName(Found) != Import.ClassName
			|| Source->GetExportClassPackage(Found) != Import.ClassPackage)
			continue;
		// Objects at the top are good for every group: some were in one when this file was made.
		if (!Outer || Export.PackageIndex == 0 || Export.PackageIndex == Outer->SourceIndex + 1)
			break;
	}
	if (Found != INDEX_NONE)
	{
		if (Source->ExportMap(Found).ObjectFlags & RF_Public)
			Import.SourceIndex = Found;
		else
			GiveUpImport(Index, 1);
		return;
	}
	if (!Outer)
		return;

	// Classes of C++ that have no script are in no file.
	UPackage* const ClassPackage = FindObject<UPackage>(NULL, *Import.ClassPackage);
	UClass* const Class = ClassPackage ? FindObject<UClass>(ClassPackage, *Import.ClassName) : NULL;
	if (!Class)
	{
		if (!Import.XObject)
			GiveUpImport(Index, 0);
		return;
	}
	const DWORD Native = RF_Public | RF_Native | RF_Transient;
	UObject* const Object = StaticFindObject(Class, Source->LinkerRoot, *Import.ObjectName);
	if (Object && (Object->GetFlags() & Native) == Native)
	{
		Import.XObject = Object;
		++GLoading.ImportCount;
		return;
	}
	const FString Name = GetImportFullName(Index);
	if (GIsEditor && !GIsUCC)
		EdLoadErrorf(FEdLoadError::TYPE_RESOURCE, TEXT("%s"), *Name);
	debugf(NAME_Warning, TEXT("Missing %s (%s)"), *Name, *Source->Filename);
	unguard;
}

/*-----------------------------------------------------------------------------
	Objects.
-----------------------------------------------------------------------------*/

INT ULinkerLoad::FindExportIndex(FName ClassName, FName ClassPackage, FName ObjectName, INT PackageIndex)
{
	guard(ULinkerLoad::FindExportIndex);
	const auto Fits = [&](INT Index)
	{
		const FObjectExport& Export = ExportMap(Index);
		return Export.ObjectName == ObjectName && (PackageIndex == INDEX_NONE || Export.PackageIndex == PackageIndex);
	};
	for (INT i = HashPlace(ObjectName, ClassName, ClassPackage); i != INDEX_NONE; i = ExportMap(i)._iHashNext)
		if (Fits(i) && GetExportClassName(i) == ClassName && GetExportClassPackage(i) == ClassPackage)
			return i;

	// One of a class that extends it.
	for (INT i = 0; i < ExportMap.Num(); ++i)
		if (Fits(i))
			for (UClass* Class = Cast<UClass>(IndexToObject(ExportMap(i).ClassIndex)); Class; Class = Class->GetSuperClass())
				if (Class->GetFName() == ClassName)
					return i;
	return INDEX_NONE;
	unguard;
}

UObject* ULinkerLoad::Create(UClass* ObjectClass, FName ObjectName, DWORD LoadFlags, UBOOL Checked)
{
	guard(ULinkerLoad::Create);
	const INT Index = FindExportIndex(ObjectClass->GetFName(), ObjectClass->GetOuter()->GetFName(), ObjectName, INDEX_NONE);
	if (Index != INDEX_NONE)
		return LoadFlags & LOAD_Verify ? (UObject*)-1 : CreateExport(Index);
	if (Checked)
		appThrowf(LocalizeError(TEXT("FailedCreate"), TEXT("Core")), ObjectClass->GetName(), *ObjectName);
	return NULL;
	unguard;
}

void ULinkerLoad::LoadAllObjects()
{
	guard(ULinkerLoad::LoadAllObjects);
	for (INT i = 0; i < Summary.ExportCount; ++i)
		CreateExport(i);
	unguard;
}

UObject* ULinkerLoad::IndexToObject(INT Index)
{
	guard(ULinkerLoad::IndexToObject);
	CheckReference(Index);
	return Index > 0 ? CreateExport(Index - 1) : Index < 0 ? CreateImport(-Index - 1) : NULL;
	unguard;
}

// The object gets its data later: from Preload, at the latest when loading ends.
UObject* ULinkerLoad::CreateExport(INT Index)
{
	guard(ULinkerLoad::CreateExport);
	FObjectExport& Export = ExportMap(Index);
	if (Export._Object || !(Export.ObjectFlags & _ContextFlags))
		return Export._Object;
	check(Export.ObjectName != NAME_None || !(Export.ObjectFlags & RF_Public));

	UClass* Class = UClass::StaticClass();
	if (Export.ClassIndex != 0)
	{
		Class = (UClass*)IndexToObject(Export.ClassIndex);
		if (!Class)
			return NULL;		// The package has a class that is gone.
		check(Class->GetClass() == UClass::StaticClass());
	}
	Preload(Class);

	// What is around it may have made it already.
	UObject* const Outer = Export.PackageIndex ? IndexToObject(Export.PackageIndex) : LinkerRoot;
	if (Export._Object)
		return Export._Object;

	UObject* const Object = StaticConstructObject(Class, Outer, Export.ObjectName,
		(Export.ObjectFlags & RF_Load) | RF_NeedLoad | RF_NeedPostLoad);
	Export._Object = Object;
	Object->SetLinker(this, Index);
	GLoading.Unfinished.AddItem(Object);
	debugf(NAME_DevLoad, TEXT("Created %s"), Object->GetFullName());

	if (Object->IsA(UStruct::StaticClass()) && Export.SuperIndex)
		((UStruct*)Object)->SuperField = (UStruct*)IndexToObject(Export.SuperIndex);
	if (Object->IsA(UClass::StaticClass()))
		((UClass*)Object)->Bind();
	return Export._Object;
	unguardf((TEXT("(%s %i)"), *ExportMap(Index).ObjectName, Index));
}

UObject* ULinkerLoad::CreateImport(INT Index)
{
	guard(ULinkerLoad::CreateImport);
	FObjectImport& Import = ImportMap(Index);
	if (Import.XObject)
		return Import.XObject;
	if (!Import.SourceLinker)
	{
		// The other file was closed since the tables were read.
		BeginLoad();
		try
		{
			VerifyImport(Index);
		}
		catch (const TCHAR*)
		{
			--GLoading.Depth;
			throw;
		}
		EndLoad();
	}
	if (Import.SourceIndex != INDEX_NONE)
	{
		Import.XObject = Import.SourceLinker->CreateExport(Import.SourceIndex);
		++GLoading.ImportCount;
	}
	return Import.XObject;
	unguard;
}

void ULinkerLoad::DetachExport(INT Index)
{
	guard(ULinkerLoad::DetachExport);
	UObject* const Object = ExportMap(Index)._Object;
	check(Object);
	const TCHAR* const Wrong = !Object->IsValid() ? TEXT("invalid") : Object->GetLinker() != this ? TEXT("mislinked")
		: Object->_LinkerIndex != Index ? TEXT("misindexed") : NULL;
	if (Wrong)
		appErrorf(TEXT("Linker object %s %s.%s is %s"), *GetExportClassName(Index), LinkerRoot->GetName(), *ExportMap(Index).ObjectName, Wrong);
	Object->SetLinker(NULL, INDEX_NONE);
	unguard;
}

/*-----------------------------------------------------------------------------
	Data of the objects.
-----------------------------------------------------------------------------*/

// For the command TRACKLOADS. Variables and functions are left out, and all but the classes of the menus.
extern UBOOL GTrackObjectLoads;
extern TArray<FString>* GLoadedObjects;

static void TrackLoad(UObject* Object)
{
	if (!GTrackObjectLoads || !GLoadedObjects || Object->GetClass()->ClassFlags & (CLASS_IsAUProperty | CLASS_IsAUFunction)
		|| Object->GetClass() == UState::StaticClass())
		return;
	if (Object->GetClass() != UClass::StaticClass())
		for (const TCHAR* Menu : { TEXT("UCMenu"), TEXT("GUI"), TEXT("UCElements") })
			if (UPackage* Package = FindObject<UPackage>(NULL, Menu))
				if (Object->IsIn(Package))
					return;
	new(*GLoadedObjects) FString(Object->GetFullName());
}

void ULinkerLoad::Preload(UObject* Object)
{
	guard(ULinkerLoad::Preload);
	check(Object);
	ULinkerLoad* const Linker = Object->GetLinker();
	if (Linker != this)
	{
		if (Linker)
			Linker->Preload(Object);
		return;
	}
	if (!(Object->GetFlags() & RF_NeedLoad))
		return;
	if (Object->IsA(UStruct::StaticClass()) && ((UStruct*)Object)->SuperField)
		Preload(((UStruct*)Object)->SuperField);

	const FObjectExport& Export = ExportMap(Object->_LinkerIndex);
	check(Export._Object == Object);
	const INT Start = Export.SerialOffset, Size = Export.SerialSize, OldPosition = Tell();
	Seek(Start);
	Loader->Precache(Size);
	Object->ClearFlags(RF_NeedLoad);
	Object->SetFlags(RF_Preloading);
	TrackLoad(Object);
	Object->Serialize(*this);
	Object->ClearFlags(RF_Preloading);
	if (Tell() - Start != Size)
		appErrorf(LocalizeError(TEXT("SerialSize"), TEXT("Core")), Object->GetFullName(), Tell() - Start, Size);
	Seek(OldPosition);
	unguardf((TEXT("(%s at %i of %i)"), Object ? Object->GetFullName() : TEXT("NULL"), Loader ? Tell() : 0, Loader ? TotalSize() : 0));
}

FArchive& ULinkerLoad::operator<<(FName& Name)
{
	guard(ULinkerLoad<<FName);
	INT Index = 0;
	*Loader << AR_INDEX(Index);
	const FName Found = IndexToName(Index);
	appMemcpy(&Name, &Found, sizeof(Found));		// It may be in packed data.
	return *this;
	unguardf((TEXT("(%s %i)"), GetFullName(), Tell()));
}

FArchive& ULinkerLoad::operator<<(UObject*& Object)
{
	guard(ULinkerLoad<<UObject);
	INT Index = 0;
	*Loader << AR_INDEX(Index);
	UObject* const Found = IndexToObject(Index);
	appMemcpy(&Object, &Found, sizeof(Found));
	return *this;
	unguardf((TEXT("(%s %i)"), GetFullName(), Tell()));
}

// Arrays that stay in the file until they are needed.
void ULinkerLoad::AttachLazyLoader(FLazyLoader* LazyLoader)
{
	checkSlow(!LazyLoader->SavedAr);
	LazyLoaders.AddItem(LazyLoader);
	LazyLoader->SavedAr = this;
	LazyLoader->SavedPos = Tell();
}

void ULinkerLoad::DetachLazyLoader(FLazyLoader* LazyLoader)
{
	guard(ULinkerLoad::DetachLazyLoader);
	checkSlow(LazyLoader->SavedAr == this);
	const INT Count = LazyLoaders.RemoveItem(LazyLoader);
	if (Count != 1)
		appErrorf(TEXT("Detachment inconsistency: %i (%s)"), Count, *Filename);
	LazyLoader->SavedAr = NULL;
	LazyLoader->SavedPos = 0;
	unguard;
}

void ULinkerLoad::DetachAllLazyLoaders(UBOOL Load)
{
	guard(ULinkerLoad::DetachAllLazyLoaders);
	for (INT i = 0; i < LazyLoaders.Num(); ++i)
	{
		FLazyLoader* const LazyLoader = LazyLoaders(i);
		if (Load)
			LazyLoader->Load();
		LazyLoader->SavedAr = NULL;
		LazyLoader->SavedPos = 0;
	}
	LazyLoaders.Empty();
	unguard;
}

/*-----------------------------------------------------------------------------
	Corrections of scripts.
-----------------------------------------------------------------------------*/

void ULinkerLoad::AppendName(const FName& NewName)
{
	if (NameMap.FindItemIndex(NewName) == INDEX_NONE)
	{
		NameMap.AddItem(NewName);
		++Summary.NameCount;
	}
}

void ULinkerLoad::AppendImport(const FObjectImport& Import)
{
	guard(ULinkerLoad::AppendImport);
	INT Index = 0;
	for (; Index < ImportMap.Num(); ++Index)
	{
		const FObjectImport& Old = ImportMap(Index);
		if (Old.PackageIndex == Import.PackageIndex && Old.ObjectName == Import.ObjectName
			&& Old.ClassName == Import.ClassName && Old.ClassPackage == Import.ClassPackage)
			break;
	}
	if (Index == ImportMap.Num())
	{
		new(ImportMap) FObjectImport(Import);
		++Summary.ImportCount;
	}
	VerifyImport(Index);
	unguard;
}

// When it is done again only the objects are made again.
TArray<UObject*> ULinkerLoad::AppendExports(const TArray<FObjectExport>& Exports, INT OrigExportCount)
{
	guard(ULinkerLoad::AppendExports);
	if (ExportMap.Num() == OrigExportCount)
		for (INT i = 0; i < Exports.Num(); ++i)
		{
			new(ExportMap) FObjectExport(Exports(i));
			AddToHash(Summary.ExportCount++);
		}
	TArray<UObject*> Objects;
	for (INT i = OrigExportCount; i < ExportMap.Num(); ++i)
	{
		UObject* const Object = CreateExport(i);
		check(Object);
		Objects.AddItem(Object);
	}
	return Objects;
	unguard;
}
