// The windows with variables: of the selected actors, of the level, of the defaults of a class, and the settings.
#include "EditorWindow.h"

#include "imgui_internal.h"

void FEditorWindow::ShowActorProperties()
{
	bShowActorProperties = 1;
	WantedFocus = TEXT("###ActorProperties");
}

void FEditorWindow::ShowClassDefaults(UClass* Class)
{
	guard(FEditorWindow::ShowClassDefaults);
	if (!Class)
		return;
	const FString Title = FString::Printf(TEXT("Defaults of %s"), Class->GetName());
	WantedFocus = Title;
	for (const auto& Window : ObjectWindows)
		if (Window->Title == Title)
			return;
	ObjectWindows.push_back(std::make_unique<FObjectWindow>());
	ObjectWindows.back()->Title = Title;
	ObjectWindows.back()->Edited.SetDefaults(Class, 0);
	unguard;
}

// The object has to stay loaded by itself.
void FEditorWindow::ShowObject(UObject* Object, const TCHAR* Title)
{
	guard(FEditorWindow::ShowObject);
	WantedFocus = Title;
	for (const auto& Window : ObjectWindows)
		if (Window->Title == Title)
			return;
	ObjectWindows.push_back(std::make_unique<FObjectWindow>());
	ObjectWindows.back()->Title = Title;
	ObjectWindows.back()->Edited.Add(Object);
	ObjectWindows.back()->Panel.OnlyCategory = Object->GetClass()->GetFName();
	unguard;
}

// Where new windows for variables go: to the others, or else to a place at the right side, above the log.
ImGuiID FEditorWindow::MakePropertiesPlace(ImGuiID Root)
{
	guard(FEditorWindow::MakePropertiesPlace);
	for (const char* const Title : { "###ActorProperties", "Level Properties" })
	{
		const ImGuiWindowSettings* const Kept = ImGui::FindWindowSettingsByID(ImHashStr(Title));
		if (Kept && Kept->DockId && ImGui::DockBuilderGetNode(Kept->DockId))
			return Kept->DockId;
	}
	ImGuiID Area = Root;
	const ImGuiWindow* const LogWindow = ImGui::FindWindowByName("Log");
	const ImGuiDockNode* const LogNode = LogWindow ? LogWindow->DockNode : NULL;
	if (LogNode && LogNode->ParentNode && LogNode->ParentNode->ID == Root && LogNode->ParentNode->ChildNodes[1] == LogNode)
		Area = LogNode->ParentNode->ChildNodes[0]->ID;
	const ImGuiID Place = ImGui::DockBuilderSplitNode(Area, ImGuiDir_Right, 0.28f, NULL, NULL);
	ImGui::DockBuilderFinish(Root);
	return Place;
	unguard;
}

// Opens a window for variables. They share a place at the right side until someone moves them.
UBOOL FEditorWindow::BeginProperties(const TCHAR* Title, UBOOL& bOpen)
{
	ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * 30.f, ImGui::GetFontSize() * 40.f), ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowDockID(PropertiesPlace, ImGuiCond_FirstUseEver);
	if (WantedFocus.Len() && appStrstr(Title, *WantedFocus))
	{
		ImGui::SetNextWindowFocus();
		WantedFocus = TEXT("");
	}
	bool bStays = true;
	const UBOOL bShown = ImGui::Begin(Title, &bStays, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
	bOpen = bStays;
	return bShown;
}

void FEditorWindow::ShowProperties()
{
	guard(FEditorWindow::ShowProperties);
	GTools.Kept.Empty();
	if (HasProperties() && !PropertiesPlace)
		return;			// The next frame has one.
	if (bShowActorProperties)
	{
		SelectedActors.Empty();
		const TArray<AActor*>& Actors = GUnrealEd->Level->Actors;
		for (INT Index = 0; Index < Actors.Num(); ++Index)
			if (Actors(Index) && Actors(Index)->bSelected)
				SelectedActors.Add(Actors(Index));
		const INT Count = SelectedActors.Objects.Num();
		const FString Title = !Count ? FString(TEXT("Actor Properties"))
			: Count == 1 ? FString(SelectedActors.Objects(0)->GetName())
			: FString::Printf(TEXT("%i x %s"), Count, SelectedActors.Class->GetName());
		if (BeginProperties(*(Title + TEXT("###ActorProperties")), bShowActorProperties))
		{
			if (!Count)
				ImGui::TextDisabled("No actor is selected");
			ActorPanel.Show(SelectedActors);
		}
		ImGui::End();
	}
	if (bShowLevelProperties)
	{
		LevelObjects.Empty();
		LevelObjects.Add(GUnrealEd->Level->GetLevelInfo());
		if (BeginProperties("Level Properties", bShowLevelProperties))
			LevelPanel.Show(LevelObjects);
		ImGui::End();
	}
	for (size_t Index = 0; Index < ObjectWindows.size(); ++Index)
	{
		FObjectWindow& Window = *ObjectWindows[Index];
		UBOOL bOpen = 1;
		GTools.Kept.AddItem(Window.Edited.DefaultsOf);
		if (BeginProperties(*Window.Title, bOpen))
			Window.Panel.Show(Window.Edited);
		ImGui::End();
		if (!bOpen)
			ObjectWindows.erase(ObjectWindows.begin() + Index--);
	}
	if (bShowPreferences)
		ShowPreferences();
	unguard;
}

// The entries below Parent, as the files of the packages list them.
void FEditorWindow::ShowSettingsTree(const TCHAR* Parent, INT Depth)
{
	guard(FEditorWindow::ShowSettingsTree);
	TArray<FPreferencesInfo> Entries;
	UObject::GetPreferences(Entries, Parent, 0);
	for (INT Index = 0; Index < Entries.Num() && Depth < 8; ++Index)
	{
		const FPreferencesInfo& Entry = Entries(Index);
		UBOOL bSeen = 0;
		for (INT Other = 0; Other < Index; ++Other)
			bSeen |= Entries(Other).Caption == Entry.Caption;
		if (bSeen)
			continue;
		const UBOOL bGroup = !Entry.Class.Len();
		const UBOOL bChosen = !bGroup && SettingsEntry.Caption == Entry.Caption && SettingsEntry.ParentCaption == Entry.ParentCaption;
		const UBOOL bOpen = ImGui::TreeNodeEx(*Entry.Caption, ImGuiTreeNodeFlags_SpanAvailWidth | (bChosen ? ImGuiTreeNodeFlags_Selected : 0)
			| (bGroup ? ImGuiTreeNodeFlags_OpenOnArrow : ImGuiTreeNodeFlags_Leaf));
		if (!bGroup && ImGui::IsItemClicked())
		{
			SettingsEntry = Entry;
			Later([this]
			{
				Settings.Empty();
				if (UClass* const Class = UObject::StaticLoadClass(UObject::StaticClass(), NULL, *SettingsEntry.Class, NULL, LOAD_NoWarn, NULL))
				{
					Class->GetDefaultObject()->LoadConfig(1);
					Settings.SetDefaults(Class, 1);
					Settings.bImmediate = SettingsEntry.Immediate;
					SettingsPanel.OnlyCategory = SettingsEntry.Category;
				}
				else
					debugf(NAME_Warning, TEXT("The class %s with these settings cannot be loaded"), *SettingsEntry.Class);
			});
		}
		if (bOpen)
		{
			if (bGroup)
				ShowSettingsTree(*Entry.Caption, Depth + 1);
			ImGui::TreePop();
		}
	}
	unguard;
}

void FEditorWindow::ShowPreferences()
{
	guard(FEditorWindow::ShowPreferences);
	ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * 52.f, ImGui::GetFontSize() * 36.f), ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
	if (WantedFocus == TEXT("Advanced Options"))
	{
		ImGui::SetNextWindowFocus();
		WantedFocus = TEXT("");
	}
	bool bStays = true;
	if (ImGui::Begin("Advanced Options", &bStays))
	{
		if (ImGui::BeginChild("##tree", ImVec2(ImGui::GetFontSize() * 17.f, 0), ImGuiChildFlags_ResizeX | ImGuiChildFlags_Borders))
			ShowSettingsTree(TEXT("Advanced Options"), 0);
		ImGui::EndChild();
		ImGui::SameLine();
		if (ImGui::BeginChild("##settings") && Settings.Class)
		{
			GTools.Kept.AddItem(Settings.Class);
			ImGui::AlignTextToFramePadding();
			ImGui::TextUnformatted(*SettingsEntry.Caption);
			ImGui::SameLine();
			if (ImGui::Button("Defaults"))
				Later([this]
				{
					UObject::ResetConfig(Settings.Class);
				});
			ImGui::SetItemTooltip("Takes the settings that the game came with");
			SettingsPanel.Show(Settings);
		}
		ImGui::EndChild();
	}
	ImGui::End();
	bShowPreferences = bStays;
	unguard;
}
