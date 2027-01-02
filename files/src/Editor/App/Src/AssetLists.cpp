// The pages of the window for assets that have no packages of objects: classes, groups, sounds and music.
#include <algorithm>

#include "AssetWindow.h"
#include "EditorIcons.h"
#include "ScriptTools.h"

/*-----------------------------------------------------------------------------
	Classes.
-----------------------------------------------------------------------------*/

static UBOOL CanBePlaced(const UClass* Class)
{
	return (Class->ClassFlags & CLASS_Placeable) && !(Class->ClassFlags & CLASS_Abstract);
}

void FAssetWindow::ChooseClass(UClass* Class)
{
	GUnrealEd->CurrentClass = Class;
	ClassPackage = Class->GetOuter()->GetName();
}

void FAssetWindow::DragClass(UClass* Class)
{
	if (CanBePlaced(Class) && ImGui::BeginDragDropSource())
	{
		UObject* const Object = Class;
		ImGui::SetDragDropPayload("Asset", &Object, sizeof(Object));
		ImGui::TextUnformatted(Class->GetName());
		ImGui::EndDragDropSource();
	}
}

void FAssetWindow::ShowClassMenu(UClass* Class)
{
	if (!ImGui::BeginPopupContextItem())
		return;
	if (ImGui::IsWindowAppearing())
		ChooseClass(Class);
	if (ImGui::MenuItem("Add to the Level", NULL, false, CanBePlaced(Class)))
		Later([Class] { GUnrealEd->AddActor(GUnrealEd->Level, Class, GUnrealEd->ClickLocation); });
	if (ImGui::MenuItem("Select All in the Level"))
		Later([Class] { GUnrealEd->Exec(*FString::Printf(TEXT("ACTOR SELECT OFCLASS CLASS=%s"), Class->GetName()), *GLog); });
	ImGui::Separator();
	if (ImGui::MenuItem("Edit Script"))
		EditScript(Class);
	if (ImGui::MenuItem("Default Properties"))
		ShowDefaults(Class);
	if (ImGui::MenuItem("New Class From This..."))
		NewClass(Class);
	if (ImGui::MenuItem("Copy the Name"))
		ImGui::SetClipboardText(Class->GetPathName());
	ImGui::EndPopup();
}

void FAssetWindow::ShowClass(UClass* Class)
{
	const auto Found = Children.find(Class);
	const bool bLeaf = Found == Children.end();
	if (Revealed && Revealed != Class && Revealed->IsChildOf(Class))
		ImGui::SetNextItemOpen(true);
	const UBOOL bDim = bPlaceable && !CanBePlaced(Class);
	if (bDim)
		ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
	const bool bNode = ImGui::TreeNodeEx((void*)Class, ImGuiTreeNodeFlags_SpanAvailWidth | (bLeaf ? ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen : ImGuiTreeNodeFlags_OpenOnArrow)
		| (GUnrealEd->CurrentClass == Class ? ImGuiTreeNodeFlags_Selected : 0), "%s", Class->GetName());
	if (bDim)
		ImGui::PopStyleColor();
	if (Revealed == Class)
	{
		ImGui::SetScrollHereY(0.3f);
		Revealed = NULL;
	}
	if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen())
		ChooseClass(Class);
	if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && bLeaf)
		EditScript(Class);
	DragClass(Class);
	ShowClassMenu(Class);
	if (!bNode || bLeaf)
		return;
	for (UClass* const Child : Found->second)
		ShowClass(Child);
	ImGui::TreePop();
}

void FAssetWindow::ShowClasses()
{
	guard(FAssetWindow::ShowClasses);
	const FLOAT Em = ImGui::GetFontSize();
	UClass* const Class = GUnrealEd->CurrentClass;
	if (AssetButton(ICON_New, "New Class..."))
		NewClass(Class ? Class : AActor::StaticClass());
	if (AssetButton(ICON_Open, "Load a Package of Classes..."))
		AskFile(TEXT("Open Package"), TEXT("../System/"), TEXT("u"), 0, 1, [this](const TArray<FString>& Paths)
		{
			for (INT Index = 0; Index < Paths.Num(); ++Index)
				GUnrealEd->Exec(*FString::Printf(TEXT("CLASS LOAD FILE=\"%s\""), *Paths(Index)), *GLog);
			bRefresh = 1;
		});
	UPackage* const Package = Class ? Cast<UPackage>(Class->GetOuter()) : NULL;
	if (AssetButton(ICON_Save, *(Package ? FString(TEXT("Save ")) + Package->GetName() : FString(TEXT("Save the Package"))), Package != NULL))
	{
		Ask(TEXT("Save Package"), TEXT("Save"), 0, NULL, [Package]() -> FString { return SaveScriptPackage(Package) ? TEXT("") : TEXT("It could not be written, the log tells why"); });
		Question.Text = FString::Printf(TEXT("Write all classes of %s to the folder System?"), Package->GetName());
	}
	if (AssetButton(ICON_FileCode, "Write Scripts as Files..."))
		ImGui::OpenPopup("scripts");
	if (ImGui::BeginPopup("scripts"))
	{
		const auto Export = [this](const FString& Command, const FString& Text)
		{
			Ask(TEXT("Export Scripts"), TEXT("Export"), 0, NULL, [Command]() -> FString
			{
				GUnrealEd->Exec(*Command, *GLog);
				return TEXT("");
			});
			Question.Text = Text + TEXT(" Files that are there already are replaced.");
		};
		if (ImGui::MenuItem(Package ? *(FString(TEXT("Of ")) + Package->GetName() + TEXT("...")) : "Of the Package...", NULL, false, Package != NULL))
			Export(FString::Printf(TEXT("CLASS SPEW PACKAGE=%s"), Package->GetName()),
				FString::Printf(TEXT("Write the scripts of all classes of %s to ../%s/Classes?"), Package->GetName(), Package->GetName()));
		if (ImGui::MenuItem("Of the Changed Classes..."))
			Export(TEXT("CLASS SPEW"), TEXT("Write the scripts of all changed classes to the Classes folders of their packages?"));
		if (ImGui::MenuItem("Of All Loaded Classes..."))
			Export(TEXT("CLASS SPEW ALL"), TEXT("Write the scripts of all loaded classes to the Classes folders of their packages?"));
		ImGui::EndPopup();
	}
	ImGui::SameLine(0.f, Em);
	if (AssetButton(ICON_Code, "Edit Script", Class != NULL))
		EditScript(Class);
	if (AssetButton(ICON_Properties, "Default Properties", Class != NULL))
		ShowDefaults(Class);
	if (AssetButton(ICON_Plus, "Add to the Level", Class && CanBePlaced(Class)))
		Later([Class] { GUnrealEd->AddActor(GUnrealEd->Level, Class, GUnrealEd->ClickLocation); });
	if (AssetButton(ICON_Hierarchy, "Show the Current Class", Class != NULL))
	{
		Filter[0] = 0;
		Revealed = Class;
	}
	ImGui::SameLine(0.f, Em);
	ImGui::SetNextItemWidth(Em * 14.f);
	ImGui::InputTextWithHint("##filter", "Name", Filter, sizeof(Filter));
	ImGui::SameLine();
	bool bMarked = bPlaceable != 0;
	if (ImGui::Checkbox("Only what can be placed", &bMarked))
		bPlaceable = bMarked;
	ImGui::SetItemTooltip("Others are dim in the tree, and not found by name");
	if (Class)
	{
		ImGui::SameLine(0.f, Em);
		ImGui::TextDisabled("%s", Class->GetPathName());
	}
	if (ImGui::BeginChild("##classes", ImVec2(0, 0)))
	{
		if (!Filter[0])
		{
			ImGui::SetNextItemOpen(true, ImGuiCond_Once);
			ShowClass(AActor::StaticClass());
		}
		else
		{
			const ImGuiTextFilter Words(Filter);
			std::vector<UClass*> Shown;
			for (const auto& Entry : Children)
				for (UClass* const Child : Entry.second)
					if (Words.PassFilter(Child->GetName()) && (!bPlaceable || CanBePlaced(Child)))
						Shown.push_back(Child);
			std::sort(Shown.begin(), Shown.end(), [](UClass* A, UClass* B) { return appStricmp(A->GetName(), B->GetName()) < 0; });
			for (UClass* const Child : Shown)
			{
				ImGui::PushID(Child);
				if (ImGui::Selectable(Child->GetName(), Child == GUnrealEd->CurrentClass, ImGuiSelectableFlags_AllowDoubleClick))
				{
					ChooseClass(Child);
					if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
						EditScript(Child);
				}
				DragClass(Child);
				ShowClassMenu(Child);
				ImGui::PopID();
			}
		}
	}
	ImGui::EndChild();
	unguard;
}

/*-----------------------------------------------------------------------------
	Groups.
-----------------------------------------------------------------------------*/

void FAssetWindow::ShowGroupList()
{
	guard(FAssetWindow::ShowGroupList);
	const FLOAT Em = ImGui::GetFontSize();
	bRefresh = ImGui::GetFrameCount() % 20 == 0;		// What is selected changes without a word.
	const UBOOL bChosen = ChosenGroup.Len() > 0;
	const auto Act = [&](std::function<void(const TCHAR* Group)> Task)
	{
		Later([this, Task, Group = ChosenGroup]
		{
			Task(*Group);
			bRefresh = 1;
		});
	};
	if (AssetButton(ICON_New, "New Group of the Selected Actors..."))
	{
		Ask(TEXT("New Group"), TEXT("Create"), FIELD_Name, NULL, [this]() -> FString
		{
			if (!GUnrealEd->GetFirstSelected())
				return TEXT("No actor is selected");
			AddSelectedToGroup(Question.Name);
			ChosenGroup = Question.Name;
			return TEXT("");
		});
		INT Number = 0;
		const auto IsTaken = [&](const TCHAR* Name)
		{
			for (const FActorGroup& Group : Groups)
				if (!appStricmp(*Group.Name, Name))
					return true;
			return false;
		};
		do
			appSprintf(Question.Name, TEXT("Group%i"), ++Number);
		while (IsTaken(Question.Name));
	}
	if (AssetButton(ICON_Function, "Rename...", bChosen != 0))
	{
		Ask(TEXT("Rename Group"), TEXT("Rename"), FIELD_Name, NULL, [this, Old = ChosenGroup]() -> FString
		{
			RenameGroup(*Old, Question.Name);
			ChosenGroup = Question.Name;
			return TEXT("");
		});
		appStrncpy(Question.Name, *ChosenGroup, ARRAY_COUNT(Question.Name));
	}
	if (AssetButton(ICON_Trash, "Delete the Group, Not Its Actors", bChosen != 0))
	{
		Act([](const TCHAR* Group) { RenameGroup(Group, TEXT("")); });
		ChosenGroup = TEXT("");
	}
	ImGui::SameLine(0.f, Em);
	if (AssetButton(ICON_Plus, "Add the Selected Actors", bChosen != 0))
		Act([](const TCHAR* Group) { AddSelectedToGroup(Group); });
	if (AssetButton(ICON_Minus, "Take the Selected Actors Out", bChosen != 0))
		Act([](const TCHAR* Group) { TakeSelectedFromGroup(Group); });
	ImGui::SameLine(0.f, Em);
	if (AssetButton(ICON_EyeCheck, "Select Its Actors", bChosen != 0))
		Act([](const TCHAR* Group) { SelectGroup(Group, 1, 0); });
	if (AssetButton(ICON_Close, "Deselect Its Actors", bChosen != 0))
		Act([](const TCHAR* Group) { SelectGroup(Group, 0, 0); });
	ImGui::SameLine(0.f, Em);
	INT Change = INDEX_NONE;
	if (AssetButton(ICON_Eye, "Show All"))
		Change = 1;
	if (AssetButton(ICON_EyeOff, "Hide All"))
		Change = 0;
	if (Change != INDEX_NONE)
		for (FActorGroup& Group : Groups)
			Group.bVisible = Change;
	ImGui::Dummy(ImVec2(0, 0));
	if (ImGui::BeginTable("##groups", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_BordersInnerV))
	{
		ImGui::TableSetupScrollFreeze(0, 1);
		ImGui::TableSetupColumn("Group", ImGuiTableColumnFlags_WidthStretch);
		ImGui::TableSetupColumn("Actors", ImGuiTableColumnFlags_WidthFixed, Em * 5.f);
		ImGui::TableSetupColumn("Selected", ImGuiTableColumnFlags_WidthFixed, Em * 5.f);
		ImGui::TableHeadersRow();
		for (FActorGroup& Group : Groups)
		{
			ImGui::PushID(*Group.Name);
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			bool bVisible = Group.bVisible != 0;
			if (ImGui::Checkbox("##visible", &bVisible))
			{
				Group.bVisible = bVisible;
				Change = 2;
			}
			ImGui::SetItemTooltip("Show its actors");
			ImGui::SameLine();
			if (ImGui::Selectable(*Group.Name, ChosenGroup == Group.Name, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick))
			{
				ChosenGroup = Group.Name;
				if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
					Later([this, Name = Group.Name]
					{
						SelectGroup(*Name, 1, 1);
						bRefresh = 1;
					});
			}
			ImGui::SetItemTooltip("Double click selects only its actors");
			ImGui::TableNextColumn();
			ImGui::Text("%i", Group.Count);
			ImGui::TableNextColumn();
			if (Group.Selected)
				ImGui::Text("%i", Group.Selected);
			ImGui::PopID();
		}
		ImGui::EndTable();
	}
	if (Groups.empty())
		ImGui::TextDisabled("This map has no groups yet");
	if (Change != INDEX_NONE)
		Later([this, Shown = Groups]
		{
			ShowGroups(Shown);
			bRefresh = 1;
		});
	unguard;
}

/*-----------------------------------------------------------------------------
	Sounds and music.
-----------------------------------------------------------------------------*/

static UAudioSubsystem* GetAudio()
{
	return GUnrealEd->Audio;
}

void FAssetWindow::StopSounds()
{
	if (UAudioSubsystem* const Audio = GetAudio())
	{
		Audio->StopSoundCues(NULL);
		Audio->StopAllMusic(0.f);
	}
	PlayUntil = 0.0;
	GTools.ListenUntil = 0.0;
}

void FAssetWindow::Play(const FString& Cue)
{
	guard(FAssetWindow::Play);
	UAudioSubsystem* const Audio = GetAudio();
	if (!Audio)
	{
		debugf(NAME_Warning, TEXT("The editor has no sound"));
		return;
	}
	StopSounds();
	CueLength = Audio->GetSoundCueDuration(FName(*Cue));
	PlayUntil = appSeconds() + CueLength;
	GTools.ListenUntil = appSeconds() + CueLength + 1.0;
	GUnrealEd->Tick(0.f);						// Somebody has to listen first.
	Audio->PlaySoundCue(NULL, FName(*Cue), 0, PlayVolume);
	unguard;
}

void FAssetWindow::ShowSounds()
{
	guard(FAssetWindow::ShowSounds);
	const FLOAT Em = ImGui::GetFontSize();
	const UBOOL bSounding = appSeconds() < PlayUntil;
	if (!bSounding && PlayUntil > 0.0)
	{
		PlayUntil = 0.0;
		if (bLoop && ChosenCue.Len())
			Play(ChosenCue);
	}
	if (AssetButton(ICON_Play, "Play", ChosenCue.Len() > 0))
		Play(ChosenCue);
	if (AssetButton(ICON_Stop, "Stop", PlayUntil > 0.0))
		StopSounds();
	if (AssetButton(ICON_Refresh, "Again and Again", true, bLoop != 0))
		bLoop = !bLoop;
	if (AssetButton(ICON_Copy, "Copy the Name", ChosenCue.Len() > 0))
		ImGui::SetClipboardText(*ChosenCue);
	if (AssetButton(ICON_Save, "Save It as a WAV File...", ChosenCue.Len() > 0))
		AskFile(TEXT("Export Sound"), *(FString(TEXT("../")) + ChosenCue.Mid(ChosenCue.InStr(TEXT(".")) + 1) + TEXT(".wav")), TEXT("wav"), 1, 0, [Cue = ChosenCue](const TArray<FString>& Paths)
		{
			if (GetAudio() && GetAudio()->SaveSoundCue(FName(*Cue), *Paths(0)))
				debugf(TEXT("Exported %s"), *Paths(0));
			else
				debugf(NAME_Error, TEXT("%s was not written"), *Paths(0));
		});
	const AActor* const Actor = GUnrealEd->GetFirstSelected();
	if (AssetButton(ICON_Pin, "Use It as the Sound Around the Selected Actors", ChosenCue.Len() > 0 && Actor))
		Later([Cue = ChosenCue]
		{
			GUnrealEd->Trans->Begin(TEXT("Set Ambient Sound"));
			for (INT Index = 0; Index < GUnrealEd->Level->Actors.Num(); ++Index)
				if (AActor* const Each = GUnrealEd->Level->Actors(Index))
					if (Each->bSelected)
					{
						Each->Modify();
						Each->AmbientSoundCue = FName(*Cue);
					}
			GUnrealEd->Trans->End();
			GUnrealEd->SetChanged(1);
		});
	ImGui::SameLine(0.f, Em);
	ImGui::SetNextItemWidth(Em * 12.f);
	ImGui::InputTextWithHint("##filter", "Name", Filter, sizeof(Filter));
	ImGui::SetItemTooltip("Looks through all banks");
	if (ChosenCue.Len())
	{
		ImGui::SameLine(0.f, Em);
		ImGui::TextDisabled("%s  %.1f s", *ChosenCue, CueLength);
	}
	const auto Read = [](FSoundBank& Entry)
	{
		if (!Entry.bRead && GetAudio())
		{
			Entry.Cues = GetAudio()->GetSoundCues(*Entry.Name);
			SortNames(Entry.Cues);
			Entry.bRead = 1;
		}
	};
	if (!TreeWidth)
		TreeWidth = Em * 13.f;
	if (ImGui::BeginChild("##banks", ImVec2(TreeWidth, 0)))
		for (INT Index = 0; Index < (INT)Banks.size(); ++Index)
			if (ImGui::Selectable(*Banks[Index].Name, Bank == Index && !Filter[0]))
			{
				Bank = Index;
				Filter[0] = 0;
			}
	ImGui::EndChild();
	StepBar("##left", TreeWidth, 1.f);
	if (ImGui::BeginChild("##cues", ImVec2(0, 0), ImGuiChildFlags_AlwaysUseWindowPadding))
	{
		const ImGuiTextFilter Words(Filter);
		std::vector<FString> Shown;
		for (INT Index = 0; Index < (INT)Banks.size(); ++Index)
		{
			if (!Filter[0] && Index != Bank)
				continue;
			Read(Banks[Index]);
			for (INT Cue = 0; Cue < Banks[Index].Cues.Num(); ++Cue)
				if (Words.PassFilter(*Banks[Index].Cues(Cue)))
					Shown.push_back(Banks[Index].Name + TEXT(".") + Banks[Index].Cues(Cue));
		}
		if (Shown.empty())
			ImGui::TextDisabled(!GetAudio() ? "The editor has no sound" : Filter[0] ? "Nothing has this name" : Bank == INDEX_NONE ? "Choose a bank at the left side" : "This bank has no sounds");
		ImGuiListClipper Clipper;
		Clipper.Begin((INT)Shown.size());
		while (Clipper.Step())
			for (INT Index = Clipper.DisplayStart; Index < Clipper.DisplayEnd; ++Index)
				if (ImGui::Selectable(*Shown[Index], ChosenCue == Shown[Index]))
				{
					ChosenCue = Shown[Index];
					Play(ChosenCue);
				}
	}
	ImGui::EndChild();
	unguard;
}

void FAssetWindow::ShowSongs()
{
	guard(FAssetWindow::ShowSongs);
	const FLOAT Em = ImGui::GetFontSize();
	const auto Start = [this]
	{
		if (UAudioSubsystem* const Audio = GetAudio())
		{
			StopSounds();
			if (Audio->PlayMusic(ChosenSong, 0.f))
				PlayUntil = GTools.ListenUntil = appSeconds() + 86400.0;
		}
	};
	if (AssetButton(ICON_Play, "Play", ChosenSong.Len() > 0))
		Start();
	if (AssetButton(ICON_Stop, "Stop", PlayUntil > 0.0))
		StopSounds();
	ALevelInfo* const Info = GUnrealEd->Level->GetLevelInfo();
	if (AssetButton(ICON_Pin, "Play It in This Level", ChosenSong.Len() > 0))
		Later([Info, Song = ChosenSong]
		{
			GUnrealEd->Trans->Begin(TEXT("Set Music"));
			Info->Modify();
			Info->Song = Song;
			GUnrealEd->Trans->End();
			GUnrealEd->SetChanged(1);
		});
	ImGui::SameLine(0.f, Em);
	ImGui::SetNextItemWidth(Em * 12.f);
	ImGui::InputTextWithHint("##filter", "Name", Filter, sizeof(Filter));
	ImGui::SameLine(0.f, Em);
	ImGui::TextDisabled("This level has %s", Info->Song.Len() ? *Info->Song : "none");
	if (ImGui::BeginChild("##songs", ImVec2(0, 0)))
	{
		const ImGuiTextFilter Words(Filter);
		for (INT Index = 0; Index < Songs.Num(); ++Index)
			if (Words.PassFilter(*Songs(Index)) && ImGui::Selectable(*Songs(Index), ChosenSong == Songs(Index), ImGuiSelectableFlags_AllowDoubleClick))
			{
				ChosenSong = Songs(Index);
				if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
					Start();
			}
	}
	ImGui::EndChild();
	unguard;
}
