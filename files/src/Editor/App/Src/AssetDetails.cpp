// The right side of the window for assets: a large picture, the variables, and what can be done with an object.
#include <algorithm>
#include <memory>

#include "AssetWindow.h"
#include "CharacterAssets.h"
#include "EditorIcons.h"
#include "GuiDrawing.h"
#include "imgui_internal.h"

static const TCHAR* const ImageFiles = TEXT("tga;pcx;bmp;dds");

static FString GetFileName(const FString& Path)
{
	const INT Slash = Max(Path.InStr(TEXT("/"), 1), Path.InStr(TEXT("\\"), 1));
	FString Name = Path.Mid(Slash + 1);
	const INT Dot = Name.InStr(TEXT("."), 1);
	if (Dot != INDEX_NONE)
		Name = Name.Left(Dot);
	TCHAR* const Letters = const_cast<TCHAR*>(*Name);
	for (INT Index = 0; Index < Name.Len(); ++Index)
		if (!appIsAlnum(Letters[Index]))
			Letters[Index] = '_';
	return Name;
}

FString DescribeAsset(UObject* Object)
{
	guard(DescribeAsset);
	if (UTexture* const Texture = Cast<UTexture>(Object))
		return FString::Printf(TEXT("%i x %i %s"), Texture->USize, Texture->VSize, *Texture->GetFormatDesc());
	if (UMaterial* const Material = Cast<UMaterial>(Object))
		return Material->MaterialUSize() > 0 ? FString::Printf(TEXT("%i x %i"), Material->MaterialUSize(), Material->MaterialVSize()) : FString(TEXT(""));
	if (const UStaticMesh* const Mesh = Cast<UStaticMesh>(Object))
	{
		INT Triangles = 0;
		for (INT Index = 0; Index < Mesh->Sections.Num(); ++Index)
			Triangles += Mesh->Sections(Index).NumTriangles;
		return FString::Printf(TEXT("%i triangles"), Triangles);
	}
	if (const USkeletalMesh* const Mesh = Cast<USkeletalMesh>(Object))
		return FString::Printf(TEXT("%i bones"), Mesh->RefSkeleton.Num());
	return TEXT("");
	unguard;
}

// The name of the object goes to the place of %s.
void FAssetWindow::RunFor(UObject* Object, const FString& Command)
{
	Later([this, Text = FString::Printf(*Command, Object->GetPathName()), Object]
	{
		GUnrealEd->Exec(*Text, *GLog);
		Pictures.Forget(Object);
		GUnrealEd->EdCallback(EDC_RedrawAllViewports, 0, 0);
		bRefresh = 1;
	});
}

/*-----------------------------------------------------------------------------
	What is made anew.
-----------------------------------------------------------------------------*/

void FAssetWindow::NewTexture()
{
	guard(FAssetWindow::NewTexture);
	if (!NewTextureClass.Len())
		NewTextureClass = TEXT("Shader");
	Ask(TEXT("New Material"), TEXT("Create"), FIELD_Place, NULL, [this]() -> FString
	{
		if (FindObject<UMaterial>(NULL, *GetPlace()))
			return TEXT("There is one with this name already");
		GUnrealEd->Exec(*FString::Printf(TEXT("TEXTURE NEW NAME=\"%s\" CLASS=\"%s\" GROUP=\"%s\" USIZE=%i VSIZE=%i PACKAGE=\"%s\""), Question.Name, *NewTextureClass,
			Question.Group, NewSize[0], NewSize[1], Question.Package), *GLog);
		UMaterial* const Material = FindObject<UMaterial>(NULL, *GetPlace());
		if (!Material)
			return TEXT("It was not made, the log tells why");
		FObjectPage& Objects = Pages[PAGE_Textures];
		Objects.Shown = SHOWN_Package;
		Objects.Package = Question.Package;
		Objects.Group = Question.Group;
		Objects.bReveal = 1;
		Choose(Material, 0);
		if (!Material->IsA(UBitmapMaterial::StaticClass()))
			OpenMaterial(Material);
		return TEXT("");
	});
	Question.ShowMore = [this]
	{
		const FLOAT Em = ImGui::GetFontSize();
		ImGui::AlignTextToFramePadding();
		ImGui::TextUnformatted("Class");
		ImGui::SameLine(Em * 6.f);
		ImGui::SetNextItemWidth(Em * 18.f);
		UClass* Chosen = NULL;
		if (ImGui::BeginCombo("##class", *NewTextureClass, ImGuiComboFlags_HeightLarge))
		{
			std::vector<UClass*> Classes;
			for (TObjectIterator<UClass> It; It; ++It)
				if (It->IsChildOf(UMaterial::StaticClass()) && !(It->ClassFlags & CLASS_Abstract) && (!It->IsChildOf(UBitmapMaterial::StaticClass()) || It->IsChildOf(UTexture::StaticClass())))
					Classes.push_back(*It);
			std::sort(Classes.begin(), Classes.end(), [](UClass* A, UClass* B) { return appStricmp(A->GetName(), B->GetName()) < 0; });
			for (UClass* const Class : Classes)
				if (ImGui::Selectable(Class->GetName(), NewTextureClass == Class->GetName()))
					NewTextureClass = Class->GetName();
			ImGui::EndCombo();
		}
		Chosen = FindObject<UClass>(ANY_PACKAGE, *NewTextureClass);
		if (!Chosen || !Chosen->IsChildOf(UTexture::StaticClass()))
			return;
		ImGui::AlignTextToFramePadding();
		ImGui::TextUnformatted("Size");
		for (INT Side = 0; Side < 2; ++Side)
		{
			ImGui::SameLine(Side ? 0.f : Em * 6.f);
			ImGui::SetNextItemWidth(Em * 6.f);
			if (ImGui::BeginCombo(Side ? "##v" : "##u", *FString::Printf(TEXT("%i"), NewSize[Side])))
			{
				for (INT Size = 1; Size <= 2048; Size *= 2)
					if (ImGui::Selectable(*FString::Printf(TEXT("%i"), Size), NewSize[Side] == Size))
						NewSize[Side] = Size;
				ImGui::EndCombo();
			}
		}
	};
	unguard;
}

void FAssetWindow::MeshFromSelection()
{
	guard(FAssetWindow::MeshFromSelection);
	Ask(TEXT("New Static Mesh"), TEXT("Create"), FIELD_Place, NULL, [this]() -> FString
	{
		if (FindObject<UStaticMesh>(NULL, *GetPlace()))
			return TEXT("There is one with this name already");
		GUnrealEd->Exec(*FString::Printf(TEXT("STATICMESH FROM SELECTION PACKAGE=%s %s%s NAME=%s"), Question.Package, Question.Group[0] ? "GROUP=" : "", Question.Group, Question.Name), *GLog);
		UStaticMesh* const Mesh = FindObject<UStaticMesh>(NULL, *GetPlace());
		if (!Mesh)
			return TEXT("Nothing that is selected has triangles");
		FObjectPage& Objects = Pages[PAGE_StaticMeshes];
		Objects.Shown = SHOWN_Package;
		Objects.Package = Question.Package;
		Objects.Group = Question.Group;
		Objects.bReveal = 1;
		Choose(Mesh, 0);
		return TEXT("");
	});
	Question.Text = TEXT("It is made of the brushes, static meshes and other meshes that are selected. Its middle is the pivot.");
	unguard;
}

void FAssetWindow::CollectForMap()
{
	guard(FAssetWindow::CollectForMap);
	struct FSource
	{
		const UPackage*	Package;
		INT				Count;
		bool			bTake;
	};
	struct FChoice
	{
		bool					bMaterials = true, bMeshes = true, bGroups = true, bUse = true, bStale = true;
		char					MaterialPackage[64] = "", MeshPackage[64] = "";
		std::vector<UObject*>	Assets;
		std::vector<FSource>	Sources;
	};
	const auto Choice = std::make_shared<FChoice>();
	FString Map = GetFileName(GetMapPath());
	if (!Map.Len())
		Map = TEXT("MyMap");
	appStrncpy(Choice->MaterialPackage, *(Map + TEXT("-Textures")), ARRAY_COUNT(Choice->MaterialPackage));
	appStrncpy(Choice->MeshPackage, *(Map + TEXT("-Meshes")), ARRAY_COUNT(Choice->MeshPackage));
	Ask(TEXT("Collect What the Map Uses"), TEXT("Collect"), 0, NULL, [this, Choice]() -> FString
	{
		FCollection Options;
		Options.MaterialPackage = Choice->bMaterials ? Choice->MaterialPackage : TEXT("");
		Options.MeshPackage = Choice->bMeshes ? Choice->MeshPackage : TEXT("");
		Options.bGroups = Choice->bGroups;
		Options.bUse = Choice->bUse;
		if ((Choice->bMaterials && !IsName(Choice->MaterialPackage)) || (Choice->bMeshes && !IsName(Choice->MeshPackage)))
			return TEXT("Names are letters, digits, _, - and +");
		std::vector<UObject*> Taken;
		for (UObject* const Asset : Choice->Assets)
			for (const FSource& Source : Choice->Sources)
				if (Source.bTake && Source.Package == GetAssetPackage(Asset))
					Taken.push_back(Asset);
		if (!CollectAssets(Taken, Options))
			return TEXT("There is nothing to collect");
		bRefresh = 1;
		return TEXT("");
	});
	Question.Text = TEXT("Copies of what the map needs go into packages of its own. These still have to be saved. With \"Use the copies\" the steps for Undo are lost.");
	Question.ShowMore = [Choice]
	{
		const FLOAT Em = ImGui::GetFontSize();
		const auto Kind = [&](const char* Label, bool& bOn, char (&Package)[64])
		{
			Choice->bStale |= ImGui::Checkbox(Label, &bOn);
			ImGui::SameLine(Em * 10.f);
			ImGui::SetNextItemWidth(Em * 18.f);
			ImGui::BeginDisabled(!bOn);
			ImGui::InputText(*(FString(TEXT("##")) + Label), Package, sizeof(Package));
			ImGui::EndDisabled();
		};
		Kind("Materials", Choice->bMaterials, Choice->MaterialPackage);
		Kind("Static Meshes", Choice->bMeshes, Choice->MeshPackage);
		if (Choice->bStale)
		{
			Choice->bStale = false;
			Choice->Assets = FindForeignAssets(Choice->bMaterials, Choice->bMeshes);
			Choice->Sources.clear();
			for (const UObject* const Asset : Choice->Assets)
			{
				const UPackage* const Package = GetAssetPackage(Asset);
				const auto Same = std::find_if(Choice->Sources.begin(), Choice->Sources.end(), [&](const FSource& Source) { return Source.Package == Package; });
				if (Same != Choice->Sources.end())
					++Same->Count;
				else		// Everybody has these.
					Choice->Sources.push_back({ Package, 1, appStricmp(Package->GetName(), TEXT("Engine")) && appStricmp(Package->GetName(), TEXT("Editor")) });
			}
		}
		ImGui::Checkbox("A group for each package they come from", &Choice->bGroups);
		ImGui::Checkbox("Use the copies in the map", &Choice->bUse);
		if (ImGui::BeginChild("##from", ImVec2(Em * 28.f, Em * 12.f), ImGuiChildFlags_Borders))
			for (FSource& Source : Choice->Sources)
				ImGui::Checkbox(*FString::Printf(TEXT("%s (%i)###%s"), Source.Package->GetName(), Source.Count, Source.Package->GetName()), &Source.bTake);
		ImGui::EndChild();
	};
	unguard;
}

void FAssetWindow::PrefabFromSelection()
{
	guard(FAssetWindow::PrefabFromSelection);
	Ask(TEXT("New Prefab"), TEXT("Create"), FIELD_Place, NULL, [this]() -> FString
	{
		if (UObject::StaticFindObject(GetPrefabClass(), NULL, *GetPlace()))
			return TEXT("There is one with this name already");
		UObject* const Prefab = MakePrefab(Question.Package, Question.Group, Question.Name);
		if (!Prefab)
			return TEXT("No actor is selected");
		FObjectPage& Objects = Pages[PAGE_Prefabs];
		Objects.Shown = SHOWN_Package;
		Objects.Package = Question.Package;
		Objects.Group = Question.Group;
		Choose(Prefab, 0);
		return TEXT("");
	});
	unguard;
}

/*-----------------------------------------------------------------------------
	Files of other programs.
-----------------------------------------------------------------------------*/

void FAssetWindow::Import(FObjectPage& Objects)
{
	guard(FAssetWindow::Import);
	const INT Kind = (INT)(&Objects - Pages);
	static const TCHAR* const Extensions[] = { ImageFiles, TEXT("ase;lwo;t3d"), TEXT("psk;psa"), TEXT("t3d") };
	AskFile(TEXT("Import"), TEXT("../"), Extensions[Kind], 0, 1, [this, Kind, &Objects](const TArray<FString>& Paths)
	{
		Ask(TEXT("Import"), TEXT("Import"), Paths.Num() > 1 ? FIELD_Package | FIELD_Group : FIELD_Place, NULL, [this, Kind, Paths, &Objects]() -> FString
		{
			INT Done = 0;
			UObject* Last = NULL;
			for (INT Index = 0; Index < Paths.Num(); ++Index)
			{
				if (Paths.Num() > 1)
					appStrncpy(Question.Name, *GetFileName(Paths(Index)), ARRAY_COUNT(Question.Name));
				const FString Place = FString::Printf(TEXT("FILE=\"%s\" NAME=\"%s\" PACKAGE=\"%s\"%s"), *Paths(Index), Question.Name, Question.Package,
					Question.Group[0] ? *FString::Printf(TEXT(" GROUP=\"%s\""), Question.Group) : TEXT(""));
				static const TCHAR* const Words[] = { TEXT("TEXTURE"), TEXT("STATICMESH"), TEXT("NEWANIM"), TEXT("PREFAB") };
				GUnrealEd->Exec(*(FString(Words[Kind]) + TEXT(" IMPORT ") + Place + (Kind == PAGE_Textures ? FString::Printf(TEXT(" MIPS=%i MASKED=%i"), bMips, bMasked) : Kind != PAGE_Animations ? FString(TEXT(""))
					: FString::Printf(TEXT(" BROWSER=1 COMP=%f"), KeysToKeep) + (bMayaAxes ? TEXT(" YAW=-64 PITCH=0 ROLL=64") : TEXT("")))), *GLog);
				if (Kind == PAGE_Animations)
					ShownMesh = NULL;
				UObject* Made = UObject::StaticFindObject(Kind == PAGE_Animations ? UObject::StaticClass() : Objects.Class, NULL, *GetPlace());
				if (!Made)				// Some importers do not know of groups.
					Made = UObject::StaticFindObject(UObject::StaticClass(), NULL, *(FString(Question.Package) + TEXT(".") + FString(Question.Name)));
				if (Made)
				{
					++Done;
					Last = Made;
					Pictures.Forget(Made);
					LoadRest(GetAssetPackage(Made));
					MarkChanged(Made);
				}
				else
					debugf(NAME_Warning, TEXT("%s was not imported"), *Paths(Index));
			}
			if (!Done)
				return TEXT("It cannot be read, the log tells why");
			if (UMeshAnimation* const Set = Cast<UMeshAnimation>(Last))		// To be tried with the mesh that is shown.
			{
				Look.Set = Set;
				Look.Animation = NAME_None;
			}
			Objects.Shown = SHOWN_Package;
			Objects.Package = Question.Package;
			Objects.Group = Question.Group;
			Objects.bReveal = 1;
			if (Last->IsA(Objects.Class))
				Choose(Last, 0);
			debugf(TEXT("Imported %i of %i files into %s"), Done, Paths.Num(), Question.Package);
			return TEXT("");
		});
		if (Paths.Num() > 1)
			Question.Text = FString::Printf(TEXT("%i files. They keep their names."), Paths.Num());
		else
			appStrncpy(Question.Name, *GetFileName(Paths(0)), ARRAY_COUNT(Question.Name));
		if (Kind == PAGE_Textures)
			Question.ShowMore = [this]
			{
				bool bSizes = bMips != 0, bHoles = bMasked != 0;
				ImGui::Checkbox("Make smaller sizes for the distance", &bSizes);
				ImGui::Checkbox("Masked: the first color is a hole", &bHoles);
				bMips = bSizes;
				bMasked = bHoles;
			};
		if (Kind == PAGE_Animations)
			Question.ShowMore = [this]
			{
				bool bTurned = bMayaAxes != 0;
				ImGui::Checkbox("Meshes are from Maya, turn them", &bTurned);
				bMayaAxes = bTurned;
				ImGui::SliderFloat("Part of the keys to keep", &KeysToKeep, 0.01f, 1.f, "%.2f");
			};
	});
	unguard;
}

void FAssetWindow::Export(UObject* Object)
{
	guard(FAssetWindow::Export);
	const TCHAR* Extensions = TEXT("t3d");
	if (const UTexture* const Texture = Cast<UTexture>(Object))
		Extensions = Texture->Format == TEXF_P8 ? TEXT("bmp;pcx;tga") : Texture->Format == TEXF_RGBA8 ? TEXT("tga;bmp") : TEXT("dds");
	FString First = Extensions;
	if (First.InStr(TEXT(";")) != INDEX_NONE)
		First = First.Left(First.InStr(TEXT(";")));
	AskFile(TEXT("Export"), *(FString(TEXT("../")) + Object->GetName() + TEXT(".") + First), Extensions, 1, 0, [Object](const TArray<FString>& Paths)
	{
		GUnrealEd->Exec(*FString::Printf(TEXT("OBJ EXPORT TYPE=%s NAME=\"%s\" FILE=\"%s\""), Object->GetClass()->GetName(), Object->GetPathName(), *Paths(0)), *GLog);
		debugf(GFileManager->FileSize(*Paths(0)) > 0 ? NAME_Log : NAME_Warning, GFileManager->FileSize(*Paths(0)) > 0 ? TEXT("Exported %s") : TEXT("There is no writer for %s"), *Paths(0));
	});
	unguard;
}

/*-----------------------------------------------------------------------------
	What can be done with an object.
-----------------------------------------------------------------------------*/

void FAssetWindow::DeleteObject(UObject* Object)
{
	guard(FAssetWindow::DeleteObject);
	const std::vector<UObject*> Users = FindUsers(Object);
	Ask(TEXT("Delete"), TEXT("Delete"), 0, Object, [this, Object]() -> FString
	{
		Pictures.Forget(Object);
		for (FObjectPage& Objects : Pages)
		{
			if (Objects.Chosen == Object)
				Objects.Chosen = NULL;
			Objects.Recent.erase(std::remove(Objects.Recent.begin(), Objects.Recent.end(), Object), Objects.Recent.end());
		}
		GTools.Kept.RemoveItem(Object);
		Edited.Empty();
		DeleteAsset(Object);
		return TEXT("");
	});
	Question.Text = FString::Printf(TEXT("Delete %s?"), Object->GetPathName());
	if (!Users.empty())
	{
		Question.Text += FString::Printf(TEXT("\n\n%i others use it and will have nothing in its place. The steps for Undo are lost.\n"), (INT)Users.size());
		for (size_t Index = 0; Index < Users.size() && Index < 12; ++Index)
			Question.Text += FString(TEXT("\n")) + Users[Index]->GetPathName();
		if (Users.size() > 12)
			Question.Text += TEXT("\n...");
	}
	unguard;
}

void FAssetWindow::ReplaceObject(UObject* Object)
{
	guard(FAssetWindow::ReplaceObject);
	Ask(TEXT("Replace"), TEXT("Replace"), FIELD_Place, Object, [this, Object]() -> FString
	{
		UObject* const Other = UObject::StaticFindObject(GetObjects()->Class, NULL, *GetPlace());
		if (!Other)
			return TEXT("Nothing with this name is loaded");
		if (Other == Object)
			return TEXT("That is the same one");
		debugf(TEXT("%i places have %s now instead of %s"), ReplaceAsset(Object, Other), Other->GetPathName(), Object->GetPathName());
		GUnrealEd->EdCallback(EDC_RedrawAllViewports, 0, 0);
		return TEXT("");
	});
	Question.Text = FString::Printf(TEXT("All that is loaded and uses %s gets this one:"), Object->GetPathName());
	unguard;
}

void FAssetWindow::ForEachTexture(UPackage* Package, const TCHAR* Step, std::function<void(UTexture* Texture)> Task)
{
	Later([this, Package, Step, Task]
	{
		LoadRest(Package);
		GWarn->BeginSlowTask(Step, 1);
		const std::vector<UObject*> All = FindAssets(UTexture::StaticClass());
		for (size_t Index = 0; Index < All.size(); ++Index)
			if (GetAssetPackage(All[Index]) == Package)
			{
				GWarn->StatusUpdatef((INT)Index, (INT)All.size(), Step);
				Task(CastChecked<UTexture>(All[Index]));
			}
		GWarn->EndSlowTask();
		Package->bDirty = 1;
		bRefresh = 1;
	});
}

void FAssetWindow::ShowTextureTools(UMaterial* Material)
{
	guard(FAssetWindow::ShowTextureTools);
	if (ImGui::MenuItem("Edit Its Parts"))
		Later([this, Material] { OpenMaterial(Material); });
	if (ImGui::MenuItem("Put on the Selected Surfaces"))
		Later([Material]
		{
			GUnrealEd->CurrentMaterial = Material;
			GUnrealEd->Exec(TEXT("POLY SETTEXTURE"), *GLog);
			GUnrealEd->SetChanged(1);
		});
	if (ImGui::MenuItem("Select the Surfaces With It"))
		Later([Material]
		{
			GUnrealEd->CurrentMaterial = Material;
			GUnrealEd->Exec(TEXT("POLY SELECT MATCHING CURRENTTEXTURE"), *GLog);
		});
	if (ImGui::MenuItem("Remove From All Surfaces"))
		Later([Material] { RemoveFromSurfaces(Material); });
	UTexture* const Texture = Cast<UTexture>(Material);
	if (!Texture)
		return;
	ImGui::Separator();
	if (ImGui::BeginMenu("Convert To"))
	{
		for (const TCHAR* const Format : { TEXT("DXT1"), TEXT("DXT3"), TEXT("DXT5"), TEXT("A8"), TEXT("L8") })
			if (ImGui::MenuItem(Format, NULL, Texture->GetFormatDesc() == Format))
				RunFor(Texture, FString(TEXT("TEXTURE CONVERT NAME=%s FORMAT=")) + Format);
		ImGui::EndMenu();
	}
	if (ImGui::BeginMenu("Make From Heights", Texture->Format == TEXF_P8 || Texture->Format == TEXF_RGBA8 || Texture->Format == TEXF_L8))
	{
		for (const TCHAR* const Format : { TEXT("TEXF_V8U8"), TEXT("TEXF_L6V5U5"), TEXT("TEXF_V16U16") })
			if (ImGui::MenuItem(*(FString(TEXT("Bumps, ")) + (Format + 5))))
				RunFor(Texture, FString(TEXT("TEXTURE BUMPMAPGEN NAME=%s FORMAT=")) + Format);
		if (ImGui::MenuItem("Distortion"))
			RunFor(Texture, TEXT("TEXTURE DISTORTIONMAPGEN NAME=%s"));
		ImGui::EndMenu();
	}
	if (ImGui::MenuItem("Fade the Smaller Sizes to Gray"))
		RunFor(Texture, TEXT("TEXTURE DETAILHACK NAME=%s"));
	if (ImGui::MenuItem("Remove the Smaller Sizes", NULL, false, Texture->Mips.Num() > 1))
		Later([this, Texture]
		{
			LoadRest(GetAssetPackage(Texture));
			Texture->CreateMips(0, 0);
			MarkChanged(Texture);
		});
	if (ImGui::BeginMenu("All of the Package"))
	{
		UPackage* const Package = GetAssetPackage(Texture);
		if (ImGui::MenuItem("Take Over the Kind of Surface"))
			ForEachTexture(Package, TEXT("Setting the kind of surface"), [Kind = Texture->MaterialType](UTexture* Other) { Other->MaterialType = Kind; });
		if (ImGui::MenuItem("Take Over the LOD Set"))
			ForEachTexture(Package, TEXT("Setting the LOD set"), [Set = Texture->LODSet](UTexture* Other) { Other->LODSet = Set; });
		if (ImGui::MenuItem("Remove the Smaller Sizes"))
			ForEachTexture(Package, TEXT("Removing sizes"), [](UTexture* Other) { Other->CreateMips(0, 0); });
		ImGui::EndMenu();
	}
	unguard;
}

void FAssetWindow::ShowMeshTools(UStaticMesh* Mesh)
{
	guard(FAssetWindow::ShowMeshTools);
	if (ImGui::MenuItem("Add to the Level"))
		RunFor(Mesh, TEXT("STATICMESH ADD NAME=%s SNAP=1"));
	if (ImGui::MenuItem("Use for the Selected Static Meshes"))
		Later([Mesh]
		{
			GUnrealEd->Trans->Begin(TEXT("Set Static Mesh"));
			for (INT Index = 0; Index < GUnrealEd->Level->Actors.Num(); ++Index)
				if (AActor* const Actor = GUnrealEd->Level->Actors(Index))
					if (Actor->bSelected && Actor->StaticMesh)
					{
						Actor->Modify();
						Actor->SetStaticMesh(Mesh);
						Actor->PostEditChange();
					}
			GUnrealEd->Trans->End();
			GUnrealEd->SetChanged(1);
			GUnrealEd->EdCallback(EDC_RedrawAllViewports, 0, 0);
		});
	if (ImGui::BeginMenu("Collision"))
	{
		static const struct { const char* Name; ECollisionShape Shape; } Shapes[] =
		{
			{ "Box", SHAPE_Box }, { "Box, Turned to Fit", SHAPE_TurnedBox }, { "10 Sides, Around X", SHAPE_10X }, { "10 Sides, Around Y", SHAPE_10Y },
			{ "10 Sides, Around Z", SHAPE_10Z }, { "18 Sides", SHAPE_18 }, { "26 Sides", SHAPE_26 },
		};
		for (const auto& Entry : Shapes)
			if (ImGui::MenuItem(Entry.Name))
				Later([this, Mesh, Shape = Entry.Shape]
				{
					FitCollision(Mesh, Shape);
					Look.bCollision = 1;
				});
		ImGui::Separator();
		if (ImGui::MenuItem("From the Builder Brush"))
			Later([this]
			{
				GUnrealEd->Exec(TEXT("STATICMESH SAVEBRUSHASCOLLISION"), *GLog);
				bRefresh = 1;
			});
		ImGui::SetItemTooltip("For the one selected actor with a static mesh");
		if (ImGui::MenuItem("Remove", NULL, false, Mesh->CollisionModel != NULL))
			Later([Mesh]
			{
				LoadRest(GetAssetPackage(Mesh));
				Mesh->CollisionModel = NULL;
				MarkChanged(Mesh);
			});
		ImGui::EndMenu();
	}
	ImGui::Separator();
	for (const auto& Entry : { std::make_pair("Smooth Edges", TEXT("SMOOTH")), std::make_pair("Hard Edges", TEXT("UNSMOOTH")), std::make_pair("Build Again", TEXT("REBUILD")) })
	{
		if (ImGui::MenuItem(Entry.first))
			RunFor(Mesh, FString(TEXT("STATICMESH ")) + Entry.second);
		ImGui::SetItemTooltip("For the selected actors with static meshes");
	}
	if (ImGui::MenuItem("Builder Brush From It"))
		RunFor(Mesh, TEXT("STATICMESH TO BRUSH"));
	unguard;
}

void FAssetWindow::ShowTools(FObjectPage& Objects, UObject* Object)
{
	guard(FAssetWindow::ShowTools);
	if (Object->IsA(UClass::StaticClass()))		// A character, which is no asset of its own.
	{
		if (ImGui::MenuItem("Copy the Name"))
			ImGui::SetClipboardText(Object->GetPathName());
		return;
	}
	if (UMaterial* const Material = Cast<UMaterial>(Object))
		ShowTextureTools(Material);
	else if (UStaticMesh* const Mesh = Cast<UStaticMesh>(Object))
		ShowMeshTools(Mesh);
	else if (&Objects == &Pages[PAGE_Prefabs] && ImGui::MenuItem("Add to the Level"))
		Later([Object] { AddPrefab(Object, GUnrealEd->ClickLocation); });
	ImGui::Separator();
	if (ImGui::MenuItem("Rename or Move..."))
	{
		Ask(TEXT("Rename or Move"), TEXT("Rename"), FIELD_Place, Object, [this, Object]() -> FString
		{
			if (!RenameAsset(Object, Question.Package, Question.Group, Question.Name))
				return TEXT("There is one with this name already");
			GetObjects()->Shown = SHOWN_Package;
			GetObjects()->Package = Question.Package;
			GetObjects()->Group = Question.Group;
			GetObjects()->bReveal = 1;
			Pictures.Forget(Object);
			return TEXT("");
		});
	}
	if (ImGui::MenuItem("Duplicate..."))
	{
		Ask(TEXT("Duplicate"), TEXT("Duplicate"), FIELD_Place, Object, [this, Object]() -> FString
		{
			UObject* const Copy = DuplicateAsset(Object, Question.Package, Question.Group, Question.Name);
			if (!Copy)
				return TEXT("There is one with this name already");
			GetObjects()->Shown = SHOWN_Package;
			GetObjects()->Package = Question.Package;
			GetObjects()->Group = Question.Group;
			GetObjects()->bReveal = 1;
			Choose(Copy, 0);
			return TEXT("");
		});
		appStrncat(Question.Name, TEXT("_Copy"), ARRAY_COUNT(Question.Name));
	}
	if (ImGui::MenuItem("Replace..."))
		ReplaceObject(Object);
	if (ImGui::MenuItem("Export..."))
		Export(Object);
	if (ImGui::MenuItem("Delete..."))
		DeleteObject(Object);
	ImGui::Separator();
	if (ImGui::MenuItem("Who Uses It"))
		Later([Object]
		{
			const std::vector<UObject*> Users = FindUsers(Object);
			debugf(TEXT("%i use %s:"), (INT)Users.size(), Object->GetPathName());
			for (UObject* const User : Users)
				debugf(TEXT("  %s"), User->GetFullName());
		});
	if (ImGui::MenuItem("Copy the Name"))
		ImGui::SetClipboardText(Object->GetPathName());
	unguard;
}

/*-----------------------------------------------------------------------------
	The right side.
-----------------------------------------------------------------------------*/

void FAssetWindow::ShowAnimations(UMesh* Mesh)
{
	guard(FAssetWindow::ShowAnimations);
	UMeshInstance* const Instance = Mesh->MeshGetInstance(NULL);
	const INT Count = Instance ? Instance->GetAnimCount() : 0;
	const FLOAT Em = ImGui::GetFontSize();
	HMeshAnim Current = NULL;
	for (INT Index = 0; Index < Count; ++Index)
		if (Instance->AnimGetName(Instance->GetAnimIndexed(Index)) == Look.Animation)
			Current = Instance->GetAnimIndexed(Index);
	ImGui::BeginDisabled(!Current);
	if (ImGui::Button(bPlaying ? ICON_Pause : ICON_Play))
		bPlaying = !bPlaying;
	const FLOAT Frames = Current ? Max(Instance->AnimGetFrameCount(Current), 1.f) : 1.f, Rate = Current ? Max(Instance->AnimGetRate(Current), 0.01f) : 1.f;
	if (bPlaying && Current)
		Look.Time = appFmod(Look.Time + ImGui::GetIO().DeltaTime * Rate / Frames, 1.f);
	FLOAT Frame = Look.Time * Frames;
	ImGui::SameLine();
	ImGui::SetNextItemWidth(-1.f);
	if (ImGui::SliderFloat("##time", &Frame, 0.f, Frames, *FString::Printf(TEXT("%%.1f of %.0f, %.0f per second"), Frames, Rate)))
	{
		Look.Time = Clamp(Frame / Frames, 0.f, 0.9999f);
		bPlaying = 0;
	}
	ImGui::EndDisabled();
	if (ImGui::BeginChild("##sequences", ImVec2(0, Em * 10.f), ImGuiChildFlags_Borders | ImGuiChildFlags_ResizeY))
	{
		if (ImGui::Selectable("Pose of the Mesh", Look.Animation == NAME_None))
		{
			Look.Animation = NAME_None;
			bPlaying = 0;
		}
		ImGuiListClipper Clipper;
		Clipper.Begin(Count);
		while (Clipper.Step())
			for (INT Index = Clipper.DisplayStart; Index < Clipper.DisplayEnd; ++Index)
			{
				const HMeshAnim Animation = Instance->GetAnimIndexed(Index);
				const FName Name = Instance->AnimGetName(Animation);
				ImGui::PushID(Index);
				if (ImGui::Selectable(*Name, Look.Animation == Name))
				{
					Look.Animation = Name;
					Look.Time = 0.f;
					bPlaying = 1;
				}
				ImGui::SetItemTooltip("%.0f frames, %.0f per second, %i events", Instance->AnimGetFrameCount(Animation), Instance->AnimGetRate(Animation), Instance->AnimGetNotifyCount(Animation));
				ImGui::PopID();
			}
	}
	ImGui::EndChild();
	unguard;
}

void FAssetWindow::ShowBigPicture(FObjectPage& Objects, FLOAT Height)
{
	guard(FAssetWindow::ShowBigPicture);
	UObject* const Object = Objects.Chosen;
	const ImVec2 Corner = ImGui::GetCursorScreenPos();
	const FLOAT Width = ImGui::GetContentRegionAvail().x;
	ImGui::InvisibleButton("##picture", ImVec2(Width, Height), ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
	ImGui::SetItemKeyOwner(ImGuiKey_MouseWheelY);
	ImDrawList* const Draw = ImGui::GetWindowDrawList();
	const ImVec2 End(Corner.x + Width, Corner.y + Height);
	Draw->PushClipRect(Corner, End, true);
	Draw->AddRectFilled(Corner, End, IM_COL32(0, 0, 0, 90), 4.f);
	if (UMaterial* const Material = Cast<UMaterial>(Object))
	{
		// The squares behind it show where it lets something through.
		const FLOAT Square = ImGui::GetFontSize() * 0.6f;
		const FLOAT U = Max(Material->MaterialUSize(), 1), V = Max(Material->MaterialVSize(), 1);
		const FLOAT Scale = Min(Width / U, Height / V);
		const ImVec2 From(Corner.x + (Width - U * Scale) / 2.f, Corner.y + (Height - V * Scale) / 2.f), To(From.x + U * Scale, From.y + V * Scale);
		if (Object->IsA(UTexture::StaticClass()))
			for (INT Row = 0; From.y + Row * Square < To.y; ++Row)
				for (INT Column = Row & 1; From.x + Column * Square < To.x; Column += 2)
					Draw->AddRectFilled(ImVec2(From.x + Column * Square, From.y + Row * Square), ImVec2(Min(From.x + (Column + 1) * Square, To.x), Min(From.y + (Row + 1) * Square, To.y)), IM_COL32(255, 255, 255, 18));
		Draw->AddImage(GuiPicture(Material), From, To);
	}
	else if (Object->IsA(UPrimitive::StaticClass()) || Object->IsA(UClass::StaticClass()))
	{
		const ImGuiIO& IO = ImGui::GetIO();
		if (ImGui::IsItemActive())
		{
			if (ImGui::IsMouseDown(ImGuiMouseButton_Middle) || (IO.KeyCtrl && ImGui::IsMouseDown(ImGuiMouseButton_Left)))
				Look.Turn.Roll += appRound(IO.MouseDelta.x * 120.f);
			else if (ImGui::IsMouseDown(ImGuiMouseButton_Left))
			{
				Look.Turn.Yaw += appRound(IO.MouseDelta.x * 120.f);
				Look.Turn.Pitch = Clamp(Look.Turn.Pitch - appRound(IO.MouseDelta.y * 120.f), -16000, 16000);
			}
			else
			{
				Look.Aside.Y -= IO.MouseDelta.x / Height * Look.Distance;
				Look.Aside.Z += IO.MouseDelta.y / Height * Look.Distance;
			}
		}
		if (ImGui::IsItemHovered() && IO.MouseWheel)
			Look.Distance = Clamp(Look.Distance * appPow(0.85f, IO.MouseWheel), 0.05f, 8.f);
		if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
		{
			Look.Distance = 1.f;
			Look.Aside = FVector(0, 0, 0);
			Look.Turn.Roll = 0;
		}
		Look.Mesh = Object;
		const FLOAT Size = appFloor(Min(Width, Height));
		const ImVec2 From(appFloor(Corner.x + (Width - Size) / 2.f), appFloor(Corner.y + (Height - Size) / 2.f));
		Draw->AddImage(Pictures.GetLarge(Look, Size), From, ImVec2(From.x + Size, From.y + Size));
		// Those that would cover others are left out until the picture is large enough.
		std::vector<ImRect> Taken;
		const FLOAT Letters = ImGui::GetFontSize() * 0.8f;
		for (const FBoneLabel& Label : Pictures.GetLabels())
		{
			const ImVec2 Place(From.x + Label.Place.x * Size, From.y + Label.Place.y * Size), Extent = ImGui::CalcTextSize(*Label.Name);
			const ImRect Area(Place, ImVec2(Place.x + Extent.x * 0.8f, Place.y + Extent.y * 0.8f));
			if (std::any_of(Taken.begin(), Taken.end(), [&](const ImRect& Other) { return Other.Overlaps(Area); }))
				continue;
			Taken.push_back(Area);
			Draw->AddText(NULL, Letters, Place, IM_COL32(255, 230, 140, 255), *Label.Name);
		}
		if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip) && !ImGui::IsItemActive())
			ImGui::SetTooltip("Left button turns, middle button or Ctrl and left tilts, right button moves,\nwheel zooms, double click sets it upright and shows all of it");
	}
	else
		Draw->AddText(NULL, Height * 0.4f, ImVec2(Corner.x + Width / 2.f - Height * 0.2f, Corner.y + Height * 0.3f), ImGui::GetColorU32(ImGuiCol_TextDisabled), ICON_Prefabs);
	Draw->PopClipRect();
	unguard;
}

void FAssetWindow::ShowDetails(FObjectPage& Objects)
{
	guard(FAssetWindow::ShowDetails);
	UObject* const Object = Objects.Chosen;
	if (!Object)
	{
		ImGui::TextDisabled("Nothing is chosen");
		return;
	}
	// The movements of a character are those of its body.
	FCharacterLook Character;
	USkeletalMesh* const Posed = Cast<USkeletalMesh>(GetCharacterLook(Object, Character) ? (UObject*)Character.Body : Object);
	if (Posed)
		FollowMesh(Posed);
	ShowBigPicture(Objects, Min(ImGui::GetContentRegionAvail().x, ImGui::GetContentRegionAvail().y * (Posed ? 0.42f : 0.5f)));
	if (Posed)
		ShowPlayback();
	if (Posed || Object->IsA(UPrimitive::StaticClass()))
	{
		bool bWire = Look.bWire != 0, bSolid = Look.bCollision != 0;
		ImGui::Checkbox("Wires", &bWire);
		ImGui::SameLine();
		if (Object->IsA(UStaticMesh::StaticClass()))
			ImGui::Checkbox("Collision", &bSolid);
		else if (Posed)
		{
			if (ImGui::Button("Show " ICON_Down))
				ImGui::OpenPopup("look");
		}
		else
			ImGui::NewLine();
		Look.bWire = bWire;
		Look.bCollision = bSolid;
		if (ImGui::BeginPopup("look"))
		{
			ImGui::PushItemFlag(ImGuiItemFlags_AutoClosePopups, false);
			ShowSkeletalLook();
			ImGui::PopItemFlag();
			ImGui::EndPopup();
		}
	}
	ImGui::TextUnformatted(Object->GetPathName());
	ImGui::TextDisabled("%s  %s", Object->GetClass()->GetName(), *DescribeAsset(Object));
	if (ImGui::Button("Actions " ICON_Down))
		ImGui::OpenPopup("tools");
	if (ImGui::BeginPopup("tools"))
	{
		ShowTools(Objects, Object);
		ImGui::EndPopup();
	}
	ImGui::SameLine();
	if (Object->IsA(UMaterial::StaticClass()) ? ImGui::Button("Put on Surfaces") : &Objects != &Pages[PAGE_Animations] && ImGui::Button("Add to the Level"))
	{
		if (UMaterial* const Material = Cast<UMaterial>(Object))
			Later([Material]
			{
				GUnrealEd->CurrentMaterial = Material;
				GUnrealEd->Exec(TEXT("POLY SETTEXTURE"), *GLog);
				GUnrealEd->SetChanged(1);
			});
		else if (Object->IsA(UStaticMesh::StaticClass()))
			RunFor(Object, TEXT("STATICMESH ADD NAME=%s SNAP=1"));
		else
			Later([Object] { AddPrefab(Object, GUnrealEd->ClickLocation); });
	}
	ImGui::NewLine();
	if (Posed)
	{
		ShowSkeletalMesh(Posed);
		return;
	}
	if (UMesh* const Mesh = Cast<UMesh>(Object))
		ShowAnimations(Mesh);
	if (Edited.Objects.Num() != 1 || Edited.Objects(0) != Object)
	{
		Edited.Empty();
		Edited.Add(Object);
		Object->SetFlags(RF_Transactional);		// For Undo, and its package notes that it has changed.
	}
	if (ImGui::BeginChild("##variables", ImVec2(0, 0)))
	{
		Panel.Show(Edited);
		if (ImGui::IsAnyItemActive() && ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows))
			Pictures.Forget(Object);
	}
	ImGui::EndChild();
	unguard;
}
