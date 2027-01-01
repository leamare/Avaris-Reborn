// A field for the text of scripts.
// ImGuiColorTextEdit by BalazsJako (https://github.com/BalazsJako/ImGuiColorTextEdit, MIT License) was used as
// closest reference implementation.
#include "TextEditor.h"

#include <algorithm>

#include "GuiText.h"
#include "imgui_internal.h"

static const INT TabSize = 4;
enum { KIND_Other, KIND_Typing, KIND_Deleting };

static const ImU32 TextColors[COLOR_MAX] =
{
	IM_COL32(219, 230, 227, 255),	// Text
	IM_COL32(83, 205, 178, 255),	// Keyword
	IM_COL32(120, 180, 235, 255),	// Type
	IM_COL32(231, 169, 108, 255),	// Number
	IM_COL32(222, 196, 120, 255),	// String
	IM_COL32(196, 156, 226, 255),	// Name
	IM_COL32(108, 130, 125, 255),	// Comment
	IM_COL32(229, 130, 150, 255),	// Macro
	IM_COL32(160, 180, 176, 255),	// Sign
};

/*-----------------------------------------------------------------------------
	The text.
-----------------------------------------------------------------------------*/

static std::vector<std::string> SplitLines(const std::string& Text)
{
	std::vector<std::string> Result(1);
	for (const char Char : Text)
		if (Char == '\n')
			Result.emplace_back();
		else if (Char != '\r' && Char)
			Result.back() += Char;
	return Result;
}

void FTextEditor::SetText(const std::string& Text)
{
	Lines = SplitLines(Text);
	Steps.clear();
	StepsDone = 0;
	KnownLines = 0;
	Cursor = Clamped(Cursor);
	Anchor = Cursor;
	Problems.clear();
	bCompleting = 0;
	++Revision;
}

std::string FTextEditor::GetText(const char* LineEnd) const
{
	std::string Result;
	for (size_t Index = 0; Index < Lines.size(); ++Index)
	{
		if (Index)
			Result += LineEnd;
		Result += Lines[Index];
	}
	return Result;
}

FTextPlace FTextEditor::Clamped(FTextPlace Place) const
{
	Place.Line = Clamp(Place.Line, 0, (INT)Lines.size() - 1);
	Place.Column = Clamp(Place.Column, 0, (INT)Lines[Place.Line].size());
	return Place;
}

FTextPlace FTextEditor::EndOf(const FTextPlace& From, const std::string& Text) const
{
	const size_t Last = Text.rfind('\n');
	if (Last == std::string::npos)
		return FTextPlace(From.Line, From.Column + (INT)Text.size());
	return FTextPlace(From.Line + (INT)std::count(Text.begin(), Text.end(), '\n'), (INT)(Text.size() - Last - 1));
}

std::string FTextEditor::TextBetween(const FTextPlace& From, const FTextPlace& To) const
{
	if (From.Line == To.Line)
		return Lines[From.Line].substr(From.Column, To.Column - From.Column);
	std::string Result = Lines[From.Line].substr(From.Column);
	for (INT Line = From.Line + 1; Line < To.Line; ++Line)
		Result += '\n' + Lines[Line];
	return Result + '\n' + Lines[To.Line].substr(0, To.Column);
}

// Marks move with their lines.
template <class T> static void MoveMarks(T& Marks, INT Line, INT Removed, INT Added);
static void MoveKey(std::set<INT>& Result, INT Key, INT Mark)	{ Result.insert(Key); }
template <class V> static void MoveKey(std::map<INT, V>& Result, INT Key, const std::pair<const INT, V>& Mark)	{ Result[Key] = Mark.second; }
static INT KeyOf(INT Mark)	{ return Mark; }
template <class V> static INT KeyOf(const std::pair<const INT, V>& Mark)	{ return Mark.first; }
template <class T> static void MoveMarks(T& Marks, INT Line, INT Removed, INT Added)
{
	if (Marks.empty() || Removed == Added)
		return;
	T Result;
	for (const auto& Mark : Marks)
	{
		const INT Key = KeyOf(Mark);
		if (Key <= Line)
			MoveKey(Result, Key, Mark);
		else
			MoveKey(Result, Key <= Line + Removed ? Line : Key + Added - Removed, Mark);
	}
	Marks.swap(Result);
}

void FTextEditor::Change(FTextPlace From, FTextPlace To, const std::string& Text)
{
	std::vector<std::string> New = SplitLines(Text);
	const INT Removed = To.Line - From.Line, Added = (INT)New.size() - 1;
	// A mark at a line that gets a new one in front of its text belongs to the text.
	const INT Above = !From.Column && !Removed && From == To && Added ? From.Line - 1 : From.Line;
	MoveMarks(Bookmarks, Above, Removed, Added);
	MoveMarks(Problems, Above, Removed, Added);
	MoveMarks(Breakpoints, Above, Removed, Added);
	const std::string Tail = Lines[To.Line].substr(To.Column);
	New[0] = Lines[From.Line].substr(0, From.Column) + New[0];
	New.back() += Tail;
	Lines.erase(Lines.begin() + From.Line, Lines.begin() + To.Line + 1);
	Lines.insert(Lines.begin() + From.Line, New.begin(), New.end());
	KnownLines = Min(KnownLines, From.Line);
	++Revision;
}

// Steps with the same group are undone together. Letters that are typed one after the other are one group.
void FTextEditor::BeginGroup(INT Kind)
{
	if (Kind == KIND_Other || Kind != LastKind)
		++Group;
	LastKind = Kind;
}

void FTextEditor::Replace(FTextPlace From, FTextPlace To, const std::string& Text)
{
	if (bReadOnly)
		return;
	From = Clamped(From);
	To = Clamped(To);
	if (To < From)
		Exchange(From, To);
	FStep Step;
	Step.From = From;
	Step.Removed = TextBetween(From, To);
	for (const char Char : Text)
		if (Char != '\r')
			Step.Inserted += Char;
	if (Step.Removed == Step.Inserted)
		return;
	Step.CursorBefore = Cursor;
	Step.AnchorBefore = Anchor;
	Step.Group = Group;
	Change(From, To, Step.Inserted);
	Cursor = Anchor = EndOf(From, Step.Inserted);
	Steps.resize(StepsDone);
	Steps.push_back(Step);
	++StepsDone;
	WantedColumn = -1;
	bReveal = 1;
	BlinkStart = ImGui::GetTime();
}

void FTextEditor::Undo()
{
	if (bReadOnly || !StepsDone)
		return;
	const INT Last = Steps[StepsDone - 1].Group;
	while (StepsDone && Steps[StepsDone - 1].Group == Last)
	{
		const FStep& Step = Steps[--StepsDone];
		Change(Step.From, EndOf(Step.From, Step.Inserted), Step.Removed);
		Cursor = Step.CursorBefore;
		Anchor = Step.AnchorBefore;
	}
	LastKind = KIND_Other;
	bReveal = 1;
}

void FTextEditor::Redo()
{
	if (bReadOnly || StepsDone >= (INT)Steps.size())
		return;
	const INT First = Steps[StepsDone].Group;
	while (StepsDone < (INT)Steps.size() && Steps[StepsDone].Group == First)
	{
		const FStep& Step = Steps[StepsDone++];
		Change(Step.From, EndOf(Step.From, Step.Removed), Step.Inserted);
		Cursor = Anchor = EndOf(Step.From, Step.Inserted);
	}
	LastKind = KIND_Other;
	bReveal = 1;
}

/*-----------------------------------------------------------------------------
	Places.
-----------------------------------------------------------------------------*/

INT FTextEditor::ScreenColumn(const std::string& Line, INT Column) const
{
	INT Result = 0;
	for (INT Index = 0; Index < Column && Index < (INT)Line.size(); ++Index)
		Result += Line[Index] == '\t' ? TabSize - Result % TabSize : 1;
	return Result;
}

INT FTextEditor::ByteColumn(const std::string& Line, INT Column) const
{
	INT Screen = 0;
	for (INT Index = 0; Index < (INT)Line.size(); ++Index)
	{
		const INT Width = Line[Index] == '\t' ? TabSize - Screen % TabSize : 1;
		if (Column < Screen + (Width + 1) / 2)
			return Index;
		Screen += Width;
	}
	return (INT)Line.size();
}

INT FTextEditor::FirstText(INT Line) const
{
	const size_t First = Lines[Line].find_first_not_of(" \t");
	return First == std::string::npos ? (INT)Lines[Line].size() : (INT)First;
}

FTextPlace FTextEditor::WordStep(FTextPlace Place, INT Direction) const
{
	const std::string& Line = Lines[Place.Line];
	const auto Kind = [&](INT Column) { return Line[Column] == ' ' || Line[Column] == '\t' ? 0 : IsWordChar(Line[Column]) ? 1 : 2; };
	if (Direction < 0)
	{
		if (!Place.Column)
			return Place.Line ? FTextPlace(Place.Line - 1, (INT)Lines[Place.Line - 1].size()) : Place;
		while (Place.Column && !Kind(Place.Column - 1))
			--Place.Column;
		for (const INT Same = Place.Column ? Kind(Place.Column - 1) : 0; Place.Column && Kind(Place.Column - 1) == Same && Same; )
			--Place.Column;
		return Place;
	}
	const INT Length = (INT)Line.size();
	if (Place.Column >= Length)
		return Place.Line + 1 < (INT)Lines.size() ? FTextPlace(Place.Line + 1, 0) : Place;
	for (const INT Same = Kind(Place.Column); Place.Column < Length && Kind(Place.Column) == Same && Same; )
		++Place.Column;
	while (Place.Column < Length && !Kind(Place.Column))
		++Place.Column;
	return Place;
}

std::string FTextEditor::GetWordAt(const FTextPlace& Place, FTextPlace* Start) const
{
	const FTextPlace Inside = Clamped(Place);
	const std::string& Line = Lines[Inside.Line];
	INT From = Inside.Column, To = Inside.Column;
	while (From && IsWordChar(Line[From - 1]))
		--From;
	while (To < (INT)Line.size() && IsWordChar(Line[To]))
		++To;
	if (Start)
		*Start = FTextPlace(Inside.Line, From);
	return Line.substr(From, To - From);
}

std::string FTextEditor::GetSelection() const
{
	return Cursor < Anchor ? TextBetween(Cursor, Anchor) : TextBetween(Anchor, Cursor);
}

void FTextEditor::GoTo(FTextPlace Place, bool bSelect)
{
	Cursor = Clamped(Place);
	if (!bSelect)
		Anchor = Cursor;
	WantedColumn = -1;
	LastKind = KIND_Other;
	bReveal = 1;
	BlinkStart = ImGui::GetTime();
	bCompleting = 0;
}

void FTextEditor::MoveTo(FTextPlace Place, UBOOL bSelect)
{
	GoTo(Place, bSelect != 0);
	bCenter = 1;
}

void FTextEditor::Select(FTextPlace From, FTextPlace To)
{
	GoTo(From, false);
	GoTo(To, true);
	bCenter = 1;
}

// The pair of brackets around the one beside the cursor.
bool FTextEditor::FindBracket(FTextPlace& Open, FTextPlace& Close) const
{
	static const char* const Signs = "()[]{}";
	for (INT Before = 1; Before >= 0; --Before)
	{
		FTextPlace Place(Cursor.Line, Cursor.Column - Before);
		if (Place.Column < 0 || Place.Column >= (INT)Lines[Place.Line].size())
			continue;
		const char Sign = Lines[Place.Line][Place.Column];
		const char* const Found = strchr(Signs, Sign);
		if (!Found || !Sign)
			continue;
		const INT Number = (INT)(Found - Signs), Step = Number & 1 ? -1 : 1;
		const char Other = Signs[Number ^ 1];
		const FTextPlace Start = Place;
		for (INT Depth = 0, Count = 0; Count < 200000; ++Count)
		{
			const std::string& Line = Lines[Place.Line];
			if (Place.Column >= 0 && Place.Column < (INT)Line.size())
			{
				if (Line[Place.Column] == Sign)
					++Depth;
				else if (Line[Place.Column] == Other && !--Depth)
				{
					Open = Step > 0 ? Start : Place;
					Close = Step > 0 ? Place : Start;
					return true;
				}
			}
			Place.Column += Step;
			if (Place.Column < 0 || Place.Column >= (INT)Line.size())
			{
				Place.Line += Step;
				if (Place.Line < 0 || Place.Line >= (INT)Lines.size())
					break;
				Place.Column = Step > 0 ? 0 : (INT)Lines[Place.Line].size() - 1;
			}
		}
	}
	return false;
}

/*-----------------------------------------------------------------------------
	Changes.
-----------------------------------------------------------------------------*/

void FTextEditor::DeleteSelection()
{
	if (HasSelection())
		Replace(Min(Cursor, Anchor), Max(Cursor, Anchor), "");
}

void FTextEditor::Insert(const std::string& Text)
{
	Replace(Min(Cursor, Anchor), Max(Cursor, Anchor), Text);
}

void FTextEditor::Type(const char* Utf8)
{
	if (bReadOnly || !*Utf8)
		return;
	const std::string Text = FromUtf8(Utf8);
	BeginGroup(HasSelection() ? KIND_Other : KIND_Typing);
	if (Text == "}" && !HasSelection() && FirstText(Cursor.Line) >= Cursor.Column && Cursor.Column && Lines[Cursor.Line][Cursor.Column - 1] == '\t')
		Replace(FTextPlace(Cursor.Line, Cursor.Column - 1), Cursor, Text);		// It stands one step farther left than what it ends.
	else
		Insert(Text);
	LastKind = KIND_Typing;
	if (bCompleting && (Text.size() != 1 || !IsWordChar(Text[0])))
		bCompleting = 0;
	if (bCompleting)
		FilterWords();
	else if (Text == "." || (Text.size() == 1 && IsWordChar(Text[0]) && GetWordAt(Cursor).size() == 3 && !(Text[0] >= '0' && Text[0] <= '9')))
	{
		bool bComment = Cursor.Line < KnownLines && StartsInComment[Cursor.Line];
		std::vector<BYTE> Here;
		ColorLine(Lines[Cursor.Line], bComment, &Here);
		const BYTE Color = Here[Cursor.Column - 1];
		if (Color != COLOR_Comment && Color != COLOR_String && Color != COLOR_Name && Color != COLOR_Number && Color != COLOR_Macro)
			Complete();
	}
}

void FTextEditor::Cut()
{
	if (bReadOnly)
		return;
	BeginGroup(KIND_Other);
	if (!HasSelection())
	{
		Anchor = FTextPlace(Cursor.Line, 0);
		Cursor = Cursor.Line + 1 < (INT)Lines.size() ? FTextPlace(Cursor.Line + 1, 0) : FTextPlace(Cursor.Line, (INT)Lines[Cursor.Line].size());
	}
	Copy();
	DeleteSelection();
}

void FTextEditor::Copy() const
{
	ImGui::SetClipboardText(ToUtf8(HasSelection() ? GetSelection() : Lines[Cursor.Line] + "\n").c_str());
}

void FTextEditor::Paste()
{
	const char* const Text = ImGui::GetClipboardText();
	if (!Text)
		return;
	BeginGroup(KIND_Other);
	Insert(FromUtf8(Text));
	LastKind = KIND_Other;
}

void FTextEditor::SelectAll()
{
	Anchor = FTextPlace();
	Cursor = FTextPlace((INT)Lines.size() - 1, (INT)Lines.back().size());
}

// Whether all lines of the selection are changed the same way, the selection stays on them.
void FTextEditor::Indent(INT Direction)
{
	if (bReadOnly)
		return;
	const FTextPlace From = Min(Cursor, Anchor), To = Max(Cursor, Anchor);
	const INT Last = To.Line > From.Line && !To.Column ? To.Line - 1 : To.Line;
	BeginGroup(KIND_Other);
	for (INT Line = From.Line; Line <= Last; ++Line)
		if (Direction > 0 && Lines[Line].size())
			Replace(FTextPlace(Line, 0), FTextPlace(Line, 0), "\t");
		else if (Direction < 0 && FirstText(Line))
			Replace(FTextPlace(Line, 0), FTextPlace(Line, Lines[Line][0] == '\t' ? 1 : Min(FirstText(Line), TabSize)), "");
	Anchor = FTextPlace(From.Line, 0);
	Cursor = Last < To.Line ? FTextPlace(To.Line, 0) : FTextPlace(Last, (INT)Lines[Last].size());
}

void FTextEditor::ToggleComment()
{
	if (bReadOnly)
		return;
	const FTextPlace OldCursor = Cursor, OldAnchor = Anchor;
	const FTextPlace From = Min(Cursor, Anchor), To = Max(Cursor, Anchor);
	const INT Last = To.Line > From.Line && !To.Column ? To.Line - 1 : To.Line;
	bool bAll = true;
	for (INT Line = From.Line; Line <= Last; ++Line)
		bAll &= FirstText(Line) == (INT)Lines[Line].size() || !Lines[Line].compare(FirstText(Line), 2, "//");
	BeginGroup(KIND_Other);
	for (INT Line = From.Line; Line <= Last; ++Line)
	{
		const INT First = FirstText(Line);
		if (First == (INT)Lines[Line].size())
			continue;
		if (bAll)
			Replace(FTextPlace(Line, First), FTextPlace(Line, First + 2), "");
		else
			Replace(FTextPlace(Line, 0), FTextPlace(Line, 0), "//");
	}
	Cursor = Clamped(OldCursor);
	Anchor = Clamped(OldAnchor);
}

void FTextEditor::DuplicateLines()
{
	const FTextPlace OldCursor = Cursor, OldAnchor = Anchor;
	const INT First = Min(Cursor, Anchor).Line, Last = Max(Cursor, Anchor).Line, Count = Last - First + 1;
	BeginGroup(KIND_Other);
	const FTextPlace End(Last, (INT)Lines[Last].size());
	Replace(End, End, "\n" + TextBetween(FTextPlace(First, 0), End));
	Cursor = Clamped(FTextPlace(OldCursor.Line + Count, OldCursor.Column));
	Anchor = Clamped(FTextPlace(OldAnchor.Line + Count, OldAnchor.Column));
}

void FTextEditor::MoveLines(INT Direction)
{
	const FTextPlace OldCursor = Cursor, OldAnchor = Anchor;
	const INT First = Min(Cursor, Anchor).Line, Last = Max(Cursor, Anchor).Line;
	if (bReadOnly || First + Direction < 0 || Last + Direction >= (INT)Lines.size())
		return;
	BeginGroup(KIND_Other);
	const FTextPlace From(Direction < 0 ? First - 1 : First, 0);
	const INT End = Direction < 0 ? Last : Last + 1;
	const std::string Block = TextBetween(FTextPlace(First, 0), FTextPlace(Last, (INT)Lines[Last].size()));
	const std::string Other = Lines[Direction < 0 ? First - 1 : Last + 1];
	Replace(From, FTextPlace(End, (INT)Lines[End].size()), Direction < 0 ? Block + "\n" + Other : Other + "\n" + Block);
	Cursor = FTextPlace(OldCursor.Line + Direction, OldCursor.Column);
	Anchor = FTextPlace(OldAnchor.Line + Direction, OldAnchor.Column);
}

/*-----------------------------------------------------------------------------
	Search.
-----------------------------------------------------------------------------*/

size_t FTextEditor::FindIn(const std::string& Line, const std::string& Text, size_t From, bool bCase, bool bWord)
{
	const auto Same = [&](char A, char B)
	{
		return A == B || (!bCase && appToUpper(A) == appToUpper(B));
	};
	for (size_t Place = From; Text.size() && Place + Text.size() <= Line.size(); ++Place)
	{
		size_t Count = 0;
		while (Count < Text.size() && Same(Line[Place + Count], Text[Count]))
			++Count;
		if (Count == Text.size() && (!bWord || ((!Place || !IsWordChar(Line[Place - 1])) && (Place + Count >= Line.size() || !IsWordChar(Line[Place + Count])))))
			return Place;
	}
	return std::string::npos;
}

bool FTextEditor::Find(const std::string& Text, bool bCase, bool bWord, bool bBack, bool bFromStart)
{
	if (!Text.size())
		return false;
	const FTextPlace Start = bBack || bFromStart ? Min(Cursor, Anchor) : Max(Cursor, Anchor);
	const INT Count = (INT)Lines.size();
	for (INT Step = 0; Step <= Count; ++Step)
	{
		const INT Line = ((bBack ? Start.Line - Step : Start.Line + Step) % Count + Count) % Count;
		size_t Found = std::string::npos;
		if (!bBack)
		{
			Found = FindIn(Lines[Line], Text, Step ? 0 : Start.Column, bCase, bWord);
			if (Step == Count && Found != std::string::npos && (INT)Found >= Start.Column)
				Found = std::string::npos;
		}
		else
			for (size_t Place = FindIn(Lines[Line], Text, 0, bCase, bWord); Place != std::string::npos; Place = FindIn(Lines[Line], Text, Place + 1, bCase, bWord))
				if (Step || (INT)Place < Start.Column)
					Found = Place;
		if (Found != std::string::npos)
		{
			Select(FTextPlace(Line, (INT)Found), FTextPlace(Line, (INT)(Found + Text.size())));
			return true;
		}
	}
	return false;
}

INT FTextEditor::ReplaceAll(const std::string& Text, const std::string& With, bool bCase, bool bWord)
{
	INT Count = 0;
	if (bReadOnly || !Text.size())
		return 0;
	BeginGroup(KIND_Other);
	for (INT Line = 0; Line < (INT)Lines.size(); ++Line)
		for (size_t Place = FindIn(Lines[Line], Text, 0, bCase, bWord); Place != std::string::npos; Place = FindIn(Lines[Line], Text, Place + With.size(), bCase, bWord))
		{
			Replace(FTextPlace(Line, (INT)Place), FTextPlace(Line, (INT)(Place + Text.size())), With);
			++Count;
		}
	return Count;
}

/*-----------------------------------------------------------------------------
	The list of words.
-----------------------------------------------------------------------------*/

void FTextEditor::Complete()
{
	if (bReadOnly || !FindCompletions)
		return;
	Words.clear();
	FindCompletions(Words);
	std::sort(Words.begin(), Words.end(), [](const FCompletion& A, const FCompletion& B) { return appStricmp(A.Word.c_str(), B.Word.c_str()) < 0; });
	Words.erase(std::unique(Words.begin(), Words.end(), [](const FCompletion& A, const FCompletion& B) { return IsSame(A.Word, B.Word); }), Words.end());
	bCompleting = 1;
	FilterWords();
}

// Words that start with what is there come first, then those that contain it.
void FTextEditor::FilterWords()
{
	FTextPlace Start;
	GetWordAt(Cursor, &Start);
	const std::string Part = TextBetween(Start, Cursor);
	ShownWords.clear();
	for (INT Pass = 0; Pass < 2; ++Pass)
		for (INT Index = 0; Index < (INT)Words.size(); ++Index)
		{
			const size_t Place = Part.size() ? FindIn(Words[Index].Word, Part, 0, false, false) : 0;
			if (Pass ? Place != std::string::npos && Place > 0 : Place == 0)
				ShownWords.push_back(Index);
		}
	ChosenWord = 0;
	if (ShownWords.empty() || (ShownWords.size() == 1 && IsSame(Words[ShownWords[0]].Word, Part)))
		bCompleting = 0;
}

void FTextEditor::TakeWord()
{
	bCompleting = 0;
	if (ChosenWord >= (INT)ShownWords.size())
		return;
	FTextPlace Start;
	GetWordAt(Cursor, &Start);
	BeginGroup(KIND_Other);
	Replace(Start, Cursor, Words[ShownWords[ChosenWord]].Word);
}

void FTextEditor::ShowWords(const ImVec2& Place, FLOAT LineHeight)
{
	const INT Count = Min((INT)ShownWords.size(), 12);
	const INT First = Clamp(ChosenWord - Count / 2, 0, (INT)ShownWords.size() - Count);
	const FLOAT Gap = ImGui::GetFontSize() * 0.4f;
	FLOAT WordWidth = 0.f, AboutWidth = 0.f;
	for (INT Index = First; Index < First + Count; ++Index)
	{
		const FCompletion& Word = Words[ShownWords[Index]];
		WordWidth = Max(WordWidth, ImGui::CalcTextSize(Word.Word.c_str()).x);
		AboutWidth = Max(AboutWidth, ImGui::CalcTextSize(Word.About.c_str()).x);
	}
	AboutWidth = Min(AboutWidth, ImGui::GetFontSize() * 34.f);
	const ImVec2 Size(WordWidth + AboutWidth + Gap * 5.f, Count * LineHeight + Gap * 2.f);
	const ImGuiViewport* const Area = ImGui::GetMainViewport();
	ImVec2 From(Min(Place.x, Area->Size.x - Size.x), Place.y + LineHeight);
	if (From.y + Size.y > Area->Size.y)
		From.y = Place.y - Size.y;
	ImDrawList* const List = ImGui::GetForegroundDrawList();
	const ImVec2 To(From.x + Size.x, From.y + Size.y);
	List->AddRectFilled(From, To, ImGui::GetColorU32(ImGuiCol_PopupBg, 1.f), 4.f);
	List->AddRect(From, To, ImGui::GetColorU32(ImGuiCol_Border), 4.f);
	List->PushClipRect(From, To, true);
	for (INT Index = First; Index < First + Count; ++Index)
	{
		const FCompletion& Word = Words[ShownWords[Index]];
		const FLOAT Y = From.y + Gap + (Index - First) * LineHeight;
		if (Index == ChosenWord)
			List->AddRectFilled(ImVec2(From.x + 2, Y), ImVec2(To.x - 2, Y + LineHeight), ImGui::GetColorU32(ImGuiCol_Header), 3.f);
		List->AddText(ImVec2(From.x + Gap * 1.5f, Y), TextColors[COLOR_Text], Word.Word.c_str());
		List->AddText(ImVec2(From.x + Gap * 3.5f + WordWidth, Y), TextColors[COLOR_Comment], Word.About.c_str());
	}
	List->PopClipRect();
}

/*-----------------------------------------------------------------------------
	Keys.
-----------------------------------------------------------------------------*/

UBOOL FTextEditor::Key(ImGuiKeyChord Keys)
{
	const bool bShift = (Keys & ImGuiMod_Shift) != 0;
	const ImGuiKeyChord Plain = Keys & ~ImGuiMod_Shift;
	const INT LastLine = (INT)Lines.size() - 1;
	const auto Vertical = [&](INT Count)
	{
		const INT Wanted = WantedColumn >= 0 ? WantedColumn : ScreenColumn(Lines[Cursor.Line], Cursor.Column);
		const INT Line = Clamp(Cursor.Line + Count, 0, LastLine);
		if (Cursor.Line + Count < 0)
			GoTo(FTextPlace(), bShift);
		else if (Cursor.Line + Count > LastLine)
			GoTo(FTextPlace(LastLine, (INT)Lines[LastLine].size()), bShift);
		else
			GoTo(FTextPlace(Line, ByteColumn(Lines[Line], Wanted)), bShift);
		WantedColumn = Wanted;
	};
	if (bCompleting)
		switch (Keys)
		{
			case ImGuiKey_UpArrow: case ImGuiKey_DownArrow: case ImGuiKey_PageUp: case ImGuiKey_PageDown:
			{
				const INT Step = Keys == ImGuiKey_UpArrow ? -1 : Keys == ImGuiKey_DownArrow ? 1 : Keys == ImGuiKey_PageUp ? -10 : 10;
				ChosenWord = Clamp(ChosenWord + Step, 0, (INT)ShownWords.size() - 1);
				return 1;
			}
			case ImGuiKey_Enter: case ImGuiKey_KeypadEnter: case ImGuiKey_Tab:
				TakeWord();
				return 1;
			case ImGuiKey_Escape:
				bCompleting = 0;
				return 1;
		}
	switch (Plain)
	{
		case ImGuiKey_LeftArrow:
			if (HasSelection() && !bShift)
				GoTo(Min(Cursor, Anchor), false);
			else
				GoTo(Cursor.Column ? FTextPlace(Cursor.Line, Cursor.Column - 1) : Cursor.Line ? FTextPlace(Cursor.Line - 1, MAXINT) : Cursor, bShift);
			return 1;
		case ImGuiKey_RightArrow:
			if (HasSelection() && !bShift)
				GoTo(Max(Cursor, Anchor), false);
			else
				GoTo(Cursor.Column < (INT)Lines[Cursor.Line].size() ? FTextPlace(Cursor.Line, Cursor.Column + 1) : Cursor.Line < LastLine ? FTextPlace(Cursor.Line + 1, 0) : Cursor, bShift);
			return 1;
		case ImGuiMod_Ctrl | ImGuiKey_LeftArrow:	GoTo(WordStep(Cursor, -1), bShift);				return 1;
		case ImGuiMod_Ctrl | ImGuiKey_RightArrow:	GoTo(WordStep(Cursor, 1), bShift);				return 1;
		case ImGuiKey_UpArrow:						Vertical(-1);									return 1;
		case ImGuiKey_DownArrow:					Vertical(1);									return 1;
		case ImGuiKey_PageUp:						Vertical(-PageLines);							return 1;
		case ImGuiKey_PageDown:						Vertical(PageLines);							return 1;
		case ImGuiKey_Home:							GoTo(FTextPlace(Cursor.Line, Cursor.Column == FirstText(Cursor.Line) ? 0 : FirstText(Cursor.Line)), bShift);	return 1;
		case ImGuiKey_End:							GoTo(FTextPlace(Cursor.Line, MAXINT), bShift);	return 1;
		case ImGuiMod_Ctrl | ImGuiKey_Home:			GoTo(FTextPlace(), bShift);						return 1;
		case ImGuiMod_Ctrl | ImGuiKey_End:			GoTo(FTextPlace(LastLine, MAXINT), bShift);		return 1;
		case ImGuiMod_Alt | ImGuiKey_UpArrow:		MoveLines(-1);									return 1;
		case ImGuiMod_Alt | ImGuiKey_DownArrow:		MoveLines(1);									return 1;
		case ImGuiKey_Escape:						GoTo(Cursor, false);							return 1;
		case ImGuiKey_Enter: case ImGuiKey_KeypadEnter:
		{
			if (bReadOnly)
				return 1;
			BeginGroup(KIND_Other);
			const FTextPlace From = Min(Cursor, Anchor);
			std::string New = "\n" + Lines[From.Line].substr(0, Min(FirstText(From.Line), From.Column));
			const size_t Last = Lines[From.Line].substr(0, From.Column).find_last_not_of(" \t");
			if (Last != std::string::npos && Lines[From.Line][Last] == '{')
				New += '\t';
			Insert(New);
			return 1;
		}
		case ImGuiKey_Backspace: case ImGuiMod_Ctrl | ImGuiKey_Backspace:
		case ImGuiKey_Delete: case ImGuiMod_Ctrl | ImGuiKey_Delete:
		{
			if (bReadOnly)
				return 1;
			const INT Direction = (Plain & ~ImGuiMod_Mask_) == ImGuiKey_Backspace ? -1 : 1;
			if (bShift && Direction > 0)
			{
				Cut();
				return 1;
			}
			BeginGroup(HasSelection() ? KIND_Other : KIND_Deleting);
			if (!HasSelection())
			{
				FTextPlace Place = Cursor;
				if (Plain & ImGuiMod_Ctrl)
					Place = WordStep(Cursor, Direction);
				else if (Direction < 0)
					Place = Cursor.Column ? FTextPlace(Cursor.Line, Cursor.Column - 1) : Cursor.Line ? FTextPlace(Cursor.Line - 1, (INT)Lines[Cursor.Line - 1].size()) : Cursor;
				else
					Place = Cursor.Column < (INT)Lines[Cursor.Line].size() ? FTextPlace(Cursor.Line, Cursor.Column + 1) : Cursor.Line < LastLine ? FTextPlace(Cursor.Line + 1, 0) : Cursor;
				Replace(Min(Place, Cursor), Max(Place, Cursor), "");
			}
			else
				DeleteSelection();
			if (bCompleting)
				FilterWords();
			return 1;
		}
		case ImGuiKey_Tab:
			if (Cursor.Line != Anchor.Line || bShift)
				Indent(bShift ? -1 : 1);
			else
			{
				BeginGroup(KIND_Other);
				Insert("\t");
			}
			return 1;
		case ImGuiMod_Ctrl | ImGuiKey_Z:
			if (bShift)
				Redo();
			else
				Undo();
			return 1;
		case ImGuiMod_Ctrl | ImGuiKey_Y:		Redo();				return 1;
		case ImGuiMod_Ctrl | ImGuiKey_X:		Cut();				return 1;
		case ImGuiMod_Ctrl | ImGuiKey_C:
		case ImGuiMod_Ctrl | ImGuiKey_Insert:	Copy();				return 1;
		case ImGuiMod_Ctrl | ImGuiKey_V:		Paste();			return 1;
		case ImGuiMod_Ctrl | ImGuiKey_A:		SelectAll();		return 1;
		case ImGuiMod_Ctrl | ImGuiKey_D:		DuplicateLines();	return 1;
		case ImGuiMod_Ctrl | ImGuiKey_Slash:	ToggleComment();	return 1;
		case ImGuiMod_Ctrl | ImGuiKey_Space:	Complete();			return 1;
		case ImGuiKey_Insert:
			if (bShift)
				Paste();
			return 1;
		case ImGuiMod_Ctrl | ImGuiKey_F2:
			if (!Bookmarks.erase(Cursor.Line))
				Bookmarks.insert(Cursor.Line);
			return 1;
		case ImGuiKey_F2:
			if (Bookmarks.size())
			{
				std::set<INT>::const_iterator Next = bShift ? Bookmarks.lower_bound(Cursor.Line) : Bookmarks.upper_bound(Cursor.Line);
				if (bShift)
					Next = Next == Bookmarks.begin() ? std::prev(Bookmarks.end()) : std::prev(Next);
				else if (Next == Bookmarks.end())
					Next = Bookmarks.begin();
				MoveTo(FTextPlace(*Next, 0));
			}
			return 1;
	}
	return 0;
}

/*-----------------------------------------------------------------------------
	The picture.
-----------------------------------------------------------------------------*/

void FTextEditor::ReadComments(INT UpTo)
{
	StartsInComment.resize(Lines.size() + 1);
	if (!KnownLines)
		StartsInComment[0] = 0;
	for (; KnownLines <= UpTo && KnownLines < (INT)Lines.size(); ++KnownLines)
	{
		bool bComment = StartsInComment[KnownLines] != 0;
		ColorLine(Lines[KnownLines], bComment, NULL);
		StartsInComment[KnownLines + 1] = bComment;
	}
}

void FTextEditor::Show(const char* Name, const ImVec2& Size, ImFont* Font, FLOAT FontSize)
{
	guard(FTextEditor::Show);
	ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::GetColorU32(ImGuiCol_FrameBg));
	ImGui::PushStyleColor(ImGuiCol_NavCursor, 0);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0));
	if (bWantsFocus)
		ImGui::SetNextWindowFocus();
	bWantsFocus = 0;
	const bool bShown = ImGui::BeginChild(Name, Size, ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar | ImGuiWindowFlags_AlwaysVerticalScrollbar
		| ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoMove);
	bFocused = ImGui::IsWindowFocused();
	if (!bFocused)
		bCompleting = 0;
	if (!bShown)
	{
		ImGui::EndChild();
		ImGui::PopStyleVar(2);
		ImGui::PopStyleColor(2);
		return;
	}
	ImGui::PushFont(Font, FontSize);
	ImGuiIO& IO = ImGui::GetIO();
	if (bFocused)
	{
		IO.WantTextInput = IO.WantCaptureKeyboard = true;
		ImGui::GetCurrentContext()->PlatformImeData.WantTextInput = true;
	}
	const FLOAT Width = ImGui::GetFontBaked()->GetCharAdvance('M'), Height = (FLOAT)appCeil(ImGui::GetTextLineHeight() * 1.25f);
	const FLOAT Digits = (FLOAT)Max<size_t>(std::to_string(Lines.size()).size(), 3);
	const FLOAT Margin = (FLOAT)appFloor(Height + Width * (Digits + 1.5f));		// Marks and numbers.
	const FLOAT TextGap = (Height - ImGui::GetTextLineHeight()) / 2.f;
	const ImVec2 Window = ImGui::GetWindowPos(), Inner(ImGui::GetCurrentWindow()->InnerRect.GetWidth(), ImGui::GetCurrentWindow()->InnerRect.GetHeight());
	PageLines = Max((INT)(Inner.y / Height) - 1, 1);

	size_t Longest = 0;
	for (const std::string& Line : Lines)
		Longest = Max(Longest, Line.size() + (std::count(Line.begin(), Line.end(), '\t') * (TabSize - 1)));
	const ImVec2 Content(Margin + Width * (Longest + 4), Height * (Lines.size() - 1) + Max(Height, Inner.y - Height * 3.f));
	ImGui::ItemSize(Content);
	const ImGuiID Id = ImGui::GetID("##text");
	const ImRect Area(Window, ImVec2(Window.x + Inner.x, Window.y + Inner.y));
	ImGui::ItemAdd(Area, Id, NULL, ImGuiItemFlags_NoNav);
	const bool bHovered = ImGui::ItemHoverable(Area, Id, 0);

	if (bReveal || bCenter)
	{
		const FLOAT Top = Cursor.Line * Height, Left = ScreenColumn(Lines[Cursor.Line], Cursor.Column) * Width;
		const FLOAT ScrollY = ImGui::GetScrollY(), ScrollX = ImGui::GetScrollX();
		const bool bOutside = Top < ScrollY || Top + Height * 2.f > ScrollY + Inner.y;
		if (bCenter && bOutside)
			ImGui::SetScrollY(Max(Top - Inner.y / 3.f, 0.f));
		else if (Top < ScrollY)
			ImGui::SetScrollY(Top);
		else if (Top + Height * 2.f > ScrollY + Inner.y)
			ImGui::SetScrollY(Top + Height * 2.f - Inner.y);
		if (Left < ScrollX)
			ImGui::SetScrollX(Max(Left - Width * 4.f, 0.f));
		else if (Left + Width * 4.f > ScrollX + Inner.x - Margin)
			ImGui::SetScrollX(Left + Width * 8.f - Inner.x + Margin);
		bReveal = bCenter = 0;
	}
	// Whole pixels, or the lines swim while they scroll.
	const ImVec2 Origin((FLOAT)appFloor(Window.x - ImGui::GetScrollX() + Margin), (FLOAT)appFloor(Window.y - ImGui::GetScrollY()));
	const auto PlaceAt = [&](const ImVec2& Point)
	{
		const INT Line = Clamp((INT)appFloor((Point.y - Origin.y) / Height), 0, (INT)Lines.size() - 1);
		return FTextPlace(Line, ByteColumn(Lines[Line], Max((INT)appFloor((Point.x - Origin.x) / Width + 0.5f), 0)));
	};

	// The mouse.
	const FTextPlace Under = PlaceAt(IO.MousePos);
	const bool bOverMargin = bHovered && IO.MousePos.x < Window.x + Margin;
	const bool bOverText = bHovered && !bOverMargin && IO.MousePos.y < Origin.y + Height * Lines.size();
	if (bHovered && !bOverMargin)
		ImGui::SetMouseCursor(ImGuiMouseCursor_TextInput);
	if (bHovered && ImGui::IsMouseClicked(0))
	{
		ImGui::FocusWindow(ImGui::GetCurrentWindow());
		if (bOverMargin && IO.MousePos.x < Window.x + Height && ClickMargin)
			ClickMargin(Under.Line);
		else if (IO.KeyCtrl && Follow && !IO.KeyShift)
		{
			GoTo(Under, false);
			Follow(Under);
		}
		else
		{
			ImGui::SetActiveID(Id, ImGui::GetCurrentWindow());
			bDragging = 1;
			DragWords = bOverMargin ? 2 : Min(IO.MouseClickedCount[0] - 1, 2);
			GoTo(Under, IO.KeyShift);
			DragStart = Anchor;
		}
	}
	else if (bHovered && ImGui::IsMouseClicked(1))
	{
		ImGui::FocusWindow(ImGui::GetCurrentWindow());
		if (!HasSelection() || Under < Min(Cursor, Anchor) || Max(Cursor, Anchor) < Under)
			GoTo(Under, false);
	}
	if (bDragging)
	{
		if (!ImGui::IsMouseDown(0))
		{
			bDragging = 0;
			if (ImGui::GetActiveID() == Id)
				ImGui::ClearActiveID();
		}
		else if (DragWords)
		{
			FTextPlace From = Min(DragStart, Under), To = Max(DragStart, Under);
			if (DragWords == 1)
			{
				const std::string Word = GetWordAt(To, &To);
				To.Column += (INT)Word.size();
				GetWordAt(From, &From);
			}
			else
			{
				From.Column = 0;
				To = To.Line + 1 < (INT)Lines.size() ? FTextPlace(To.Line + 1, 0) : FTextPlace(To.Line, (INT)Lines[To.Line].size());
			}
			const bool bBack = Under < DragStart;
			Cursor = bBack ? From : To;
			Anchor = bBack ? To : From;
		}
		else if (ImGui::IsMouseDragging(0, 2.f))
		{
			Cursor = Under;
			bReveal = 1;
		}
	}

	// What is seen of the text.
	ImDrawList* const List = ImGui::GetWindowDrawList();
	const INT First = Clamp((INT)(ImGui::GetScrollY() / Height), 0, (INT)Lines.size() - 1);
	const INT Last = Min(First + (INT)(Inner.y / Height) + 1, (INT)Lines.size() - 1);
	ReadComments(Last);
	const FTextPlace From = Min(Cursor, Anchor), To = Max(Cursor, Anchor);
	FTextPlace Open(-1, 0), Close(-1, 0);
	const bool bBrackets = bFocused && FindBracket(Open, Close);
	const std::string Same = bFocused && !HasSelection() ? "" : GetSelection().size() < 80 ? GetSelection() : "";
	const ImRect TextArea(ImVec2(Window.x + Margin, Area.Min.y), Area.Max);
	const INT FirstColumn = (INT)(ImGui::GetScrollX() / Width);
	List->PushClipRect(TextArea.Min, TextArea.Max, true);
	for (INT Number = First; Number <= Last; ++Number)
	{
		const std::string& Line = Lines[Number];
		const FLOAT Y = Origin.y + Number * Height;
		const auto X = [&](INT Column) { return Origin.x + ScreenColumn(Line, Column) * Width; };
		const auto Fill = [&](FLOAT Left, FLOAT Right, ImU32 Color) { List->AddRectFilled(ImVec2(Left, Y), ImVec2(Right, Y + Height), Color); };
		if (Number == CurrentLine)
			Fill(TextArea.Min.x, TextArea.Max.x, IM_COL32(190, 160, 50, 70));
		else if (Problems.count(Number))
			Fill(TextArea.Min.x, TextArea.Max.x, IM_COL32(190, 50, 50, 60));
		else if (Number == Cursor.Line && bFocused && !HasSelection())
			Fill(TextArea.Min.x, TextArea.Max.x, IM_COL32(255, 255, 255, 9));
		// The same text as the selected one, elsewhere.
		if (Same.size() > 1 && IsWordChar(Same[0]))
			for (size_t Place = FindIn(Line, Same, 0, false, true); Place != std::string::npos; Place = FindIn(Line, Same, Place + Same.size(), false, true))
				Fill(X((INT)Place), X((INT)(Place + Same.size())), IM_COL32(120, 180, 170, 40));
		if (HasSelection() && Number >= From.Line && Number <= To.Line)
			Fill(Number == From.Line ? X(From.Column) : Origin.x, Number == To.Line ? X(To.Column) : X((INT)Line.size()) + Width, ImGui::GetColorU32(ImGuiCol_TextSelectedBg));
		if (bBrackets)
			for (const FTextPlace& Place : { Open, Close })
				if (Place.Line == Number)
					List->AddRect(ImVec2(X(Place.Column), Y), ImVec2(X(Place.Column) + Width, Y + Height), IM_COL32(83, 205, 178, 160));

		// Runs of one colour, each character at its own place.
		bool bComment = StartsInComment[Number] != 0;
		ColorLine(Line, bComment, &Colors);
		INT Column = 0;
		for (size_t Start = 0; Start < Line.size(); )
		{
			if (Line[Start] == '\t' || Line[Start] == ' ')
			{
				Column += Line[Start++] == '\t' ? TabSize - Column % TabSize : 1;
				continue;
			}
			size_t End = Start + 1;
			while (End < Line.size() && Colors[End] == Colors[Start] && Line[End] != '\t' && Line[End] != ' ')
				++End;
			if (Column + (INT)(End - Start) >= FirstColumn && Column < FirstColumn + Inner.x / Width)
			{
				const std::string Run = ToUtf8(Line.substr(Start, End - Start));
				List->AddText(ImVec2(Origin.x + Column * Width, Y + TextGap), TextColors[Colors[Start]], Run.c_str(), Run.c_str() + Run.size());
			}
			Column += (INT)(End - Start);
			Start = End;
		}
		if (Number == Cursor.Line && bFocused)
		{
			if (appFmod(ImGui::GetTime() - BlinkStart, 1.06) < 0.6)
				List->AddRectFilled(ImVec2(X(Cursor.Column) - 1.f, Y), ImVec2(X(Cursor.Column) + 1.f, Y + Height), IM_COL32(230, 245, 240, 255));
			// Where an input method shows what it is about to write.
			ImGuiPlatformImeData& Input = ImGui::GetCurrentContext()->PlatformImeData;
			Input.WantVisible = true;
			Input.InputPos = ImVec2(X(Cursor.Column), Y);
			Input.InputLineHeight = Height;
			Input.ViewportId = ImGui::GetWindowViewport()->ID;
		}
	}

	// A link under the pointer.
	FTextPlace Start;
	const std::string Word = bOverText ? GetWordAt(Under, &Start) : "";
	const bool bOnWord = Word.size() && IO.MousePos.x < Origin.x + (ScreenColumn(Lines[Under.Line], Start.Column) + Word.size()) * Width;
	if (bOnWord && IO.KeyCtrl && Follow)
	{
		const FLOAT Left = Origin.x + ScreenColumn(Lines[Start.Line], Start.Column) * Width, Y = Origin.y + (Start.Line + 1) * Height - 2.f;
		List->AddLine(ImVec2(Left, Y), ImVec2(Left + Word.size() * Width, Y), IM_COL32(83, 205, 178, 255));
		ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
	}
	List->PopClipRect();

	// The margin.
	List->PushClipRect(Area.Min, ImVec2(Window.x + Margin, Area.Max.y), true);
	List->AddRectFilled(Area.Min, ImVec2(Window.x + Margin - Width * 0.5f, Area.Max.y), ImGui::GetColorU32(ImGuiCol_WindowBg));
	for (INT Number = First; Number <= Last; ++Number)
	{
		const FLOAT Y = Origin.y + Number * Height;
		const ImVec2 Middle(Window.x + Height * 0.5f, Y + Height * 0.5f);
		const std::string Text = std::to_string(Number + 1);
		List->AddText(ImVec2(Window.x + Margin - Width * (Text.size() + 1.f), Y + TextGap), ImGui::GetColorU32(Number == Cursor.Line ? ImGuiCol_Text : ImGuiCol_TextDisabled), Text.c_str());
		if (Bookmarks.count(Number))
			List->AddRectFilled(ImVec2(Window.x + 2.f, Y + 1.f), ImVec2(Window.x + 5.f, Y + Height - 1.f), IM_COL32(120, 180, 235, 255));
		const auto Breakpoint = Breakpoints.find(Number);
		if (Breakpoint != Breakpoints.end())
		{
			const INT Kind = Breakpoint->second & 3;
			if (Kind != 1)
				List->AddCircle(Middle, Height * 0.28f, Kind == 2 ? IM_COL32(225, 75, 75, 255) : IM_COL32(150, 150, 150, 255), 0, 1.5f);
			else
				List->AddCircleFilled(Middle, Height * 0.3f, IM_COL32(225, 75, 75, 255));
		}
		if (Number == CurrentLine)
			List->AddTriangleFilled(ImVec2(Middle.x - Height * 0.2f, Y + Height * 0.2f), ImVec2(Middle.x + Height * 0.35f, Middle.y), ImVec2(Middle.x - Height * 0.2f, Y + Height * 0.8f), IM_COL32(245, 205, 70, 255));
	}
	List->PopClipRect();
	ImGui::PopFont();

	// Hints.
	if (!bHovered || !(HoverPlace == (bOverMargin ? FTextPlace(Under.Line, -1) : Start)) || IO.MouseDelta.x || IO.MouseDelta.y)
	{
		const FTextPlace New = bOverMargin ? FTextPlace(Under.Line, -1) : Start;
		if (HoverPlace != New || !bHovered)
		{
			HoverStart = ImGui::GetTime();
			HoverText = "";
		}
		HoverPlace = New;
	}
	if (bHovered && !bDragging && ImGui::GetTime() - HoverStart > 0.45)
	{
		const auto Problem = Problems.find(Under.Line);
		if (HoverText.empty() && Problem != Problems.end())
			HoverText = Problem->second;
		if (HoverText.empty() && bOnWord && Describe)
			HoverText = Describe(Start);
		if (HoverText.size() && (bOnWord || Problem != Problems.end()))
			ImGui::SetTooltip("%s", HoverText.c_str());
	}
	if (bCompleting)
		ShowWords(ImVec2(Origin.x + ScreenColumn(Lines[Cursor.Line], Cursor.Column) * Width, Origin.y + Cursor.Line * Height), Height);

	ImGui::EndChild();
	ImGui::PopStyleVar(2);
	ImGui::PopStyleColor(2);
	unguard;
}
