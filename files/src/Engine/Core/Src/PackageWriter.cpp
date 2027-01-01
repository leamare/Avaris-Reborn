// Package of SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
//
// Writes packages. What is used most comes first in the tables, so that its numbers are short in old formats.
#include "CorePrivate.h"
#include "ScriptTrust.h"

IMPLEMENT_CLASS(ULinkerSave);

/*-----------------------------------------------------------------------------
	The file.
-----------------------------------------------------------------------------*/

ULinkerSave::ULinkerSave(UObject* InParent, const TCHAR* InFilename)
:	ULinker(InParent, InFilename), Saver(GFileManager->CreateFileWriter(InFilename, 0, GThrow))
{
	if (!Saver)
		appThrowf(TEXT("%s"), LocalizeError(TEXT("OpenFailed"), TEXT("Core")));
	Summary.Tag = PACKAGE_FILE_TAG;
	Summary.SetFileVersions(PACKAGE_FILE_VERSION, PACKAGE_FILE_VERSION_LICENSEE);
	if (UPackage* Package = Cast<UPackage>(LinkerRoot))
		Summary.PackageFlags = Package->PackageFlags & ~PKG_FromServer;
	ArIsSaving = ArIsPersistent = 1;
	ArForEdit = GIsEditor;
	ArForClient = ArForServer = 1;
	ObjectIndices.AddZeroed(Objects.Num());
	NameIndices.AddZeroed(FName::GetMaxNames());
	Success = 1;
}

void ULinkerSave::Destroy()
{
	guard(ULinkerSave::Destroy);
	delete Saver;
	Saver = NULL;
	Super::Destroy();
	unguard;
}

FArchive& ULinkerSave::operator<<(FName& Name)
{
	INT Index = MapName(&Name);
	return *this << AR_INDEX(Index);
}

FArchive& ULinkerSave::operator<<(UObject*& Object)
{
	INT Index = MapObject(Object);
	return *this << AR_INDEX(Index);
}

/*-----------------------------------------------------------------------------
	What belongs into it.
-----------------------------------------------------------------------------*/

enum { RF_SaveMarks = RF_TagImp | RF_TagExp | RF_LoadForEdit | RF_LoadForClient | RF_LoadForServer };

// Who needs the object.
static void MarkUsers(UObject* Object)
{
	const DWORD Flags = Object->GetFlags();
	Object->SetFlags((Flags & RF_NotForEdit ? 0 : RF_LoadForEdit) | (Flags & RF_NotForClient ? 0 : RF_LoadForClient)
		| (Flags & RF_NotForServer ? 0 : RF_LoadForServer));
}

// Marks an object of the package and all others of it that it needs.
class FExportMarker : public FArchive
{
public:
	FExportMarker(UObject* InPackage) : Package(InPackage) { ArIsSaving = ArIsPersistent = 1; }

	FArchive& operator<<(UObject*& Object)
	{
		guard(FExportMarker<<UObject);
		if (!Object || !Object->IsIn(Package) || Object->GetFlags() & (RF_Transient | RF_TagExp))
			return *this;
		Object->SetFlags(RF_TagExp);
		MarkUsers(Object);
		UObject *Class = Object->GetClass(), *Outer = Object->GetOuter();
		*this << Class << Outer;
		Object->Serialize(*this);
		return *this;
		unguard;
	}

private:
	UObject* Package;
};

// Counts how often names and objects are used by an object of the package, and marks what is in other packages.
class FUseCounter : public FArchive
{
public:
	FUseCounter(ULinkerSave* InLinker, UObject* User) : Linker(InLinker), NameFlags(RF_TagExp | (User->GetFlags() & RF_LoadContextFlags))
	{
		ArIsSaving = ArIsPersistent = 1;
		User->Serialize(*this);
		UObject* Class = User->GetClass();
		*this << Class;
	}

	FArchive& operator<<(UObject*& Object)
	{
		guard(FUseCounter<<UObject);
		if (!Object || Object->IsPendingKill() || (Object->GetFlags() & (RF_Transient | RF_Public)) == RF_Transient)
			return *this;
		++Linker->ObjectIndices(Object->GetIndex());
		if (!(Object->GetFlags() & RF_TagExp))
		{
			Object->SetFlags(RF_TagImp);
			MarkUsers(Object);
			UObject* Outer = Object->GetOuter();
			*this << Outer;
		}
		return *this;
		unguard;
	}
	FArchive& operator<<(FName& Name)
	{
		Name.SetFlags(NameFlags);
		++Linker->NameIndices(Name.GetIndex());
		return *this;
	}

private:
	ULinkerSave*	Linker;
	DWORD			NameFlags;
};

// Says whether an object refers to another one.
class FReferenceSearch : public FArchive
{
public:
	FReferenceSearch(UObject* InWanted, UObject* User) : Found(0), Wanted(InWanted) { User->Serialize(*this); }

	FArchive& operator<<(UObject*& Object)
	{
		Found |= Object == Wanted;
		return *this;
	}
	UBOOL Found;

private:
	UObject* Wanted;
};

/*-----------------------------------------------------------------------------
	Writing, step by step.
-----------------------------------------------------------------------------*/

static ULinkerSave* GSortedLinker;		// Whose numbers the functions below compare. They are counts at that time.

static INT CDECL CompareNames(const void* A, const void* B)
{
	return GSortedLinker->MapName((FName*)B) - GSortedLinker->MapName((FName*)A);
}
static INT CDECL CompareImports(const void* A, const void* B)
{
	return GSortedLinker->MapObject(((FObjectImport*)B)->XObject) - GSortedLinker->MapObject(((FObjectImport*)A)->XObject);
}
static INT CDECL CompareExports(const void* A, const void* B)
{
	return GSortedLinker->MapObject(((FObjectExport*)B)->_Object) - GSortedLinker->MapObject(((FObjectExport*)A)->_Object);
}

class FPackageWriter
{
public:
	// Previous is an earlier version of the package. What it has keeps its number, so that both can play together.
	FPackageWriter(UObject* InPackage, ULinkerLoad* InPrevious, const TCHAR* Filename)
	:	Package(InPackage), Previous(InPrevious), Linker(new ULinkerSave(InPackage, Filename))
	{}
	~FPackageWriter()
	{
		delete Linker;
	}

	void Write(const TCHAR* Filename)
	{
		CountUses();
		MarkNames(Filename);
		WriteSummary();
		WriteNames();
		ListObjects();
		WriteObjects();
		WriteTables();
		if (!Linker->Saver->Close())
			appThrowf(TEXT("%s"), LocalizeError(TEXT("WriteFailed"), TEXT("Core")));
	}

private:
	UObject*		Package;
	ULinkerLoad*	Previous;
	ULinkerSave*	Linker;

	void CountUses()
	{
		guard(FPackageWriter::CountUses);
		for (FObjectIterator It; It; ++It)
			if (It->GetFlags() & RF_TagExp)
			{
				FUseCounter Counter(Linker, *It);
				if (It->IsIn(UObject::GetTransientPackage()))
					appErrorf(LocalizeError(TEXT("TransientImport"), TEXT("Core")), It->GetFullName());
			}
		unguard;
	}

	// The names of the objects themselves are for everybody.
	void MarkNames(const TCHAR* Filename)
	{
		guard(FPackageWriter::MarkNames);
		const DWORD ForAll = RF_TagExp | RF_LoadContextFlags;
		if (Previous)
			FName(NAME_None).SetFlags(ForAll);		// For the places of what is gone.
		for (FObjectIterator It; It; ++It)
		{
			if (!(It->GetFlags() & (RF_TagExp | RF_TagImp)))
				continue;
			It->GetFName().SetFlags(ForAll);
			if (It->GetOuter())
				It->GetOuter()->GetFName().SetFlags(ForAll);
			if (!(It->GetFlags() & RF_TagImp))
			{
				debugf(NAME_DevSave, TEXT("Saving %s"), It->GetFullName());
				continue;
			}
			check(It->GetClass()->GetOuter());
			It->GetClass()->GetFName().SetFlags(ForAll);
			It->GetClass()->GetOuter()->GetFName().SetFlags(ForAll);
			if (!(It->GetFlags() & RF_Public))
				RefusePrivate(*It, Filename);
		}
		unguard;
	}

	void RefusePrivate(UObject* Object, const TCHAR* Filename)
	{
		warnf(TEXT("Referencers of %s:"), Object->GetFullName());
		for (FObjectIterator It; It; ++It)
			if (FReferenceSearch(Object, *It).Found)
				warnf(TEXT("   %s"), It->GetFullName());
		appThrowf(LocalizeError(TEXT("FailedSavePrivate"), TEXT("Core")), Filename, Object->GetFullName());
	}

	// Has the right length already. It is written again at the end.
	void WriteSummary()
	{
		FPackageFileSummary& Summary = Linker->Summary;
		if (Previous)
		{
			debugf(TEXT("Conformal save, relative to: %s, Generation %i"), *Previous->Filename, Previous->Summary.Generations.Num() + 1);
			Summary.Guid = Previous->Summary.Guid;
			Summary.Generations = Previous->Summary.Generations;
		}
		else
			Summary.Guid = appCreateGuid();
		new(Summary.Generations) FGenerationInfo(0, 0);
		*Linker << Summary;
	}

	void WriteNames()
	{
		guard(FPackageWriter::WriteNames);
		TArray<FName>& Names = Linker->NameMap;
		TArray<BYTE> Listed;
		Listed.AddZeroed(FName::GetMaxNames());
		if (Previous)
			Names = Previous->NameMap;
		const INT Fixed = Names.Num();
		for (INT i = 0; i < Fixed; ++i)
			Listed(Names(i).GetIndex()) = 1;
		for (INT i = 0; i < FName::GetMaxNames(); ++i)
			if (FName::GetEntry(i) && FName::GetEntry(i)->Flags & RF_TagExp && !Listed(i))
				Names.AddItem(FName((EName)i));
		SortRest(Names, Fixed, CompareNames);

		Linker->Summary.NameOffset = Linker->Tell();
		Linker->Summary.NameCount = Names.Num();
		for (INT i = 0; i < Names.Num(); ++i)
		{
			*Linker << *FName::GetEntry(Names(i).GetIndex());
			Linker->NameIndices(Names(i).GetIndex()) = i;
		}
		unguard;
	}

	template <class T> void SortRest(TArray<T>& Items, INT Fixed, QSORT_COMPARE CompareItems)
	{
		GSortedLinker = Linker;
		if (Items.Num() > Fixed)
			appQsort(&Items(Fixed), Items.Num() - Fixed, sizeof(T), CompareItems);
	}

	static UObject* ObjectOf(const FObjectExport& Export)	{ return Export._Object; }
	static UObject* ObjectOf(const FObjectImport& Import)	{ return Import.XObject; }

	// Puts those the earlier version had to their old places. What is gone leaves an empty one.
	template <class T, class TName> INT KeepPlaces(TArray<T>& Items, INT Count, TName NameOf)
	{
		TMap<FString, INT> Places;
		for (INT i = 0; i < Items.Num(); ++i)
			Places.Set(ObjectOf(Items(i))->GetFullName(), i);
		TArray<BYTE> Used;
		Used.AddZeroed(Items.Num());
		TArray<T> Sorted;
		for (INT i = 0; i < Count; ++i)
		{
			const INT* const Place = Places.Find(NameOf(i));
			if (Place && !Used(*Place))
			{
				new(Sorted) T(Items(*Place));
				Used(*Place) = 1;
			}
			else
				new(Sorted) T(NULL);
		}
		for (INT i = 0; i < Items.Num(); ++i)
			if (!Used(i))
				new(Sorted) T(Items(i));
		Items = Sorted;
		return Count;
	}

	void ListObjects()
	{
		guard(FPackageWriter::ListObjects);
		TArray<FObjectImport>& Imports = Linker->ImportMap;
		TArray<FObjectExport>& Exports = Linker->ExportMap;
		for (FObjectIterator It; It; ++It)
		{
			if (It->GetFlags() & RF_TagImp)
				new(Imports) FObjectImport(*It);
			if (It->GetFlags() & RF_TagExp)
				new(Exports) FObjectExport(*It);
		}
		INT FixedImports = 0, FixedExports = 0;
		if (Previous)
		{
			const FString Root = Package->GetPathName();
			FixedImports = KeepPlaces(Imports, Previous->ImportMap.Num(), [&](INT i) { return Previous->GetImportFullName(i); });
			FixedExports = KeepPlaces(Exports, Previous->ExportMap.Num(), [&](INT i) { return Previous->GetExportFullName(i, *Root); });
		}
		SortRest(Imports, FixedImports, CompareImports);
		SortRest(Exports, FixedExports, CompareExports);
		Linker->Summary.ImportCount = Imports.Num();
		Linker->Summary.ExportCount = Exports.Num();

		// From now on these are the numbers in the file.
		for (INT i = 0; i < Exports.Num(); ++i)
			if (Exports(i)._Object)
				Linker->ObjectIndices(Exports(i)._Object->GetIndex()) = i + 1;
		for (INT i = 0; i < Imports.Num(); ++i)
			if (Imports(i).XObject)
				Linker->ObjectIndices(Imports(i).XObject->GetIndex()) = -i - 1;
		unguard;
	}

	void WriteObjects()
	{
		guard(FPackageWriter::WriteObjects);
		for (INT i = 0; i < Linker->ExportMap.Num(); ++i)
		{
			FObjectExport& Export = Linker->ExportMap(i);
			UObject* const Object = Export._Object;
			if (!Object)
				continue;
			if (!Object->IsA(UClass::StaticClass()))
			{
				Export.ClassIndex = Linker->MapObject(Object->GetClass());
				check(Export.ClassIndex != 0);
			}
			if (Object->IsA(UStruct::StaticClass()) && ((UStruct*)Object)->SuperField)
			{
				Export.SuperIndex = Linker->MapObject(((UStruct*)Object)->SuperField);
				check(Export.SuperIndex != 0);
			}
			if (Object->GetOuter() != Package)
			{
				Export.PackageIndex = Linker->MapObject(Object->GetOuter());
				check(Export.PackageIndex > 0);
			}
			Export.SerialOffset = Linker->Tell();
			Object->Serialize(*Linker);
			Export.SerialSize = Linker->Tell() - Export.SerialOffset;
		}
		unguard;
	}

	void WriteTables()
	{
		guard(FPackageWriter::WriteTables);
		FPackageFileSummary& Summary = Linker->Summary;
		Summary.ImportOffset = Linker->Tell();
		for (INT i = 0; i < Linker->ImportMap.Num(); ++i)
		{
			FObjectImport& Import = Linker->ImportMap(i);
			if (Import.XObject && Import.XObject->GetOuter())
			{
				Import.PackageIndex = Linker->MapObject(Import.XObject->GetOuter());
				check(Import.PackageIndex < 0);
			}
			*Linker << Import;
		}
		Summary.ExportOffset = Linker->Tell();
		for (INT i = 0; i < Linker->ExportMap.Num(); ++i)
			*Linker << Linker->ExportMap(i);

		GWarn->StatusUpdatef(0, 0, LocalizeProgress(TEXT("Closing"), TEXT("Core")));
		Summary.Generations.Last() = FGenerationInfo(Summary.ExportCount, Summary.NameCount);
		Linker->Seek(0);
		*Linker << Summary;
		unguard;
	}
};

/*-----------------------------------------------------------------------------
	Saving.
-----------------------------------------------------------------------------*/

// Writes Base with all it needs, and all objects of the package that have one of the flags. A file that is there already is
// only replaced when the new one is complete.
UBOOL UObject::SavePackage(UObject* InOuter, UObject* Base, DWORD TopLevelFlags, const TCHAR* Filename, FOutputDevice* Error, ULinkerLoad* Conform)
{
	guard(UObject::SavePackage);
	check(InOuter && Filename);
	const DOUBLE Start = appSeconds();
	if (UPackage* Package = Cast<UPackage>(InOuter))
		Package->PackageFlags |= PKG_AllowDownload;
	const FString Path = Filename;
	const INT Directory = Max(Max(Path.InStr(TEXT("/"), 1), Path.InStr(TEXT("\\"), 1)), Path.InStr(TEXT(":"), 1)) + 1;
	const FString Unfinished = Path.Left(Directory) + TEXT("Save.tmp");
	GWarn->StatusUpdatef(0, 0, LocalizeProgress(TEXT("Saving"), TEXT("Core")), Filename);

	// The file must not be open.
	ResetLoaders(InOuter, 0, 1);

	for (FObjectIterator It; It; ++It)
		It->ClearFlags(RF_SaveMarks);
	for (INT i = 0; i < FName::GetMaxNames(); ++i)
		if (FNameEntry* Entry = FName::GetEntry(i))
			Entry->Flags &= ~RF_SaveMarks;
	FExportMarker Marker(InOuter);
	Marker << Base;
	for (FObjectIterator It; It; ++It)
		if (It->GetFlags() & TopLevelFlags && It->IsIn(InOuter))
		{
			UObject* Object = *It;
			Marker << Object;
		}

	UBOOL Success = 0;
	try
	{
		FPackageWriter(InOuter, Conform, *Unfinished).Write(Filename);
		Success = 1;
	}
	catch (const TCHAR* Reason)
	{
		Error->Logf(NAME_Warning, TEXT("%s"), Reason);
	}
	debugf(NAME_Log, TEXT("Save=%f"), (appSeconds() - Start) * 1000.0);
	if (Success)
	{
		debugf(NAME_Log, TEXT("Moving '%s' to '%s'"), *Unfinished, Filename);
		if (!GFileManager->Move(Filename, *Unfinished))
		{
			warnf(LocalizeError(TEXT("SaveWarning"), TEXT("Core")), Filename);
			Success = 0;
		}
	}
	if (!Success)
		GFileManager->Delete(*Unfinished);
	return Success;
	unguard;
}
