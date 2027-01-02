// The window with what maps are made of: its pages, the packages and the lists of objects.
#include "AssetWindow.h"
#include "CharacterAssets.h"

#include <algorithm>

#include "EditorIcons.h"
#include "GuiDrawing.h"
#include "imgui_internal.h"

static const TCHAR* const Section = TEXT("AvarisEditor");
static const char* const DragKind = "Asset";
static const TCHAR* const PageNames[] = { TEXT("TEXTURES"), TEXT("STATICMESHES"), TEXT("ANIMATIONS"), TEXT("PREFABS"), TEXT("CLASSES"), TEXT("GROUPS"), TEXT("SOUNDS"), TEXT("MUSIC") };

enum { KIND_Textures = 1, KIND_Shaders = 2, KIND_Modifiers = 4, KIND_Combiners = 8, KIND_FinalBlends = 16, KIND_All = 31 };

static DWORD GetKind(const UObject* Material)
{
	return Material->IsA(UShader::StaticClass()) ? KIND_Shaders
		: Material->IsA(UModifier::StaticClass()) ? (Material->IsA(UFinalBlend::StaticClass()) ? KIND_FinalBlends : KIND_Modifiers)
		: Material->IsA(UCombiner::StaticClass()) ? KIND_Combiners : KIND_Textures;
}

bool AssetButton(const char* Icon, const char* Hint, bool bEnabled, bool bOn)
{
	ImGui::PushID(Hint);
	ImGui::BeginDisabled(!bEnabled);
	if (bOn)
		ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
	const bool bPressed = ImGui::Button(Icon);
	if (bOn)
		ImGui::PopStyleColor();
	ImGui::EndDisabled();
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled))
		ImGui::SetTooltip("%s", Hint);
	ImGui::PopID();
	ImGui::SameLine(0.f, ImGui::GetStyle().ItemSpacing.x * 0.5f);
	return bPressed;
}

/*-----------------------------------------------------------------------------
	Settings.
-----------------------------------------------------------------------------*/

void FAssetWindow::LoadSettings()
{
	static const struct { UClass* (*Class)(); const TCHAR* Extension; const TCHAR* Title; } Kinds[] =
	{
		{ [] { return UMaterial::StaticClass(); }, TEXT("utx"), TEXT("Texture") },
		{ [] { return UStaticMesh::StaticClass(); }, TEXT("usx"), TEXT("Static Mesh") },
		{ [] { return UMesh::StaticClass(); }, TEXT("ukx"), TEXT("Mesh") },
		{ [] { return GetPrefabClass(); }, TEXT("upx"), TEXT("Prefab") },
	};
	for (INT Index = 0; Index <= PAGE_Prefabs; ++Index)
	{
		Pages[Index].Class = Kinds[Index].Class();
		Pages[Index].Extension = Kinds[Index].Extension;
		Pages[Index].Title = Kinds[Index].Title;
		GConfig->GetString(Section, *FString::Printf(TEXT("%sPackage"), PageNames[Index]), Pages[Index].Package);
	}
	GConfig->GetBool(Section, TEXT("ShowAssets"), bOpen);
	GConfig->GetInt(Section, TEXT("AssetPage"), Page);
	Page = Clamp<INT>(Page, 0, NUM_PAGES - 1);
	WantedPage = Page;
	GConfig->GetFloat(Section, TEXT("AssetSize"), TileSize);
	TileSize = Clamp(TileSize, 32.f, 512.f);
	GConfig->GetFloat(Section, TEXT("AssetTreeWidth"), TreeWidth);
	GConfig->GetFloat(Section, TEXT("AssetDetailsWidth"), DetailsWidth);
	GConfig->GetBool(Section, TEXT("AssetList"), bList);
	GConfig->GetBool(Section, TEXT("ApplyOnClick"), bApplyOnClick);
}

void FAssetWindow::SaveSettings() const
{
	for (INT Index = 0; Index <= PAGE_Prefabs; ++Index)
		GConfig->SetString(Section, *FString::Printf(TEXT("%sPackage"), PageNames[Index]), *Pages[Index].Package);
	GConfig->SetBool(Section, TEXT("ShowAssets"), bOpen);
	GConfig->SetInt(Section, TEXT("AssetPage"), Page);
	GConfig->SetFloat(Section, TEXT("AssetSize"), TileSize);
	GConfig->SetFloat(Section, TEXT("AssetTreeWidth"), TreeWidth);
	GConfig->SetFloat(Section, TEXT("AssetDetailsWidth"), DetailsWidth);
	GConfig->SetBool(Section, TEXT("AssetList"), bList);
	GConfig->SetBool(Section, TEXT("ApplyOnClick"), bApplyOnClick);
}

void FAssetWindow::Open(const TCHAR* Name)
{
	bOpen = bRefresh = 1;
	if (!appStricmp(Name, TEXT("NEWMATERIAL")))
	{
		WantedPage = PAGE_Textures;
		NewTexture();
		return;
	}
	const UBOOL bMesh = !appStricmp(Name, TEXT("NEWMESH")), bPrefab = !appStricmp(Name, TEXT("NEWPREFAB"));
	if (bMesh || bPrefab)
	{
		WantedPage = bMesh ? PAGE_StaticMeshes : PAGE_Prefabs;
		if (bMesh)
			MeshFromSelection();
		else
			PrefabFromSelection();
		return;
	}
	for (INT Index = 0; Index < NUM_PAGES; ++Index)
		if (!appStricmp(Name, PageNames[Index]))
			WantedPage = Index;
	// What is current in the editor is shown at once.
	if (WantedPage == PAGE_Textures && GUnrealEd->CurrentMaterial && GUnrealEd->CurrentMaterial != Pages[PAGE_Textures].Chosen)
	{
		FObjectPage& Objects = Pages[PAGE_Textures];
		Objects.Chosen = GUnrealEd->CurrentMaterial;
		Objects.Package = GetAssetPackage(Objects.Chosen)->GetName();
		Objects.Group = TEXT("");
		Objects.Shown = SHOWN_Package;
		Objects.bReveal = 1;
	}
	else if (WantedPage == PAGE_Classes)
		Revealed = GUnrealEd->CurrentClass;
}

/*-----------------------------------------------------------------------------
	What there is.
-----------------------------------------------------------------------------*/

void FAssetWindow::Update()
{
	guard(FAssetWindow::Update);
	bRefresh = 0;
	if (Page == PAGE_Groups)
		Groups = FindGroups();
	else if (Page == PAGE_Classes)
	{
		Children.clear();
		for (TObjectIterator<UClass> It; It; ++It)
			if (It->IsChildOf(AActor::StaticClass()))
				Children[It->GetSuperClass()].push_back(*It);
		for (auto& Entry : Children)
			std::sort(Entry.second.begin(), Entry.second.end(), [](UClass* A, UClass* B) { return appStricmp(A->GetName(), B->GetName()) < 0; });
	}
	else if (Page == PAGE_Sounds && Banks.empty())
	{
		// Those of music have no cues, and the voices of other languages are not banks of their own.
		TArray<FString> Files = GFileManager->FindFiles(TEXT("../Sounds/*.xsb"), 1, 0);
		SortNames(Files);
		for (INT Index = 0; Index < Files.Num(); ++Index)
		{
			FSoundBank Entry;
			Entry.Name = Files(Index).Left(Files(Index).Len() - 4);
			Banks.push_back(Entry);
		}
	}
	else if (Page == PAGE_Music)
	{
		TArray<FString> Files = GFileManager->FindFiles(TEXT("../Sounds/M_*.xwb"), 1, 0);
		SortNames(Files);
		Songs.Empty();
		for (INT Index = 0; Index < Files.Num(); ++Index)
			new(Songs) FString(Files(Index).Mid(2, Files(Index).Len() - 6));
	}
	if (FObjectPage* const Objects = GetObjects())
		List(*Objects);
	unguard;
}

void FAssetWindow::List(FObjectPage& Objects)
{
	guard(FAssetWindow::List);
	Objects.All = FindAssets(Objects.Class);
	Objects.Packages.clear();
	for (UObject* const Object : Objects.All)
	{
		UPackage* const Package = GetAssetPackage(Object);
		if (Objects.Packages.empty() || Objects.Packages.back().Package != Package)
		{
			FPackageRow Row;
			Row.Package = Package;
			Row.Name = Package->GetName();
			Objects.Packages.push_back(Row);
		}
		FPackageRow& Row = Objects.Packages.back();
		++Row.Count;
		const FString Group = GetAssetGroup(Object);
		if (Group.Len() && (Row.Groups.empty() || Row.Groups.back() != Group))
			Row.Groups.push_back(Group);
	}
	for (const FAssetFile& File : FindAssetFiles(Objects.Extension))
	{
		UBOOL bLoaded = 0;
		for (FPackageRow& Row : Objects.Packages)
			if (!appStricmp(*Row.Name, *File.Name))
			{
				Row.Path = File.Path;
				bLoaded = 1;
			}
		if (bLoaded)
			continue;
		FPackageRow Row;
		Row.Name = File.Name;
		Row.Path = File.Path;
		Objects.Packages.push_back(Row);
	}
	// What is not loaded has groups too. A changed package counts as it is in memory.
	for (FPackageRow& Row : Objects.Packages)
	{
		if (!Row.Path.Len() || (Row.Package && Row.Package->bDirty))
			continue;
		for (const FString& Group : FindFileGroups(*Row.Path, Objects.Class))
			if (std::find(Row.Groups.begin(), Row.Groups.end(), Group) == Row.Groups.end())
				Row.Groups.push_back(Group);
		std::sort(Row.Groups.begin(), Row.Groups.end(), [](const FString& A, const FString& B) { return appStricmp(*A, *B) < 0; });
	}
	std::stable_sort(Objects.Packages.begin(), Objects.Packages.end(), [](const FPackageRow& A, const FPackageRow& B) { return appStricmp(*A.Name, *B.Name) < 0; });

	// Others may be gone by now.
	const auto IsThere = [&](UObject* Object) { return Object->IsA(UClass::StaticClass()) || std::find(Objects.All.begin(), Objects.All.end(), Object) != Objects.All.end(); };
	if (Objects.Chosen && !IsThere(Objects.Chosen))
		Objects.Chosen = NULL;
	Objects.Recent.erase(std::remove_if(Objects.Recent.begin(), Objects.Recent.end(), [&](UObject* Object) { return !IsThere(Object); }), Objects.Recent.end());

	std::vector<UObject*> Listed;
	if (Objects.Shown == SHOWN_Map)
		Listed = FindUsedAssets(Objects.Class, UsedBy);
	else if (Objects.Shown == SHOWN_Recent)
		Listed = Objects.Recent;
	else if (Objects.Shown == SHOWN_Characters)
		Listed = FindCharacters();
	else
		for (UObject* const Object : Objects.All)
			if (Objects.Shown == SHOWN_All || (!appStricmp(GetAssetPackage(Object)->GetName(), *Objects.Package)
				&& (!Objects.Group.Len() || !appStricmp(*GetAssetGroup(Object), *Objects.Group))))
				Listed.push_back(Object);
	Objects.Listed.clear();
	const ImGuiTextFilter Words(Filter);
	for (UObject* const Object : Listed)
		if (Words.PassFilter(Object->GetName()) && (&Objects != &Pages[PAGE_Textures] || GetKind(Object) & Kinds))
			Objects.Listed.push_back(Object);
	unguard;
}

void FAssetWindow::Choose(UObject* Object, UBOOL bApply)
{
	guard(FAssetWindow::Choose);
	FObjectPage& Objects = *GetObjects();
	if (Objects.Chosen != Object)
	{
		Look.Animation = NAME_None;
		Look.Time = 0.f;
		Look.Distance = 1.f;
		Look.Aside = FVector(0, 0, 0);
		bPlaying = 0;
	}
	Objects.Chosen = Object;
	if (!Object)
		return;
	if (Objects.Shown != SHOWN_Recent)
	{
		Objects.Recent.erase(std::remove(Objects.Recent.begin(), Objects.Recent.end(), Object), Objects.Recent.end());
		Objects.Recent.insert(Objects.Recent.begin(), Object);
		if (Objects.Recent.size() > 100)
			Objects.Recent.pop_back();
	}
	if (UMaterial* const Material = Cast<UMaterial>(Object))
	{
		GUnrealEd->CurrentMaterial = Material;
		UBOOL bSurfaces = 0;
		const UModel* const Model = GUnrealEd->Level->Model;
		for (INT Index = 0; Index < Model->Surfs.Num() && !bSurfaces; ++Index)
			bSurfaces = (Model->Surfs(Index).PolyFlags & PF_Selected) != 0;
		if (bApply && bSurfaces)
			Later([]
			{
				GUnrealEd->Exec(TEXT("POLY SETTEXTURE"), *GLog);
				GUnrealEd->SetChanged(1);
			});
		GUnrealEd->EdCallback(EDC_CurTexChange, 0, 0);
	}
	else if (UStaticMesh* const Mesh = Cast<UStaticMesh>(Object))
		GUnrealEd->CurrentStaticMesh = Mesh;
	unguard;
}

UObject* FAssetWindow::TakeDropped()
{
	UObject* Object = NULL;
	if (ImGui::BeginDragDropTarget())
	{
		if (const ImGuiPayload* const Payload = ImGui::AcceptDragDropPayload(DragKind))
			Object = *(UObject* const*)Payload->Data;
		ImGui::EndDragDropTarget();
	}
	return Object;
}

/*-----------------------------------------------------------------------------
	Lists of objects.
-----------------------------------------------------------------------------*/

// Between two parts. Its place is changed with the mouse.
void FAssetWindow::StepBar(const char* Id, FLOAT& Width, FLOAT Direction)
{
	ImGui::SameLine(0.f, 0.f);
	const FLOAT Thick = ImGui::GetStyle().ItemSpacing.x;
	ImGui::InvisibleButton(Id, ImVec2(Thick, Max(ImGui::GetContentRegionAvail().y, 1.f)));
	if (ImGui::IsItemHovered() || ImGui::IsItemActive())
		ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
	if (ImGui::IsItemActive())
		Width = Max(Width + ImGui::GetIO().MouseDelta.x * Direction, ImGui::GetFontSize() * 8.f);
	ImGui::SameLine(0.f, 0.f);
}

void FAssetWindow::StepGroup(FObjectPage& Objects, INT Direction)
{
	for (const FPackageRow& Row : Objects.Packages)
		if (!appStricmp(*Row.Name, *Objects.Package) && !Row.Groups.empty())
		{
			INT Place = 0;			// All of them.
			for (size_t Index = 0; Index < Row.Groups.size(); ++Index)
				if (Row.Groups[Index] == Objects.Group)
					Place = (INT)Index + 1;
			const INT Count = (INT)Row.Groups.size() + 1;
			Place = (Place + Direction + Count) % Count;
			Objects.Group = Place ? Row.Groups[Place - 1] : FString(TEXT(""));
			Objects.Shown = SHOWN_Package;
			bRefresh = 1;
		}
}

void FAssetWindow::SavePackage(FObjectPage& Objects, UPackage* Package)
{
	guard(FAssetWindow::SavePackage);
	if (!Package)
		return;
	FString Path = FindAssetPath(Package);
	if (!Path.Len())
	{
		static const TCHAR* const Folders[] = { TEXT("../Textures/"), TEXT("../StaticMeshes/"), TEXT("../Animations/"), TEXT("../Prefabs/") };
		Path = FString(Folders[&Objects - Pages]) + Package->GetName() + TEXT(".") + Objects.Extension;
	}
	AskFile(TEXT("Save Package"), *Path, Objects.Extension, 1, 0, [this, Package](const TArray<FString>& Paths)
	{
		SaveAssetPackage(Package, *Paths(0));
		bRefresh = 1;
	});
	unguard;
}

void FAssetWindow::ShowObjectBar(FObjectPage& Objects)
{
	guard(FAssetWindow::ShowObjectBar);
	const INT Kind = (INT)(&Objects - Pages);
	UPackage* Package = NULL;
	for (const FPackageRow& Row : Objects.Packages)
		if (Objects.Shown == SHOWN_Package && !appStricmp(*Row.Name, *Objects.Package))
			Package = Row.Package;
	if (!Package && Objects.Chosen)
		Package = GetAssetPackage(Objects.Chosen);
	if (Kind == PAGE_Textures && AssetButton(ICON_New, "New Material..."))
		NewTexture();
	if (Kind == PAGE_StaticMeshes && AssetButton(ICON_New, "New Static Mesh From the Selected Ones..."))
		MeshFromSelection();
	if (Kind == PAGE_Prefabs && AssetButton(ICON_New, "New Prefab From the Selected Actors..."))
		PrefabFromSelection();
	if (AssetButton(ICON_Open, "Open a Package From Another Folder..."))
		AskFile(TEXT("Open Package"), TEXT("../"), Objects.Extension, 0, 1, [this, &Objects](const TArray<FString>& Paths)
		{
			for (INT Index = 0; Index < Paths.Num(); ++Index)
				if (UPackage* const Opened = LoadAssetPackage(*Paths(Index)))
				{
					Objects.Package = Opened->GetName();
					Objects.Group = TEXT("");
					Objects.Shown = SHOWN_Package;
				}
			bRefresh = 1;
		});
	const FString SaveHint = Package ? FString::Printf(TEXT("Save %s###save"), Package->GetName()) : FString(TEXT("Save the Package###save"));
	if (AssetButton(ICON_Save, *SaveHint.Left(SaveHint.InStr(TEXT("###"))), Package != NULL))
		SavePackage(Objects, Package);
	if (AssetButton(ICON_Plus, "Import..."))
		Import(Objects);
	if (Kind <= PAGE_StaticMeshes && AssetButton(ICON_Prefabs, "Collect What the Map Uses..."))
		CollectForMap();
	ImGui::SameLine(0.f, ImGui::GetFontSize());
	if (AssetButton(ICON_Left, "Previous Group"))
		StepGroup(Objects, -1);
	if (AssetButton(ICON_Right, "Next Group"))
		StepGroup(Objects, 1);
	ImGui::SameLine(0.f, ImGui::GetFontSize());
	ImGui::SetNextItemWidth(ImGui::GetFontSize() * 11.f);
	if (ImGui::InputTextWithHint("##filter", "Name", Filter, sizeof(Filter)))
		bRefresh = 1;
	ImGui::SetItemTooltip("Shows only those with this in their names");
	ImGui::SameLine();
	if (Kind == PAGE_Textures)
	{
		if (AssetButton(ICON_Filter, "Kinds of Materials", true, Kinds != KIND_All))
			ImGui::OpenPopup("kinds");
		if (ImGui::BeginPopup("kinds"))
		{
			static const char* const Names[] = { "Textures", "Shaders", "Modifiers", "Combiners", "Final Blends" };
			for (INT Index = 0; Index < ARRAY_COUNT(Names); ++Index)
				if (ImGui::CheckboxFlags(Names[Index], (unsigned int*)&Kinds, 1u << Index))
					bRefresh = 1;
			if (ImGui::Button("All"))
				Kinds = KIND_All, bRefresh = 1;
			ImGui::SameLine();
			if (ImGui::Button("None"))
				Kinds = 0, bRefresh = 1;
			ImGui::EndPopup();
		}
	}
	if (Kind <= PAGE_StaticMeshes && Objects.Shown == SHOWN_Map)
	{
		if (AssetButton(ICON_EyeCheck, "Where They Are in the Map", true, UsedBy != USED_All))
			ImGui::OpenPopup("usedby");
		if (ImGui::BeginPopup("usedby"))
		{
			static const char* const Names[] = { "Actors", "Sprites", "Brushes", "Static Meshes", "Terrain" };
			for (INT Index = 0; Index < ARRAY_COUNT(Names); ++Index)
				if (ImGui::CheckboxFlags(Names[Index], (unsigned int*)&UsedBy, 1u << Index))
					bRefresh = 1;
			if (ImGui::Button("All"))
				UsedBy = USED_All, bRefresh = 1;
			ImGui::SameLine();
			if (ImGui::Button("None"))
				UsedBy = 0, bRefresh = 1;
			ImGui::EndPopup();
		}
	}
	if (AssetButton(ICON_List, "Names Only", true, bList != 0))
		bList = !bList;
	ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7.f);
	ImGui::BeginDisabled(bList != 0);
	ImGui::SliderFloat("##size", &TileSize, 32.f, 512.f, "%.0f", ImGuiSliderFlags_Logarithmic);
	ImGui::EndDisabled();
	ImGui::SetItemTooltip("Size of the pictures");
	if (Kind == PAGE_Textures)
	{
		ImGui::SameLine();
		bool bApply = bApplyOnClick != 0;
		if (ImGui::Checkbox("Apply on click", &bApply))
			bApplyOnClick = bApply;
		ImGui::SetItemTooltip("A click on a material puts it on the selected surfaces");
	}
	unguard;
}

void FAssetWindow::ShowPackages(FObjectPage& Objects)
{
	guard(FAssetWindow::ShowPackages);
	const auto Source = [&](const char* Label, EShown Shown)
	{
		if (ImGui::Selectable(Label, Objects.Shown == Shown))
		{
			Objects.Shown = Shown;
			bRefresh = 1;
		}
	};
	Source(ICON_Cube "  In the Map", SHOWN_Map);
	Source(ICON_List "  All Loaded", SHOWN_All);
	Source(ICON_Undo "  Recent", SHOWN_Recent);
	if (&Objects == &Pages[PAGE_Animations])
		Source(ICON_Cube "  Characters", SHOWN_Characters);
	ImGui::Separator();
	for (const FPackageRow& Row : Objects.Packages)
	{
		ImGui::PushID(*Row.Name);
		const bool bHere = Objects.Shown == SHOWN_Package && !appStricmp(*Row.Name, *Objects.Package);
		if (!Row.Package)
			ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
		const bool bOpened = ImGui::TreeNodeEx("##package", ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_OpenOnArrow | (bHere && !Objects.Group.Len() ? ImGuiTreeNodeFlags_Selected : 0)
			| (Row.Groups.empty() ? ImGuiTreeNodeFlags_Leaf : 0), "%s%s", *Row.Name, Row.Package && Row.Package->bDirty ? "*" : "");
		if (!Row.Package)
			ImGui::PopStyleColor();
		if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen())
		{
			Objects.Shown = SHOWN_Package;
			Objects.Package = Row.Name;
			Objects.Group = TEXT("");
			bRefresh = 1;
			if (!Row.Package)
				Later([this, Path = Row.Path]
				{
					LoadAssetPackage(*Path);
					bRefresh = 1;
				});
		}
		if (bHere && Objects.bReveal)
			ImGui::SetScrollHereY(0.3f);
		if (ImGui::BeginPopupContextItem())
		{
			if (ImGui::MenuItem(Row.Package ? "Load All of It" : "Load", NULL, false, Row.Path.Len() > 0))
				Later([this, Path = Row.Path]
				{
					LoadAssetPackage(*Path);
					bRefresh = 1;
				});
			if (ImGui::MenuItem("Save...", NULL, false, Row.Package != NULL))
				SavePackage(Objects, Row.Package);
			if (&Objects == &Pages[PAGE_Textures] && Row.Package)
			{
				ImGui::Separator();
				if (ImGui::MenuItem("Remove the Smaller Sizes of All Textures"))
					ForEachTexture(Row.Package, TEXT("Removing sizes"), [](UTexture* Texture) { Texture->CreateMips(0, 0); });
			}
			ImGui::EndPopup();
		}
		else if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip) && Row.Path.Len())
			ImGui::SetTooltip("%s\n%s", *Row.Path, Row.Package ? *FString::Printf(TEXT("%i loaded"), Row.Count) : "Not loaded");
		if (bOpened)
		{
			for (const FString& Group : Row.Groups)
			{
				// A leaf of the tree, so its name starts further right than that of the package.
				ImGui::TreeNodeEx(*Group, ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen | ImGuiTreeNodeFlags_SpanAvailWidth
					| (bHere && Objects.Group == Group ? ImGuiTreeNodeFlags_Selected : 0));
				if (ImGui::IsItemClicked())
				{
					Objects.Shown = SHOWN_Package;
					Objects.Package = Row.Name;
					Objects.Group = Group;
					bRefresh = 1;
				}
			}
			ImGui::TreePop();
		}
		ImGui::PopID();
	}
	unguard;
}

void FAssetWindow::ShowTile(FObjectPage& Objects, UObject* Object, FLOAT Size)
{
	guard(FAssetWindow::ShowTile);
	ImGui::PushID(Object);
	const bool bChosen = Objects.Chosen == Object;
	// All characters start alike, which would be all that fits under a tile.
	const TCHAR* Title = Object->GetName();
	if (Object->IsA(UClass::StaticClass()) && !appStrnicmp(Title, TEXT("UCPawn_"), 7))
		Title += 7;
	const ImGuiStyle& Style = ImGui::GetStyle();
	if (bList)
	{
		if (ImGui::Selectable(Title, bChosen, ImGuiSelectableFlags_AllowDoubleClick))
			Choose(Object, bApplyOnClick);
		ImGui::SameLine(ImGui::GetFontSize() * 18.f);
		ImGui::TextDisabled("%s  %s", Object->GetClass()->GetName(), *DescribeAsset(Object));
	}
	else
	{
		const ImVec2 Corner = ImGui::GetCursorScreenPos();
		const FLOAT Line = ImGui::GetTextLineHeight();
		const ImVec2 End(Corner.x + Size, Corner.y + Size + Line + Style.FramePadding.y);
		if (ImGui::InvisibleButton("tile", ImVec2(End.x - Corner.x, End.y - Corner.y)))
			Choose(Object, bApplyOnClick);
		ImDrawList* const Draw = ImGui::GetWindowDrawList();
		const bool bHovered = ImGui::IsItemHovered();
		if (bChosen || bHovered)
			Draw->AddRectFilled(ImVec2(Corner.x - 3.f, Corner.y - 3.f), ImVec2(End.x + 3.f, End.y + 1.f), ImGui::GetColorU32(bChosen ? ImGuiCol_Header : ImGuiCol_FrameBgHovered), 4.f);
		Draw->AddRectFilled(Corner, ImVec2(Corner.x + Size, Corner.y + Size), IM_COL32(0, 0, 0, 90), 3.f);
		ImTextureID Picture = 0;
		FLOAT Width = Size, Height = Size;
		if (UMaterial* const Material = Cast<UMaterial>(Object))
		{
			Picture = GuiPicture(Material);
			const FLOAT U = Max(Material->MaterialUSize(), 1), V = Max(Material->MaterialVSize(), 1);
			Width = Size * Min(U / V, 1.f);
			Height = Size * Min(V / U, 1.f);
		}
		else if (Object->IsA(UPrimitive::StaticClass()) || Object->IsA(UClass::StaticClass()))
			Picture = Pictures.GetSmall(Object);
		if (Picture)
		{
			const ImVec2 At(Corner.x + (Size - Width) / 2.f, Corner.y + (Size - Height) / 2.f);
			Draw->AddImage(Picture, At, ImVec2(At.x + Width, At.y + Height));
		}
		else
			Draw->AddText(NULL, Size * 0.4f, ImVec2(Corner.x + Size * 0.3f, Corner.y + Size * 0.3f), ImGui::GetColorU32(ImGuiCol_TextDisabled), ICON_Prefabs);
		const DWORD Kind = &Objects == &Pages[PAGE_Textures] ? GetKind(Object) : KIND_Textures;
		if (Kind != KIND_Textures && Size >= 64.f)
			Draw->AddText(ImVec2(Corner.x + 3.f, Corner.y + 2.f), IM_COL32(255, 205, 90, 255), Kind == KIND_Shaders ? "S" : Kind == KIND_Combiners ? "C" : Kind == KIND_FinalBlends ? "F" : "M");
		ImGui::RenderTextEllipsis(Draw, ImVec2(Corner.x, Corner.y + Size + Style.FramePadding.y * 0.5f), ImVec2(End.x, End.y), End.x, Title, NULL, NULL);
	}
	if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
	{
		if (UMaterial* const Material = Cast<UMaterial>(Object))
			Later([this, Material] { OpenMaterial(Material); });
		if (Object->IsA(UStaticMesh::StaticClass()))
			RunFor(Object, TEXT("STATICMESH ADD NAME=%s SNAP=1"));
		else if (&Objects == &Pages[PAGE_Prefabs])
			Later([Object] { AddPrefab(Object, GUnrealEd->ClickLocation); });
	}
	if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceAllowNullID))
	{
		ImGui::SetDragDropPayload(DragKind, &Object, sizeof(Object));
		ImGui::TextUnformatted(Object->GetName());
		ImGui::EndDragDropSource();
	}
	if (ImGui::BeginPopupContextItem("menu"))
	{
		if (ImGui::IsWindowAppearing())
			Choose(Object, 0);
		ShowTools(Objects, Object);
		ImGui::EndPopup();
	}
	else if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip))
		ImGui::SetTooltip("%s\n%s  %s", Object->GetPathName(), Object->GetClass()->GetName(), *DescribeAsset(Object));
	ImGui::PopID();
	unguard;
}

void FAssetWindow::ShowTiles(FObjectPage& Objects)
{
	guard(FAssetWindow::ShowTiles);
	const INT Count = (INT)Objects.Listed.size();
	if (!Count)
	{
		Objects.bReveal = 0;
		ImGui::TextDisabled(Filter[0] ? "Nothing has this name here" : Objects.Shown == SHOWN_Package ? "Choose a package at the left side" : "Nothing");
		return;
	}
	const FLOAT Gap = ImGui::GetStyle().ItemSpacing.x + 2.f;
	const INT Columns = bList ? 1 : Max(appFloor((ImGui::GetContentRegionAvail().x + Gap) / (TileSize + Gap)), 1);
	if (Objects.bReveal)
	{
		Objects.bReveal = 0;
		for (INT Index = 0; Index < Count; ++Index)
			if (Objects.Listed[Index] == Objects.Chosen)
			{
				const FLOAT Row = bList ? ImGui::GetTextLineHeightWithSpacing() : TileSize + ImGui::GetTextLineHeight() + ImGui::GetStyle().FramePadding.y + ImGui::GetStyle().ItemSpacing.y;
				ImGui::SetScrollY(Max(Row * (Index / Columns) - ImGui::GetWindowHeight() * 0.3f, 0.f));
			}
	}
	ImGuiListClipper Clipper;
	Clipper.Begin((Count + Columns - 1) / Columns);
	while (Clipper.Step())
		for (INT Row = Clipper.DisplayStart; Row < Clipper.DisplayEnd; ++Row)
			for (INT Column = 0; Column < Columns && Row * Columns + Column < Count; ++Column)
			{
				if (Column)
					ImGui::SameLine(0.f, Gap);
				ShowTile(Objects, Objects.Listed[Row * Columns + Column], TileSize);
			}
	unguard;
}

void FAssetWindow::ShowObjects(FObjectPage& Objects)
{
	guard(FAssetWindow::ShowObjects);
	const FLOAT Em = ImGui::GetFontSize();
	if (!TreeWidth)
		TreeWidth = Em * 13.f;
	if (!DetailsWidth)
		DetailsWidth = Em * 21.f;
	ShowObjectBar(Objects);
	ImGui::Dummy(ImVec2(0, 0));
	if (ImGui::BeginChild("##packages", ImVec2(TreeWidth, 0)))
		ShowPackages(Objects);
	ImGui::EndChild();
	StepBar("##left", TreeWidth, 1.f);
	const FLOAT Middle = Max(ImGui::GetContentRegionAvail().x - DetailsWidth - ImGui::GetStyle().ItemSpacing.x, Em * 8.f);
	if (ImGui::BeginChild("##list", ImVec2(Middle, 0), ImGuiChildFlags_AlwaysUseWindowPadding))
	{
		if (ImGui::IsWindowHovered() && ImGui::GetIO().KeyCtrl && ImGui::GetIO().MouseWheel && !bList)
			TileSize = Clamp(TileSize * (ImGui::GetIO().MouseWheel > 0.f ? 1.25f : 0.8f), 32.f, 512.f);
		ShowTiles(Objects);
	}
	ImGui::EndChild();
	StepBar("##right", DetailsWidth, -1.f);
	if (ImGui::BeginChild("##details", ImVec2(0, 0)))
		ShowDetails(Objects);
	ImGui::EndChild();
	unguard;
}

/*-----------------------------------------------------------------------------
	Questions.
-----------------------------------------------------------------------------*/

void FAssetWindow::AskFile(const TCHAR* Title, const TCHAR* Path, const TCHAR* Extension, UBOOL bSave, UBOOL bSeveral, std::function<void(const TArray<FString>& Paths)> Take)
{
	TakeFiles = Take;
	FileDialog.Open(Title, Path, Extension, bSave, bSeveral);
}

void FAssetWindow::ShowFiles()
{
	if (!TakeFiles)
		return;
	FString Path;
	const FFileDialog::EResult Result = FileDialog.Show(Path);
	if (Result == FFileDialog::Nothing)
		return;
	const auto Take = TakeFiles;
	TakeFiles = nullptr;
	if (Result != FFileDialog::Chosen)
		return;
	TArray<FString> Paths = FileDialog.GetPaths();
	if (!Paths.Num())
		new(Paths) FString(Path);
	Later([Take, Paths] { Take(Paths); });
}

// The fields begin with the place of another object, or with the package that is shown.
void FAssetWindow::Ask(const TCHAR* Title, const TCHAR* Button, DWORD Fields, UObject* Like, std::function<FString()> Act)
{
	guard(FAssetWindow::Ask);
	FQuestion New;
	New.Title = Title;
	New.Button = Button;
	New.Fields = Fields;
	New.Act = Act;
	const auto Copy = [](char (&To)[64], const TCHAR* From) { appStrncpy(To, From, ARRAY_COUNT(To)); };
	if (Like)
	{
		Copy(New.Package, GetAssetPackage(Like)->GetName());
		Copy(New.Group, *GetAssetGroup(Like));
		Copy(New.Name, Like->GetName());
	}
	else if (const FObjectPage* const Objects = GetObjects())
	{
		Copy(New.Package, Objects->Package.Len() ? *Objects->Package : TEXT("MyPackage"));
		Copy(New.Group, *Objects->Group);
	}
	Question = New;
	bAsk = 1;
	unguard;
}

UBOOL IsName(const char* Text)
{
	for (const char* Place = Text; *Place; ++Place)
		if (!((*Place >= 'a' && *Place <= 'z') || (*Place >= 'A' && *Place <= 'Z') || (*Place >= '0' && *Place <= '9') || *Place == '_' || *Place == '-' || *Place == '+'))
			return 0;
	return *Text != 0;
}

FString FAssetWindow::CheckPlace() const
{
	if ((Question.Fields & FIELD_Package && !IsName(Question.Package)) || (Question.Fields & FIELD_Name && !IsName(Question.Name))
		|| (Question.Fields & FIELD_Group && Question.Group[0] && !IsName(Question.Group)))
		return TEXT("Names are letters, digits, _, - and +");
	return TEXT("");
}

FString FAssetWindow::GetPlace() const
{
	return FString(Question.Package) + TEXT(".") + (Question.Group[0] ? FString(Question.Group) + TEXT(".") : FString(TEXT(""))) + FString(Question.Name);
}

void FAssetWindow::ShowQuestion()
{
	guard(FAssetWindow::ShowQuestion);
	const FString Title = Question.Title + TEXT("###assetquestion");
	if (bAsk && !ImGui::IsPopupOpen("###assetquestion"))
		ImGui::OpenPopup("###assetquestion");
	ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
	if (!ImGui::BeginPopupModal(*Title, NULL, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings))
		return;
	if (!bAsk)
	{
		ImGui::CloseCurrentPopup();
		ImGui::EndPopup();
		return;
	}
	const FLOAT Em = ImGui::GetFontSize();
	if (Question.Text.Len())
	{
		ImGui::PushTextWrapPos(Em * 28.f);
		ImGui::TextUnformatted(*Question.Text);
		ImGui::PopTextWrapPos();
	}
	UBOOL bGo = 0, bFirst = ImGui::IsWindowAppearing();
	const auto Field = [&](DWORD Kind, const char* Label, char (&Text)[64])
	{
		if (!(Question.Fields & Kind))
			return;
		ImGui::AlignTextToFramePadding();
		ImGui::TextUnformatted(Label);
		ImGui::SameLine(Em * 6.f);
		ImGui::SetNextItemWidth(Em * 18.f);
		bGo |= ImGui::InputText(*(FString(TEXT("##")) + Label), Text, sizeof(Text), ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
		if (bFirst)
			ImGui::SetKeyboardFocusHere(-1);
		bFirst = 0;
	};
	Field(FIELD_Name, "Name", Question.Name);
	Field(FIELD_Group, "Group", Question.Group);
	Field(FIELD_Package, "Package", Question.Package);
	if (Question.ShowMore)
		Question.ShowMore();
	if (Question.Problem.Len())
		ImGui::TextColored(ImVec4(1.f, 0.42f, 0.36f, 1.f), "%s", *Question.Problem);
	ImGui::Spacing();
	const ImVec2 Size(Em * 7.f, 0);
	bGo |= ImGui::Button(*Question.Button, Size);
	ImGui::SameLine();
	if (ImGui::Button("Cancel", Size) || ImGui::IsKeyPressed(ImGuiKey_Escape, false))
		bAsk = 0;
	else if (bGo)
	{
		Question.Problem = CheckPlace();
		if (!Question.Problem.Len())
			Later([this]
			{
				const auto Act = Question.Act;
				Question.Problem = Act();
				if (!Question.Problem.Len())
					bAsk = 0;
				bRefresh = 1;
			});
	}
	ImGui::EndPopup();
	unguard;
}

/*-----------------------------------------------------------------------------
	The window.
-----------------------------------------------------------------------------*/

void FAssetWindow::Show()
{
	guard(FAssetWindow::Show);
	bVisible = 0;
	if (!bOpen)
		return;
	ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * 75.f, ImGui::GetFontSize() * 36.f), ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
	bool bStays = true;
	if (ImGui::Begin("Assets", &bStays, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))
	{
		bVisible = 1;
		if (ImGui::BeginTabBar("##pages", ImGuiTabBarFlags_DrawSelectedOverline))
		{
			static const char* const Labels[] = { ICON_Textures "  Textures", ICON_StaticMeshes "  Static Meshes", ICON_Animations "  Animations", ICON_Prefabs "  Prefabs",
				ICON_Classes "  Classes", ICON_Groups "  Groups", ICON_Sounds "  Sounds", ICON_Music "  Music" };
			const INT Wanted = WantedPage;
			WantedPage = INDEX_NONE;
			for (INT Index = 0; Index < NUM_PAGES; ++Index)
				if (ImGui::BeginTabItem(Labels[Index], NULL, Wanted == Index ? ImGuiTabItemFlags_SetSelected : 0))
				{
					if (Page != Index && (Wanted == INDEX_NONE || Wanted == Index))
					{
						Page = Index;
						Filter[0] = 0;
						bRefresh = 1;
					}
					ImGui::EndTabItem();
				}
			ImGui::EndTabBar();
		}
		if (bRefresh)
			Update();
		ImGui::PushID(Page);
		if (FObjectPage* const Objects = GetObjects())
			ShowObjects(*Objects);
		else if (Page == PAGE_Classes)
			ShowClasses();
		else if (Page == PAGE_Groups)
			ShowGroupList();
		else if (Page == PAGE_Sounds)
			ShowSounds();
		else
			ShowSongs();
		ImGui::PopID();
		ShowQuestion();
		ShowFiles();
	}
	ImGui::End();
	bOpen = bStays;
	for (const FObjectPage& Objects : Pages)
	{
		if (Objects.Chosen)
			GTools.Kept.AddItem(Objects.Chosen);
		for (UObject* const Object : Objects.Recent)
			GTools.Kept.AddItem(Object);
	}
	unguard;
}
