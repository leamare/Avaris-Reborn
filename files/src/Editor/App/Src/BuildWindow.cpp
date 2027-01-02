// What a build of the level does, and how large the result is.
#include "EditorIcons.h"
#include "EditorLog.h"
#include "MapWindows.h"
#include "imgui_internal.h"

static const TCHAR* const DefaultName = TEXT("Default");

void FMapWindows::BuildAll()
{
	guard(FMapWindows::BuildAll);
	static const struct { DWORD Option; const TCHAR* Command; } Steps[] =
	{
		{ REBUILD_Geometry, TEXT("MAP REBUILD") }, { REBUILD_BSP, TEXT("BSP REBUILD") }, { REBUILD_Lighting, TEXT("LIGHT APPLY") },
		{ REBUILD_Paths, TEXT("PATHS DEFINE") }, { REBUILD_Fluids, TEXT("FLUID REBUILD") },
	};
	const FRebuildOptions& Options = *GRebuildTools.GetCurrent();
	const DOUBLE Start = appSeconds();
	for (const auto& Step : Steps)
		if (Options.Options & Step.Option)
			GUnrealEd->Exec(Step.Command, *GLog);
	UBOOL bOld = 0;
	const TArray<AActor*>& Actors = GUnrealEd->Level->Actors;
	for (INT Index = 0; Index < Actors.Num(); ++Index)
		if (Actors(Index) && (Actors(Index)->GetClass()->ClassFlags & CLASS_Deprecated))
		{
			GWarn->MapCheck_Add(MCTYPE_WARNING, Actors(Index), TEXT("This class is out of use"));
			bOld = 1;
		}
	if (!Options.ReportErrors)
		GWarn->MapCheck_Hide();
	else if (bOld)
		GWarn->MapCheck_Show();
	GUnrealEd->SetChanged(1);
	Numbers.bKnown = 0;
	debugf(TEXT("The level was built in %.1f seconds"), appSeconds() - Start);
	unguard;
}

void FMapWindows::ShowBuildOptions()
{
	guard(FMapWindows::ShowBuildOptions);
	const FLOAT Em = ImGui::GetFontSize();
	FRebuildOptions& Options = *GRebuildTools.GetCurrent();

	// Named sets of options.
	ImGui::SetNextItemWidth(Em * 12.f);
	if (ImGui::BeginCombo("##configuration", *Options.GetName()))
	{
		FString Chosen;
		for (INT Index = 0; Index < GRebuildTools.Options.Num(); ++Index)
			if (ImGui::Selectable(*GRebuildTools.Options(Index).GetName(), GRebuildTools.Options(Index).GetName() == Options.GetName()))
				Chosen = GRebuildTools.Options(Index).GetName();
		ImGui::EndCombo();
		if (Chosen.Len())
			GRebuildTools.SetCurrent(Chosen);
	}
	ImGui::SetItemTooltip("Saved sets of these options");
	ImGui::SameLine();
	if (ImGui::Button("Save As..."))
	{
		appStrncpy(NewConfiguration, Options.GetName() == DefaultName ? TEXT("") : *Options.GetName(), ARRAY_COUNT(NewConfiguration));
		ImGui::OpenPopup("save");
	}
	ImGui::SameLine();
	ImGui::BeginDisabled(Options.GetName() == DefaultName);
	if (ImGui::Button("Delete"))
	{
		GRebuildTools.Delete(FString(Options.GetName()));
		GRebuildTools.SetCurrent(DefaultName);
	}
	ImGui::EndDisabled();
	if (ImGui::BeginPopup("save"))
	{
		if (ImGui::IsWindowAppearing())
			ImGui::SetKeyboardFocusHere();
		UBOOL bSave = ImGui::InputTextWithHint("##name", "Name", NewConfiguration, sizeof(NewConfiguration), ImGuiInputTextFlags_EnterReturnsTrue);
		const UBOOL bGood = NewConfiguration[0] && appStricmp(NewConfiguration, DefaultName) && !appStrchr(NewConfiguration, ',');
		ImGui::BeginDisabled(!bGood);
		bSave |= ImGui::Button("Save");
		ImGui::EndDisabled();
		if (bSave && bGood)
		{
			GRebuildTools.Save(NewConfiguration);
			GRebuildTools.SetCurrent(NewConfiguration);
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
	}

	const auto Flag = [&](const char* Name, DWORD Option, const char* Hint)
	{
		ImGui::CheckboxFlags(Name, (unsigned int*)&Options.Options, (unsigned int)Option);
		ImGui::SetItemTooltip("%s", Hint);
	};
	const auto Slider = [&](const char* Left, INT& Value, const char* Right)
	{
		ImGui::SetNextItemWidth(Em * 11.f);
		ImGui::PushID(Left);
		if (ImGui::SliderInt("##value", &Value, 0, 100))
			Value = Clamp(Value, 0, 100);
		ImGui::PopID();
		ImGui::SetItemTooltip("0: %s\n100: %s", Left, Right);
		ImGui::SameLine();
	};
	const auto Switch = [](const char* Name, UBOOL& Value, const char* Hint)
	{
		bool bOn = Value != 0;
		if (ImGui::Checkbox(Name, &bOn))
			Value = bOn;
		ImGui::SetItemTooltip("%s", Hint);
	};
	Flag("Only Visible Actors", REBUILD_OnlyVisible, "Hidden actors are left out of the geometry and of the light");

	ImGui::Separator();
	Flag("Geometry", REBUILD_Geometry, "Cuts the level out of its brushes");

	ImGui::Separator();
	Flag("BSP", REBUILD_BSP, "Divides the level, so that it can be drawn and walked in quickly");
	ImGui::BeginDisabled(!(Options.Options & REBUILD_BSP));
	ImGui::Indent();
	static const struct { const char* Name; EBspOptimization Kind; } Kinds[] = { { "Quick", BSP_Lame }, { "Good", BSP_Good }, { "Optimal", BSP_Optimal } };
	for (const auto& Entry : Kinds)
	{
		if (ImGui::RadioButton(Entry.Name, Options.BspOpt == Entry.Kind))
			Options.BspOpt = Entry.Kind;
		ImGui::SameLine();
	}
	ImGui::NewLine();
	Slider("few cuts", Options.Balance, "a flat tree");
	ImGui::TextUnformatted("Balance");
	Slider("portals count as little as walls", Options.PortalBias, "portals cut everything");
	ImGui::TextUnformatted("Portals");
	ImGui::Unindent();
	ImGui::EndDisabled();

	ImGui::Separator();
	Flag("Lighting", REBUILD_Lighting, "Calculates the light and the shadows");
	ImGui::BeginDisabled(!(Options.Options & REBUILD_Lighting));
	ImGui::Indent();
	static const struct { const char* Name; INT Format; } Formats[] = { { "DXT1 (small)", TEXF_DXT1 }, { "DXT3", TEXF_DXT3 }, { "RGBA8 (exact)", TEXF_RGBA8 } };
	const char* Shown = "";
	for (const auto& Entry : Formats)
		if (Options.LightmapFormat == Entry.Format)
			Shown = Entry.Name;
	ImGui::SetNextItemWidth(Em * 11.f);
	if (ImGui::BeginCombo("Format", Shown))
	{
		for (const auto& Entry : Formats)
			if (ImGui::Selectable(Entry.Name, Options.LightmapFormat == Entry.Format))
				Options.LightmapFormat = Entry.Format;
		ImGui::EndCombo();
	}
	Switch("Dither", Options.DitherLightmaps, "Hides the steps between similar colors");
	ImGui::SameLine();
	Switch("Save as Pictures", Options.SaveOutLightmaps, "Also writes the light maps as BMP files");
	ImGui::Unindent();
	ImGui::EndDisabled();

	ImGui::Separator();
	Flag("Paths", REBUILD_Paths, "Finds the ways between the navigation points");
	ImGui::SameLine(Em * 9.f);
	Flag("Fluids", REBUILD_Fluids, "Fits the surfaces of fluids into the level");
	ImGui::SameLine(Em * 16.f);
	Switch("Report Problems", Options.ReportErrors, "Shows what the build has found in the map");

	ImGui::Spacing();
	ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
	if (ImGui::Button(ICON_Hammer "  Build", ImVec2(Em * 9.f, ImGui::GetFrameHeight() * 1.3f)))
		Run(TEXT("EDITOR BUILDALL"));
	ImGui::PopStyleColor();

	ImGui::SeparatorText("One Step");
	const ImVec2 Size(Em * 11.f, 0);
	static const struct { const char* Name; const TCHAR* Command; const char* Hint; } Steps[] =
	{
		{ "Changed Lighting",	TEXT("LIGHT APPLY CHANGED=1"),	"Only the light of what has changed since the last build" },
		{ "Changed Paths",		TEXT("PATHS DEFINECHANGED"),	"Only the ways from and to navigation points that have changed" },
		{ "Review the Paths",	TEXT("PATHS REVIEW"),			"Looks for mistakes in the navigation points" },
		{ "New Path Network",	TEXT("PATHS BUILD"),			"Deletes all path nodes and places new ones by itself. It asks first and takes very long." },
	};
	INT Column = 0;
	for (const auto& Step : Steps)
	{
		if (Column++ % 2)
			ImGui::SameLine();
		if (ImGui::Button(Step.Name, Size))
			Run(Step.Command);
		ImGui::SetItemTooltip("%s", Step.Hint);
	}
	unguard;
}

void FMapWindows::CountLevel()
{
	guard(FMapWindows::CountLevel);
	const auto Get = [](const TCHAR* Topic, const TCHAR* Item)
	{
		FStringOutputDevice Text;
		GUnrealEd->Get(Topic, Item, Text);
		return appAtoi(*Text);
	};
	Numbers.Brushes = Get(TEXT("MAP"), TEXT("BRUSHES"));
	Numbers.Zones = Get(TEXT("MAP"), TEXT("ZONES"));
	Numbers.Polys = Get(TEXT("BSP"), TEXT("POLYS"));		// Comes first, it counts for the others as well.
	Numbers.Nodes = Get(TEXT("BSP"), TEXT("NODES"));
	Numbers.MaxDepth = Get(TEXT("BSP"), TEXT("MAXDEPTH"));
	Numbers.AvgDepth = Get(TEXT("BSP"), TEXT("AVGDEPTH"));
	Numbers.Lights = Get(TEXT("LIGHT"), TEXT("COUNT"));
	Numbers.bKnown = 1;
	unguard;
}

void FMapWindows::ShowNumbers()
{
	if (!Numbers.bKnown)
	{
		Numbers.bKnown = 1;
		Later([this] { CountLevel(); });
	}
	const auto Row = [](const char* Name, const FString& Value)
	{
		ImGui::TableNextColumn();
		ImGui::TextUnformatted(Name);
		ImGui::TableNextColumn();
		ImGui::TextUnformatted(*Value);
	};
	const auto Number = [&](const char* Name, INT Value) { Row(Name, FString::Printf(TEXT("%i"), Value)); };
	if (ImGui::BeginTable("##numbers", 2, ImGuiTableFlags_RowBg))
	{
		Number("Brushes", Numbers.Brushes);
		Number("Zones", Numbers.Zones);
		Number("Polygons", Numbers.Polys);
		Number("Nodes", Numbers.Nodes);
		Row("Nodes for each polygon", FString::Printf(TEXT("%.2f"), Numbers.Polys ? (FLOAT)Numbers.Nodes / Numbers.Polys : 0.f));
		Number("Largest depth", Numbers.MaxDepth);
		Number("Average depth", Numbers.AvgDepth);
		Number("Lights", Numbers.Lights);
		ImGui::EndTable();
	}
	if (ImGui::Button(ICON_Refresh "  Count Again"))
		Numbers.bKnown = 0;
}

void FMapWindows::ShowBuild()
{
	guard(FMapWindows::ShowBuild);
	if (Begin(WINDOW_Build, "Build Options", 28.f, 42.f) && ImGui::BeginTabBar("##pages", ImGuiTabBarFlags_DrawSelectedOverline))
	{
		if (ImGui::BeginTabItem("Options"))
		{
			ShowBuildOptions();
			ImGui::EndTabItem();
		}
		if (ImGui::BeginTabItem("Level"))
		{
			ShowNumbers();
			ImGui::EndTabItem();
		}
		ImGui::EndTabBar();
	}
	ImGui::End();
	unguard;
}
