// Started from the network code of OpenUT2k4 (Net/UE2NetPackageMap.cpp, commit a3e35ed), MIT License,
// Copyright (c) 2026 OpenUT2k4 contributors. It was changed and completed here for the objects of this engine.
//
// All objects of the common packages are numbered in a row, package by package, and so are the names.
#include "CorePrivate.h"

IMPLEMENT_CLASS(UPackageMap);

/*-----------------------------------------------------------------------------
	Packages and classes.
-----------------------------------------------------------------------------*/

FPackageInfo::FPackageInfo(ULinkerLoad* InLinker)
:	Linker(InLinker)
,	Parent(NULL)
,	Guid(0, 0, 0, 0)
,	FileSize(0)
,	DownloadSize(0)
,	ObjectBase(INDEX_NONE)
,	ObjectCount(INDEX_NONE)
,	NameBase(INDEX_NONE)
,	NameCount(INDEX_NONE)
,	LocalGeneration(0)
,	RemoteGeneration(0)
,	PackageFlags(0)
{
	if (!Linker)
		return;
	Parent = Linker->LinkerRoot;
	Guid = Linker->Summary.Guid;
	PackageFlags = Linker->Summary.PackageFlags;
	FileSize = DownloadSize = Linker->Loader->TotalSize();
	if (PackageFlags & PKG_AllowDownload)
		URL = *Linker->Filename;
}

FClassNetCache::FClassNetCache(UPackageMap& Map, UClass* InClass, FClassNetCache* InSuper)
:	Class(InClass)
,	Super(InSuper)
,	FieldsBase(InSuper ? InSuper->GetMaxIndex() : 0)
,	RepConditionCount(InSuper ? InSuper->RepConditionCount : 0)
{
	if (Super)
		RepProperties = Super->RepProperties;

	for (INT i = 0; i < Class->NetFields.Num(); ++i)
	{
		UField* Field = Class->NetFields(i);
		if (Map.ObjectToIndex(Field) == INDEX_NONE)
			continue;
		FFieldNetCache Cache = { Field, GetMaxIndex(), INDEX_NONE };
		UProperty* Property = Cast<UProperty>(Field);
		if (Property && (Property->RepOwner == Property || Map.ObjectToIndex(Property->RepOwner) == INDEX_NONE))
			Cache.ConditionIndex = RepConditionCount++;
		Fields.AddItem(Cache);
	}

	// From here on the fields stay where they are in memory.
	for (INT i = 0; i < Fields.Num(); ++i)
		ByField.Set(Fields(i).Field, &Fields(i));
	for (INT i = 0; i < Fields.Num(); ++i)
	{
		UProperty* Property = Cast<UProperty>(Fields(i).Field);
		if (!Property)
			continue;
		if (Fields(i).ConditionIndex == INDEX_NONE)
		{
			const FFieldNetCache* Owner = GetFromField(Property->RepOwner);
			Fields(i).ConditionIndex = Owner ? Owner->ConditionIndex : RepConditionCount++;
		}
		if (!(Property->GetOwnerClass()->ClassFlags & CLASS_NativeReplication))
			RepProperties.AddItem(&Fields(i));
	}
}

FFieldNetCache* FClassNetCache::GetFromField(UObject* Field)
{
	for (FClassNetCache* Cache = this; Cache; Cache = Cache->Super)
		if (FFieldNetCache* Found = Cache->ByField.FindRef(Field))
			return Found;
	return NULL;
}

FFieldNetCache* FClassNetCache::GetFromIndex(INT Index)
{
	if (Index < 0 || Index >= GetMaxIndex())
		return NULL;
	FClassNetCache* Cache = this;
	while (Index < Cache->FieldsBase)
		Cache = Cache->Super;
	return &Cache->Fields(Index - Cache->FieldsBase);
}

/*-----------------------------------------------------------------------------
	Tables. All connections of a server normally use the ones of its driver.
-----------------------------------------------------------------------------*/

struct FTables
{
	INT								Users;
	TArray<FPackageInfo>			Packages;
	TMap<UObject*, INT>				PackageOfLinker;
	TArray<INT>						NumberOfName;		// By the index the name has here.
	TMap<UObject*, FClassNetCache*>	Classes;

	FTables() : Users(0) {}
	~FTables()
	{
		for (TMap<UObject*, FClassNetCache*>::TIterator It(Classes); It; ++It)
			delete It.Value();
	}
};

UPackageMap::UPackageMap()
:	List(NULL)
,	MaxObjectIndex(0)
,	MaxNameIndex(0)
,	Tables(NULL)
{
	Use(new FTables);
}

void UPackageMap::Use(FTables* NewTables)
{
	if (NewTables)
		++NewTables->Users;
	if (Tables && --Tables->Users == 0)
		delete Tables;
	Tables = NewTables;
	List = Tables ? &Tables->Packages : NULL;
}

// Whoever wants to change the lists must not change them for the others.
void UPackageMap::Unshare()
{
	if (Tables->Users == 1)
		return;
	FTables* Own = new FTables;
	Own->Packages = Tables->Packages;
	Own->PackageOfLinker = Tables->PackageOfLinker;
	Own->NumberOfName = Tables->NumberOfName;
	Use(Own);
}

void UPackageMap::Destroy()
{
	Super::Destroy();
	Use(NULL);
}

void UPackageMap::Serialize(FArchive& Ar)
{
	Super::Serialize(Ar);
	if (!Tables)
		return;
	for (INT i = 0; i < Tables->Packages.Num(); ++i)
		Ar << Tables->Packages(i).Parent << Tables->Packages(i).Linker;
	for (TMap<UObject*, FClassNetCache*>::TIterator It(Tables->Classes); It; ++It)
		Ar << It.Value()->Class;
}

/*-----------------------------------------------------------------------------
	The list of packages.
-----------------------------------------------------------------------------*/

INT UPackageMap::AddLinker(ULinkerLoad* Linker)
{
	if (Linker->Summary.PackageFlags & PKG_ServerSideOnly)
		return INDEX_NONE;
	for (INT i = 0; i < List->Num(); ++i)
		if ((*List)(i).Parent == Linker->LinkerRoot)
			return i;

	Unshare();
	const INT Added = List->Num();
	new(*List) FPackageInfo(Linker);

	for (INT i = 0; i < Linker->ImportMap.Num(); ++i)
	{
		const FObjectImport& Import = Linker->ImportMap(i);
		if (Import.ClassName != NAME_Package || Import.PackageIndex != 0)
			continue;
		for (INT j = 0; j < GLoading.Linkers.Num(); ++j)
			if (GLoading.Linkers(j)->LinkerRoot->GetFName() == Import.ObjectName)
				AddLinker(GLoading.Linkers(j));
	}
	return Added;
}

UBOOL UPackageMap::SupportsPackage(UObject* Package)
{
	for (INT i = 0; i < List->Num(); ++i)
		if ((*List)(i).Parent == Package)
			return 1;
	return 0;
}

void UPackageMap::Copy(UPackageMap* Other)
{
	Use(Other->Tables);
	MaxObjectIndex = Other->MaxObjectIndex;
	MaxNameIndex = Other->MaxNameIndex;
}

void UPackageMap::CopyLinkers(UPackageMap* Other)
{
	for (INT i = 0; i < Other->List->Num(); ++i)
		if (ULinkerLoad* Linker = (*Other->List)(i).Linker)
			AddLinker(Linker);
	Compute();
}

INT UPackageMap::FindPackage(const FGuid& Guid) const
{
	for (INT i = 0; i < List->Num(); ++i)
		if ((*List)(i).Guid == Guid)
			return i;
	return INDEX_NONE;
}

void UPackageMap::SetRemoteGeneration(FGuid Guid, INT Generation)
{
	const INT Found = FindPackage(Guid);
	if (Found == INDEX_NONE || Generation <= 0 || (*List)(Found).RemoteGeneration == Generation)
		return;
	Unshare();
	(*List)(Found).RemoteGeneration = Generation;
	Compute();
}

void UPackageMap::RemovePackage(FGuid Guid)
{
	const INT Found = FindPackage(Guid);
	if (Found == INDEX_NONE)
		return;
	Unshare();
	List->Remove(Found);
	Compute();
}

/*-----------------------------------------------------------------------------
	Numbers.
-----------------------------------------------------------------------------*/

void UPackageMap::Compute()
{
	// Shared tables have their numbers already.
	if (Tables->Users > 1)
		return;

	MaxObjectIndex = MaxNameIndex = 0;
	Tables->PackageOfLinker.Empty();
	Tables->NumberOfName.Empty(FName::GetMaxNames());
	for (INT i = 0; i < FName::GetMaxNames(); ++i)
		Tables->NumberOfName.AddItem(INDEX_NONE);

	for (INT i = 0; i < List->Num(); ++i)
	{
		FPackageInfo& Info = (*List)(i);
		check(Info.Linker);
		const TArray<FGenerationInfo>& Generations = Info.Linker->Summary.Generations;
		Info.ObjectBase = MaxObjectIndex;
		Info.ObjectCount = Info.Linker->ExportMap.Num();
		Info.NameBase = MaxNameIndex;
		Info.NameCount = Info.Linker->NameMap.Num();
		Info.LocalGeneration = Generations.Num();
		if (Info.RemoteGeneration <= 0)
			Info.RemoteGeneration = Info.LocalGeneration;
		if (Info.RemoteGeneration < Info.LocalGeneration)
		{
			// New objects and names are added at the end, so an older package knows the first ones.
			const FGenerationInfo& Common = Generations(Info.RemoteGeneration - 1);
			Info.ObjectCount = Clamp(Common.ExportCount, 0, Info.ObjectCount);
			Info.NameCount = Clamp(Common.NameCount, 0, Info.NameCount);
		}
		MaxObjectIndex += Info.ObjectCount;
		MaxNameIndex += Info.NameCount;

		Tables->PackageOfLinker.Set(Info.Linker, i);
		for (INT j = 0; j < Info.NameCount; ++j)
		{
			INT& Number = Tables->NumberOfName(Info.Linker->NameMap(j).GetIndex());
			if (Number == INDEX_NONE)
				Number = Info.NameBase + j;
		}
	}
}

// The package that holds a number below the maximum. Empty packages start where the next one does.
static FPackageInfo& PackageOfNumber(TArray<FPackageInfo>& Packages, INT Number, INT FPackageInfo::*Base)
{
	INT First = 0, End = Packages.Num();
	while (End - First > 1)
	{
		const INT Middle = (First + End) / 2;
		if (Packages(Middle).*Base <= Number)
			First = Middle;
		else
			End = Middle;
	}
	return Packages(First);
}

INT UPackageMap::ObjectToIndex(UObject* Object)
{
	if (!Object || !Object->GetLinker() || Object->_LinkerIndex == INDEX_NONE)
		return INDEX_NONE;
	const INT* Package = Tables->PackageOfLinker.Find(Object->GetLinker());
	if (!Package)
		return INDEX_NONE;
	const FPackageInfo& Info = (*List)(*Package);
	return Object->_LinkerIndex < Info.ObjectCount ? Info.ObjectBase + (INT)Object->_LinkerIndex : INDEX_NONE;
}

UObject* UPackageMap::IndexToObject(INT Index, UBOOL Load)
{
	if (Index < 0 || (DWORD)Index >= MaxObjectIndex)
		return NULL;
	const FPackageInfo& Info = PackageOfNumber(*List, Index, &FPackageInfo::ObjectBase);
	const INT Export = Index - Info.ObjectBase;
	UObject* Object = Info.Linker->ExportMap(Export)._Object;
	if (!Object && Load)
	{
		BeginLoad();
		Object = Info.Linker->CreateExport(Export);
		EndLoad();
	}
	return Object;
}

FClassNetCache* UPackageMap::GetClassNetCache(UClass* Class)
{
	if (FClassNetCache* Known = Tables->Classes.FindRef(Class))
		return Known;
	if (ObjectToIndex(Class) == INDEX_NONE)
		return NULL;
	UClass* SuperClass = Class->GetSuperClass();
	FClassNetCache* SuperCache = SuperClass ? GetClassNetCache(SuperClass) : NULL;
	return Tables->Classes.Set(Class, new FClassNetCache(*this, Class, SuperCache));
}

UBOOL UPackageMap::SerializeName(FArchive& Ar, FName& Name)
{
	// The number after the last one stands for None and for names that the other side does not know.
	DWORD Number = MaxNameIndex;
	if (Ar.IsLoading())
	{
		Ar.SerializeInt(Number, MaxNameIndex + 1);
		Name = NAME_None;
		if (Number < MaxNameIndex && !Ar.IsError())
		{
			const FPackageInfo& Info = PackageOfNumber(*List, Number, &FPackageInfo::NameBase);
			Name = Info.Linker->NameMap(Number - Info.NameBase);
		}
		return 1;
	}

	const INT Index = Name.GetIndex();
	if (Index < Tables->NumberOfName.Num() && Tables->NumberOfName(Index) != INDEX_NONE)
		Number = Tables->NumberOfName(Index);
	Ar.SerializeInt(Number, MaxNameIndex + 1);
	return Number != MaxNameIndex;
}

// Which objects can be sent depends on the connection, so only the map of a connection knows.
UBOOL UPackageMap::CanSerializeObject(UObject* Object)
{
	appErrorf(TEXT("%s has no connection to send objects to"), GetFullName());
	return 0;
}

UBOOL UPackageMap::SerializeObject(FArchive& Ar, UClass* Class, UObject*& Object)
{
	return CanSerializeObject(Object);
}
