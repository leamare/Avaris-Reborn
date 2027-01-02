// The windows that are about many actors: the search, what is wrong with the map, and small ones with a few numbers.
#include <algorithm>

#include "EditorIcons.h"
#include "EditorLog.h"
#include "MapWindows.h"
#include "imgui_internal.h"

void FMapWindows::Init()
{
	GRebuildTools.Init();
}

void FMapWindows::Close()
{
	GRebuildTools.Shutdown();
}

UBOOL FMapWindows::Begin(EWindow Window, const char* Title, FLOAT Width, FLOAT Height)
{
	const ImVec2 Center = ImGui::GetMainViewport()->GetCenter();
	ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * Width, ImGui::GetFontSize() * Height), ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowPos(Center, ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
	if (WantedFocus == Window)
	{
		ImGui::SetNextWindowFocus();
		WantedFocus = INDEX_NONE;
	}
	return ImGui::Begin(Title, &bOpen[Window]);
}

UBOOL FMapWindows::Open(const TCHAR* Name)
{
	static const struct { const TCHAR* Name; INT Window; ETool Tool; } Names[] =
	{
		{ TEXT("SURFACES"),		WINDOW_Surfaces,	TOOL_None },
		{ TEXT("BUILDOPTIONS"),	WINDOW_Build,		TOOL_None },
		{ TEXT("SEARCH"),		WINDOW_Search,		TOOL_None },
		{ TEXT("PROBLEMS"),		WINDOW_Problems,	TOOL_None },
		{ TEXT("SCALELIGHTS"),	INDEX_NONE,			TOOL_ScaleLights },
		{ TEXT("ARRAY"),		INDEX_NONE,			TOOL_Array },
		{ TEXT("SCALEMAP"),		INDEX_NONE,			TOOL_ScaleMap },
		{ TEXT("SCALEBRUSH"),	INDEX_NONE,			TOOL_ScaleBrush },
		{ TEXT("ROTATEACTORS"),	INDEX_NONE,			TOOL_RotateActors },
		{ TEXT("EXTRUDE"),		INDEX_NONE,			TOOL_Extrude },
		{ TEXT("BEVEL"),		INDEX_NONE,			TOOL_Bevel },
	};
	for (const auto& Entry : Names)
		if (!appStricmp(Entry.Name, Name))
		{
			if (Entry.Tool != TOOL_None)
				OpenTool(Entry.Tool);
			else
			{
				bOpen[Entry.Window] = true;
				WantedFocus = Entry.Window;
			}
			return 1;
		}
	return 0;
}

void FMapWindows::Show()
{
	guard(FMapWindows::Show);
	if (GEditorMessages.bShowProblems)
	{
		GEditorMessages.bShowProblems = 0;
		bOpen[WINDOW_Problems] = true;
		WantedFocus = WINDOW_Problems;
	}
	else if (GEditorMessages.bHideProblems)
		bOpen[WINDOW_Problems] = false;
	GEditorMessages.bHideProblems = 0;
	if (bOpen[WINDOW_Surfaces])
		ShowSurfaces();
	if (bOpen[WINDOW_Build])
		ShowBuild();
	if (bOpen[WINDOW_Search])
		ShowSearch();
	if (bOpen[WINDOW_Problems])
		ShowProblems();
	if (Tool != TOOL_None)
		ShowTool();
	unguard;
}

/*-----------------------------------------------------------------------------
	Actors by name.
-----------------------------------------------------------------------------*/

static AActor* FindActor(FName Name)
{
	const TArray<AActor*>& Actors = GUnrealEd->Level->Actors;
	for (INT Index = 0; Index < Actors.Num() && Name != NAME_None; ++Index)
		if (Actors(Index) && Actors(Index)->GetFName() == Name)
			return Actors(Index);
	return NULL;
}

// Selects only this actor and looks at it in all views.
void FMapWindows::GoTo(FName Name)
{
	guard(FMapWindows::GoTo);
	AActor* const Actor = FindActor(Name);
	if (!Actor)
		return;
	{
		const FKeepChanged Keep;
		GUnrealEd->Trans->Begin(TEXT("Select Actor"));
		GUnrealEd->SelectNone(GUnrealEd->Level, 0);
		GUnrealEd->SelectActor(GUnrealEd->Level, Actor);
		GUnrealEd->Trans->End();
	}
	GUnrealEd->Exec(*FString::Printf(TEXT("CAMERA ALIGN NAME=%s"), Actor->GetName()));
	unguard;
}

void FMapWindows::DeleteActor(FName Name)
{
	guard(FMapWindows::DeleteActor);
	AActor* const Actor = FindActor(Name);
	if (!Actor)
		return;
	GUnrealEd->Trans->Begin(TEXT("Delete Actor"));
	GUnrealEd->SelectNone(GUnrealEd->Level, 0);
	GUnrealEd->SelectActor(GUnrealEd->Level, Actor);
	GUnrealEd->DeleteSelected();
	GUnrealEd->Trans->End();
	unguard;
}

static UBOOL Contains(const TCHAR* Text, const char* Part)
{
	return !*Part || ImStristr(Text, NULL, Part, NULL) != NULL;
}

void FMapWindows::ShowSearch()
{
	guard(FMapWindows::ShowSearch);
	if (!Begin(WINDOW_Search, "Search for Actors", 46.f, 32.f))
	{
		ImGui::End();
		return;
	}
	const FLOAT Em = ImGui::GetFontSize();
	static const char* const Hints[] = { "Name", "Class", "Tag", "Event" };
	char* const Filters[] = { NameFilter, ClassFilter, TagFilter, EventFilter };
	const FLOAT Width = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x * 3.f) / 4.f;
	for (INT Index = 0; Index < 4; ++Index)
	{
		if (Index)
			ImGui::SameLine();
		ImGui::SetNextItemWidth(Width);
		if (!Index && ImGui::IsWindowAppearing())
			ImGui::SetKeyboardFocusHere();
		ImGui::InputTextWithHint(*FString::Printf(TEXT("##filter%i"), Index), Hints[Index], Filters[Index], sizeof(NameFilter));
	}

	std::vector<AActor*> Shown;
	const TArray<AActor*>& Actors = GUnrealEd->Level->Actors;
	for (INT Index = 0; Index < Actors.Num(); ++Index)
	{
		AActor* const Actor = Actors(Index);
		if (Actor && !Actor->IsA(ACamera::StaticClass()) && Contains(Actor->GetName(), NameFilter) && Contains(Actor->GetClass()->GetName(), ClassFilter)
			&& Contains(*Actor->Tag, TagFilter) && Contains(*Actor->Event, EventFilter))
			Shown.push_back(Actor);
	}

	if (ImGui::BeginTable("##actors", 4, ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable | ImGuiTableFlags_Sortable | ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV,
		ImVec2(0, -ImGui::GetFrameHeightWithSpacing())))
	{
		for (const char* const Name : Hints)
			ImGui::TableSetupColumn(Name);
		ImGui::TableSetupScrollFreeze(0, 1);
		ImGui::TableHeadersRow();
		INT Column = 0;
		UBOOL bDown = 0;
		if (const ImGuiTableSortSpecs* const Order = ImGui::TableGetSortSpecs())
			if (Order->SpecsCount > 0)
			{
				Column = Order->Specs[0].ColumnIndex;
				bDown = Order->Specs[0].SortDirection == ImGuiSortDirection_Descending;
			}
		const auto GetText = [Column](const AActor* Actor) { return Column == 1 ? Actor->GetClass()->GetName() : Column == 2 ? *Actor->Tag : Column == 3 ? *Actor->Event : Actor->GetName(); };
		std::stable_sort(Shown.begin(), Shown.end(), [&](const AActor* A, const AActor* B)
		{
			const INT Order = ImStricmp(GetText(A), GetText(B));
			return bDown ? Order > 0 : Order < 0;
		});
		ImGuiListClipper Clipper;
		Clipper.Begin((int)Shown.size());
		while (Clipper.Step())
			for (INT Index = Clipper.DisplayStart; Index < Clipper.DisplayEnd; ++Index)
			{
				AActor* const Actor = Shown[Index];
				ImGui::TableNextRow();
				ImGui::TableNextColumn();
				ImGui::PushID(Index);
				if (ImGui::Selectable(Actor->GetName(), Found == Actor->GetFName(), ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick))
				{
					Found = Actor->GetFName();
					if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
						Later([this, Name = Found] { GoTo(Name); });
				}
				ImGui::PopID();
				for (const TCHAR* const Text : { Actor->GetClass()->GetName(), *Actor->Tag, *Actor->Event })
				{
					ImGui::TableNextColumn();
					ImGui::TextUnformatted(Text);
				}
			}
		ImGui::EndTable();
	}
	ImGui::AlignTextToFramePadding();
	ImGui::TextDisabled("%i actors", (INT)Shown.size());
	ImGui::SameLine(Em * 9.f);
	ImGui::BeginDisabled(!FindActor(Found));
	if (ImGui::Button("Go There"))
		Later([this, Name = Found] { GoTo(Name); });
	ImGui::SameLine();
	if (ImGui::Button("Delete"))
		Later([this, Name = Found] { DeleteActor(Name); });
	ImGui::EndDisabled();
	ImGui::SameLine();
	ImGui::BeginDisabled(Shown.empty());
	if (ImGui::Button("Select All of These"))
	{
		TArray<FName> Names;
		for (const AActor* const Actor : Shown)
			Names.AddItem(Actor->GetFName());
		Later([Names]
		{
			const FKeepChanged Keep;
			GUnrealEd->Trans->Begin(TEXT("Select Actors"));
			GUnrealEd->SelectNone(GUnrealEd->Level, 0);
			const TArray<AActor*>& Actors = GUnrealEd->Level->Actors;
			for (INT Index = 0; Index < Actors.Num(); ++Index)
				if (Actors(Index) && Names.FindItemIndex(Actors(Index)->GetFName()) != INDEX_NONE)
					GUnrealEd->SelectActor(GUnrealEd->Level, Actors(Index), 1, 0);
			GUnrealEd->NoteSelectionChange(GUnrealEd->Level);
			GUnrealEd->Trans->End();
		});
	}
	ImGui::EndDisabled();
	ImGui::End();
	unguard;
}

/*-----------------------------------------------------------------------------
	What is wrong with the map.
-----------------------------------------------------------------------------*/

void FMapWindows::ShowProblems()
{
	guard(FMapWindows::ShowProblems);
	if (Begin(WINDOW_Problems, "Map Check", 50.f, 22.f))
	{
		static const struct { const char* Icon; ImVec4 Color; } Kinds[] =
		{
			{ ICON_Error, ImVec4(1.f, 0.42f, 0.36f, 1.f) }, { ICON_Warning, ImVec4(1.f, 0.78f, 0.35f, 1.f) }, { ICON_Info, ImVec4(0.55f, 0.75f, 0.85f, 1.f) },
		};
		const TArray<FEditorMessages::FProblem>& Problems = GEditorMessages.Problems;
		if (ImGui::BeginTable("##problems", 3, ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable | ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV,
			ImVec2(0, -ImGui::GetFrameHeightWithSpacing())))
		{
			ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoResize, ImGui::GetFontSize() * 1.6f);
			ImGui::TableSetupColumn("Actor", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 12.f);
			ImGui::TableSetupColumn("What is wrong", ImGuiTableColumnFlags_WidthStretch);
			ImGui::TableSetupScrollFreeze(0, 1);
			ImGui::TableHeadersRow();
			for (INT Index = 0; Index < Problems.Num(); ++Index)
			{
				const FEditorMessages::FProblem& Entry = Problems(Index);
				ImGui::TableNextRow();
				ImGui::TableNextColumn();
				const auto& Kind = Kinds[Clamp<INT>(Entry.Type, 0, 2)];
				ImGui::TextColored(Kind.Color, "%s", Kind.Icon);
				ImGui::TableNextColumn();
				ImGui::PushID(Index);
				if (ImGui::Selectable(*Entry.Actor, Problem == Index, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick))
				{
					Problem = Index;
					if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
						Later([this, Name = Entry.Actor] { GoTo(Name); });
				}
				ImGui::PopID();
				ImGui::TableNextColumn();
				ImGui::TextUnformatted(*Entry.Text);
			}
			ImGui::EndTable();
		}
		if (ImGui::Button(ICON_Refresh "  Check Again"))
			Run(TEXT("MAP CHECK"));
		ImGui::SameLine();
		const FName Actor = Problems.IsValidIndex(Problem) ? Problems(Problem).Actor : FName(NAME_None);
		ImGui::BeginDisabled(!FindActor(Actor));
		if (ImGui::Button("Go There"))
			Later([this, Actor] { GoTo(Actor); });
		ImGui::SameLine();
		if (ImGui::Button("Delete the Actor"))
			Later([this, Actor] { DeleteActor(Actor); });
		ImGui::EndDisabled();
		ImGui::SameLine();
		if (Problems.Num())
			ImGui::TextDisabled("%i found", Problems.Num());
		else
			ImGui::TextDisabled("Nothing was found");
	}
	ImGui::End();
	unguard;
}

/*-----------------------------------------------------------------------------
	A few numbers and a button.
-----------------------------------------------------------------------------*/

void FMapWindows::OpenTool(ETool NewTool)
{
	Tool = NewTool;
	bToolOpened = 1;
}

void FMapWindows::AskBrushImport(const TCHAR* Path)
{
	ImportPath = Path;
	OpenTool(TOOL_ImportBrush);
}

void FMapWindows::AskMapImport(const TCHAR* Path, std::function<void(UBOOL bAdd)> Import)
{
	ImportPath = Path;
	ImportMap = Import;
	OpenTool(TOOL_ImportMap);
}

static void Row(const char* Label)
{
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted(Label);
	ImGui::SameLine(ImGui::GetFontSize() * 7.f);
	ImGui::SetNextItemWidth(ImGui::GetFontSize() * 15.f);
}

static INT ToAngle(FLOAT Degrees)
{
	return appRound(Degrees * 65536.f / 360.f);
}

void FMapWindows::ShowTool()
{
	guard(FMapWindows::ShowTool);
	static const struct { const char* Title; const char* Button; const char* Text; UBOOL bOnce; } Kinds[] =
	{
		{},
		{ "Scale Lights",	"Apply",	"The brightness of the selected lights", 0 },
		{ "Array",			"Create",	"Copies of the selected actors, each one a step farther", 1 },
		{ "Scale Map",		"Scale",	"The selected actors, around the middle of the level", 0 },
		{ "Scale Brush",	"Scale",	"The selected brushes", 0 },
		{ "Rotate Actors",	"Rotate",	"Each selected actor by another angle between these", 0 },
		{ "Extrude",		"Extrude",	"The selected surfaces", 0 },
		{ "Bevel",			"Bevel",	"The selected surfaces", 0 },
		{ "Import Brush",	"Import",	NULL, 1 },
		{ "Import Map",		"Import",	NULL, 1 },
	};
	const auto& Kind = Kinds[Tool];
	ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
	if (bToolOpened)
		ImGui::SetNextWindowFocus();
	bToolOpened = 0;
	bool bStays = true;
	if (ImGui::Begin(Kind.Title, &bStays, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoCollapse))
	{
		ImGui::TextDisabled("%s", Kind.Text ? Kind.Text : *ImportPath);
		ImGui::Spacing();
		UBOOL bGood = 1;
		FString Command;
		std::function<void()> Task;
		switch (Tool)
		{
			case TOOL_ScaleLights:
				Row("Add");
				ImGui::InputFloat("##value", &LightValue, 0.f, 0.f, "%g");
				if (ImGui::RadioButton("Percent of its own", bPercent))
					bPercent = true;
				ImGui::SameLine();
				if (ImGui::RadioButton("The number itself", !bPercent))
					bPercent = false;
				Task = [this] { ScaleLights(LightValue, bPercent); };
				break;
			case TOOL_Array:
				Row("Copies");
				ImGui::InputInt("##copies", &Copies);
				Row("Move");
				ImGui::InputFloat3("##move", ArrayMove, "%g");
				Row("Rotate");
				ImGui::InputFloat3("##turn", ArrayTurn, "%g");
				ImGui::SetItemTooltip("Pitch, yaw and roll in degrees");
				Row("Scale");
				ImGui::InputFloat3("##scale", ArrayScale, "%g");
				bGood = Copies > 0 && Copies <= 1000 && ArrayScale[0] && ArrayScale[1] && ArrayScale[2] && GUnrealEd->GetFirstSelected();
				Task = [this]
				{
					DuplicateInSteps(Copies, FVector(ArrayMove[0], ArrayMove[1], ArrayMove[2]), FRotator(ToAngle(ArrayTurn[0]), ToAngle(ArrayTurn[1]), ToAngle(ArrayTurn[2])),
						FVector(ArrayScale[0], ArrayScale[1], ArrayScale[2]));
				};
				break;
			case TOOL_ScaleMap:
				Row("Factor");
				ImGui::InputFloat("##factor", &MapFactor, 0.f, 0.f, "%g");
				ImGui::Checkbox("Locations", &bScaleLocations);
				ImGui::Checkbox("Brightness and radius of lights", &bScaleLights);
				ImGui::Checkbox("Sprites", &bScaleSprites);
				ImGui::Checkbox("Collision cylinders", &bScaleCollision);
				bGood = MapFactor > 0.f;
				Command = FString::Printf(TEXT("MAP SCALE FACTOR=%f ADJUSTLIGHTS=%i SCALESPRITES=%i SCALELOCATIONS=%i SCALECOLLISION=%i"), MapFactor, (INT)bScaleLights, (INT)bScaleSprites,
					(INT)bScaleLocations, (INT)bScaleCollision);
				break;
			case TOOL_ScaleBrush:
				Row("X, Y, Z");
				ImGui::InputFloat3("##scale", BrushScale, "%g");
				bGood = BrushScale[0] > 0.f && BrushScale[1] > 0.f && BrushScale[2] > 0.f;
				Command = FString::Printf(TEXT("BRUSH SCALE X=%f Y=%f Z=%f"), BrushScale[0], BrushScale[1], BrushScale[2]);
				break;
			case TOOL_RotateActors:
				Row("From");
				ImGui::InputFloat3("##from", TurnFrom, "%g\xc2\xb0");
				ImGui::SetItemTooltip("Pitch, yaw and roll");
				Row("To");
				ImGui::InputFloat3("##to", TurnTo, "%g\xc2\xb0");
				ImGui::SetItemTooltip("Pitch, yaw and roll");
				Command = FString::Printf(TEXT("ACTOR ROTATERANGE PITCHMIN=%i PITCHMAX=%i YAWMIN=%i YAWMAX=%i ROLLMIN=%i ROLLMAX=%i"), ToAngle(TurnFrom[0]), ToAngle(TurnTo[0]),
					ToAngle(TurnFrom[1]), ToAngle(TurnTo[1]), ToAngle(TurnFrom[2]), ToAngle(TurnTo[2]));
				break;
			case TOOL_Extrude: case TOOL_Bevel:
				Row("Depth");
				ImGui::InputInt("##depth", &Depth, 8);
				if (Tool == TOOL_Bevel)
				{
					Row("Bevel");
					ImGui::InputInt("##bevel", &Bevel, 8);
				}
				bGood = Depth > 0;
				Command = Tool == TOOL_Bevel ? FString::Printf(TEXT("POLY BEVEL DEPTH=%i BEVEL=%i"), Depth, Bevel) : FString::Printf(TEXT("POLY EXTRUDE DEPTH=%i"), Depth);
				break;
			case TOOL_ImportBrush:
				ImGui::Checkbox("Merge faces in one plane", &bMergeFaces);
				if (ImGui::RadioButton("Solid: closed, without gaps or holes", bSolid))
					bSolid = true;
				if (ImGui::RadioButton("Nonsolid: with gaps or holes", !bSolid))
					bSolid = false;
				Command = FString::Printf(TEXT("BRUSH IMPORT FILE=\"%s\" MERGE=%i FLAGS=%i"), *ImportPath, (INT)bMergeFaces, bSolid ? 0 : (INT)PF_NotSolid);
				break;
			case TOOL_ImportMap:
				if (ImGui::RadioButton("Add it to the open map", bAddMap))
					bAddMap = true;
				if (ImGui::RadioButton("As a new map", !bAddMap))
					bAddMap = false;
				Task = [this] { ImportMap(bAddMap); };
				break;
			default:
				break;
		}
		ImGui::Spacing();
		const ImVec2 Size(ImGui::GetFontSize() * 7.f, 0);
		ImGui::BeginDisabled(!bGood);
		if (ImGui::Button(Kind.Button, Size))
		{
			if (Task)
				Later(Task);
			else
				Run(*Command);
			if (Kind.bOnce)
				bStays = false;
		}
		ImGui::EndDisabled();
		ImGui::SameLine();
		if (ImGui::Button("Close", Size) || (ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows) && !ImGui::IsAnyItemActive() && ImGui::IsKeyPressed(ImGuiKey_Escape, false)))
			bStays = false;
	}
	ImGui::End();
	if (!bStays)
		Tool = TOOL_None;
	unguard;
}
