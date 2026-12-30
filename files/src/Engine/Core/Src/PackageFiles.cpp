// Package of SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
//
// The tables in files with packages.
#include "CorePrivate.h"

IMPLEMENT_CLASS(ULinker);

enum
{
	VERSION_Generations		= 68,	// Before it, a list of ids said which versions fit together.
	VERSION_ShortReferences	= 150,	// Tables have 16 bits for the number of an object.
};

/*-----------------------------------------------------------------------------
	Entries of the tables.
-----------------------------------------------------------------------------*/

// The number of an object, in the size that newer files have for it.
static void SerializeShort(FArchive& Ar, INT& Reference)
{
	SWORD Short = Reference;
	if (Ar.IsSaving() && Short != Reference)
		appThrowf(TEXT("The package has more objects than its format allows"));
	Ar << Short;
	Reference = Short;
}

// The class and the base of an object are written in full, but the upper half means nothing in newer files.
static void SerializeLong(FArchive& Ar, INT& Reference)
{
	Ar << AR_INDEX(Reference);
	if (Ar.IsLoading() && Ar.Ver() >= VERSION_ShortReferences)
		Reference = (SWORD)Reference;
}

static void SerializeOuter(FArchive& Ar, INT& Reference)
{
	if (Ar.Ver() >= VERSION_ShortReferences)
		SerializeShort(Ar, Reference);
	else
		Ar << Reference;
}

FObjectExport::FObjectExport(UObject* Object)
:	ClassIndex(0), SuperIndex(0), PackageIndex(0), ObjectName(NAME_None), ObjectFlags(0), SerialSize(0), SerialOffset(0),
	_Object(Object), _iHashNext(INDEX_NONE)
{
	if (Object)
	{
		ObjectName = Object->GetFName();
		ObjectFlags = Object->GetFlags() & RF_Load;
	}
}

FArchive& operator<<(FArchive& Ar, FObjectExport& Export)
{
	guard(FObjectExport<<);
	SerializeLong(Ar, Export.ClassIndex);
	SerializeLong(Ar, Export.SuperIndex);
	SerializeOuter(Ar, Export.PackageIndex);
	Ar << Export.ObjectName << Export.ObjectFlags << AR_INDEX(Export.SerialSize);
	if (Export.SerialSize)
		Ar << AR_INDEX(Export.SerialOffset);
	return Ar;
	unguard;
}

FObjectImport::FObjectImport(UObject* Object)
:	ClassPackage(NAME_None), ClassName(NAME_None), PackageIndex(0), ObjectName(NAME_None), SourceLinker(NULL),
	SourceIndex(INDEX_NONE), XObject(Object)
{
	if (Object)
	{
		ClassPackage = Object->GetClass()->GetOuter()->GetFName();
		ClassName = Object->GetClass()->GetFName();
		ObjectName = Object->GetFName();
	}
}

FArchive& operator<<(FArchive& Ar, FObjectImport& Import)
{
	guard(FObjectImport<<);
	Ar << Import.ClassPackage << Import.ClassName;
	SerializeOuter(Ar, Import.PackageIndex);
	return Ar << Import.ObjectName;
	unguard;
}

/*-----------------------------------------------------------------------------
	The beginning of the file.
-----------------------------------------------------------------------------*/

FArchive& operator<<(FArchive& Ar, FGenerationInfo& Info)
{
	return Ar << Info.ExportCount << Info.NameCount;
}

FPackageFileSummary::FPackageFileSummary()
:	Tag(0), PackageFlags(0), NameCount(0), NameOffset(0), ExportCount(0), ExportOffset(0), ImportCount(0), ImportOffset(0),
	Guid(0, 0, 0, 0), FileVersion(0), LicenseeVersion(0)
{}

// Of a file with another tag nothing else is read.
FArchive& operator<<(FArchive& Ar, FPackageFileSummary& Summary)
{
	guard(FPackageFileSummary<<);
	Ar << Summary.Tag;
	if (Ar.IsLoading() && Summary.Tag != PACKAGE_FILE_TAG)
		return Ar;
	Ar << Summary.FileVersion << Summary.LicenseeVersion << Summary.PackageFlags;
	Ar << Summary.NameCount << Summary.NameOffset;
	Ar << Summary.ExportCount << Summary.ExportOffset;
	Ar << Summary.ImportCount << Summary.ImportOffset;

	TArray<FGenerationInfo>& Generations = Summary.Generations;
	if (Summary.FileVersion >= VERSION_Generations)
	{
		INT Count = Generations.Num();
		Ar << Summary.Guid << Count;
		if (Ar.IsLoading())
			Generations.Empty();
		for (INT i = 0; i < Count && !Ar.IsError(); ++i)
		{
			if (Ar.IsLoading())
				new(Generations) FGenerationInfo(0, 0);
			Ar << Generations(i);
		}
	}
	else
	{
		// The last id is the one of this version.
		INT Count = 0, Offset = 0;
		Ar << Count << Offset;
		const INT Position = Ar.Tell();
		if (Count > 0)
			Ar.Seek(Offset);
		for (INT i = 0; i < Count && !Ar.IsError(); ++i)
			Ar << Summary.Guid;
		Ar.Seek(Position);
		if (Ar.IsLoading())
		{
			Generations.Empty();
			new(Generations) FGenerationInfo(Summary.ExportCount, Summary.NameCount);
		}
	}
	return Ar;
	unguard;
}

/*-----------------------------------------------------------------------------
	All tables of a file.
-----------------------------------------------------------------------------*/

ULinker::ULinker(UObject* InRoot, const TCHAR* InFilename)
:	LinkerRoot(InRoot), Success(0), Filename(InFilename), _ContextFlags(0)
{
	check(LinkerRoot);
	if (GIsEditor)
		_ContextFlags |= RF_LoadForEdit;
	if (GIsClient)
		_ContextFlags |= RF_LoadForClient;
	if (GIsServer)
		_ContextFlags |= RF_LoadForServer;
}

// Keeps the names, the package and the files it depends on. The objects in the tables are not kept.
void ULinker::Serialize(FArchive& Ar)
{
	guard(ULinker::Serialize);
	Super::Serialize(Ar);
	ImportMap.CountBytes(Ar);
	ExportMap.CountBytes(Ar);
	Ar << NameMap << LinkerRoot;
	for (INT i = 0; i < ExportMap.Num(); ++i)
		Ar << ExportMap(i).ObjectName;
	for (INT i = 0; i < ImportMap.Num(); ++i)
		Ar << ImportMap(i).SourceLinker << ImportMap(i).ClassPackage << ImportMap(i).ClassName;
	unguard;
}

FString ULinker::GetImportFullName(INT Index)
{
	guard(ULinker::GetImportFullName);
	const FObjectImport* Import = &ImportMap(Index);
	const FName ClassName = Import->ClassName;
	FString Path = *Import->ObjectName;
	while (Import->PackageIndex < 0)
	{
		Import = &ImportMap(-Import->PackageIndex - 1);
		Path = FString(*Import->ObjectName) + TEXT(".") + Path;
	}
	return FString(*ClassName) + TEXT(" ") + Path;
	unguard;
}

FString ULinker::GetExportFullName(INT Index, const TCHAR* FakeRoot)
{
	guard(ULinker::GetExportFullName);
	const FObjectExport* Export = &ExportMap(Index);
	const INT Class = Export->ClassIndex;
	const FName ClassName = Class > 0 ? ExportMap(Class - 1).ObjectName : Class < 0 ? ImportMap(-Class - 1).ObjectName : FName(NAME_Class);
	FString Path = *Export->ObjectName;
	while (Export->PackageIndex > 0)
	{
		Export = &ExportMap(Export->PackageIndex - 1);
		Path = FString(*Export->ObjectName) + TEXT(".") + Path;
	}
	return FString(*ClassName) + TEXT(" ") + (FakeRoot ? FakeRoot : LinkerRoot->GetPathName()) + TEXT(".") + Path;
	unguard;
}

FName ULinker::IndexToName(INT Index)
{
	if (!NameMap.IsValidIndex(Index))
		appErrorf(TEXT("Bad name index %i/%i in '%s'"), Index, NameMap.Num(), *Filename);
	return NameMap(Index);
}

void ULinker::CheckReference(INT Index)
{
	if (Index > 0 && !ExportMap.IsValidIndex(Index - 1))
		appErrorf(LocalizeError(TEXT("ExportIndex"), TEXT("Core")), Index - 1, ExportMap.Num());
	if (Index < 0 && !ImportMap.IsValidIndex(-Index - 1))
		appErrorf(LocalizeError(TEXT("ImportIndex"), TEXT("Core")), -Index - 1, ImportMap.Num());
}

UObject* ULinker::IndexToObject(INT Index)
{
	CheckReference(Index);
	return Index > 0 ? ExportMap(Index - 1)._Object : Index < 0 ? ImportMap(-Index - 1).XObject : NULL;
}
