// The window with what maps are made of: textures, meshes, animations, prefabs, classes, groups, sounds and music.
#pragma once

#include <functional>
#include <map>
#include <string>
#include <vector>

#include "AnimationTools.h"
#include "AssetPictures.h"
#include "AssetTools.h"
#include "FileDialog.h"
#include "PropertyPanel.h"
#include "imgui.h"

UBOOL IsName(const char* Text);			// Can be one in a package.

class FAssetWindow
{
public:
	enum EPage { PAGE_Textures, PAGE_StaticMeshes, PAGE_Animations, PAGE_Prefabs, PAGE_Classes, PAGE_Groups, PAGE_Sounds, PAGE_Music, NUM_PAGES };

	UBOOL			bOpen = 0;
	FAssetPictures	Pictures;

	// What it asks of the window of the editor.
	std::function<void(std::function<void()> Task)>	Later;
	std::function<void(UClass* Class)>				ShowDefaults, EditScript, NewClass;
	std::function<FString()>	GetMapPath;			// Empty for a new one.
	std::function<void(UMaterial* Material)>		OpenMaterial;

	void LoadSettings();
	void SaveSettings() const;
	void Open(const TCHAR* Page);			// The one that was open last if the name is empty. NEWMESH and NEWPREFAB take what is selected, NEWMATERIAL asks for a name.
	UObject* GetPrefab() const				{ return Pages[PAGE_Prefabs].Chosen; }
	void Show();
	void Refresh()							{ bRefresh = 1; }	// Something was loaded, made or deleted.
	UBOOL IsBusy() const					{ return bVisible && (Pictures.IsBusy() || bPlaying || bRefresh); }

	// What is dragged out of the window, over a view of the map. NULL if it is not let go there.
	static UObject* TakeDropped();

private:
	enum EShown { SHOWN_Package, SHOWN_All, SHOWN_Map, SHOWN_Recent, SHOWN_Characters };

	struct FPackageRow
	{
		UPackage*				Package = NULL;		// NULL until it is loaded.
		FString					Name, Path;
		std::vector<FString>	Groups;
		INT						Count = 0;
	};

	// A page with objects in packages.
	struct FObjectPage
	{
		UClass*					Class = NULL;
		const TCHAR*			Extension = TEXT("");
		const TCHAR*			Title = TEXT("");
		EShown					Shown = SHOWN_Package;
		FString					Package, Group;		// An empty group shows all of the package.
		UObject*				Chosen = NULL;
		std::vector<UObject*>	All, Listed, Recent;
		std::vector<FPackageRow>	Packages;
		UBOOL					bReveal = 0;
	};
	FObjectPage		Pages[PAGE_Prefabs + 1];
	INT				Page = PAGE_Textures, WantedPage = INDEX_NONE;
	UBOOL			bVisible = 0, bRefresh = 1, bList = 0;
	char			Filter[64] = "";
	FLOAT			TileSize = 96.f, TreeWidth = 0.f, DetailsWidth = 0.f;
	DWORD			Kinds = 31;					// Of materials.
	DWORD			UsedBy = USED_All;
	UBOOL			bApplyOnClick = 1;
	FPropertyPanel	Panel;
	FEditedObjects	Edited;

	// How meshes are looked at.
	FMeshLook		Look;
	UBOOL			bPlaying = 0;

	// Meshes with a skeleton. What is not in the mesh itself is read when another one is shown.
	UBOOL			bLoopSequence = 1, bMoveLevel = 0, bMovesLevel = 0;
	char			SequenceFilter[64] = "";
	INT				ChosenEvent = INDEX_NONE;
	FLOAT			KeysToKeep = 1.f;
	UBOOL			bShortNumbers = 0, bReplaceSequences = 1, bMayaAxes = 0;
	USkeletalMesh*	ShownMesh = NULL;
	FName			ShownName = NAME_None;
	std::vector<FLodPlan>		Plans;
	std::vector<FMeshSocket>	Sockets;
	FString			NoteText;

	// Classes.
	std::map<UClass*, std::vector<UClass*>>	Children;
	UBOOL			bPlaceable = 1;
	UClass*			Revealed = NULL;
	FString			ClassPackage;

	// Groups.
	std::vector<FActorGroup>	Groups;
	FString			ChosenGroup;

	// Sounds.
	struct FSoundBank
	{
		FString			Name;
		TArray<FString>	Cues;
		UBOOL			bRead = 0;
	};
	std::vector<FSoundBank>	Banks;
	TArray<FString>	Songs;
	INT				Bank = INDEX_NONE;
	FString			ChosenCue, ChosenSong;
	FLOAT			CueLength = 0.f, PlayVolume = 1.f;
	UBOOL			bLoop = 0;
	DOUBLE			PlayUntil = 0.0;

	// The one question that can be open.
	enum { FIELD_Package = 1, FIELD_Group = 2, FIELD_Name = 4, FIELD_Place = 7 };
	struct FQuestion
	{
		FString			Title, Text, Button, Problem;
		DWORD			Fields = 0;
		char			Package[64] = "", Group[64] = "", Name[64] = "";
		std::function<void()>		ShowMore;
		std::function<FString()>	Act;			// Gives what is wrong, or nothing.
	};
	FQuestion		Question;
	UBOOL			bAsk = 0;
	FString			NewTextureClass;
	INT				NewSize[2] = { 256, 256 };
	UBOOL			bMips = 1, bMasked = 0;

	FFileDialog		FileDialog;
	std::function<void(const TArray<FString>& Paths)>	TakeFiles;

	// AssetWindow.cpp.
	FObjectPage* GetObjects()				{ return Page <= PAGE_Prefabs ? &Pages[Page] : NULL; }
	void Update();
	void List(FObjectPage& Objects);
	void Choose(UObject* Object, UBOOL bApply);
	void ShowObjects(FObjectPage& Objects);
	void ShowObjectBar(FObjectPage& Objects);
	void ShowPackages(FObjectPage& Objects);
	void ShowTiles(FObjectPage& Objects);
	void ShowTile(FObjectPage& Objects, UObject* Object, FLOAT Size);
	void ShowQuestion();
	void ShowFiles();
	void Ask(const TCHAR* Title, const TCHAR* Button, DWORD Fields, UObject* Like, std::function<FString()> Act);
	void AskFile(const TCHAR* Title, const TCHAR* Path, const TCHAR* Extension, UBOOL bSave, UBOOL bSeveral, std::function<void(const TArray<FString>& Paths)> Take);
	FString CheckPlace() const;
	FString GetPlace() const;					// Package.Group.Name of the question.
	void SavePackage(FObjectPage& Objects, UPackage* Package);
	void StepGroup(FObjectPage& Objects, INT Direction);
	void StepBar(const char* Id, FLOAT& Width, FLOAT Direction);

	// AssetDetails.cpp.
	void ShowDetails(FObjectPage& Objects);
	void ShowTools(FObjectPage& Objects, UObject* Object);	// As entries of a menu.
	void ShowTextureTools(UMaterial* Material);
	void ShowMeshTools(UStaticMesh* Mesh);
	void ShowBigPicture(FObjectPage& Objects, FLOAT Height);
	void ShowAnimations(UMesh* Mesh);
	void Import(FObjectPage& Objects);
	void Export(UObject* Object);
	void NewTexture();
	void MeshFromSelection();
	void PrefabFromSelection();
	void CollectForMap();
	void DeleteObject(UObject* Object);
	void ReplaceObject(UObject* Object);
	void ForEachTexture(UPackage* Package, const TCHAR* Step, std::function<void(UTexture* Texture)> Task);
	void RunFor(UObject* Object, const FString& Command);

	// AnimationDetails.cpp.
	void ShowSkeletalMesh(USkeletalMesh* Mesh);
	void ShowSkeletalLook();
	void ShowPlayback();
	void FollowMesh(USkeletalMesh* Mesh);
	void ShowSequences(USkeletalMesh* Mesh);
	void ShowAnimationSets(USkeletalMesh* Mesh);
	void ShowSequence(UMeshAnimation* Set);
	void ShowSkeletalMeshSettings(USkeletalMesh* Mesh);
	void ShowLodModels(USkeletalMesh* Mesh);
	void ShowSkeleton(USkeletalMesh* Mesh);
	void ImportSequences(USkeletalMesh* Mesh, UMeshAnimation* Set);
	void MoveLevelActors(UBOOL bMove);

	// AssetLists.cpp.
	void ShowClasses();
	void ShowClass(UClass* Class);
	void ShowClassMenu(UClass* Class);
	void DragClass(UClass* Class);
	void ChooseClass(UClass* Class);
	void ShowGroupList();
	void ShowSounds();
	void ShowSongs();
	void Play(const FString& Cue);
	void StopSounds();
};

FString DescribeAsset(UObject* Object);			// Its size in a few words. In AssetDetails.cpp.
// A small button with a hint. In AssetWindow.cpp.
bool AssetButton(const char* Icon, const char* Hint, bool bEnabled = true, bool bOn = false);
