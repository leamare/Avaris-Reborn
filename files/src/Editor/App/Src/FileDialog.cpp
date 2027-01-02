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

void FFileDialog::Open(const TCHAR* InTitle, const TCHAR* Path, const TCHAR* InExtensions, UBOOL bInSave, UBOOL bInSeveral)
{
	Title = InTitle;
	const FString Whole = Path;
	const INT Start = FindName(Whole);
	Directory = Start ? Whole.Left(Start) : FString(TEXT("../Maps/"));
	appStrncpy(Name, *Whole.Mid(Start), ARRAY_COUNT(Name));
	Extensions.Empty();
	FString(InExtensions).ParseIntoArray(TEXT(";"), &Extensions);
	Problem = TEXT("");
	*Filter = 0;
	bSave = bInSave;
	bSeveral = bInSeveral;
	bOpening = 1;
	Read();
}

void FFileDialog::Read()
{
	Files.Empty();
	Selected.Empty();
	LastSelected = INDEX_NONE;
	for (INT Index = 0; Index < Extensions.Num(); ++Index)
		Files += GFileManager->FindFiles(*(Directory + TEXT("*.") + Extensions(Index)), 1, 0);
	Directories.Empty();
	const TArray<FString> Found = GFileManager->FindFiles(*(Directory + TEXT("*")), 0, 1);
	for (INT Index = 0; Index < Found.Num(); ++Index)
		if (Found(Index)[0] != '.')
			Directories.AddItem(Found(Index));
	SortNames(Files);
	SortNames(Directories);
}

void FFileDialog::Select(INT File)
{
	const ImGuiIO& IO = ImGui::GetIO();
	const FString Wanted = FString(Filter).Caps();
	if (bSeveral && IO.KeyShift && LastSelected != INDEX_NONE)
	{
		for (INT Index = Min(File, LastSelected); Index <= Max(File, LastSelected); ++Index)
			if (!Wanted.Len() || Files(Index).Caps().InStr(*Wanted) != INDEX_NONE)
				Selected.AddUniqueItem(Files(Index));
	}
	else if (bSeveral && IO.KeyCtrl)
	{
		if (!Selected.RemoveItem(Files(File)))
			Selected.AddItem(Files(File));
	}
	else
	{
		Selected.Empty();
		Selected.AddItem(Files(File));
	}
	LastSelected = File;
	appStrncpy(Name, Selected.Num() ? *Selected.Last() : TEXT(""), ARRAY_COUNT(Name));
	Problem = TEXT("");
}

TArray<FString> FFileDialog::GetPaths() const
{
	TArray<FString> Result;
	// A name that was typed counts alone.
	if (Selected.Num() > 1 && Selected.FindItemIndex(FString(Name)) != INDEX_NONE)
		for (INT Index = 0; Index < Selected.Num(); ++Index)
			Result.AddItem(Shorten(Directory + Selected(Index)));
	else
		Result.AddItem(Shorten(Directory + FString(Name)));
	return Result;
}

UBOOL FFileDialog::Check()
{
	FString File = Name;
	// A path that was typed leads into another directory.
	if (const INT Start = FindName(File))
	{
		const UBOOL bWhole = File[0] == '/' || File[0] == '\\' || File[1] == ':';
		Directory = Shorten((bWhole ? FString() : Directory) + File.Left(Start));
		File = File.Mid(Start);
		appStrncpy(Name, *File, ARRAY_COUNT(Name));
		Read();
	}
	if (!File.Len())
		return 0;
	UBOOL bKnown = 0;
	for (INT Index = 0; Index < Extensions.Num(); ++Index)
		bKnown |= !appStricmp(*File.Right(Extensions(Index).Len() + 1), *(FString(TEXT(".")) + Extensions(Index)));
	if (!bKnown)
		File += FString(TEXT(".")) + Extensions(0);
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
			const UBOOL bChosen = Selected.Num() ? Selected.FindItemIndex(Files(Index)) != INDEX_NONE : !appStricmp(*Files(Index), Name);
			if (ImGui::Selectable(*Files(Index), bChosen, ImGuiSelectableFlags_AllowDoubleClick | ImGuiSelectableFlags_NoAutoClosePopups))
			{
				Select(Index);
				bAccept |= ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);
			}
			if (bChosen && bOpening)
				ImGui::SetScrollHereY();
		}
	}
	ImGui::EndChild();

	if (bOpening || bAgain)
		ImGui::SetKeyboardFocusHere();
	bAgain = 0;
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
	if (Selected.Num() > 1)
	{
		ImGui::SameLine(0.f, 0.f);
		ImGui::SetCursorPosX(ImGui::GetStyle().WindowPadding.x);
		ImGui::AlignTextToFramePadding();
		ImGui::TextDisabled("%i files", Selected.Num());
	}

	if (bAccept && Check())
	{
		if (bSave && GFileManager->Exists(*(Directory + FString(Name))))
			ImGui::OpenPopup(Question);
		else
			Result = Chosen;
	}
	else
		bAgain = bAccept;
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
