// Asks how a class is to be called that is made from something in the map, and tells how it went.
#include "ClassDialog.h"

#include "imgui.h"

void FClassDialog::Open(const TCHAR* Suggested)
{
	appStrncpy(ClassName, Suggested, ARRAY_COUNT(ClassName));
	// The compiler warns about names that end in a digit.
	for (INT End = appStrlen(ClassName); End && appIsDigit(ClassName[End - 1]); )
		ClassName[--End] = 0;
	Path = Problem = TEXT("");
	bOpening = 1;
}

static void AskName(const char* Label, const char* Id, char* Name, INT Size)
{
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted(Label);
	ImGui::SameLine(ImGui::GetFontSize() * 9.f);
	ImGui::SetNextItemWidth(-1.f);
	ImGui::InputText(Id, Name, Size, ImGuiInputTextFlags_CharsNoBlank);
}

void FClassDialog::Show(const FWriter& Write, const std::function<void(const FString& Path)>& OpenScript, const std::function<void()>& Options)
{
	guard(FClassDialog::Show);
	static const char* const Title = "Write a Class";
	if (bOpening)
		ImGui::OpenPopup(Title);
	bOpening = 0;
	ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
	if (!ImGui::BeginPopupModal(Title, NULL, ImGuiWindowFlags_AlwaysAutoResize))
		return;
	const FLOAT Font = ImGui::GetFontSize();
	if (!Path.Len())
	{
		ImGui::BeginChild("fields", ImVec2(Font * 27.f, 0), ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_NavFlattened);
		AskName("Class", "##class", ClassName, sizeof(ClassName));
		AskName("Package", "##package", PackageName, sizeof(PackageName));
		if (Options)
			Options();
		ImGui::EndChild();
	}
	else
		ImGui::Text("%s is written.", *Path);
	if (Problem.Len())
	{
		ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(235, 120, 70, 255));
		ImGui::PushTextWrapPos(Font * 40.f);
		ImGui::TextUnformatted(*Problem);
		ImGui::PopTextWrapPos();
		ImGui::PopStyleColor();
	}
	ImGui::Spacing();
	if (!Path.Len())
	{
		ImGui::BeginDisabled(!*ClassName || !*PackageName);
		if (ImGui::Button("Write"))
		{
			Problem = TEXT("");
			Path = Write(PackageName, ClassName, Problem);
		}
		ImGui::EndDisabled();
	}
	else if (ImGui::Button("Open It"))
	{
		OpenScript(Path);
		ImGui::CloseCurrentPopup();
	}
	ImGui::SameLine();
	if (ImGui::Button(Path.Len() ? "Close" : "Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape, false))
		ImGui::CloseCurrentPopup();
	ImGui::EndPopup();
	unguard;
}
