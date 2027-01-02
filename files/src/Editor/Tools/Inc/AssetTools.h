// Textures, meshes and prefabs for the windows of the editor: what packages have, where it is used, and how it is
// renamed, replaced and saved. Also the groups of actors.
#pragma once

#include <vector>

#include "EditorTools.h"

// Files that can hold a package.
struct FAssetFile
{
	FString		Name, Path;
};
UNREALED_API std::vector<FAssetFile> FindAssetFiles(const TCHAR* Extension);

// All of a class that is loaded, by package, group and name.
UNREALED_API std::vector<UObject*> FindAssets(UClass* Class);
UNREALED_API UPackage* GetAssetPackage(const UObject* Asset);
// The groups that hold something of this class, read from the tables of the file. Nothing is loaded.
UNREALED_API std::vector<FString> FindFileGroups(const TCHAR* Path, UClass* Class);
UNREALED_API FString GetAssetGroup(const UObject* Asset);			// Empty if it is in none.

// Gives NULL if the file cannot be read.
UNREALED_API UPackage* LoadAssetPackage(const TCHAR* Path);
UNREALED_API UBOOL SaveAssetPackage(UPackage* Package, const TCHAR* Path);
UNREALED_API FString FindAssetPath(const UPackage* Package);		// Empty if it has no file.
// Before a package is changed. Otherwise only the part that is in use would be written back.
UNREALED_API void LoadRest(UPackage* Package);
UNREALED_API void MarkChanged(UObject* Asset);

UNREALED_API UBOOL RenameAsset(UObject* Asset, const TCHAR* Package, const TCHAR* Group, const TCHAR* Name);
// Gives the new one. NULL if the name is taken.
UNREALED_API UObject* DuplicateAsset(UObject* Asset, const TCHAR* Package, const TCHAR* Group, const TCHAR* Name);
// Who names it, besides of its own parts.
UNREALED_API std::vector<UObject*> FindUsers(UObject* Asset);
UNREALED_API INT ReplaceAsset(UObject* Asset, UObject* Replacement);
// Whoever names it has nothing in its place then. The steps for Undo are gone as well.
UNREALED_API void DeleteAsset(UObject* Asset);

// Where materials and meshes are looked for.
enum EUsedBy
{
	USED_Actors			= 1,		// Their skins.
	USED_Sprites		= 2,
	USED_Brushes		= 4,
	USED_StaticMeshes	= 8,
	USED_Terrain		= 16,
	USED_All			= 31
};
// The assets of this class that the open map shows.
UNREALED_API std::vector<UObject*> FindUsedAssets(UClass* Class, DWORD UsedBy = USED_All);
// What the map needs of other packages, with the parts of materials and the materials of meshes.
UNREALED_API std::vector<UObject*> FindForeignAssets(UBOOL bMaterials, UBOOL bMeshes);
// Puts copies of them into packages of its own. Gives how many there are.
struct FCollection
{
	FString		MaterialPackage, MeshPackage;
	UBOOL		bGroups = 1;			// A group for each package they come from, instead of their own groups.
	UBOOL		bUse = 1;				// The map gets the copies.
};
UNREALED_API INT CollectAssets(const std::vector<UObject*>& Assets, const FCollection& Options);
UNREALED_API void RemoveFromSurfaces(UMaterial* Material);

// Puts something where the mouse lets go of it in a view: a material on a surface or a mesh, a class, a static mesh or
// a prefab into the level. 0 if it does not belong there.
UNREALED_API UBOOL DropInView(UViewport* View, INT X, INT Y, UObject* Asset);
// It stands on the surface with this direction.
UNREALED_API AActor* AddStaticMesh(UStaticMesh* Mesh, FVector Place, const FVector& Normal);

// A solid of some flat sides around a static mesh, for collisions.
enum ECollisionShape
{
	SHAPE_Box, SHAPE_10X, SHAPE_10Y, SHAPE_10Z, SHAPE_18, SHAPE_26,
	SHAPE_TurnedBox					// The smallest one in any direction.
};
UNREALED_API UBOOL FitCollision(UStaticMesh* Mesh, ECollisionShape Shape);

// Groups of actors. An actor can be in several.
struct FActorGroup
{
	FString		Name;
	INT			Count = 0, Selected = 0;
	UBOOL		bVisible = 1;
};
UNREALED_API std::vector<FActorGroup> FindGroups();
UNREALED_API void AddSelectedToGroup(const TCHAR* Group);
UNREALED_API void TakeSelectedFromGroup(const TCHAR* Group);
UNREALED_API void RenameGroup(const TCHAR* Group, const TCHAR* NewName);		// An empty name puts an end to it.
UNREALED_API void SelectGroup(const TCHAR* Group, UBOOL bSelect, UBOOL bOnly);
UNREALED_API void ShowGroups(const std::vector<FActorGroup>& Groups);			// Takes over what is visible.

// Actors as a text that can be put into maps again and again.
UNREALED_API UClass* GetPrefabClass();
UNREALED_API UObject* MakePrefab(const TCHAR* Package, const TCHAR* Group, const TCHAR* Name);		// Of what is selected.
// The middle of its actors comes to this place. They are selected then.
UNREALED_API void AddPrefab(UObject* Prefab, FVector Place);
