// The debugger for scripts.
#include "DebugPanel.h"

#include <algorithm>
#include <random>

#include <SDL3/SDL.h>

#include "EditorIcons.h"
#include "GuiText.h"

static const TCHAR* const Section = TEXT("AvarisEditor");

enum { MARK_Set = 1, MARK_Unreachable = 2, MARK_Disabled = 3 };		// See FTextEditor::Breakpoints.

static std::string LowerText(std::string Text)
{
	for (char& Letter : Text)
		Letter = (char)appToLower(Letter);
	return Text;
}

// "Engine.Pawn" of "Engine.Pawn.Dying.BeginState".
static std::string ClassOf(const std::string& Path)
{
	const size_t First = Path.find('.');
	return First == std::string::npos ? Path : Path.substr(0, Path.find('.', First + 1));
}

static std::string NameOf(const std::string& Path)
{
	return Path.substr(Path.find('.') + 1);
}

FDebugPanel::FDebugPanel(FScriptWindow& InScripts) : Scripts(InScripts)
{
	Scripts.ClickMargin = [this](FScriptDocument& Document, INT Line) { Toggle(Document, Line); };
	Scripts.Opened = [this](FScriptDocument&) { ShowMarks(); };
	Scripts.DescribeValue = [this](FScriptDocument& Document, const FTextPlace& Place) { return DescribeValue(Document, Place); };
}

FDebugPanel::~FDebugPanel()
{
	if (Process)
		SDL_DestroyProcess(Process);
}

void FDebugPanel::LoadSettings()
{
	GConfig->GetBool(Section, TEXT("ShowDebugger"), bOpen);
	GConfig->GetBool(Section, TEXT("StopAtNone"), bStopAtNone);
	TArray<FString> Lines;
	GConfig->GetArray(Section, TEXT("Breakpoints"), Lines);
	for (INT Index = 0; Index < Lines.Num(); ++Index)
	{
		// "1 Engine.Pawn 120 Health < 50".
		const TCHAR* Rest = *Lines(Index);
		FString Enabled, Class, Line;
		if (!ParseToken(Rest, Enabled, 0) || !ParseToken(Rest, Class, 0) || !ParseToken(Rest, Line, 0))
			continue;
		while (*Rest == ' ')
			++Rest;
		Breakpoints.push_back({ NextId++, *Class, Max(appAtoi(*Line) - 1, 0), Rest, appAtoi(*Enabled) != 0 });
	}
	TArray<FString> Names;
	GConfig->GetArray(Section, TEXT("Watches"), Names);
	for (INT Index = 0; Index < Names.Num(); ++Index)
		Watches.push_back(*Names(Index));
	ShowMarks();
}

void FDebugPanel::SaveSettings() const
{
	TArray<FString> Lines, Names;
	for (const FBreakpoint& Breakpoint : Breakpoints)
		new(Lines) FString(FString::Printf(TEXT("%i %s %i %s"), Breakpoint.bEnabled ? 1 : 0, Breakpoint.Class.c_str(), Breakpoint.Line + 1, Breakpoint.Condition.c_str()));
	for (const std::string& Watch : Watches)
		new(Names) FString(Watch.c_str());
	GConfig->SetBool(Section, TEXT("ShowDebugger"), bOpen);
	GConfig->SetBool(Section, TEXT("StopAtNone"), bStopAtNone);
	GConfig->SetArray(Section, TEXT("Breakpoints"), Lines);
	GConfig->SetArray(Section, TEXT("Watches"), Names);
}

/*-----------------------------------------------------------------------------
	Lines and code.
-----------------------------------------------------------------------------*/

UClass* FDebugPanel::FindClass(const std::string& Path)
{
	UClass* const Class = FindObject<UClass>(NULL, Path.c_str());
	return Class ? Class : UObject::StaticLoadClass(UObject::StaticClass(), NULL, Path.c_str(), NULL, LOAD_NoWarn | LOAD_Quiet, NULL);
}

const FDebugPanel::FClassCode& FDebugPanel::CodeOf(const std::string& Name)
{
	guard(FDebugPanel::CodeOf);
	const std::string Key = LowerText(Name);
	const auto Known = Codes.find(Key);
	if (Known != Codes.end())
		return Known->second;
	FClassCode& Code = Codes[Key];
	if (UClass* const Class = FindClass(Name))
	{
		const std::string Text = Scripts.GetCompiledText(Class);
		if (Text.size() && !FindStatements(Class, FString(Text.c_str()), Code.Functions))
			debugf(NAME_Warning, TEXT("The debugger does not know the lines of %s: its script does not compile"), Class->GetName());
	}
	return Code;
	unguard;
}

const FStatements* FDebugPanel::FindCode(const std::string& Path)
{
	for (const FStatements& Function : CodeOf(ClassOf(Path)).Functions)
		if (!appStricmp(*Function.Path, Path.c_str()))
			return &Function;
	return NULL;
}

// The next line with a statement is the one that it can stop at.
void FDebugPanel::Place(FBreakpoint& Breakpoint)
{
	INT Best = MAXINT;
	for (const FStatements& Function : CodeOf(Breakpoint.Class).Functions)
		for (const FStatements::FPlace& Place : Function.Places)
			if (Place.Line >= Breakpoint.Line)
				Best = Min(Best, Place.Line);
	Breakpoint.bUnreachable = Best == MAXINT;
	if (!Breakpoint.bUnreachable)
		Breakpoint.Line = Best;
}

void FDebugPanel::SendBreakpoints()
{
	guard(FDebugPanel::SendBreakpoints);
	if (!Process)
		return;
	for (FBreakpoint& Breakpoint : Breakpoints)
		Place(Breakpoint);
	ShowMarks();
	Link.Send({ "clear" });
	Link.Send({ "none", bStopAtNone ? "1" : "0" });
	for (const FBreakpoint& Breakpoint : Breakpoints)
		if (Breakpoint.bEnabled && !Breakpoint.bUnreachable)
			for (const FStatements& Function : CodeOf(Breakpoint.Class).Functions)
				for (const FStatements::FPlace& Place : Function.Places)
					if (Place.Line == Breakpoint.Line)
					{
						// The first statement of the line. A loop of one line would stop at each turn otherwise.
						Link.Send({ "break", *Function.Path, std::to_string(Place.Offset), std::to_string(Function.CodeSize), Breakpoint.Condition });
						break;
					}
	unguard;
}

// Into the margins of the open scripts.
void FDebugPanel::ShowMarks()
{
	Scripts.ForEachDocument([this](FScriptDocument& Document)
	{
		Document.Editor.Breakpoints.clear();
		const TCHAR* const Path = Document.Class->GetPathName();
		for (const FBreakpoint& Breakpoint : Breakpoints)
			if (!appStricmp(Breakpoint.Class.c_str(), Path))
				Document.Editor.Breakpoints[Breakpoint.Line] = Breakpoint.Id * 4 + (!Breakpoint.bEnabled ? MARK_Disabled : Breakpoint.bUnreachable ? MARK_Unreachable : MARK_Set);
		Document.Editor.CurrentLine = -1;
		if (IsStopped())
		{
			const FCall& Call = Calls[CurrentCall];
			if (!appStricmp(ClassOf(Call.Path).c_str(), Path))
				Document.Editor.CurrentLine = Call.Line;
		}
	});
}

// They move with the text that is typed above them.
void FDebugPanel::ReadMarks()
{
	Scripts.ForEachDocument([this](FScriptDocument& Document)
	{
		const TCHAR* const Path = Document.Class->GetPathName();
		for (size_t Index = Breakpoints.size(); Index-- > 0; )
		{
			FBreakpoint& Breakpoint = Breakpoints[Index];
			if (appStricmp(Breakpoint.Class.c_str(), Path))
				continue;
			INT Line = -1;
			for (const auto& Mark : Document.Editor.Breakpoints)
				if (Mark.second / 4 == Breakpoint.Id)
					Line = Mark.first;
			if (Line < 0)
				Breakpoints.erase(Breakpoints.begin() + Index);
			else
				Breakpoint.Line = Line;
		}
	});
}

void FDebugPanel::Toggle(FScriptDocument& Document, INT Line)
{
	guard(FDebugPanel::Toggle);
	if (Document.Editor.bReadOnly)
		return;
	ReadMarks();
	const std::string Path = Document.Class->GetPathName();
	const auto Found = std::find_if(Breakpoints.begin(), Breakpoints.end(), [&](const FBreakpoint& Breakpoint) { return Breakpoint.Line == Line && Breakpoint.Class == Path; });
	if (Found != Breakpoints.end())
		Breakpoints.erase(Found);
	else
		Breakpoints.push_back({ NextId++, Path, Line });
	ShowMarks();
	if (Process)
		Later([this] { SendBreakpoints(); });
	unguard;
}

/*-----------------------------------------------------------------------------
	The game.
-----------------------------------------------------------------------------*/

void FDebugPanel::Start()
{
	guard(FDebugPanel::Start);
	bOpen = 1;
	if (Process)
	{
		if (IsStopped())
			Go("go");
		return;
	}
	if (!Scripts.PrepareToRun())
		return;
	const INT Port = Link.Listen();
	if (!Port)
	{
		debugf(NAME_Error, TEXT("The debugger cannot open a port for the game"));
		return;
	}
	// Nobody else on this computer is let in.
	std::random_device Random;
	Password.clear();
	for (INT Index = 0; Index < 4; ++Index)
		Password += *FString::Printf(TEXT("%08x"), (DWORD)Random());
	TArray<FString> Options;
	Options.AddItem(FString::Printf(TEXT("-DEBUGGER=%i"), Port));
	Options.AddItem(FString::Printf(TEXT("-DEBUGKEY=%s"), Password.c_str()));
	Codes.clear();
	bConnected = 0;
	QuitTime = 0.0;
	Step.Word = NULL;
	Process = StartGame(Options);
	if (!Process)
		Link.Close();
	unguard;
}

void FDebugPanel::Stop()
{
	guard(FDebugPanel::Stop);
	if (!Process)
		return;
	if (!bConnected || QuitTime > 0.0)
		SDL_KillProcess(Process, false);
	else
		Link.Send({ "quit" });
	QuitTime = appSeconds();
	Resume();
	unguard;
}

void FDebugPanel::Ended()
{
	guard(FDebugPanel::Ended);
	SDL_DestroyProcess(Process);
	Process = NULL;
	Link.Close();
	bConnected = 0;
	Resume();
	Values.clear();
	Insides.clear();
	debugf(TEXT("The game has ended"));
	unguard;
}

UBOOL FDebugPanel::Update()
{
	guard(FDebugPanel::Update);
	if (!Process)
		return 0;
	UBOOL bNew = 0;
	if (!bConnected)
		bConnected = bNew = Link.Accept();
	// Steps inside of a line take many answers.
	FDebugFields Fields;
	for (const DOUBLE Start = appSeconds(); appSeconds() - Start < 0.05; )
	{
		if (Link.Receive(Fields))
		{
			Handle(Fields);
			bNew = 1;
		}
		else if (Step.Word && bConnected && Link.IsOpen())
			Link.Wait(5);
		else
			break;
	}
	INT ExitCode = 0;
	if (SDL_WaitProcess(Process, false, &ExitCode))
	{
		Ended();
		return 1;
	}
	if (QuitTime > 0.0 && appSeconds() - QuitTime > 5.0)
	{
		SDL_KillProcess(Process, true);
		QuitTime = appSeconds();
	}
	return bNew;
	unguard;
}

void FDebugPanel::Handle(FDebugFields& Fields)
{
	guard(FDebugPanel::Handle);
	const std::string Word = Fields[0];
	if (Word == "hello")
	{
		if (Fields.size() < 2 || Fields[1] != Password)
		{
			debugf(NAME_Error, TEXT("Something else than the game came to the port of the debugger"));
			Link.Close();
			return;
		}
		SendBreakpoints();
		Link.Send({ "start" });
	}
	else if (Word == "stopped")
		Stopped(Fields);
	else if (Word == "other" && Fields.size() > 1)
		debugf(NAME_Warning, TEXT("The game has another version of %s than the script here, so it does not stop there. Is the package saved?"), Fields[1].c_str());
	else if ((Word == "value" || Word == "inside") && Fields.size() > 1)
	{
		const auto Question = Questions.find(appAtoi(Fields[1].c_str()));
		if (Question == Questions.end())
			return;
		FAnswer& Answer = (Word == "value" ? Values : Insides)[Question->second];
		Questions.erase(Question);
		std::vector<FRow> Rows;
		for (size_t Index = 2; Index + 3 < Fields.size(); Index += 4)
		{
			FRow Row;
			Row.Name = Fields[Index];
			Row.Type = Fields[Index + 1];
			Row.Text = Fields[Index + 2];
			Row.bOpens = Fields[Index + 3] == "1";
			for (const FRow& Old : Answer.Rows)
				if (Old.Name == Row.Name)
					Row.bChanged = Old.Text != Row.Text || (Old.bChanged && Answer.KnownAt == Answer.AskedAt);
			Rows.push_back(Row);
		}
		Answer.Rows.swap(Rows);
		Answer.KnownAt = Answer.AskedAt;
	}
	unguard;
}

void FDebugPanel::Resume()
{
	Calls.clear();
	CurrentCall = 0;
	Questions.clear();
	Editing.clear();
	ShowMarks();
}

void FDebugPanel::Go(const char* Word)
{
	guard(FDebugPanel::Go);
	if (!IsStopped())
		return;
	Step.Word = appStricmp(Word, "go") ? Word : NULL;
	Step.Path = Calls[0].Path;
	Step.Line = Calls[0].Line;
	Step.Depth = Calls.size();
	Resume();
	Link.Send({ Word });
	unguard;
}

void FDebugPanel::Stopped(const FDebugFields& Fields)
{
	guard(FDebugPanel::Stopped);
	std::vector<FCall> New;
	for (size_t Index = 2; Index + 3 < Fields.size(); Index += 4)
	{
		FCall Call;
		Call.Path = Fields[Index];
		Call.Offset = appAtoi(Fields[Index + 1].c_str());
		Call.CodeSize = appAtoi(Fields[Index + 2].c_str());
		Call.Object = Fields[Index + 3];
		New.push_back(Call);
	}
	if (New.empty())
	{
		Link.Send({ "go" });
		return;
	}
	const std::string Why = Fields.size() > 1 ? Fields[1] : "";
	// Before a statement, or in the middle of one.
	const UBOOL bBefore = Why == "step" || Why == "break" || Why == "pause";
	UBOOL bStart = 0;
	for (size_t Index = 0; Index < New.size(); ++Index)
	{
		FCall& Call = New[Index];
		if (Index > 0 && Step.Word && Why == "step")
			break;							// It may go on at once.
		const FStatements* const Code = FindCode(Call.Path);
		if (!Code)
			continue;
		Call.bOtherCode = Code->CodeSize != Call.CodeSize;
		for (const FStatements::FPlace& Place : Code->Places)
			if (Place.Offset < Call.Offset || (!Index && bBefore && Place.Offset == Call.Offset))
			{
				Call.Line = Place.Line;
				bStart |= !Index && Place.Offset == Call.Offset;
			}
	}
	if (Step.Word && Why == "step")
	{
		const FCall& Call = New[0];
		const char* Next = NULL;
		if (Call.Line < 0)
			Next = appStrcmp(Step.Word, "into") || New.size() < 2 ? Step.Word : "out";		// There is no script of it.
		else if (!bStart || (Call.Path == Step.Path && Call.Line == Step.Line && New.size() == Step.Depth))
			Next = appStrcmp(Step.Word, "out") ? Step.Word : "over";
		if (Next)
		{
			Link.Send({ Next });
			return;
		}
		for (size_t Index = 1; Index < New.size(); ++Index)
			if (const FStatements* const Code = FindCode(New[Index].Path))
				for (const FStatements::FPlace& Place : Code->Places)
					if (Place.Offset < New[Index].Offset)
						New[Index].Line = Place.Line;
	}
	const UBOOL bStepped = Step.Word != NULL;
	Step.Word = NULL;
	Reason = Why;
	Calls.swap(New);
	++StopCount;
	bOpen = 1;
	Select(0);
	if (!bStepped)
		ComeForward();
	unguard;
}

void FDebugPanel::Select(INT Number)
{
	guard(FDebugPanel::Select);
	CurrentCall = Number;
	Editing.clear();
	const FCall& Call = Calls[Number];
	if (Call.Line >= 0)
		if (UClass* const Class = FindClass(ClassOf(Call.Path)))
			Scripts.Open(Class, Call.Line);
	ShowMarks();
	unguard;
}

/*-----------------------------------------------------------------------------
	Values.
-----------------------------------------------------------------------------*/

// Answers stay until there are new ones, so nothing flickers from step to step.
FDebugPanel::FAnswer& FDebugPanel::Ask(const char* Word, const std::string& Expression)
{
	const std::string Key = Calls[CurrentCall].Path + "\n" + Expression;
	FAnswer& Answer = (appStrcmp(Word, "value") ? Insides : Values)[Key];
	if (Answer.AskedAt != StopCount)
	{
		Answer.AskedAt = StopCount;
		Questions[NextQuestion] = Key;
		Link.Send({ Word, std::to_string(NextQuestion++), std::to_string(CurrentCall), Expression });
	}
	return Answer;
}

// For hints: the variable under the pointer with what stands before its dots.
std::string FDebugPanel::DescribeValue(FScriptDocument& Document, const FTextPlace& Place)
{
	guard(FDebugPanel::DescribeValue);
	if (!IsStopped() || appStricmp(ClassOf(Calls[CurrentCall].Path).c_str(), Document.Class->GetPathName()))
		return "";
	const std::string& Line = Document.Editor.GetLines()[Place.Line];
	const auto IsLetter = [&](INT Column) { return Column >= 0 && Column < (INT)Line.size() && (appIsAlnum(Line[Column]) || Line[Column] == '_'); };
	INT End = Place.Column, Start = Place.Column;
	while (IsLetter(End))
		++End;
	while (Start > 0 && Line[Start - 1] == '.')
	{
		--Start;
		if (Start > 0 && Line[Start - 1] == ']')
		{
			INT Depth = 0;
			do
				Depth += Line[--Start] == ']' ? 1 : Line[Start] == '[' ? -1 : 0;
			while (Start > 0 && Depth > 0);
		}
		if (!IsLetter(Start - 1))
			return "";
		while (IsLetter(Start - 1))
			--Start;
	}
	if (End == Start || appIsDigit(Line[Start]))
		return "";
	const std::string Expression = Line.substr(Start, End - Start);
	FAnswer& Answer = Ask("value", Expression);
	FDebugFields Fields;
	for (const DOUBLE Begin = appSeconds(); Answer.KnownAt != StopCount && Link.IsOpen() && appSeconds() - Begin < 0.2; )
		if (Link.Receive(Fields))
			Handle(Fields);
		else
			Link.Wait(10);
	return Answer.KnownAt == StopCount && Answer.Rows.size() ? ToUtf8(Expression + " = " + Answer.Rows[0].Text + "\n" + Answer.Rows[0].Type) : "";
	unguard;
}

/*-----------------------------------------------------------------------------
	The window.
-----------------------------------------------------------------------------*/

UBOOL FDebugPanel::Key(ImGuiKeyChord Keys)
{
	guard(FDebugPanel::Key);
	if (!bActive && !Scripts.IsActive())
		return 0;
	switch (Keys)
	{
		case ImGuiKey_F5:						Later([this] { Start(); });			return 1;
		case ImGuiMod_Shift | ImGuiKey_F5:		Later([this] { Stop(); });			return 1;
		case ImGuiKey_F6:						Link.Send({ "pause" });				return 1;
		case ImGuiKey_F10:						Later([this] { Go("over"); });		return 1;
		case ImGuiKey_F11:						Later([this] { Go("into"); });		return 1;
		case ImGuiMod_Shift | ImGuiKey_F11:		Later([this] { Go("out"); });		return 1;
		case ImGuiKey_F9:
			if (FScriptDocument* const Document = Scripts.Current())
				Toggle(*Document, Document->Editor.GetCursor().Line);
			return 1;
	}
	const INT Plain = Keys & ~ImGuiMod_Mask_;
	return bActive && !(Plain >= ImGuiKey_F1 && Plain <= ImGuiKey_F12);		// Nothing here is for the map.
	unguard;
}

void FDebugPanel::ShowBar()
{
	const auto Button = [](const char* Icon, const char* Hint, UBOOL bEnabled)
	{
		ImGui::BeginDisabled(!bEnabled);
		const bool bPressed = ImGui::Button(Icon);
		ImGui::EndDisabled();
		if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled))
			ImGui::SetTooltip("%s", Hint);
		ImGui::SameLine(0.f, ImGui::GetStyle().ItemSpacing.x * 0.5f);
		return bPressed;
	};
	const auto Gap = [] { ImGui::SameLine(0.f, ImGui::GetFontSize()); };
	if (Button(ICON_PlayFilled, Process ? "Continue (F5)" : "Play the Map With the Debugger (F5)", !Process || IsStopped()))
		Later([this] { Start(); });
	if (Button(ICON_Pause, "Stop at the Next Statement (F6)", bConnected && !IsStopped()))
		Link.Send({ "pause" });
	if (Button(ICON_Stop, "End the Game (Shift+F5)", Process != NULL))
		Later([this] { Stop(); });
	Gap();
	if (Button(ICON_StepInto, "Step Into Functions (F11)", IsStopped()))
		Later([this] { Go("into"); });
	if (Button(ICON_StepOver, "Step Over Functions (F10)", IsStopped()))
		Later([this] { Go("over"); });
	if (Button(ICON_StepOut, "Step Out of the Function (Shift+F11)", IsStopped()))
		Later([this] { Go("out"); });
	Gap();
	bool bNone = bStopAtNone != 0;
	if (ImGui::Checkbox("Stop at Accessed None", &bNone))
	{
		bStopAtNone = bNone;
		Link.Send({ "none", bStopAtNone ? "1" : "0" });
	}
	Gap();
	ImGui::AlignTextToFramePadding();
	if (!Process)
		ImGui::TextDisabled("The game is not running");
	else if (!bConnected)
		ImGui::TextDisabled("The game starts");
	else if (!IsStopped())
		ImGui::TextDisabled(QuitTime > 0.0 ? "The game ends" : "The game runs");
	else
	{
		const char* const Text = Reason == "break" ? "Stopped at a breakpoint" : Reason == "none" ? "Stopped: Accessed None" : Reason == "assert" ? "Stopped: an assertion failed"
			: Reason == "loop" ? "Stopped: a loop that does not end" : "Stopped";
		ImGui::TextColored(ImVec4(0.96f, 0.8f, 0.28f, 1.f), "%s", Text);
	}
}

void FDebugPanel::ShowCalls()
{
	guard(FDebugPanel::ShowCalls);
	for (INT Index = 0; Index < (INT)Calls.size(); ++Index)
	{
		const FCall& Call = Calls[Index];
		ImGui::PushID(Index);
		std::string Text = NameOf(Call.Path);
		if (Call.Line >= 0)
			Text += "  " + std::to_string(Call.Line + 1);
		if (ImGui::Selectable(Text.c_str(), Index == CurrentCall))
			Later([this, Index] { if (Index < (INT)Calls.size()) Select(Index); });
		if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip))
			ImGui::SetTooltip("%s%s", ToUtf8(Call.Object).c_str(), Call.Line < 0 ? "\nThere is no script of it here" : Call.bOtherCode ? "\nThe game has another version of this function, the line may be wrong" : "");
		ImGui::PopID();
	}
	unguard;
}

static bool BeginRows(const char* Name)
{
	if (!ImGui::BeginTable(Name, 3, ImGuiTableFlags_Resizable | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_BordersInnerV))
		return false;
	ImGui::TableSetupScrollFreeze(0, 1);
	ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 0.34f);
	ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 0.46f);
	ImGui::TableSetupColumn("Type", ImGuiTableColumnFlags_WidthStretch, 0.2f);
	ImGui::TableHeadersRow();
	return true;
}

void FDebugPanel::ShowRow(const FRow& Row, const std::string& Expression, INT Watch)
{
	guard(FDebugPanel::ShowRow);
	ImGui::TableNextRow();
	ImGui::TableNextColumn();
	ImGui::PushID(Expression.c_str());
	const bool bInside = ImGui::TreeNodeEx("##row", ImGuiTreeNodeFlags_SpanAllColumns | ImGuiTreeNodeFlags_AllowOverlap | ImGuiTreeNodeFlags_OpenOnArrow
		| (Row.bOpens ? 0 : ImGuiTreeNodeFlags_Leaf), "%s", ToUtf8(Row.Name).c_str());
	if (ImGui::BeginPopupContextItem("##menu"))
	{
		if (Watch < 0 && ImGui::MenuItem("Watch"))
			Watches.push_back(Expression);
		if (ImGui::MenuItem("Copy the Value"))
			ImGui::SetClipboardText(ToUtf8(Row.Text).c_str());
		if (Watch >= 0 && ImGui::MenuItem("Remove"))
			Later([this, Watch] { if (Watch < (INT)Watches.size()) Watches.erase(Watches.begin() + Watch); });
		ImGui::EndPopup();
	}
	ImGui::TableNextColumn();
	if (Editing == Expression && IsStopped())
	{
		ImGui::SetNextItemWidth(-1.f);
		if (bEditFocus)
			ImGui::SetKeyboardFocusHere();
		const UBOOL bNew = bEditFocus;
		bEditFocus = 0;
		if (ImGui::InputText("##value", NewValue, ARRAY_COUNT(NewValue), ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll))
		{
			Link.Send({ "set", "0", std::to_string(CurrentCall), Expression, FromUtf8(NewValue) });
			++StopCount;						// Everything is asked again.
			Editing.clear();
		}
		else if (!bNew && ImGui::IsItemDeactivated())
			Editing.clear();
	}
	else
	{
		if (Row.bChanged)
			ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(245, 205, 70, 255));
		ImGui::TextUnformatted(ToUtf8(Row.Text).c_str());
		if (Row.bChanged)
			ImGui::PopStyleColor();
		const ImVec2 From = ImGui::GetItemRectMin();
		const FLOAT Gap = ImGui::GetStyle().CellPadding.y;
		const bool bOver = ImGui::IsMouseHoveringRect(ImVec2(From.x, From.y - Gap), ImVec2(From.x + ImGui::GetColumnWidth(), ImGui::GetItemRectMax().y + Gap)) && ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
		if (bOver && ImGui::IsMouseDoubleClicked(0) && Row.Type.size() && IsStopped())
		{
			Editing = Expression;
			bEditFocus = 1;
			// The text is how it is written for a variable of this type.
			std::string Text = Row.Text;
			if (Text.size() > 1 && Text[0] == '"')
				Text = Text.substr(1, Text.size() - 2);
			appStrncpy(NewValue, ToUtf8(Text).c_str(), ARRAY_COUNT(NewValue));
		}
	}
	ImGui::TableNextColumn();
	ImGui::TextDisabled("%s", Row.Type.c_str());
	if (bInside)
	{
		if (Row.bOpens)
			ShowInside(Expression);
		ImGui::TreePop();
	}
	ImGui::PopID();
	unguard;
}

void FDebugPanel::ShowInside(const std::string& Expression)
{
	const std::vector<FRow> Rows = Ask("inside", Expression).Rows;
	for (const FRow& Row : Rows)
		if (Expression.empty() || VariableFilter.PassFilter(Row.Name.c_str()))
			ShowRow(Row, Expression.empty() ? Row.Name : Row.Name[0] == '[' ? Expression + Row.Name : Expression + "." + Row.Name);
}

void FDebugPanel::ShowVariables()
{
	guard(FDebugPanel::ShowVariables);
	ImGui::SetNextItemWidth(-1.f);
	if (ImGui::InputTextWithHint("##filter", "Only these in objects", VariableFilter.InputBuf, ARRAY_COUNT(VariableFilter.InputBuf)))
		VariableFilter.Build();
	if (IsStopped() && BeginRows("##variables"))
	{
		ShowInside("");
		ImGui::EndTable();
	}
	unguard;
}

void FDebugPanel::ShowWatches()
{
	guard(FDebugPanel::ShowWatches);
	ImGui::SetNextItemWidth(-1.f);
	if (ImGui::InputTextWithHint("##watch", "A variable or a comparison, as in Pawn(Owner).Health > 50", NewWatch, ARRAY_COUNT(NewWatch), ImGuiInputTextFlags_EnterReturnsTrue) && *NewWatch)
	{
		Watches.push_back(FromUtf8(NewWatch));
		*NewWatch = 0;
		ImGui::SetKeyboardFocusHere(-1);
	}
	if (Watches.size() && BeginRows("##watches"))
	{
		for (INT Index = 0; Index < (INT)Watches.size(); ++Index)
		{
			FRow Row;
			if (IsStopped())
			{
				const FAnswer& Answer = Ask("value", Watches[Index]);
				if (Answer.Rows.size())
					Row = Answer.Rows[0];
				else if (Answer.KnownAt == StopCount)
					Row.Text = "is not known here";
			}
			Row.Name = Watches[Index];
			ImGui::PushID(Index);
			ShowRow(Row, Watches[Index], Index);
			ImGui::PopID();
		}
		ImGui::EndTable();
	}
	unguard;
}

void FDebugPanel::ShowBreakpoints()
{
	guard(FDebugPanel::ShowBreakpoints);
	if (Breakpoints.empty())
	{
		ImGui::TextDisabled("Click into the margin of a script, or press F9 in it");
		return;
	}
	if (!ImGui::BeginTable("##breakpoints", 3, ImGuiTableFlags_Resizable | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_BordersInnerV))
		return;
	ImGui::TableSetupScrollFreeze(0, 1);
	ImGui::TableSetupColumn("Line", ImGuiTableColumnFlags_WidthStretch, 0.4f);
	ImGui::TableSetupColumn("Only if", ImGuiTableColumnFlags_WidthStretch, 0.5f);
	ImGui::TableSetupColumn("##remove", ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoResize, ImGui::GetFrameHeight());
	ImGui::TableHeadersRow();
	UBOOL bChanged = 0;
	INT Removed = -1;
	for (INT Index = 0; Index < (INT)Breakpoints.size(); ++Index)
	{
		FBreakpoint& Breakpoint = Breakpoints[Index];
		ImGui::PushID(Breakpoint.Id);
		ImGui::TableNextRow();
		ImGui::TableNextColumn();
		bool bEnabled = Breakpoint.bEnabled != 0;
		if (ImGui::Checkbox("##enabled", &bEnabled))
		{
			Breakpoint.bEnabled = bEnabled;
			bChanged = 1;
		}
		ImGui::SameLine();
		ImGui::AlignTextToFramePadding();
		if (ImGui::Selectable((NameOf(Breakpoint.Class) + "  " + std::to_string(Breakpoint.Line + 1)).c_str()))
			Later([this, Class = Breakpoint.Class, Line = Breakpoint.Line] { Scripts.Open(FindClass(Class), Line); });
		if (Breakpoint.bUnreachable && ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip))
			ImGui::SetTooltip("There is no code from this line on");
		ImGui::TableNextColumn();
		char Condition[256];
		appStrncpy(Condition, ToUtf8(Breakpoint.Condition).c_str(), ARRAY_COUNT(Condition));
		ImGui::SetNextItemWidth(-1.f);
		if (ImGui::InputTextWithHint("##condition", "Health < 50", Condition, ARRAY_COUNT(Condition)))
			Breakpoint.Condition = FromUtf8(Condition);
		bChanged |= ImGui::IsItemDeactivatedAfterEdit();
		ImGui::TableNextColumn();
		if (ImGui::Button(ICON_Trash))
			Removed = Index;
		ImGui::PopID();
	}
	ImGui::EndTable();
	if (Removed >= 0)
		Breakpoints.erase(Breakpoints.begin() + Removed);
	if (Removed >= 0 || bChanged)
	{
		ShowMarks();
		Later([this] { SendBreakpoints(); });
	}
	unguard;
}

void FDebugPanel::Show()
{
	guard(FDebugPanel::Show);
	ReadMarks();
	bActive = 0;
	if (!bOpen)
		return;
	const FLOAT Letter = ImGui::GetFontSize();
	const ImGuiViewport* const Area = ImGui::GetMainViewport();
	ImGui::SetNextWindowSize(ImVec2(Letter * 84.f, Letter * 19.f), ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowPos(ImVec2(Area->WorkPos.x + Area->WorkSize.x * 0.5f, Area->WorkPos.y + Area->WorkSize.y - Letter * 2.f), ImGuiCond_FirstUseEver, ImVec2(0.5f, 1.f));
	bool bStays = true;
	if (ImGui::Begin("Debugger", &bStays, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))
	{
		bActive = ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows | ImGuiFocusedFlags_NoPopupHierarchy);
		ShowBar();
		if (ImGui::BeginChild("##calls", ImVec2(Letter * 20.f, 0), ImGuiChildFlags_ResizeX | ImGuiChildFlags_Borders))
			ShowCalls();
		ImGui::EndChild();
		ImGui::SameLine();
		if (ImGui::BeginChild("##values") && ImGui::BeginTabBar("##tabs", ImGuiTabBarFlags_DrawSelectedOverline))
		{
			if (ImGui::BeginTabItem("Variables"))
			{
				ShowVariables();
				ImGui::EndTabItem();
			}
			if (ImGui::BeginTabItem("Watch"))
			{
				ShowWatches();
				ImGui::EndTabItem();
			}
			if (ImGui::BeginTabItem("Breakpoints"))
			{
				ShowBreakpoints();
				ImGui::EndTabItem();
			}
			ImGui::EndTabBar();
		}
		ImGui::EndChild();
	}
	ImGui::End();
	bOpen = bStays;
	unguard;
}
