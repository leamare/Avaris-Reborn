// Textures, meshes, prefabs and groups of actors for the windows of the editor.
#include "AssetTools.h"
#include "Sorting.h"

#include <algorithm>
#include <filesystem>
#include <functional>
#include <map>
#include <set>
#include <string>

namespace
{

// Packages of which everything is in memory.
TArray<UPackage*> Complete;

UBOOL IsReal(UObject* Object)
{
	return Object && !Object->IsPendingKill() && !(Object->GetFlags() & RF_Transient);
}

UPackage* MakePlace(const TCHAR* Package, const TCHAR* Group)
{
	UPackage* Place = UObject::CreatePackage(NULL, Package);
	TArray<FString> Parts;
	FString(Group).ParseIntoArray(TEXT("."), &Parts);
	for (INT Index = 0; Index < Parts.Num(); ++Index)
		if (Parts(Index).Len())
			Place = UObject::CreatePackage(Place, *Parts(Index));
	return Place;
}

// Reads the tables of a package and none of its objects, so no linker stays behind.
class FTableReader : public FArchive
{
public:
	FArchive* const File;
	TArray<FName> Names;

	explicit FTableReader(FArchive* InFile) : File(InFile) { ArIsLoading = ArIsPersistent = 1; }
	~FTableReader() { delete File; }
	void Serialize(void* Data, INT Length) { File->Serialize(Data, Length); }
	void Seek(INT Position) { File->Seek(Position); }
	INT TotalSize() { return File->TotalSize(); }
	FArchive& operator<<(FName& Name)
	{
		INT Index = 0;
		*File << AR_INDEX(Index);
		Name = Index >= 0 && Index < Names.Num() ? Names(Index) : FName(NAME_None);
		return *this;
	}
	void SetVersions(INT Version, INT Licensee)
	{
		ArVer = Version;
		ArLicenseeVer = Licensee;
		File->SetVer(Version);
		File->SetLicenseeVer(Licensee);
	}
	// Every entry takes some bytes, so a damaged file cannot ask for more than it has.
	UBOOL Holds(INT Count, INT Offset) { return Count >= 0 && Offset >= 0 && Offset <= TotalSize() && Count <= TotalSize() - Offset; }
};

std::vector<FString> ReadGroups(const TCHAR* Path, UClass* Class)
{
	std::vector<FString> Result;
	FArchive* const File = GFileManager->CreateFileReader(Path);
	if (!File)
		return Result;
	FTableReader Reader(File);
	FPackageFileSummary Summary;
	Reader << Summary;
	if (Summary.Tag != PACKAGE_FILE_TAG || !Reader.Holds(Summary.NameCount, Summary.NameOffset) ||
		!Reader.Holds(Summary.ImportCount, Summary.ImportOffset) || !Reader.Holds(Summary.ExportCount, Summary.ExportOffset))
		return Result;
	Reader.SetVersions(Summary.GetFileVersion(), Summary.GetFileVersionLicensee());
	Reader.Seek(Summary.NameOffset);
	for (INT Index = 0; Index < Summary.NameCount; ++Index)
	{
		FNameEntry Entry;
		Reader << Entry;
		Reader.Names.AddItem(FName(Entry.GetName()));
	}
	TArray<FObjectImport> Imports;
	Reader.Seek(Summary.ImportOffset);
	for (INT Index = 0; Index < Summary.ImportCount; ++Index)
		Reader << *new(Imports) FObjectImport;
	TArray<FObjectExport> Exports;
	Reader.Seek(Summary.ExportOffset);
	for (INT Index = 0; Index < Summary.ExportCount; ++Index)
		Reader << *new(Exports) FObjectExport;
	for (INT Index = 0; Index < Exports.Num(); ++Index)
	{
		const INT Kind = -Exports(Index).ClassIndex - 1;
		if (Kind < 0 || Kind >= Imports.Num())
			continue;
		UClass* const Found = FindObject<UClass>(ANY_PACKAGE, *Imports(Kind).ObjectName);
		if (!Found || !Found->IsChildOf(Class))
			continue;
		FString Group;
		INT Outer = Exports(Index).PackageIndex;
		for (INT Depth = 0; Outer > 0 && Outer <= Exports.Num() && Depth < 16; ++Depth, Outer = Exports(Outer - 1).PackageIndex)
			Group = Group.Len() ? FString(*Exports(Outer - 1).ObjectName) + TEXT(".") + Group : FString(*Exports(Outer - 1).ObjectName);
		if (Group.Len() && std::find(Result.begin(), Result.end(), Group) == Result.end())
			Result.push_back(Group);
	}
	return Result;
}

}

std::vector<FString> FindFileGroups(const TCHAR* Path, UClass* Class)
{
	guard(FindFileGroups);
	// Asked again after every change, so a file is read once until it is written.
	struct FKnown
	{
		std::filesystem::file_time_type Written;
		std::vector<FString> Groups;
	};
	static std::map<std::pair<std::string, UClass*>, FKnown> Known;
	std::error_code Failed;
	const auto Written = std::filesystem::last_write_time(Path, Failed);
	const auto Place = Known.try_emplace(std::make_pair(std::string(Path), Class));
	if (Place.second || Failed || Place.first->second.Written != Written)
		Place.first->second = { Written, ReadGroups(Path, Class) };
	return Place.first->second.Groups;
	unguard;
}

/*-----------------------------------------------------------------------------
	Packages.
-----------------------------------------------------------------------------*/

std::vector<FAssetFile> FindAssetFiles(const TCHAR* Extension)
{
	guard(FindAssetFiles);
	std::vector<FAssetFile> Result;
	const FString Pattern = FString(TEXT("*.")) + Extension;
	for (INT Index = 0; Index < GSys->Paths.Num(); ++Index)
	{
		const FString& Path = GSys->Paths(Index);
		if (appStricmp(*Path.Right(Pattern.Len()), *Pattern))
			continue;
		const TArray<FString> Files = GFileManager->FindFiles(*Path, 1, 0);
		for (INT File = 0; File < Files.Num(); ++File)
		{
			FAssetFile Found;
			Found.Name = Files(File).LeftChop(appStrlen(Extension) + 1);
			Found.Path = Path.LeftChop(Pattern.Len()) + Files(File);
			Result.push_back(Found);
		}
	}
	std::sort(Result.begin(), Result.end(), [](const FAssetFile& A, const FAssetFile& B) { return appStricmp(*A.Name, *B.Name) < 0; });
	return Result;
	unguard;
}

UPackage* GetAssetPackage(const UObject* Asset)
{
	UObject* Result = (UObject*)Asset;
	while (Result->GetOuter())
		Result = Result->GetOuter();
	return Cast<UPackage>(Result);
}

FString GetAssetGroup(const UObject* Asset)
{
	FString Result;
	for (const UObject* Outer = Asset->GetOuter(); Outer && Outer->GetOuter(); Outer = Outer->GetOuter())
		Result = Result.Len() ? FString(Outer->GetName()) + TEXT(".") + Result : FString(Outer->GetName());
	return Result;
}

std::vector<UObject*> FindAssets(UClass* Class)
{
	guard(FindAssets);
	struct FEntry
	{
		UObject*	Object;
		std::string	Package, Path;
	};
	std::vector<FEntry> Entries;
	const auto Lower = [](const TCHAR* Text)
	{
		std::string Result = Text;
		for (char& Letter : Result)
			Letter = appToLower(Letter);
		return Result;
	};
	for (FObjectIterator It(Class); It; ++It)
	{
		UPackage* const Package = GetAssetPackage(*It);
		if (IsReal(*It) && Package && Package != UObject::GetTransientPackage() && !It->IsA(ULevel::StaticClass()))
			Entries.push_back({ *It, Lower(Package->GetName()), Lower(It->GetPathName(Package)) });
	}
	std::sort(Entries.begin(), Entries.end(), [](const FEntry& A, const FEntry& B)
	{
		return A.Package != B.Package ? A.Package < B.Package : A.Path < B.Path;
	});
	std::vector<UObject*> Result;
	for (const FEntry& Entry : Entries)
		Result.push_back(Entry.Object);
	return Result;
	unguard;
}

UPackage* LoadAssetPackage(const TCHAR* Path)
{
	guard(LoadAssetPackage);
	GWarn->BeginSlowTask(*FString::Printf(TEXT("Loading %s"), Path), 1);
	UPackage* const Package = Cast<UPackage>(UObject::LoadPackage(NULL, Path, LOAD_NoWarn));
	GWarn->EndSlowTask();
	if (Package)
		Complete.AddUniqueItem(Package);
	else
		debugf(NAME_Error, TEXT("%s cannot be loaded"), Path);
	return Package;
	unguard;
}

FString FindAssetPath(const UPackage* Package)
{
	TCHAR Path[256];
	return appFindPackageFile(Package->GetName(), NULL, Path) ? FString(Path) : FString();
}

void LoadRest(UPackage* Package)
{
	guard(LoadRest);
	if (!Package || Complete.FindItemIndex(Package) != INDEX_NONE || Package == GUnrealEd->Level->GetOuter())
		return;
	const FString Path = FindAssetPath(Package);
	if (Path.Len())
		LoadAssetPackage(*Path);
	Complete.AddUniqueItem(Package);
	unguard;
}

void MarkChanged(UObject* Asset)
{
	if (UPackage* const Package = GetAssetPackage(Asset))
		Package->bDirty = 1;
}

// A package cannot name something in the map.
class FMapReferences : public FArchive
{
public:
	const UObject*	Map;
	const UObject*	Found = NULL;

	FMapReferences(UObject* InMap) : Map(InMap) {}
	FArchive& operator<<(UObject*& Object)
	{
		if (Object && Object->IsIn((UObject*)Map))
			Found = Object;
		return *this;
	}
};

UBOOL SaveAssetPackage(UPackage* Package, const TCHAR* Path)
{
	guard(SaveAssetPackage);
	LoadRest(Package);
	FMapReferences References(GUnrealEd->Level->GetOuter());
	for (FObjectIterator It; It; ++It)
	{
		if (!It->IsIn(Package) || !IsReal(*It))
			continue;
		It->Serialize(References);
		if (References.Found)
		{
			debugf(NAME_Error, TEXT("%s was not saved: %s uses %s, which is in the map"), Path, It->GetPathName(), *FString(References.Found->GetPathName()));
			return 0;
		}
	}
	for (FObjectIterator It; It; ++It)
		It->ClearFlags(RF_TagImp | RF_TagExp);
	// The old file is there until the new one is complete.
	const FString Unfinished = FString(Path) + TEXT(".tmp");
	const INT Folder = Max(Unfinished.InStr(TEXT("/"), 1), Unfinished.InStr(TEXT("\\"), 1));
	if (Folder > 0)
		GFileManager->MakeDirectory(*Unfinished.Left(Folder), 1);
	GWarn->BeginSlowTask(*FString::Printf(TEXT("Saving %s"), Path), 1);
	UBOOL bSaved = UObject::SavePackage(Package, NULL, RF_Standalone, *Unfinished, GWarn);
	if (bSaved)
	{
		UObject::ResetLoaders(Package, 0, 1);
		bSaved = GFileManager->Move(Path, *Unfinished);
	}
	GWarn->EndSlowTask();
	if (!bSaved)
	{
		GFileManager->Delete(*Unfinished);
		debugf(NAME_Error, TEXT("%s was not saved. It may be write protected"), Path);
		return 0;
	}
	Package->bDirty = 0;
	debugf(TEXT("Saved %s"), Path);
	return 1;
	unguard;
}

/*-----------------------------------------------------------------------------
	One asset.
-----------------------------------------------------------------------------*/

static UBOOL IsNameFree(UObject* Place, const TCHAR* Name, const UObject* Except = NULL)
{
	const UObject* const Other = UObject::StaticFindObject(NULL, Place, Name);
	if (!Other || Other == Except)
		return 1;
	debugf(NAME_Error, TEXT("There is %s already"), Other->GetFullName());
	return 0;
}

UBOOL RenameAsset(UObject* Asset, const TCHAR* Package, const TCHAR* Group, const TCHAR* Name)
{
	guard(RenameAsset);
	LoadRest(GetAssetPackage(Asset));
	UPackage* const Place = MakePlace(Package, Group);
	LoadRest(GetAssetPackage(Place));
	if (!IsNameFree(Place, Name, Asset))
		return 0;
	MarkChanged(Asset);
	Asset->Rename(Name, Place);
	Asset->SetFlags(RF_Public | RF_Standalone);
	MarkChanged(Asset);
	return 1;
	unguard;
}

// Names and objects stay as they are in memory.
class FCopyWriter : public FBufferWriter
{
public:
	FCopyWriter(TArray<BYTE>& Bytes) : FBufferWriter(Bytes)			{ ArIsTrans = 1; }
	FArchive& operator<<(FName& Name) override						{ Serialize(&Name, sizeof(Name)); return *this; }
	FArchive& operator<<(UObject*& Object) override					{ Serialize(&Object, sizeof(Object)); return *this; }
	using FArchive::operator<<;
};

class FCopyReader : public FBufferReader
{
public:
	FCopyReader(const TArray<BYTE>& Bytes) : FBufferReader(Bytes)	{}
	FArchive& operator<<(FName& Name) override						{ Serialize(&Name, sizeof(Name)); return *this; }
	FArchive& operator<<(UObject*& Object) override					{ Serialize(&Object, sizeof(Object)); return *this; }
	using FArchive::operator<<;
};

UObject* DuplicateAsset(UObject* Asset, const TCHAR* Package, const TCHAR* Group, const TCHAR* Name)
{
	guard(DuplicateAsset);
	UPackage* const Place = MakePlace(Package, Group);
	LoadRest(GetAssetPackage(Place));
	if (!IsNameFree(Place, Name))
		return NULL;
	// What is still in the file has to come along.
	if (UTexture* const Texture = Cast<UTexture>(Asset))
		for (INT Index = 0; Index < Texture->Mips.Num(); ++Index)
			Texture->Mips(Index).DataArray.Load();
	else if (UStaticMesh* const Mesh = Cast<UStaticMesh>(Asset))
		Mesh->RawTriangles.Load();
	// There is no file to read the rest from later, and the variables of a material come from the other one.
	const DWORD OldFlags = GUglyHackFlags;
	GUglyHackFlags |= 8;
	TArray<BYTE> Bytes;
	FCopyWriter Writer(Bytes);
	Asset->Serialize(Writer);
	UObject* const Result = UObject::StaticConstructObject(Asset->GetClass(), Place, Name, RF_Public | RF_Standalone | RF_Transactional, Asset);
	FCopyReader Reader(Bytes);
	Result->Serialize(Reader);
	GUglyHackFlags = OldFlags;
	FArchiveReplaceObjectRef(Result, Asset, Result);
	if (UTexture* const Texture = Cast<UTexture>(Result))
		if (const UPalette* const Shared = Texture->Palette)
		{
			Texture->Palette = new(Place, NAME_None, RF_Public) UPalette;
			Texture->Palette->Colors = Shared->Colors;
		}
	Result->PostLoad();
	Result->PostEditChange();
	MarkChanged(Result);
	return Result;
	unguard;
}

std::vector<UObject*> FindUsers(UObject* Asset)
{
	guard(FindUsers);
	class FSearch : public FArchive
	{
	public:
		const UObject*	Wanted;
		INT				Count = 0;
		FSearch(const UObject* InWanted) : Wanted(InWanted) {}
		FArchive& operator<<(UObject*& Object)
		{
			Count += Object == Wanted;
			return *this;
		}
	};
	std::vector<UObject*> Result;
	FSearch Search(Asset);
	for (FObjectIterator It; It; ++It)
	{
		if (*It == Asset || *It == GUnrealEd || *It == GUnrealEd->Trans || It->IsIn(Asset) || It->IsPendingKill() || It->IsA(ULinkerLoad::StaticClass()))
			continue;
		const INT Before = Search.Count;
		It->Serialize(Search);
		if (Search.Count != Before)
			Result.push_back(*It);
	}
	return Result;
	unguard;
}

INT ReplaceAsset(UObject* Asset, UObject* Replacement)
{
	guard(ReplaceAsset);
	INT Count = 0;
	for (UObject* const User : FindUsers(Asset))
	{
		if (User == Replacement)
			continue;
		LoadRest(GetAssetPackage(User));
		Count += FArchiveReplaceObjectRef(User, Asset, Replacement).GetCount();
		MarkChanged(User);
		if (AActor* const Actor = Cast<AActor>(User))
		{
			Actor->ClearRenderData();
			if (!Actor->bDeleteMe)
				Actor->PostEditChange();
		}
	}
	UObject** const Current[] = { (UObject**)&GUnrealEd->CurrentMaterial, (UObject**)&GUnrealEd->CurrentStaticMesh, (UObject**)&GUnrealEd->CurrentMesh };
	for (UObject** const Object : Current)
		if (*Object == Asset)
			*Object = Replacement;
	GUnrealEd->EdCallback(EDC_RedrawAllViewports, 0, 0);
	return Count;
	unguard;
}

void DeleteAsset(UObject* Asset)
{
	guard(DeleteAsset);
	LoadRest(GetAssetPackage(Asset));
	MarkChanged(Asset);
	GUnrealEd->Trans->Reset(TEXT("an asset was deleted"));
	ReplaceAsset(Asset, NULL);
	Asset->ClearFlags(RF_Public | RF_Standalone);
	const FString Name = Asset->GetPathName();
	UObject::CollectGarbage(RF_Native | RF_Standalone);
	GCache.Flush();
	debugf(TEXT("Deleted %s"), *Name);
	unguard;
}

/*-----------------------------------------------------------------------------
	The map.
-----------------------------------------------------------------------------*/

std::vector<UObject*> FindUsedAssets(UClass* Class, DWORD UsedBy)
{
	guard(FindUsedAssets);
	std::set<UObject*> Found;
	const auto Add = [&](UObject* Object)
	{
		if (Object && Object->IsA(Class))
			Found.insert(Object);
	};
	ULevel* const Level = GUnrealEd->Level;
	if (UsedBy & USED_Brushes)
		for (INT Index = 0; Index < Level->Model->Surfs.Num(); ++Index)
			Add(Level->Model->Surfs(Index).Material);
	for (INT Index = 0; Index < Level->Actors.Num(); ++Index)
	{
		AActor* const Actor = Level->Actors(Index);
		if (!Actor || Actor->bDeleteMe || Actor == Level->Brush())
			continue;
		if (UsedBy & USED_Actors)
		{
			for (INT Skin = 0; Skin < Actor->Skins.Num(); ++Skin)
				Add(Actor->Skins(Skin));
			if (Actor->DrawType == DT_Mesh)
			{
				Add(Actor->Mesh);
				if (const ULodMesh* const Mesh = Cast<ULodMesh>(Actor->Mesh))
					for (INT Material = 0; Material < Mesh->Materials.Num(); ++Material)
						Add(Mesh->Materials(Material));
			}
		}
		if (UsedBy & USED_Sprites && (Actor->DrawType == DT_Sprite || Actor->DrawType == DT_None))
			Add(Actor->Texture);
		if (UsedBy & USED_Brushes && Actor->Brush && Actor->Brush->Polys)
			for (INT Poly = 0; Poly < Actor->Brush->Polys->Element.Num(); ++Poly)
				Add(Actor->Brush->Polys->Element(Poly).Material);
		if (UsedBy & USED_StaticMeshes && Actor->DrawType == DT_StaticMesh && Actor->StaticMesh)
		{
			Add(Actor->StaticMesh);
			for (INT Material = 0; Material < Actor->StaticMesh->Materials.Num(); ++Material)
				Add(Actor->StaticMesh->GetSkin(Actor, Material));
		}
		if (const ATerrainInfo* const Terrain = UsedBy & USED_Terrain ? Cast<ATerrainInfo>(Actor) : NULL)
		{
			Add(Terrain->TerrainMap);
			for (const FTerrainLayer& Layer : Terrain->Layers)
			{
				Add(Layer.Texture);
				Add(Layer.AlphaMap);
			}
			for (INT Deco = 0; Deco < Terrain->DecoLayers.Num(); ++Deco)
				Add(Terrain->DecoLayers(Deco).StaticMesh);
		}
	}
	std::vector<UObject*> Result;
	for (UObject* const Object : FindAssets(Class))
		if (Found.count(Object))
			Result.push_back(Object);
	return Result;
	unguard;
}

std::vector<UObject*> FindForeignAssets(UBOOL bMaterials, UBOOL bMeshes)
{
	guard(FindForeignAssets);
	class FParts : public FArchive
	{
	public:
		std::vector<UObject*>	Found;
		std::set<UObject*>		Known;
		void Add(UObject* Object)
		{
			if (Object && Known.insert(Object).second)
				Found.push_back(Object);
		}
		FArchive& operator<<(UObject*& Object)
		{
			if (Object && Object->IsA(UMaterial::StaticClass()))
				Add(Object);
			return *this;
		}
	};
	FParts Parts;
	if (bMeshes)
		for (UObject* const Mesh : FindUsedAssets(UStaticMesh::StaticClass()))
			Parts.Add(Mesh);
	if (bMaterials)
	{
		// A mesh can only have other materials if it is a copy as well.
		for (UObject* const Material : FindUsedAssets(UMaterial::StaticClass(), bMeshes ? USED_All : USED_All & ~USED_StaticMeshes))
			Parts.Add(Material);
		for (size_t Index = 0; Index < Parts.Found.size(); ++Index)
			Parts.Found[Index]->Serialize(Parts);
	}
	const UObject* const Map = GUnrealEd->Level->GetOuter();
	std::vector<UObject*> Result;
	for (UObject* const Object : Parts.Found)
		if (IsReal(Object) && GetAssetPackage(Object) != Map && GetAssetPackage(Object) != UObject::GetTransientPackage())
			Result.push_back(Object);
	return Result;
	unguard;
}

INT CollectAssets(const std::vector<UObject*>& Assets, const FCollection& Options)
{
	guard(CollectAssets);
	class FExchange : public FArchive
	{
	public:
		std::map<UObject*, UObject*>	Copies;
		INT								Count = 0;
		FArchive& operator<<(UObject*& Object)
		{
			const auto Found = Copies.find(Object);
			if (Found != Copies.end())
			{
				Object = Found->second;
				++Count;
			}
			return *this;
		}
	};
	FExchange Exchange;
	GWarn->BeginSlowTask(TEXT("Collecting what the map uses"), 1);
	for (size_t Index = 0; Index < Assets.size(); ++Index)
	{
		UObject* const Asset = Assets[Index];
		GWarn->StatusUpdatef((INT)Index, (INT)Assets.size(), TEXT("Collecting what the map uses"));
		const FString& Package = Asset->IsA(UStaticMesh::StaticClass()) ? Options.MeshPackage : Options.MaterialPackage;
		const UPackage* const From = GetAssetPackage(Asset);
		if (!Package.Len() || !appStricmp(*Package, From->GetName()))
			continue;
		const FString Group = Options.bGroups ? FString(From->GetName()) : GetAssetGroup(Asset);
		UPackage* const Place = MakePlace(*Package, *Group);
		LoadRest(GetAssetPackage(Place));
		FString Name = Asset->GetName();
		for (INT Number = 2; UObject::StaticFindObject(NULL, Place, *Name); ++Number)
			Name = FString::Printf(TEXT("%s_%i"), Asset->GetName(), Number);
		if (UObject* const Copy = DuplicateAsset(Asset, *Package, *Group, *Name))
			Exchange.Copies[Asset] = Copy;
	}
	for (const auto& Pair : Exchange.Copies)
	{
		Pair.second->Serialize(Exchange);
		Pair.second->PostEditChange();
	}
	if (Options.bUse && !Exchange.Copies.empty())
	{
		GUnrealEd->Trans->Reset(TEXT("the map got copies of its assets"));
		UObject* const Map = GUnrealEd->Level->GetOuter();
		for (FObjectIterator It; It; ++It)
		{
			if (!It->IsIn(Map) || It->IsPendingKill())
				continue;
			const INT Before = Exchange.Count;
			It->Serialize(Exchange);
			if (Exchange.Count == Before)
				continue;
			if (AActor* const Actor = Cast<AActor>(*It))
			{
				Actor->ClearRenderData();
				if (!Actor->bDeleteMe)
					Actor->PostEditChange();
			}
			else if (UModel* const Model = Cast<UModel>(*It))
				Model->ClearRenderData(GUnrealEd->GRenDev);
		}
		GUnrealEd->SetChanged(1);
		GUnrealEd->EdCallback(EDC_RedrawAllViewports, 0, 0);
	}
	GWarn->EndSlowTask();
	debugf(TEXT("Collected %i assets, %i places have the copies now"), (INT)Exchange.Copies.size(), Options.bUse ? Exchange.Count : 0);
	return (INT)Exchange.Copies.size();
	unguard;
}

void RemoveFromSurfaces(UMaterial* Material)
{
	guard(RemoveFromSurfaces);
	ULevel* const Level = GUnrealEd->Level;
	GUnrealEd->Trans->Begin(TEXT("Remove Material"));
	for (INT Index = 0; Index < Level->Model->Surfs.Num(); ++Index)
		if (Level->Model->Surfs(Index).Material == Material)
		{
			Level->Model->ModifySurf(Index, 1);
			Level->Model->Surfs(Index).Material = NULL;
			GUnrealEd->polyUpdateMaster(Level->Model, Index, 0);
		}
	for (INT Index = 0; Index < Level->Actors.Num(); ++Index)
	{
		AActor* const Actor = Level->Actors(Index);
		if (!Actor || !Actor->Brush || !Actor->Brush->Polys)
			continue;
		TTransArray<FPoly>& Polys = Actor->Brush->Polys->Element;
		for (INT Poly = 0; Poly < Polys.Num(); ++Poly)
			if (Polys(Poly).Material == Material)
			{
				Polys.ModifyItem(Poly);
				Polys(Poly).Material = NULL;
			}
	}
	GUnrealEd->Trans->End();
	GUnrealEd->SetChanged(1);
	GUnrealEd->EdCallback(EDC_RedrawAllViewports, 0, 0);
	unguard;
}

/*-----------------------------------------------------------------------------
	Solids for collisions.
-----------------------------------------------------------------------------*/

// The size of the box around all points in the axes of Turn.
static FLOAT MeasureBox(const TArray<FStaticMeshVertex>& Vertices, const FCoords& Axes)
{
	FVector Low(WORLD_MAX, WORLD_MAX, WORLD_MAX), High = -Low;
	for (INT Index = 0; Index < Vertices.Num(); ++Index)
	{
		const FVector& Point = Vertices(Index).Position;
		const FVector Place(Point | Axes.XAxis, Point | Axes.YAxis, Point | Axes.ZAxis);
		for (INT Axis = 0; Axis < 3; ++Axis)
		{
			Low.Component(Axis) = Min(Low.Component(Axis), Place.Component(Axis));
			High.Component(Axis) = Max(High.Component(Axis), Place.Component(Axis));
		}
	}
	// A flat thing has no volume, but one side can still be smaller than another one.
	const FVector Size = High - Low + FVector(1, 1, 1);
	return Size.X * Size.Y * Size.Z;
}

static FCoords FindSmallestBox(const TArray<FStaticMeshVertex>& Vertices)
{
	FRotator Best(0, 0, 0);
	FLOAT Smallest = MeasureBox(Vertices, GMath.UnitCoords / Best);
	const auto Try = [&](const FRotator& Turn)
	{
		const FLOAT Size = MeasureBox(Vertices, GMath.UnitCoords / Turn);
		// Straight is better than nearly straight.
		if (Size < Smallest * 0.999f)
		{
			Smallest = Size;
			Best = Turn;
		}
	};
	const INT Part = 16384 / 4;
	for (INT Pitch = 0; Pitch < 4; ++Pitch)
		for (INT Yaw = 0; Yaw < 4; ++Yaw)
			for (INT Roll = 0; Roll < 4; ++Roll)
				Try(FRotator(Pitch * Part, Yaw * Part, Roll * Part));
	for (INT Step = Part / 2; Step >= 32; Step /= 2)
		for (INT Round = 0; Round < 3; ++Round)
		{
			const FRotator Center = Best;
			for (INT Which = 0; Which < 27; ++Which)
				Try(Center + FRotator((Which % 3 - 1) * Step, (Which / 3 % 3 - 1) * Step, (Which / 9 - 1) * Step));
			if (Center == Best)
				break;
		}
	return GMath.UnitCoords / Best;
}

UBOOL FitCollision(UStaticMesh* Mesh, ECollisionShape Shape)
{
	guard(FitCollision);
	const TArray<FStaticMeshVertex>& Vertices = Mesh->VertexStream.Vertices;
	if (Vertices.Num() < 3)
		return 0;

	// The sides come in pairs. An edge lies between two axes, a corner between all three.
	std::vector<FVector> Sides;
	const auto AddPair = [&](FVector Side)
	{
		Side.Normalize();
		Sides.push_back(Side);
		Sides.push_back(-Side);
	};
	if (Shape == SHAPE_TurnedBox)
	{
		const FCoords Axes = FindSmallestBox(Vertices);
		AddPair(Axes.XAxis);
		AddPair(Axes.YAxis);
		AddPair(Axes.ZAxis);
	}
	else
	{
		AddPair(FVector(1, 0, 0));
		AddPair(FVector(0, 1, 0));
		AddPair(FVector(0, 0, 1));
		for (const FLOAT Sign : { 1.f, -1.f })
		{
			if (Shape == SHAPE_10X || Shape >= SHAPE_18)
				AddPair(FVector(0, 1, Sign));
			if (Shape == SHAPE_10Y || Shape >= SHAPE_18)
				AddPair(FVector(1, 0, Sign));
			if (Shape == SHAPE_10Z || Shape >= SHAPE_18)
				AddPair(FVector(1, Sign, 0));
			if (Shape == SHAPE_26)
			{
				AddPair(FVector(1, 1, Sign));
				AddPair(FVector(1, -1, Sign));
			}
		}
	}
	std::vector<FLOAT> Distances;
	for (const FVector& Side : Sides)
	{
		FLOAT Far = -WORLD_MAX;
		for (INT Index = 0; Index < Vertices.Num(); ++Index)
			Far = Max(Far, Vertices(Index).Position | Side);
		Distances.push_back(Far);
	}
	// Something flat gets at least some thickness, or nothing would be left between its two sides.
	for (size_t Index = 0; Index < Sides.size(); Index += 2)
		if (Distances[Index] + Distances[Index + 1] < 1.f)
		{
			const FLOAT Missing = (1.f - Distances[Index] - Distances[Index + 1]) / 2.f;
			Distances[Index] += Missing;
			Distances[Index + 1] += Missing;
		}

	LoadRest(GetAssetPackage(Mesh));
	UModel* const Model = new(Mesh->GetOuter()) UModel(NULL, 1);
	TTransArray<FPoly>& Polys = Model->Polys->Element;
	for (size_t Index = 0; Index < Sides.size(); ++Index)
	{
		// A square as large as the world, cut by all other sides.
		FPoly Poly;
		Poly.Init();
		Poly.Normal = Sides[Index];
		FVector Across, Up;
		Poly.Normal.FindBestAxisVectors(Across, Up);
		const FVector Center = Sides[Index] * Distances[Index];
		Across *= HALF_WORLD_MAX;
		Up *= HALF_WORLD_MAX;
		Poly.NumVertices = 4;
		Poly.Vertex[0] = Center + Across + Up;
		Poly.Vertex[1] = Center + Across - Up;
		Poly.Vertex[2] = Center - Across - Up;
		Poly.Vertex[3] = Center - Across + Up;
		UBOOL bLeft = 1;
		for (size_t Other = 0; Other < Sides.size() && bLeft; ++Other)
			if (Other != Index)
				bLeft = Poly.Split(-Sides[Other], Sides[Other] * Distances[Other]) != 0;
		if (!bLeft || Poly.NumVertices < 3)
			continue;
		Poly.iLink = Polys.Num();
		Poly.CalcNormal(1);
		new(Polys) FPoly(Poly);
	}
	if (Polys.Num() < 4)
		return 0;
	Model->BuildBound();
	GUnrealEd->bspBuild(Model, BSP_Good, 15, 70, 1, 0);
	GUnrealEd->bspRefresh(Model, 1);
	GUnrealEd->bspBuildBounds(Model);
	Mesh->CollisionModel = Model;
	MarkChanged(Mesh);
	return 1;
	unguard;
}

/*-----------------------------------------------------------------------------
	Groups of actors.
-----------------------------------------------------------------------------*/

namespace
{

void ForEachInMap(const std::function<void(AActor* Actor)>& Task)
{
	ULevel* const Level = GUnrealEd->Level;
	for (INT Index = 0; Index < Level->Actors.Num(); ++Index)
	{
		AActor* const Actor = Level->Actors(Index);
		if (Actor && !Actor->bDeleteMe && Actor != Level->Brush() && !Actor->IsA(ACamera::StaticClass()) && !Actor->GetClass()->GetDefaultActor()->bHiddenEd)
			Task(Actor);
	}
}

TArray<FString> SplitGroups(const TCHAR* Text)
{
	TArray<FString> Result;
	if (*Text && appStricmp(Text, TEXT("None")))
		FString(Text).ParseIntoArray(TEXT(","), &Result);
	return Result;
}

INT FindGroup(const TArray<FString>& Groups, const TCHAR* Name)
{
	for (INT Index = 0; Index < Groups.Num(); ++Index)
		if (!appStricmp(*Groups(Index), Name))
			return Index;
	return INDEX_NONE;
}

void SetGroups(AActor* Actor, const TArray<FString>& Groups)
{
	FString Text;
	for (INT Index = 0; Index < Groups.Num(); ++Index)
		if (Groups(Index).Len() && FindGroup(Groups, *Groups(Index)) == Index)
			Text = Text.Len() ? Text + TEXT(",") + Groups(Index) : Groups(Index);
	if (Text.Len() >= NAME_SIZE)
	{
		debugf(NAME_Error, TEXT("%s is in too many groups. Their names have no room for another one"), Actor->GetName());
		return;
	}
	const FName Name = Text.Len() ? FName(*Text) : FName(NAME_None);
	if (Name == Actor->Group)
		return;
	Actor->Modify();
	Actor->Group = Name;
}

class FGroupStep
{
public:
	FGroupStep(const TCHAR* Name)	{ GUnrealEd->Trans->Begin(Name); }
	~FGroupStep()
	{
		GUnrealEd->Trans->End();
		GUnrealEd->SetChanged(1);
		GUnrealEd->NoteSelectionChange(GUnrealEd->Level);
	}
};

}

std::vector<FActorGroup> FindGroups()
{
	guard(FindGroups);
	std::vector<FActorGroup> Result;
	ForEachInMap([&](AActor* Actor)
	{
		const TArray<FString> Groups = SplitGroups(*Actor->Group);
		for (INT Index = 0; Index < Groups.Num(); ++Index)
		{
			FActorGroup* Group = NULL;
			for (FActorGroup& Known : Result)
				if (!appStricmp(*Known.Name, *Groups(Index)))
					Group = &Known;
			if (!Group)
			{
				Result.emplace_back();
				Group = &Result.back();
				Group->Name = Groups(Index);
			}
			++Group->Count;
			Group->Selected += Actor->bSelected;
		}
	});
	const TArray<FString> Visible = SplitGroups(*GUnrealEd->Level->GetLevelInfo()->VisibleGroups);
	for (FActorGroup& Group : Result)
		Group.bVisible = FindGroup(Visible, *Group.Name) != INDEX_NONE;
	std::sort(Result.begin(), Result.end(), [](const FActorGroup& A, const FActorGroup& B) { return appStricmp(*A.Name, *B.Name) < 0; });
	return Result;
	unguard;
}

void AddSelectedToGroup(const TCHAR* Group)
{
	guard(AddSelectedToGroup);
	const FGroupStep Step(TEXT("Add to Group"));
	ALevelInfo* const Info = GUnrealEd->Level->GetLevelInfo();
	UBOOL bNew = 1;
	for (const FActorGroup& Known : FindGroups())
		bNew &= appStricmp(*Known.Name, Group) != 0;
	if (bNew && FindGroup(SplitGroups(*Info->VisibleGroups), Group) == INDEX_NONE)
	{
		Info->Modify();
		FString Visible = Info->VisibleGroups;
		Info->VisibleGroups = Visible.Len() ? Visible + TEXT(",") + Group : FString(Group);
	}
	ForEachInMap([&](AActor* Actor)
	{
		if (!Actor->bSelected)
			return;
		TArray<FString> Groups = SplitGroups(*Actor->Group);
		new(Groups) FString(Group);
		SetGroups(Actor, Groups);
	});
	unguard;
}

void TakeSelectedFromGroup(const TCHAR* Group)
{
	guard(TakeSelectedFromGroup);
	const FGroupStep Step(TEXT("Remove from Group"));
	ForEachInMap([&](AActor* Actor)
	{
		TArray<FString> Groups = SplitGroups(*Actor->Group);
		const INT Index = FindGroup(Groups, Group);
		if (!Actor->bSelected || Index == INDEX_NONE)
			return;
		Groups.Remove(Index);
		SetGroups(Actor, Groups);
	});
	unguard;
}

void RenameGroup(const TCHAR* Group, const TCHAR* NewName)
{
	guard(RenameGroup);
	const FGroupStep Step(*NewName ? TEXT("Rename Group") : TEXT("Delete Group"));
	ForEachInMap([&](AActor* Actor)
	{
		TArray<FString> Groups = SplitGroups(*Actor->Group);
		const INT Index = FindGroup(Groups, Group);
		if (Index == INDEX_NONE)
			return;
		Groups(Index) = NewName;
		SetGroups(Actor, Groups);
		if (!*NewName && Actor->bHiddenEdGroup)
			Actor->bHiddenEdGroup = 0;
	});
	ALevelInfo* const Info = GUnrealEd->Level->GetLevelInfo();
	TArray<FString> Visible = SplitGroups(*Info->VisibleGroups);
	const INT Index = FindGroup(Visible, Group);
	if (Index != INDEX_NONE)
	{
		Info->Modify();
		Visible(Index) = NewName;
		FString Text;
		for (INT Part = 0; Part < Visible.Num(); ++Part)
			if (Visible(Part).Len())
				Text = Text.Len() ? Text + TEXT(",") + Visible(Part) : Visible(Part);
		Info->VisibleGroups = Text;
	}
	unguard;
}

void SelectGroup(const TCHAR* Group, UBOOL bSelect, UBOOL bOnly)
{
	guard(SelectGroup);
	const FKeepChanged Keep;
	GUnrealEd->Trans->Begin(TEXT("Select Group"));
	if (bOnly)
		GUnrealEd->SelectNone(GUnrealEd->Level, 0);
	ForEachInMap([&](AActor* Actor)
	{
		if (FindGroup(SplitGroups(*Actor->Group), Group) != INDEX_NONE)
			GUnrealEd->SelectActor(GUnrealEd->Level, Actor, bSelect, 0);
	});
	GUnrealEd->Trans->End();
	GUnrealEd->NoteSelectionChange(GUnrealEd->Level);
	unguard;
}

void ShowGroups(const std::vector<FActorGroup>& Groups)
{
	guard(ShowGroups);
	TArray<FString> Visible;
	FString Text;
	for (const FActorGroup& Group : Groups)
		if (Group.bVisible)
		{
			new(Visible) FString(Group.Name);
			Text = Text.Len() ? Text + TEXT(",") + Group.Name : Group.Name;
		}
	GUnrealEd->Level->GetLevelInfo()->VisibleGroups = Text;
	// One visible group is enough, and none at all as well.
	ForEachInMap([&](AActor* Actor)
	{
		const TArray<FString> Own = SplitGroups(*Actor->Group);
		UBOOL bVisible = !Own.Num();
		for (INT Index = 0; Index < Own.Num(); ++Index)
			bVisible |= FindGroup(Visible, *Own(Index)) != INDEX_NONE;
		if (Actor->bHiddenEdGroup != (DWORD)!bVisible)
		{
			Actor->bHiddenEdGroup = !bVisible;
			Actor->ClearRenderData();
			if (!bVisible && Actor->bSelected)
				GUnrealEd->SelectActor(GUnrealEd->Level, Actor, 0, 0);
		}
	});
	GUnrealEd->SetChanged(1);
	GUnrealEd->NoteSelectionChange(GUnrealEd->Level);
	GUnrealEd->EdCallback(EDC_RedrawAllViewports, 0, 0);
	unguard;
}

/*-----------------------------------------------------------------------------
	Prefabs.
-----------------------------------------------------------------------------*/

// What the user has copied stays there.
class FKeepClipboard
{
public:
	FKeepClipboard() : Text(appClipboardPaste())	{}
	~FKeepClipboard()								{ appClipboardCopy(*Text); }
private:
	const FString Text;
};

UClass* GetPrefabClass()
{
	return UPrefab::StaticClass();
}

UObject* MakePrefab(const TCHAR* Package, const TCHAR* Group, const TCHAR* Name)
{
	guard(MakePrefab);
	UPackage* const Place = MakePlace(Package, Group);
	LoadRest(GetAssetPackage(Place));
	if (!IsNameFree(Place, Name))
		return NULL;
	FStringOutputDevice Text;
	UExporter::ExportToOutputDevice(GUnrealEd->Level, NULL, Text, TEXT("copy"), 0);
	UPrefab* const Prefab = new(Place, Name, RF_Public | RF_Standalone) UPrefab;
	Prefab->FileType = FName(TEXT("t3d"));
	Prefab->T3DText = Text;
	MarkChanged(Prefab);
	return Prefab;
	unguard;
}

void AddPrefab(UObject* Prefab, FVector Place)
{
	guard(AddPrefab);
	const FKeepClipboard Keep;
	appClipboardCopy(*CastChecked<UPrefab>(Prefab)->T3DText);
	GUnrealEd->Trans->Begin(TEXT("Add Prefab"));
	GUnrealEd->Paste(TEXT("Add Prefab"), FVector(0, 0, 0));
	FBox Box(0);
	ULevel* const Level = GUnrealEd->Level;
	for (INT Index = 0; Index < Level->Actors.Num(); ++Index)
		if (Level->Actors(Index) && Level->Actors(Index)->bSelected)
			Box += Level->Actors(Index)->Location;
	if (Box.IsValid())
	{
		GUnrealEd->Constraints.Snap(Place, FVector(0, 0, 0));
		GUnrealEd->SetPivot(Box.GetCenter(), 0, 0, 0);
		GUnrealEd->MoveSelected(Place - Box.GetCenter(), FRotator(0, 0, 0), 0);
		GUnrealEd->FinishAllSnaps((ULevel*)Level);
		debugf(TEXT("Added %s at %.0f, %.0f, %.0f"), Prefab->GetName(), Place.X, Place.Y, Place.Z);
	}
	GUnrealEd->Trans->End();
	GUnrealEd->SetChanged(1);
	GUnrealEd->EdCallback(EDC_RedrawAllViewports, 0, 0);
	unguard;
}

/*-----------------------------------------------------------------------------
	Static meshes in the map.
-----------------------------------------------------------------------------*/

AActor* AddStaticMesh(UStaticMesh* Mesh, FVector Place, const FVector& Normal)
{
	guard(AddStaticMesh);
	GUnrealEd->Trans->Begin(TEXT("Add Static Mesh"));
	GUnrealEd->Constraints.Snap(Place, FVector(0, 0, 0));
	// On a floor its lowest point, at a wall its back.
	const FBox Box = Mesh->GetRenderBoundingBox(NULL);
	for (INT Axis = 0; Axis < 3; ++Axis)
		if (Abs(Normal.Component(Axis)) > 0.7f)
			Place.Component(Axis) -= Normal.Component(Axis) > 0.f ? Box.Min.Component(Axis) : Box.Max.Component(Axis);
	AActor* const Actor = GUnrealEd->AddActor(GUnrealEd->Level, AStaticMeshActor::StaticClass(), Place, 1);
	if (Actor)
	{
		Actor->StaticMesh = Mesh;
		Actor->ClearRenderData();
		Actor->PostEditChange();
		debugf(TEXT("Added %s at %.0f, %.0f, %.0f"), Mesh->GetName(), Place.X, Place.Y, Place.Z);
	}
	GUnrealEd->Trans->End();
	GUnrealEd->SetChanged(1);
	GUnrealEd->EdCallback(EDC_RedrawAllViewports, 0, 0);
	return Actor;
	unguard;
}
