// The panel with the log and the line for commands, and the status bar.
#include "EditorLog.h"
#include "EditorWindow.h"
#include "imgui_internal.h"

static ImVec4 GetColor(EName Event)
{
	switch (Event)
	{
		case NAME_Warning: case NAME_ScriptWarning:	return ImVec4(0.95f, 0.75f, 0.3f, 1.f);
		case NAME_Error: case NAME_Critical:		return ImVec4(1.f, 0.42f, 0.36f, 1.f);
		case NAME_Cmd:								return ImVec4(0.2f, 0.8f, 0.68f, 1.f);
		default:									return ImGui::GetStyleColorVec4(ImGuiCol_Text);
	}
}

// The up and down keys bring back what was written before.
struct FCommandHistory
{
	TArray<FString>	Lines;
	INT				Place = 0;

	static int Recall(ImGuiInputTextCallbackData* Data)
	{
		FCommandHistory& History = *(FCommandHistory*)Data->UserData;
		const INT Step = Data->EventKey == ImGuiKey_UpArrow ? -1 : 1;
		History.Place = Clamp(History.Place + Step, 0, History.Lines.Num());
		Data->DeleteChars(0, Data->BufTextLen);
		if (History.Place < History.Lines.Num())
			Data->InsertChars(0, *History.Lines(History.Place));
		return 0;
	}
};

void FEditorWindow::ShowLog()
{
	guard(FEditorWindow::ShowLog);
	if (!bShowLog)
		return;
	static ImGuiTextFilter Filter;
	static FCommandHistory History;
	static char Command[512] = "";
	static INT Seen = 0;
	bool bOpen = true;
	if (ImGui::Begin("Log", &bOpen))
	{
		const FLOAT LineHeight = ImGui::GetFrameHeightWithSpacing();
		Filter.Draw("##filter", ImGui::GetFontSize() * 14.f);
		ImGui::SameLine();
		ImGui::TextDisabled("Filter");
		ImGui::SameLine(ImGui::GetContentRegionMax().x - ImGui::CalcTextSize("Clear").x - ImGui::GetStyle().FramePadding.x * 2.f);
		if (ImGui::Button("Clear"))
			GEditorLog.Lines.Empty();

		if (ImGui::BeginChild("lines", ImVec2(0, -LineHeight), 0, ImGuiWindowFlags_HorizontalScrollbar))
		{
			const UBOOL bAtEnd = ImGui::GetScrollY() >= ImGui::GetScrollMaxY();
			TArray<INT> Shown;
			for (INT Index = 0; Index < GEditorLog.Lines.Num(); ++Index)
				if (Filter.PassFilter(*GEditorLog.Lines(Index).Text))
					Shown.AddItem(Index);
			ImGuiListClipper Clipper;
			Clipper.Begin(Shown.Num());
			while (Clipper.Step())
				for (INT Index = Clipper.DisplayStart; Index < Clipper.DisplayEnd; ++Index)
				{
					const FEditorLog::FLine& Line = GEditorLog.Lines(Shown(Index));
					ImGui::PushStyleColor(ImGuiCol_Text, GetColor(Line.Event));
					ImGui::TextUnformatted(*Line.Text);
					ImGui::PopStyleColor();
				}
			if (Seen != GEditorLog.Count && bAtEnd)
				ImGui::SetScrollHereY(1.f);
			Seen = GEditorLog.Count;
		}
		ImGui::EndChild();

		ImGui::SetNextItemWidth(-1.f);
		if (ImGui::InputTextWithHint("##command", "Command", Command, sizeof(Command), ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CallbackHistory, FCommandHistory::Recall, &History))
		{
			if (*Command)
			{
				if (!appStrnicmp(Command, TEXT("EDITOR "), 7))		// The engine writes down its own.
					debugf(NAME_Cmd, TEXT("%s"), Command);
				History.Lines.AddItem(Command);
				History.Place = History.Lines.Num();
				Run(Command);
			}
			*Command = 0;
			ImGui::SetKeyboardFocusHere(-1);
			TypingFrames = 4;
		}
	}
	ImGui::End();
	bShowLog = bOpen;
	unguard;
}

static INT CountSelectedSurfaces()
{
	const UModel* const Model = GUnrealEd->Level->Model;
	INT Result = 0;
	for (INT Index = 0; Index < Model->Surfs.Num(); ++Index)
		Result += (Model->Surfs(Index).PolyFlags & PF_Selected) != 0;
	return Result;
}

void FEditorWindow::ShowStatusBar()
{
	guard(FEditorWindow::ShowStatusBar);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(ImGui::GetStyle().WindowPadding.x, ImGui::GetStyle().FramePadding.y));
	const bool bShown = ImGui::BeginViewportSideBar("##status", ImGui::GetMainViewport(), ImGuiDir_Down, ImGui::GetFrameHeight(),
		ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav);
	ImGui::PopStyleVar();
	if (!bShown)
	{
		ImGui::End();
		return;
	}
	const INT Count = GUnrealEd->CountSelected();
	AActor* const First = GUnrealEd->GetFirstSelected();
	if (Count == 1)
		ImGui::Text("%s   %.0f, %.0f, %.0f", First->GetName(), First->Location.X, First->Location.Y, First->Location.Z);
	else if (Count)
		ImGui::Text("%i actors selected", Count);
	else if (const INT Surfaces = CountSelectedSurfaces())
		ImGui::Text(Surfaces == 1 ? "%i surface selected" : "%i surfaces selected", Surfaces);
	else
		ImGui::TextDisabled("Nothing selected");

	const FDrag& Drag = GTools.Drag;
	if (Drag.Kind == DRAG_Measure)
	{
		ImGui::SameLine(0.f, 30.f);
		ImGui::Text("Distance %.0f", (Drag.End - Drag.Start).Size());
	}
	INT NumActors = 0;
	for (INT Index = 0; Index < GUnrealEd->Level->Actors.Num(); ++Index)
		NumActors += GUnrealEd->Level->Actors(Index) != NULL;
	const FString Right = FString::Printf(TEXT("%i actors"), NumActors);
	ImGui::SameLine(ImGui::GetContentRegionMax().x - ImGui::CalcTextSize(*Right).x);
	ImGui::TextDisabled("%s", *Right);
	ImGui::End();
	unguard;
}
