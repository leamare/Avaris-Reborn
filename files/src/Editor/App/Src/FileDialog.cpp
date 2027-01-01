// The window that asks for a file.
#include "FileDialog.h"
#include "imgui.h"

static INT Compare(FString& First, FString& Second)
{
	return appStricmp(*First, *Second);
}

// Where the name of the file starts.
static INT FindName(const FString& Path)
{
	INT Start = 0;
	for (INT Index = 0; Index < Path.Len(); ++Index)
		if (Path[Index] == '/' || Path[Index] == '\\')
			Start = Index + 1;
	return Start;
}

// Takes out the directories that are entered and left again.
static FString Shorten(FString Path)
{
	for (INT Search = 0; ; )
	{
		const INT Up = Path.Mid(Search).InStr(TEXT("/../"));
		if (Up == INDEX_NONE)
			return Path;
		const INT End = Search + Up, Start = FindName(Path.Left(End));
		const FString Entered = Path.Mid(Start, End - Start);
		if (!Entered.Len() || Entered == TEXT("..") || Entered == TEXT("."))
			Search = End + 1;
		else
		{
			Path = Path.Left(Start) + Path.Mid(End + 4);
			Search = 0;
		}
	}
}

void SortNames(TArray<FString>& Names)
{
	if (Names.Num())
		Sort(&Names(0), Names.Num());
}

void FFileDialog::Open(const TCHAR* InTitle, const TCHAR* Path, const TCHAR* InExtension, UBOOL bInSave)
{
	Title = InTitle;
	const FString Whole = Path;
	const INT Start = FindName(Whole);
	Directory = Start ? Whole.Left(Start) : FString(TEXT("../Maps/"));
	appStrncpy(Name, *Whole.Mid(Start), ARRAY_COUNT(Name));
	Extension = InExtension;
	Problem = TEXT("");
	*Filter = 0;
	bSave = bInSave;
	bOpening = 1;
	Read();
}

void FFileDialog::Read()
{
	Files = GFileManager->FindFiles(*(Directory + TEXT("*.") + Extension), 1, 0);
	Directories.Empty();
	const TArray<FString> Found = GFileManager->FindFiles(*(Directory + TEXT("*")), 0, 1);
	for (INT Index = 0; Index < Found.Num(); ++Index)
		if (Found(Index)[0] != '.')
			Directories.AddItem(Found(Index));
	SortNames(Files);
	SortNames(Directories);
}

UBOOL FFileDialog::Check()
{
	FString File = Name;
	if (!File.Len())
		return 0;
	if (appStricmp(*File.Right(Extension.Len() + 1), *(FString(TEXT(".")) + Extension)))
		File += FString(TEXT(".")) + Extension;
	appStrncpy(Name, *File, ARRAY_COUNT(Name));
	if (!bSave && !GFileManager->Exists(*(Directory + File)))
		Problem = TEXT("There is no such file.");
	else if (bSave && File.InStr(TEXT(" ")) != INDEX_NONE)
		Problem = TEXT("The engine does not know names with spaces.");
	else
		return 1;
	return 0;
}

FFileDialog::EResult FFileDialog::Show(FString& Path)
{
	if (bOpening)
		ImGui::OpenPopup(*Title);
	EResult Result = Nothing;
	const FLOAT Size = ImGui::GetFontSize();
	ImGui::SetNextWindowSize(ImVec2(Size * 40.f, Size * 30.f), ImGuiCond_Appearing);
	ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
	bool bStays = true;
	if (!ImGui::BeginPopupModal(*Title, &bStays, ImGuiWindowFlags_NoSavedSettings))
		return bOpening ? Nothing : Cancelled;

	if (ImGui::Button("Up"))
	{
		const INT Parent = FindName(Directory.LeftChop(1));
		const FString Last = Directory.Mid(Parent);
		if (Last == TEXT("../") || Last == TEXT("./") || (!Parent && !Directory.Len()))
			Directory += TEXT("../");
		else if (Parent || Directory[0] != '/')
			Directory = Directory.Left(Parent);
		Read();
	}
	ImGui::SameLine();
	ImGui::AlignTextToFramePadding();
	ImGui::TextDisabled("%s", Directory.Len() ? *Directory : TEXT("./"));
	ImGui::SameLine(ImGui::GetContentRegionMax().x - Size * 12.f);
	ImGui::SetNextItemWidth(-1.f);
	ImGui::InputTextWithHint("##filter", "Filter", Filter, sizeof(Filter));

	UBOOL bAccept = 0;
	const FLOAT Below = ImGui::GetFrameHeightWithSpacing() * (Problem.Len() ? 3.f : 2.f);
	if (ImGui::BeginChild("files", ImVec2(0, -Below), ImGuiChildFlags_Borders))
	{
		for (INT Index = 0; Index < Directories.Num(); ++Index)
			if (ImGui::Selectable(*(Directories(Index) + TEXT("/"))))
			{
				Directory += Directories(Index) + TEXT("/");
				Read();
				break;
			}
		const FString Wanted = FString(Filter).Caps();
		for (INT Index = 0; Index < Files.Num(); ++Index)
		{
			if (Wanted.Len() && Files(Index).Caps().InStr(*Wanted) == INDEX_NONE)
				continue;
			const UBOOL bChosen = !appStricmp(*Files(Index), Name);
			if (ImGui::Selectable(*Files(Index), bChosen, ImGuiSelectableFlags_AllowDoubleClick | ImGuiSelectableFlags_NoAutoClosePopups))
			{
				appStrncpy(Name, *Files(Index), ARRAY_COUNT(Name));
				Problem = TEXT("");
				bAccept |= ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);
			}
			if (bChosen && bOpening)
				ImGui::SetScrollHereY();
		}
	}
	ImGui::EndChild();

	if (bOpening)
		ImGui::SetKeyboardFocusHere();
	ImGui::SetNextItemWidth(-1.f);
	bAccept |= ImGui::InputTextWithHint("##name", "Name", Name, sizeof(Name), ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
	if (Problem.Len())
		ImGui::TextColored(ImVec4(1.f, 0.42f, 0.36f, 1.f), "%s", *Problem);
	const char* const Question = "Replace the file?";
	const char* const Word = bSave ? "Save" : "Open";
	const ImVec2 Button(Size * 7.f, 0);
	ImGui::SetCursorPosX(ImGui::GetContentRegionMax().x - Button.x * 2.f - ImGui::GetStyle().ItemSpacing.x);
	bAccept |= ImGui::Button(Word, Button);
	ImGui::SameLine();
	if (ImGui::Button("Cancel", Button) || (ImGui::IsKeyPressed(ImGuiKey_Escape, false) && !ImGui::IsPopupOpen(Question)))
		Result = Cancelled;
	bOpening = 0;

	if (bAccept && Check())
	{
		if (bSave && GFileManager->Exists(*(Directory + FString(Name))))
			ImGui::OpenPopup(Question);
		else
			Result = Chosen;
	}
	if (ImGui::BeginPopupModal(Question, NULL, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings))
	{
		ImGui::Text("%s is there already.", Name);
		ImGui::Spacing();
		if (ImGui::Button("Replace", Button))
			Result = Chosen;
		ImGui::SameLine();
		if (ImGui::Button("Cancel", Button) || ImGui::IsKeyPressed(ImGuiKey_Escape, false) || Result == Chosen)
			ImGui::CloseCurrentPopup();
		ImGui::EndPopup();
	}
	Path = Shorten(Directory + FString(Name));
	if (Result != Nothing)
		ImGui::CloseCurrentPopup();
	ImGui::EndPopup();
	return Result;
}
