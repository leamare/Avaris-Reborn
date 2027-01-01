// A field for the text of scripts: with colours, undo, marks beside the lines and a list that completes words.
// ImGuiColorTextEdit by BalazsJako (https://github.com/BalazsJako/ImGuiColorTextEdit, MIT License) was used as
// closest reference implementation.
#pragma once

#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "Engine.h"
#include "ScriptLanguage.h"
#include "imgui.h"

// The column counts bytes. The text has one for each character, as everywhere in the engine.
struct FTextPlace
{
	INT Line = 0, Column = 0;

	FTextPlace() {}
	FTextPlace(INT InLine, INT InColumn) : Line(InLine), Column(InColumn) {}
	bool operator==(const FTextPlace& Other) const	{ return Line == Other.Line && Column == Other.Column; }
	bool operator!=(const FTextPlace& Other) const	{ return !(*this == Other); }
	bool operator<(const FTextPlace& Other) const	{ return Line != Other.Line ? Line < Other.Line : Column < Other.Column; }
	bool operator>(const FTextPlace& Other) const	{ return Other < *this; }
	bool operator<=(const FTextPlace& Other) const	{ return !(Other < *this); }
	bool operator>=(const FTextPlace& Other) const	{ return !(*this < Other); }
};

struct FCompletion
{
	std::string	Word, About;
};

class FTextEditor
{
public:
	UBOOL						bReadOnly = 0;
	std::set<INT>				Bookmarks;
	std::map<INT, std::string>	Problems;				// Lines with a message.
	std::map<INT, INT>			Breakpoints;			// Lines with 1, 2 for one that the code cannot stop at, 3 for one that is off. More than two bits belong to the debugger.
	INT							CurrentLine = -1;		// Where the debugger has stopped.

	// What the program around it knows.
	std::function<void(std::vector<FCompletion>& List)>	FindCompletions;	// For the word that ends at the cursor.
	std::function<std::string(const FTextPlace& Place)>	Describe;			// A hint for what is under the pointer.
	std::function<void(const FTextPlace& Place)>		Follow;				// Ctrl and a click.
	std::function<void(INT Line)>						ClickMargin;

	void SetText(const std::string& Text);
	std::string GetText(const char* LineEnd = "\r\n") const;
	const std::vector<std::string>& GetLines() const	{ return Lines; }
	INT GetRevision() const								{ return Revision; }		// Grows with each change.

	FTextPlace GetCursor() const						{ return Cursor; }
	void MoveTo(FTextPlace Place, UBOOL bSelect = 0);								// Into the middle if it is not in sight.
	void Select(FTextPlace From, FTextPlace To);
	bool HasSelection() const							{ return Cursor != Anchor; }
	std::string GetSelection() const;
	std::string GetWordAt(const FTextPlace& Place, FTextPlace* Start = NULL) const;
	void Insert(const std::string& Text);				// In place of the selection.
	void Replace(FTextPlace From, FTextPlace To, const std::string& Text);

	// Finds a text from the cursor on, and goes on at the other end.
	bool Find(const std::string& Text, bool bCase, bool bWord, bool bBack, bool bFromStart = false);
	INT ReplaceAll(const std::string& Text, const std::string& With, bool bCase, bool bWord);
	static size_t FindIn(const std::string& Line, const std::string& Text, size_t From, bool bCase, bool bWord);

	bool CanUndo() const								{ return StepsDone > 0; }
	bool CanRedo() const								{ return StepsDone < (INT)Steps.size(); }
	void Undo();
	void Redo();
	void Cut();
	void Copy() const;
	void Paste();
	void SelectAll();
	void ToggleComment();
	void Indent(INT Direction);
	void DuplicateLines();
	void MoveLines(INT Direction);
	void Complete();									// Opens the list.

	// Keys as they come from the system. Gives 0 for those that it does not need.
	UBOOL Key(ImGuiKeyChord Keys);
	void Type(const char* Utf8);

	void Show(const char* Name, const ImVec2& Size, ImFont* Font, FLOAT FontSize);
	UBOOL HasFocus() const								{ return bFocused; }
	void Focus()										{ bWantsFocus = 1; }

private:
	struct FStep
	{
		FTextPlace	From;
		std::string	Removed, Inserted;
		FTextPlace	CursorBefore, AnchorBefore;
		INT			Group;
	};

	std::vector<std::string>	Lines = std::vector<std::string>(1);
	std::vector<BYTE>			StartsInComment;		// Each line, as far as it is known.
	INT							KnownLines = 0;
	std::vector<BYTE>			Colors;
	FTextPlace					Cursor, Anchor;
	INT							WantedColumn = -1;		// On the screen, for moves over short lines.
	std::vector<FStep>			Steps;
	INT							StepsDone = 0, Group = 0, LastKind = 0;
	INT							Revision = 1;
	UBOOL						bFocused = 0, bWantsFocus = 0, bReveal = 0, bCenter = 0, bDragging = 0;
	INT							DragWords = 0;			// 1 for whole words, 2 for lines.
	FTextPlace					DragStart;
	DOUBLE						BlinkStart = 0.0;
	INT							PageLines = 20;
	DOUBLE						HoverStart = 0.0;
	FTextPlace					HoverPlace;
	std::string					HoverText;

	std::vector<FCompletion>	Words;
	std::vector<INT>			ShownWords;
	INT							ChosenWord = 0;
	UBOOL						bCompleting = 0;

	FTextPlace Clamped(FTextPlace Place) const;
	FTextPlace EndOf(const FTextPlace& From, const std::string& Text) const;
	std::string TextBetween(const FTextPlace& From, const FTextPlace& To) const;
	void Change(FTextPlace From, FTextPlace To, const std::string& Text);		// Without a step.
	void BeginGroup(INT Kind);
	void GoTo(FTextPlace Place, bool bSelect);
	void DeleteSelection();
	INT ScreenColumn(const std::string& Line, INT Column) const;
	INT ByteColumn(const std::string& Line, INT Column) const;
	FTextPlace WordStep(FTextPlace Place, INT Direction) const;
	INT FirstText(INT Line) const;
	bool FindBracket(FTextPlace& Open, FTextPlace& Close) const;
	void FilterWords();
	void TakeWord();
	void ShowWords(const ImVec2& Place, FLOAT LineHeight);
	void ReadComments(INT UpTo);
};
