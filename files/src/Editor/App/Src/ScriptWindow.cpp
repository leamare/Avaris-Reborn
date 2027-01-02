// The window with the scripts.
#include "ScriptWindow.h"

#include <algorithm>
#include <string.h>

#include "EditorIcons.h"
#include "GuiText.h"
#include "imgui_internal.h"

extern ImFont* GCodeFont;
static const TCHAR* const Section = TEXT("AvarisEditor");

const std::vector<FScriptPart>& FScriptDocument::GetParts()
{
	if (PartsRevision != Editor.GetRevision())
	{
		Parts.clear();
		FindParts(Editor.GetLines(), Parts);
		PartsRevision = Editor.GetRevision();
	}
	return Parts;
}

void FScriptWindow::LoadSettings()
{
	GConfig->GetBool(Section, TEXT("ShowScripts"), bOpen);
	FString Package;
	appStrncpy(NewPackage, GConfig->GetString(Section, TEXT("NewClassPackage"), Package) && Package.Len() ? *Package : TEXT("MyPackage"), ARRAY_COUNT(NewPackage));
	TArray<FString> Names;
	GConfig->GetArray(Section, TEXT("OpenScripts"), Names);
	for (INT Index = 0; Index < Names.Num(); ++Index)
		if (UClass* const Class = FindObject<UClass>(NULL, *Names(Index)))
			Open(Class);
	bWantsFocus = 0;
}

void FScriptWindow::SaveSettings() const
{
	TArray<FString> Names;
	for (const auto& Document : Documents)
		new(Names) FString(Document->Class->GetPathName());
	GConfig->SetArray(Section, TEXT("OpenScripts"), Names);
	GConfig->SetBool(Section, TEXT("ShowScripts"), bOpen);
	GConfig->SetString(Section, TEXT("NewClassPackage"), NewPackage);
}

/*-----------------------------------------------------------------------------
	Files.
-----------------------------------------------------------------------------*/

std::string FScriptWindow::LoadText(UClass* Class, FString& Path, UBOOL* bUtf8)
{
	TArray<BYTE> File;
	if (FindScriptFile(Class->GetOuter()->GetName(), Class->GetName(), Path) && appLoadFileToArray(File, *Path))
	{
		File.AddItem(0);
		const char* Text = (const char*)&File(0);
		const UBOOL bMarked = File.Num() > 3 && !memcmp(Text, "\xef\xbb\xbf", 3);
		if (bUtf8)
			*bUtf8 = bMarked;
		return bMarked ? FromUtf8(Text + 3) : std::string(Text);
	}
	Path = TEXT("");
	if (Class->ScriptText && Class->ScriptText->Text.Len() > 1)
	{
		// As the package keeps it: the default properties are only there as values.
		FStringOutputDevice Values;
		UClass* const Super = Class->GetSuperClass();
		UObject::ExportProperties(Values, Class, Class->GetDefaultsSafe(0), 1, Super, Super ? Super->GetDefaultsSafe(0) : NULL);
		return std::string(*Class->ScriptText->Text) + "\r\ndefaultproperties\r\n{\r\n" + *Values + "}\r\n";
	}
	return "";
}

FScriptDocument* FScriptWindow::FindDocument(const UClass* Class)
{
	for (const auto& Document : Documents)
		if (Document->Class == Class)
			return Document.get();
	return NULL;
}

// Without spaces and default properties, which a package keeps in another way.
static std::string WordsOfScript(const std::string& Text)
{
	std::string Result;
	size_t End = 0;
	for (size_t Next = 0; (Next = FTextEditor::FindIn(Text, "defaultproperties", Next, false, true)) != std::string::npos; ++Next)
		End = Next;
	for (const char Letter : End ? Text.substr(0, End) : Text)
		if (Letter != ' ' && Letter != '\t' && Letter != '\r' && Letter != '\n')
			Result += Letter;
	return Result;
}

void FScriptWindow::Open(UClass* Class, INT Line)
{
	guard(FScriptWindow::Open);
	if (!Class)
		return;
	bOpen = bWantsFocus = 1;
	FScriptDocument* Document = FindDocument(Class);
	if (!Document)
	{
		Documents.push_back(std::make_unique<FScriptDocument>());
		Document = Documents.back().get();
		Document->Class = Class;
		std::string Text = LoadText(Class, Document->Path, &Document->bUtf8);
		if (Text.empty())
		{
			Text = *DescribeClass(Class);
			Document->Editor.bReadOnly = 1;
		}
		Document->Editor.SetText(Text);
		Document->SavedRevision = Document->CompiledRevision = Document->Editor.GetRevision();
		Document->CompiledText = Document->Editor.GetText("\n");
		// Somebody has written it with another program, or not compiled it the last time.
		if (Document->Path.Len() && Class->ScriptText && Class->ScriptText->Text.Len() > 1 && WordsOfScript(Text) != WordsOfScript(*Class->ScriptText->Text))
		{
			Document->CompiledRevision = -1;
			Document->CompiledText = *Class->ScriptText->Text;
		}
		FTextEditor& Editor = Document->Editor;
		Editor.FindCompletions = [this, Document](std::vector<FCompletion>& List) { FindCompletions(*Document, List); };
		Editor.Describe = [this, Document](const FTextPlace& Place) { return Describe(*Document, Place); };
		Editor.Follow = [this, Document](const FTextPlace& Place) { Later([this, Document, Place] { GoToDeclaration(*Document, Place); }); };
		Editor.ClickMargin = [this, Document](INT Line) { if (ClickMargin) ClickMargin(*Document, Line); };
		if (Opened)
			Opened(*Document);
	}
	if (Line >= 0)
		Document->Editor.MoveTo(FTextPlace(Line, 0));
	WantedDocument = Document;
	Document->Editor.Focus();
	unguard;
}

UBOOL FScriptWindow::Save(FScriptDocument& Document)
{
	guard(FScriptWindow::Save);
	if (Document.Editor.bReadOnly)
		return 1;
	const FString Path = ScriptFileToWrite(Document.Class->GetOuter()->GetName(), Document.Class->GetName());
	FString Folder = Path;
	while (Folder.Len() && Folder.Right(1) != TEXT("/") && Folder.Right(1) != TEXT("\\"))
		Folder = Folder.LeftChop(1);
	GFileManager->MakeDirectory(*Folder.LeftChop(1), 1);
	std::string Text = Document.Editor.GetText();
	if (Document.bUtf8)
		Text = "\xef\xbb\xbf" + ToUtf8(Text);
	if (!appSaveStringToFile(FString(Text.c_str()), *Path))
	{
		debugf(NAME_Error, TEXT("%s was not saved"), *Path);
		return 0;
	}
	Document.Path = Path;
	Document.SavedRevision = Document.Editor.GetRevision();
	debugf(TEXT("Saved %s"), *Path);
	return 1;
	unguard;
}

UBOOL FScriptWindow::HasUnsaved() const
{
	for (const auto& Document : Documents)
		if (Document->IsUnsaved())
			return 1;
	return 0;
}

UBOOL FScriptWindow::SaveAll()
{
	UBOOL bDone = 1;
	for (const auto& Document : Documents)
		if (Document->IsUnsaved())
			bDone &= Save(*Document);
	return bDone;
}

// The classes of a package that the game came with are the same for everyone in a network game.
void FScriptWindow::SavePackages()
{
	guard(FScriptWindow::SavePackages);
	TArray<UPackage*> Waiting = ChangedPackages;
	ChangedPackages.Empty();
	for (INT Index = 0; Index < Waiting.Num(); ++Index)
	{
		UBOOL bOwn = 1;
		for (TObjectIterator<UClass> It; It; ++It)
			if (It->IsIn(Waiting(Index)) && !(It->ScriptText && It->ScriptText->Text.Len() > 1))
				bOwn = 0;
		if (bOwn)
			SaveScriptPackage(Waiting(Index));
		else
			AskedPackage = Waiting(Index);
	}
	unguard;
}

std::string FScriptWindow::GetCompiledText(UClass* Class)
{
	if (const FScriptDocument* const Document = FindDocument(Class))
		return Document->Editor.bReadOnly ? "" : Document->CompiledText;
	FString Path;
	return LoadText(Class, Path);
}

UBOOL FScriptWindow::PrepareToRun()
{
	guard(FScriptWindow::PrepareToRun);
	for (const auto& Document : Documents)
		if (Document->IsUncompiled())
		{
			if (!Compile(0))
			{
				bOpen = 1;
				return 0;
			}
			break;
		}
	SavePackages();
	return AskedPackage == NULL;		// That one has a question first.
	unguard;
}

void FScriptWindow::Close(FScriptDocument* Document)
{
	for (size_t Index = 0; Index < Documents.size(); ++Index)
		if (Documents[Index].get() == Document)
		{
			if (WantedDocument == Document)
				WantedDocument = NULL;
			if (Closing == Document)
				Closing = NULL;
			Documents.erase(Documents.begin() + Index);
			CurrentDocument = Clamp(CurrentDocument, 0, Max((INT)Documents.size() - 1, 0));
			return;
		}
}

// A script from anywhere. Its folder names the package: ...\Package\Classes\Name.uc.
void FScriptWindow::OpenFile(const FString& Path)
{
	guard(FScriptWindow::OpenFile);
	FString Text;
	if (!appLoadFileToString(Text, *Path))
	{
		debugf(NAME_Error, TEXT("%s cannot be read"), *Path);
		return;
	}
	TArray<FString> Folders;
	FString Name;
	for (INT Index = 0; Index <= Path.Len(); ++Index)
		if (Index == Path.Len() || Path[Index] == '/' || Path[Index] == '\\')
		{
			Folders.AddItem(Name);
			Name = TEXT("");
		}
		else
			Name += Path.Mid(Index, 1);
	FTextEditor Lines;
	Lines.SetText(*Text);
	std::vector<FScriptWord> Words;
	ReadWords(Lines.GetLines(), Words);
	std::string ClassName, ParentName;
	for (size_t Index = 0; Index + 1 < Words.size() && Words[Index].Kind != ';'; ++Index)
		if (Words[Index].Is("class") && ClassName.empty())
			ClassName = Words[Index + 1].Text;
		else if (Words[Index].Is("extends") && ParentName.empty())
			ParentName = Words[Index + 1].Text;
	UClass* Class = ClassName.size() ? FindObject<UClass>(ANY_PACKAGE, ClassName.c_str()) : NULL;
	const UBOOL bNew = !Class;
	if (!Class)
	{
		UClass* const Parent = ParentName.size() ? FindObject<UClass>(ANY_PACKAGE, ParentName.c_str()) : NULL;
		if (!Parent)
		{
			debugf(NAME_Error, TEXT("%s: the class that it extends is not loaded"), *Path);
			return;
		}
		const INT Count = Folders.Num();
		const FString Package = Count > 2 && !appStricmp(*Folders(Count - 2), TEXT("Classes")) && Folders(Count - 3).Len() && Folders(Count - 3) != TEXT("..") ? Folders(Count - 3) : FString(NewPackage);
		Class = NewScriptClass(*Package, ClassName.c_str(), Parent);
		KnownClasses = 0;
	}
	if (!Class)
		return;
	Open(Class);
	FScriptDocument* const Document = FindDocument(Class);
	if (bNew)
	{
		Document->CompiledRevision = -1;
		Document->CompiledText.clear();
	}
	if (Document->Editor.GetText("\n") == Lines.GetText("\n"))
		return;
	Document->Editor.bReadOnly = 0;
	Document->Editor.SelectAll();
	Document->Editor.Insert(Lines.GetText("\n"));
	Document->Editor.MoveTo(FTextPlace());
	unguard;
}

/*-----------------------------------------------------------------------------
	Compiling.
-----------------------------------------------------------------------------*/

// The declarations of a script without what functions do.
static std::string DeclarationsOf(FScriptDocument& Document, UBOOL bVariables)
{
	std::string Result;
	for (const FScriptPart& Part : Document.GetParts())
	{
		const bool bVariable = Part.Kind == PART_Variable || Part.Kind == PART_Struct || Part.Kind == PART_Class || Part.Kind == PART_Constant;
		if (Part.Kind == PART_Defaults || (bVariables && !bVariable))
			continue;
		Result += Part.State + ":" + Part.Text + ";";
		if (Part.Kind == PART_Struct || Part.Kind == PART_Variable || Part.Kind == PART_Replication)
			for (INT Line = Part.Line; Line <= Part.EndLine && Line < (INT)Document.Editor.GetLines().size(); ++Line)
				Result += Document.Editor.GetLines()[Line];
	}
	return Result;
}

static EScriptChange FindChange(FScriptDocument& Document)
{
	FScriptDocument Before;
	Before.Editor.SetText(Document.CompiledText);
	if (DeclarationsOf(Before, 1) != DeclarationsOf(Document, 1))
		return CHANGE_Variables;
	return DeclarationsOf(Before, 0) != DeclarationsOf(Document, 0) ? CHANGE_Declarations : CHANGE_Code;
}

UBOOL FScriptWindow::Compile(UBOOL bAll)
{
	guard(FScriptWindow::Compile);
	std::vector<FChangedScript> Scripts;
	for (const auto& Document : Documents)
		if (!Document->Editor.bReadOnly && (bAll || Document->IsUncompiled()))
			Scripts.push_back({ Document->Class, FString(Document->Editor.GetText().c_str()), FindChange(*Document) });
	Found.clear();
	if (Scripts.empty())
	{
		FoundTitle = TEXT("Nothing has changed since the last time");
		bShowFound = 1;
		return 1;
	}
	const DOUBLE Start = appSeconds();
	std::vector<FScriptProblem> Problems;
	const auto Run = [&] { return CompileChangedScripts(Scripts, Problems); };
	const UBOOL bDone = NeedsNewObjects(Scripts) ? WithoutMap(Run) : Run();

	INT Errors = 0;
	for (const auto& Document : Documents)
		Document->Editor.Problems.clear();
	for (const FScriptProblem& Problem : Problems)
	{
		Errors += Problem.bError;
		INT Line = Problem.Line;
		FScriptDocument* const Document = FindDocument(Problem.Class);
		if (Document && Problem.bInDefaults)
		{
			// The compiler only names the property.
			for (const FScriptPart& Part : Document->GetParts())
				if (Part.Kind == PART_Defaults)
				{
					Line = Part.Line;
					for (INT Number = Part.Line; Number < Part.EndLine; ++Number)
					{
						const std::string& Text = Document->Editor.GetLines()[Number];
						const size_t First = Text.find_first_not_of(" \t");
						const size_t End = First == std::string::npos ? First : Text.find_first_of("=( \t", First);
						if (End != std::string::npos && Text[End] != ' ' && FTextEditor::FindIn(*Problem.Text, Text.substr(First, End - First), 0, false, true) != std::string::npos)
							Line = Number;
					}
				}
		}
		if (Document && Line >= 0)
			Document->Editor.Problems[Line] = *Problem.Text;
		Found.push_back({ Problem.Class, Line, Problem.Text, Problem.bError });
	}
	if (bDone)
	{
		for (const FChangedScript& Script : Scripts)
		{
			FScriptDocument* const Document = FindDocument(Script.Class);
			Document->CompiledRevision = Document->Editor.GetRevision();
			Document->CompiledText = Document->Editor.GetText("\n");
			ChangedPackages.AddUniqueItem(CastChecked<UPackage>(Script.Class->GetOuter()));
		}
		KnownClasses = 0;
		FoundTitle = FString::Printf(TEXT("Compiled %i %s in %.1f seconds"), (INT)Scripts.size(), Scripts.size() == 1 ? TEXT("script") : TEXT("scripts"), appSeconds() - Start);
	}
	else
	{
		FoundTitle = FString::Printf(TEXT("%i %s, the classes stay as they were"), Errors, Errors == 1 ? TEXT("error") : TEXT("errors"));
		for (const FFound& Problem : Found)
			if (Problem.bError && Problem.Class)
			{
				Open(Problem.Class, Problem.Line);
				break;
			}
	}
	debugf(TEXT("%s"), *FoundTitle);
	bShowFound = 1;
	return bDone;
	unguard;
}

/*-----------------------------------------------------------------------------
	What the words mean.
-----------------------------------------------------------------------------*/

FScriptType FScriptWindow::TypeOf(const UProperty* Property) const
{
	FScriptType Type;
	UObject* const Object = (UObject*)Property;
	if (const UClassProperty* const Class = Cast<UClassProperty>(Object))
		Type.Meta = Class->MetaClass ? Class->MetaClass : UObject::StaticClass();
	else if (const UObjectProperty* const Reference = Cast<UObjectProperty>(Object))
		Type.Struct = Reference->PropertyClass;
	else if (const UStructProperty* const Struct = Cast<UStructProperty>(Object))
		Type.Struct = Struct->Struct;
	else if (const UArrayProperty* const Array = Cast<UArrayProperty>(Object))
	{
		Type.Item = Array->Inner;
		Type.bArray = 1;
	}
	return Type;
}

static UStruct* FindStruct(const std::string& Name)
{
	if (UClass* const Class = FindObject<UClass>(ANY_PACKAGE, Name.c_str()))
		return Class;
	for (TObjectIterator<UStruct> It; It; ++It)
		if (It->GetClass() == UStruct::StaticClass() && !appStricmp(It->GetName(), Name.c_str()))
			return *It;
	return NULL;
}

FScriptType FScriptWindow::TypeNamed(const std::string& Name, const std::string& Inner) const
{
	FScriptType Type;
	if (IsSame(Name, "class"))
	{
		Type.Meta = Inner.size() ? FindObject<UClass>(ANY_PACKAGE, Inner.c_str()) : NULL;
		if (!Type.Meta)
			Type.Meta = UObject::StaticClass();
	}
	else if (IsSame(Name, "array"))
	{
		Type.Struct = FindStruct(Inner);
		Type.bArray = 1;
	}
	else
		Type.Struct = FindStruct(Name);
	return Type;
}

// The type of what stands in front of the dot before a place. bMember says whether there is a dot.
FScriptType FScriptWindow::TypeBefore(FScriptDocument& Document, const FTextPlace& Place, UBOOL& bMember)
{
	FScriptType Nothing;
	FTextPlace Start;
	Document.Editor.GetWordAt(Place, &Start);
	std::vector<FScriptWord> Words;
	const INT FirstLine = Max(Start.Line - 30, 0);		// Long enough for an expression.
	const std::vector<std::string>& Lines = Document.Editor.GetLines();
	ReadWords(std::vector<std::string>(Lines.begin() + FirstLine, Lines.begin() + Start.Line + 1), Words, Start.Line - FirstLine, Start.Column);
	bMember = Words.size() && Words.back().Kind == '.';
	if (!bMember)
		return Nothing;

	struct FLink
	{
		std::string	Name, Inner;	// class<Inner>(...)
		UBOOL		bCall, bItem;
	};
	std::vector<FLink> Chain;
	UClass* Literal = NULL;
	for (INT Index = (INT)Words.size() - 2; ; --Index)
	{
		FLink Link;
		Link.bCall = Link.bItem = 0;
		const auto SkipBack = [&](char Close, char Open)
		{
			for (INT Depth = 0; Index >= 0; --Index)
				if (Words[Index].Kind == Close)
					++Depth;
				else if (Words[Index].Kind == Open && !--Depth)
				{
					--Index;
					return;
				}
		};
		if (Index >= 0 && Words[Index].Kind == ']')
		{
			SkipBack(']', '[');
			Link.bItem = 1;
		}
		if (Index >= 0 && Words[Index].Kind == ')')
		{
			SkipBack(')', '(');
			Link.bCall = 1;
			if (Index > 1 && Words[Index].Kind == '>')
			{
				Link.Inner = Words[Index - 1].Text;
				SkipBack('>', '<');
			}
		}
		if (Index < 0)
			return Nothing;
		if (Words[Index].Kind == '\'' && Index && Words[Index - 1].Kind == 'w' && Chain.size() < 20)
		{
			std::string Name = Words[Index].Text.substr(1, Words[Index].Text.size() > 2 ? Words[Index].Text.size() - 2 : 0);
			const size_t Dot = Name.rfind('.');
			if (Dot != std::string::npos)
				Name = Name.substr(Dot + 1);
			if (!Words[Index - 1].Is("class"))
				return Nothing;
			Literal = FindObject<UClass>(ANY_PACKAGE, Name.c_str());
			if (!Literal)
				return Nothing;
			break;
		}
		if (Words[Index].Kind != 'w')
			return Nothing;
		Link.Name = Words[Index].Text;
		Chain.insert(Chain.begin(), Link);
		if (!Index || Words[Index - 1].Kind != '.')
			break;
		--Index;
	}

	FScriptType Type;
	size_t First = 0;
	if (Literal)
		Type.Meta = Literal;
	else
	{
		const FLink& Link = Chain[0];
		First = 1;
		if (IsSame(Link.Name, "self") || IsSame(Link.Name, "default") || IsSame(Link.Name, "static") || IsSame(Link.Name, "global"))
			Type.Struct = Document.Class;
		else if (IsSame(Link.Name, "super"))
			Type.Struct = Link.bCall || !Document.Class->GetSuperClass() ? Document.Class : Document.Class->GetSuperClass();
		else if (Link.bCall && IsSame(Link.Name, "class") && Link.Inner.size())
			Type = TypeNamed("class", Link.Inner);
		else
		{
			UBOOL bKnown = 0;
			if (Link.bCall)
			{
				if (UClass* const Cast = FindObject<UClass>(ANY_PACKAGE, Link.Name.c_str()))
				{
					Type.Struct = Cast;
					bKnown = 1;
				}
			}
			else
			{
				std::vector<FScriptLocal> Locals;
				FindLocals(Lines, Document.GetParts(), Place.Line, Locals);
				for (const FScriptLocal& Local : Locals)
					if (IsSame(Local.Name, Link.Name))
					{
						Type = TypeNamed(Local.Type, Local.Inner);
						bKnown = 1;
					}
				// One that the compiler has not seen yet.
				if (!bKnown && !FindField<UField>(Document.Class, Link.Name.c_str()))
					for (const FScriptPart& Part : Document.GetParts())
						if (Part.Kind == PART_Variable && IsSame(Part.Name, Link.Name))
						{
							std::vector<FScriptWord> TypeWords;
							ReadWords({ Part.Type }, TypeWords);
							const size_t Count = TypeWords.size();
							if (Count > 3 && TypeWords[Count - 1].Kind == '>')
								Type = TypeNamed(TypeWords[Count - 4].Text, TypeWords[Count - 2].Text);
							else if (Count)
								Type = TypeNamed(TypeWords[Count - 1].Text, "");
							bKnown = 1;
						}
			}
			if (!bKnown)
				First = 0;
			if (bKnown && Link.bItem && Type.bArray)
				Type.bArray = 0;
		}
		if (!First)
			Type.Struct = Document.Class;
	}
	for (size_t Index = First; Index < Chain.size(); ++Index)
	{
		const FLink& Link = Chain[Index];
		if (IsSame(Link.Name, "default") || IsSame(Link.Name, "static") || IsSame(Link.Name, "outer"))
		{
			if (Type.Meta)
				Type = TypeNamed(Type.Meta->GetName(), "");
			continue;
		}
		if (!Type.Struct || Type.bArray)
			return Nothing;
		UField* const Field = FindField<UField>(Type.Struct, Link.Name.c_str());
		UProperty* Property = Cast<UProperty>(Field);
		if (UFunction* const Function = Cast<UFunction>(Field))
			Property = Function->GetReturnProperty();
		if (!Property)
			return Nothing;
		Type = TypeOf(Property);
		if (Link.bItem && Type.bArray && Type.Item)
			Type = TypeOf(Type.Item);
	}
	return Type;
}

static void AddField(std::vector<FCompletion>& List, const UField* Field)
{
	const UFunction* const Function = Cast<UFunction>((UObject*)Field);
	if (Function && Function->FunctionFlags & FUNC_Operator)
		return;
	FCompletion Word;
	Word.Word = Field->GetName();
	Word.About = *DescribeField(Field);
	List.push_back(Word);
}

void FScriptWindow::FindCompletions(FScriptDocument& Document, std::vector<FCompletion>& List)
{
	guard(FScriptWindow::FindCompletions);
	UBOOL bMember = 0;
	const FTextPlace Place = Document.Editor.GetCursor();
	const FScriptType Type = TypeBefore(Document, Place, bMember);
	if (bMember)
	{
		if (Type.bArray)
			for (const char* const Word : { "Length", "Insert", "Remove" })
				List.push_back({ Word, "of an array" });
		else if (Type.Meta)
		{
			List.push_back({ "default", "the default values of the class" });
			List.push_back({ "static", "the static functions of the class" });
			for (TFieldIterator<UField> It(UClass::StaticClass()); It; ++It)
				AddField(List, *It);
		}
		else if (Type.Struct)
		{
			if (Cast<UClass>(Type.Struct))
				List.push_back({ "default", "the default values of the class" });
			for (TFieldIterator<UField> It(Type.Struct); It; ++It)
				if (It->IsA(UProperty::StaticClass()) || It->IsA(UFunction::StaticClass()))
					AddField(List, *It);
		}
		return;
	}
	std::vector<FScriptLocal> Locals;
	FindLocals(Document.Editor.GetLines(), Document.GetParts(), Place.Line, Locals);
	for (const FScriptLocal& Local : Locals)
		List.push_back({ Local.Name, Local.Type + (Local.Inner.size() ? "<" + Local.Inner + "> " : " ") + Local.Name });
	for (const FScriptPart& Part : Document.GetParts())
		if (Part.Kind != PART_Replication && Part.Kind != PART_Defaults && Part.Name.size() && IsWordChar(Part.Name[0]))
			List.push_back({ Part.Name, Part.Text.substr(0, 160) });
	for (TFieldIterator<UField> It(Document.Class); It; ++It)
		AddField(List, *It);
	for (UClass* Class : AllClasses)
		List.push_back({ Class->GetName(), *DescribeField(Class) });
	std::vector<std::string> Keywords;
	AddKeywords(Keywords);
	for (const std::string& Word : Keywords)
		List.push_back({ Word, "" });
	unguard;
}

// What the word at a place names: a local variable, or something of a class.
UField* FScriptWindow::FindMeaning(FScriptDocument& Document, const FTextPlace& Place, FScriptLocal& Local, UBOOL& bLocal)
{
	guard(FScriptWindow::FindMeaning);
	bLocal = 0;
	FTextPlace Start;
	const std::string Word = Document.Editor.GetWordAt(Place, &Start);
	if (Word.empty())
		return NULL;
	UBOOL bMember = 0;
	const FScriptType Type = TypeBefore(Document, Place, bMember);
	if (bMember)
	{
		UStruct* const Struct = Type.Struct ? Type.Struct : Type.Meta ? (UStruct*)UClass::StaticClass() : NULL;
		return Struct ? FindField<UField>(Struct, Word.c_str()) : NULL;
	}
	std::vector<FScriptLocal> Locals;
	FindLocals(Document.Editor.GetLines(), Document.GetParts(), Place.Line, Locals);
	for (const FScriptLocal& Candidate : Locals)
		if (IsSame(Candidate.Name, Word))
		{
			Local = Candidate;
			bLocal = 1;
			return NULL;
		}
	const std::string& Line = Document.Editor.GetLines()[Start.Line];
	const size_t Behind = Line.find_first_not_of(" \t", Start.Column + Word.size());
	if (!(Behind != std::string::npos && Line[Behind] == '('))
		if (UClass* const Class = FindObject<UClass>(ANY_PACKAGE, Word.c_str()))
			return Class;
	if (UField* const Field = FindField<UField>(Document.Class, Word.c_str()))
		return Field;
	if (UStruct* const Struct = FindStruct(Word))
		return Struct;
	// A value of an enumeration.
	const FName Name(Word.c_str(), FNAME_Find);
	if (Name != NAME_None)
		for (TObjectIterator<UEnum> It; It; ++It)
			if (It->Names.FindItemIndex(Name) != INDEX_NONE || It->GetFName() == Name)
				return *It;
	return NULL;
	unguard;
}

std::string FScriptWindow::Describe(FScriptDocument& Document, const FTextPlace& Place)
{
	guard(FScriptWindow::Describe);
	if (DescribeValue)
	{
		const std::string Value = DescribeValue(Document, Place);
		if (Value.size())
			return Value;
	}
	FScriptLocal Local;
	UBOOL bLocal = 0;
	UField* const Field = FindMeaning(Document, Place, Local, bLocal);
	if (bLocal)
		return Local.Type + (Local.Inner.size() ? "<" + Local.Inner + "> " : " ") + Local.Name;
	const std::string Word = Document.Editor.GetWordAt(Place);
	if (!Field || (IsKeyword(Word) && !Field->IsA(UFunction::StaticClass())))
		return "";
	std::string Text = *DescribeField(Field);
	if (Text.size() > 400)
		Text = Text.substr(0, 400) + "...";
	const UClass* const Owner = Field->IsA(UClass::StaticClass()) ? NULL : Field->GetOwnerClass();
	return Owner && Owner != Document.Class ? Text + "\nin " + Owner->GetName() : Text;
	unguard;
}

void FScriptWindow::GoToField(UField* Field)
{
	guard(FScriptWindow::GoToField);
	UClass* const Owner = Cast<UClass>(Field) ? (UClass*)Field : Field->GetOwnerClass();
	if (!Owner)
		return;
	Open(Owner);
	FScriptDocument* const Document = FindDocument(Owner);
	if (Field == Owner || !Document)
		return;
	UObject* const Within = Field->GetOuter();
	const std::string State = Within != Owner && Within->IsA(UState::StaticClass()) ? Within->GetName() : "";
	const std::string Name = Within != Owner && Within->GetClass() == UStruct::StaticClass() ? Within->GetName() : Field->GetName();
	for (const FScriptPart& Part : Document->GetParts())
		if (IsSame(Part.Name, Name) && IsSame(Part.State, State) && Part.Kind != PART_Class)
		{
			INT Line = Part.Line;
			// A variable of a structure.
			if (Name != Field->GetName())
				for (INT Number = Part.Line; Number <= Part.EndLine; ++Number)
					if (FTextEditor::FindIn(Document->Editor.GetLines()[Number], Field->GetName(), 0, false, true) != std::string::npos)
						Line = Number;
			const size_t Column = FTextEditor::FindIn(Document->Editor.GetLines()[Line], Field->GetName(), 0, false, true);
			Document->Editor.MoveTo(FTextPlace(Line, Column == std::string::npos ? 0 : (INT)Column));
			return;
		}
	unguard;
}

void FScriptWindow::GoToDeclaration(FScriptDocument& Document, const FTextPlace& Place)
{
	guard(FScriptWindow::GoToDeclaration);
	FScriptLocal Local;
	UBOOL bLocal = 0;
	const std::string Word = Document.Editor.GetWordAt(Place);
	UField* const Field = FindMeaning(Document, Place, Local, bLocal);
	Remember();
	if (bLocal)
		Document.Editor.MoveTo(FTextPlace(Local.Line, Local.Column));
	else if (Field)
		GoToField(Field);
	else
	{
		for (const FScriptPart& Part : Document.GetParts())
			if (IsSame(Part.Name, Word))
			{
				Document.Editor.MoveTo(FTextPlace(Part.Line, 0));
				return;
			}
		// The type in front of it is not known. Everything with this name then.
		std::vector<UField*> Fields;
		const FName Name(Word.c_str(), FNAME_Find);
		if (Word.size() && Name != NAME_None && !IsKeyword(Word))
			for (TObjectIterator<UField> It; It; ++It)
				if (It->GetFName() == Name && It->GetOwnerClass() && !Cast<UFunction>(It->GetOuter()) && Fields.size() < 200)
					Fields.push_back(*It);
		if (Fields.size() == 1)
			GoToField(Fields[0]);
		else if (Fields.size())
		{
			Found.clear();
			for (UField* const Candidate : Fields)
			{
				FString Path;
				FTextEditor Text;
				Text.SetText(LoadText(Candidate->GetOwnerClass(), Path));
				std::vector<FScriptPart> Parts;
				FindParts(Text.GetLines(), Parts);
				INT Line = 0;
				for (const FScriptPart& Part : Parts)
					if (IsSame(Part.Name, Word))
						Line = Part.Line;
				Found.push_back({ Candidate->GetOwnerClass(), Line, DescribeField(Candidate), 0 });
			}
			FoundTitle = FString::Printf(TEXT("%i declarations of %s"), (INT)Found.size(), Word.c_str());
			bShowFound = 1;
		}
	}
	unguard;
}

/*-----------------------------------------------------------------------------
	Search.
-----------------------------------------------------------------------------*/

void FScriptWindow::Remember()
{
	if (FScriptDocument* const Document = Current())
	{
		Visits.resize(VisitsDone);
		Visits.push_back({ Document->Class, Document->Editor.GetCursor() });
		VisitsDone = (INT)Visits.size();
	}
}

void FScriptWindow::Visit(INT Direction)
{
	FScriptDocument* const Document = Current();
	if (!Document || (Direction < 0 ? VisitsDone <= 0 : VisitsDone >= (INT)Visits.size() - 1))
		return;
	const FVisit Here = { Document->Class, Document->Editor.GetCursor() };
	if (VisitsDone == (INT)Visits.size())
		Visits.push_back(Here);
	else
		Visits[VisitsDone] = Here;
	VisitsDone += Direction;
	const FVisit There = Visits[VisitsDone];
	Open(There.Class);
	if (FScriptDocument* const Other = FindDocument(There.Class))
		Other->Editor.MoveTo(There.Place);
}

void FScriptWindow::FindNext(UBOOL bBack)
{
	if (FScriptDocument* const Document = Current())
		bFindProblem = *FindText && !Document->Editor.Find(FromUtf8(FindText), bCase != 0, bWord != 0, bBack != 0);
}

void FScriptWindow::FindEverywhere(const std::string& Text)
{
	guard(FScriptWindow::FindEverywhere);
	Found.clear();
	if (Text.empty())
		return;
	enum { MAX_FOUND = 3000 };
	INT Count = 0, Scripts = 0;
	for (UClass* Class : AllClasses)
	{
		GWarn->StatusUpdatef(&Class - &AllClasses[0], (INT)AllClasses.size(), TEXT("Searching"));
		const FScriptDocument* const Document = FindDocument(Class);
		FTextEditor Loaded;
		if (!Document)
		{
			FString Path;
			const std::string Whole = LoadText(Class, Path);
			if (FTextEditor::FindIn(Whole, Text, 0, bCase != 0, bWord != 0) == std::string::npos)
				continue;
			Loaded.SetText(Whole);
		}
		const std::vector<std::string>& Lines = Document ? Document->Editor.GetLines() : Loaded.GetLines();
		UBOOL bAny = 0;
		for (INT Line = 0; Line < (INT)Lines.size(); ++Line)
			if (FTextEditor::FindIn(Lines[Line], Text, 0, bCase != 0, bWord != 0) != std::string::npos)
			{
				bAny = 1;
				if (++Count <= MAX_FOUND)
				{
					const size_t First = Lines[Line].find_first_not_of(" \t");
					Found.push_back({ Class, Line, FString(ToUtf8(Lines[Line].substr(First, 300)).c_str()), 0 });
				}
			}
		Scripts += bAny;
	}
	FoundTitle = FString::Printf(TEXT("%i lines in %i scripts with \"%s\""), Count, Scripts, ToUtf8(Text).c_str());
	bShowFound = 1;
	unguard;
}

/*-----------------------------------------------------------------------------
	Keys.
-----------------------------------------------------------------------------*/

UBOOL FScriptWindow::Type(const char* Text)
{
	FScriptDocument* const Document = Current();
	if (!bActive || !Document || !Document->Editor.HasFocus())
		return 0;
	Document->Editor.Type(Text);
	return 1;
}

UBOOL FScriptWindow::Key(ImGuiKeyChord Keys)
{
	guard(FScriptWindow::Key);
	if (!bActive)
		return 0;
	FScriptDocument* const Document = Current();
	const auto OpenFind = [&](UBOOL bReplace)
	{
		if (Document && Document->Editor.HasSelection() && Document->Editor.GetCursor().Line >= 0)
		{
			const std::string Chosen = Document->Editor.GetSelection();
			if (Chosen.find('\n') == std::string::npos)
				appStrncpy(FindText, ToUtf8(Chosen).c_str(), ARRAY_COUNT(FindText));
		}
		bFindBar = bFindFocus = 1;
		bReplaceBar = bReplace;
	};
	switch (Keys)
	{
		case ImGuiMod_Ctrl | ImGuiKey_S:
			if (Document)
				Later([this, Document] { Save(*Document); });
			return 1;
		case ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_S:	Later([this] { SaveAll(); });		return 1;
		case ImGuiKey_F7:									Later([this] { Compile(0); });		return 1;
		case ImGuiMod_Ctrl | ImGuiKey_F7:					Later([this] { Compile(1); });		return 1;
		case ImGuiMod_Ctrl | ImGuiKey_F:					OpenFind(0);						return 1;
		case ImGuiMod_Ctrl | ImGuiKey_H:					OpenFind(1);						return 1;
		case ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_F:
		{
			std::string Text = Document && Document->Editor.HasSelection() ? Document->Editor.GetSelection() : Document ? Document->Editor.GetWordAt(Document->Editor.GetCursor()) : "";
			if (Text.find('\n') != std::string::npos)
				Text = "";
			if (Text.size())
				appStrncpy(FindText, ToUtf8(Text).c_str(), ARRAY_COUNT(FindText));
			bFindBar = bFindFocus = 1;
			if (Text.size())
				Later([this, Text] { FindEverywhere(Text); });
			return 1;
		}
		case ImGuiKey_F3:									FindNext(0);						return 1;
		case ImGuiMod_Shift | ImGuiKey_F3:					FindNext(1);						return 1;
		case ImGuiMod_Ctrl | ImGuiKey_G:
			if (Document)
				WantedLine = Document->Editor.GetCursor().Line + 1;
			bAskLine = 1;
			return 1;
		case ImGuiKey_F12:
			if (Document)
				Later([this, Document] { GoToDeclaration(*Document, Document->Editor.GetCursor()); });
			return 1;
		case ImGuiMod_Alt | ImGuiKey_LeftArrow:				Visit(-1);							return 1;
		case ImGuiMod_Alt | ImGuiKey_RightArrow:			Visit(1);							return 1;
		case ImGuiMod_Ctrl | ImGuiKey_N:					NewClass(Document ? Document->Class : NULL);	return 1;
		case ImGuiMod_Ctrl | ImGuiKey_O:
			bFileDialog = 1;
			FileDialog.Open(TEXT("Open Script"), TEXT("../"), TEXT("uc"), 0);
			return 1;
		case ImGuiMod_Ctrl | ImGuiKey_W:
			if (Document)
				Later([this, Document] { if (Document->IsUnsaved()) Closing = Document; else Close(Document); });
			return 1;
		case ImGuiMod_Ctrl | ImGuiKey_PageUp: case ImGuiMod_Ctrl | ImGuiKey_PageDown:
			if (Documents.size())
				WantedDocument = Documents[(CurrentDocument + (Keys == (ImGuiMod_Ctrl | ImGuiKey_PageUp) ? Documents.size() - 1 : 1)) % Documents.size()].get();
			return 1;
	}
	if (Document && Document->Editor.HasFocus())
	{
		if (Keys == ImGuiKey_Escape && bFindBar)
			bFindBar = 0;
		else if (Document->Editor.Key(Keys))
			return 1;
	}
	else if (Keys == ImGuiKey_Escape && bFindBar)
	{
		bFindBar = 0;
		if (Document)
			Document->Editor.Focus();
	}
	else if (Document && !ImGui::GetIO().WantTextInput && (Keys == (ImGuiMod_Ctrl | ImGuiKey_Z) || Keys == (ImGuiMod_Ctrl | ImGuiKey_Y)))
		Document->Editor.Key(Keys);
	const INT Plain = Keys & ~ImGuiMod_Mask_;
	return !(Plain >= ImGuiKey_F1 && Plain <= ImGuiKey_F12);			// Nothing here is for the map.
	unguard;
}

/*-----------------------------------------------------------------------------
	The window.
-----------------------------------------------------------------------------*/

void FScriptWindow::ReadClasses()
{
	INT Count = 0;
	for (TObjectIterator<UClass> It; It; ++It)
		++Count;
	if (Count == KnownClasses)
		return;
	KnownClasses = Count;
	Children.clear();
	AllClasses.clear();
	for (TObjectIterator<UClass> It; It; ++It)
	{
		AllClasses.push_back(*It);
		Children[It->GetSuperClass()].push_back(*It);
	}
	const auto Before = [](UClass* A, UClass* B) { return appStricmp(A->GetName(), B->GetName()) < 0; };
	std::sort(AllClasses.begin(), AllClasses.end(), Before);
	for (auto& List : Children)
		std::sort(List.second.begin(), List.second.end(), Before);
}

void FScriptWindow::ShowClassMenu(UClass* Class)
{
	if (!ImGui::BeginPopupContextItem())
		return;
	if (ImGui::MenuItem("Edit Script"))
		Later([this, Class] { Open(Class); });
	if (ImGui::MenuItem("Default Properties") && ShowDefaults)
		Later([this, Class] { ShowDefaults(Class); });
	if (ImGui::MenuItem("New Class From This..."))
		NewClass(Class);
	ImGui::Separator();
	if (ImGui::MenuItem("Make It the Current Class"))
		GUnrealEd->CurrentClass = Class;
	if (ImGui::MenuItem("Copy the Name"))
		ImGui::SetClipboardText(Class->GetPathName());
	ImGui::EndPopup();
}

void FScriptWindow::ShowClass(UClass* Class)
{
	const auto Found = Children.find(Class);
	const bool bLeaf = Found == Children.end();
	if (Revealed && Revealed != Class && Revealed->IsChildOf(Class))
		ImGui::SetNextItemOpen(true);
	const FScriptDocument* const Document = Current();
	const bool bNode = ImGui::TreeNodeEx((void*)Class, ImGuiTreeNodeFlags_SpanAvailWidth | (bLeaf ? ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen : ImGuiTreeNodeFlags_OpenOnArrow)
		| (Document && Document->Class == Class ? ImGuiTreeNodeFlags_Selected : 0), "%s", Class->GetName());
	if (Revealed == Class)
	{
		ImGui::SetScrollHereY(0.3f);
		Revealed = NULL;
	}
	if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen())
		Later([this, Class] { Open(Class); });
	ShowClassMenu(Class);
	if (!bNode || bLeaf)
		return;
	for (UClass* const Child : Found->second)
		ShowClass(Child);
	ImGui::TreePop();
}

void FScriptWindow::ShowClasses()
{
	guard(FScriptWindow::ShowClasses);
	ClassFilter.Draw("##classes", -ImGui::GetFrameHeight() - ImGui::GetStyle().ItemSpacing.x);
	ImGui::SetItemTooltip("Shows only classes with this in their names");
	ImGui::SameLine();
	if (ImGui::Button(ICON_Hierarchy) && Current())
	{
		ClassFilter.Clear();
		Revealed = Current()->Class;
	}
	ImGui::SetItemTooltip("Show the open class in the tree");
	if (ImGui::BeginChild("##tree", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar))
	{
		if (!ClassFilter.IsActive())
		{
			ImGui::SetNextItemOpen(true, ImGuiCond_Once);
			ShowClass(UObject::StaticClass());
		}
		else
		{
			std::vector<UClass*> Shown;
			for (UClass* const Class : AllClasses)
				if (ClassFilter.PassFilter(Class->GetName()))
					Shown.push_back(Class);
			ImGuiListClipper Clipper;
			Clipper.Begin((INT)Shown.size());
			while (Clipper.Step())
				for (INT Index = Clipper.DisplayStart; Index < Clipper.DisplayEnd; ++Index)
				{
					UClass* const Class = Shown[Index];
					ImGui::PushID(Class);
					if (ImGui::Selectable(Class->GetName()))
						Later([this, Class] { Open(Class); });
					ImGui::SetItemTooltip("%s.%s extends %s", Class->GetOuter()->GetName(), Class->GetName(), Class->GetSuperClass() ? Class->GetSuperClass()->GetName() : "nothing");
					ShowClassMenu(Class);
					ImGui::PopID();
				}
		}
	}
	ImGui::EndChild();
	unguard;
}

void FScriptWindow::ShowMembers()
{
	guard(FScriptWindow::ShowMembers);
	MemberFilter.Draw("##members", -1.f);
	ImGui::SetItemTooltip("Shows only parts of the script with this in their names");
	FScriptDocument* const Document = Current();
	if (ImGui::BeginChild("##parts", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar) && Document)
	{
		const INT Here = Document->Editor.GetCursor().Line;
		const std::vector<FScriptPart>& Parts = Document->GetParts();
		for (size_t Index = 0; Index < Parts.size(); ++Index)
		{
			const FScriptPart& Part = Parts[Index];
			if (Part.Kind == PART_Class || !MemberFilter.PassFilter(Part.Name.c_str()))
				continue;
			static const char* const Icons[] = { ICON_Classes, ICON_Variable, ICON_Pin, ICON_List, ICON_Box, ICON_Function, ICON_Circle, ICON_Table, ICON_Refresh };
			const bool bInside = Here >= Part.Line && Here <= Part.EndLine && Part.Kind != PART_Variable;
			ImGui::PushID((INT)Index);
			if (Part.State.size())
				ImGui::Indent();
			if (ImGui::Selectable((std::string(Icons[Part.Kind]) + "  " + Part.Name).c_str(), bInside))
			{
				Remember();
				Document->Editor.MoveTo(FTextPlace(Part.Line, 0));
				Document->Editor.Focus();
			}
			if (Part.State.size())
				ImGui::Unindent();
			ImGui::SetItemTooltip("%s", Part.Text.substr(0, 400).c_str());
			ImGui::PopID();
		}
	}
	ImGui::EndChild();
	unguard;
}

void FScriptWindow::ShowBar()
{
	guard(FScriptWindow::ShowBar);
	FScriptDocument* const Document = Current();
	const auto Button = [](const char* Icon, const char* Hint, bool bEnabled = true)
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
	UBOOL bUncompiled = 0;
	for (const auto& Open : Documents)
		bUncompiled |= Open->IsUncompiled();
	if (Button(ICON_New, "New Class (Ctrl+N)"))
		NewClass(Document ? Document->Class : NULL);
	if (Button(ICON_Open, "Open a .uc File (Ctrl+O)"))
	{
		bFileDialog = 1;
		FileDialog.Open(TEXT("Open Script"), TEXT("../"), TEXT("uc"), 0);
	}
	if (Button(ICON_Save, "Save the Script (Ctrl+S), all with Ctrl+Shift+S", Document && Document->IsUnsaved()))
		Later([this, Document] { Save(*Document); });
	Gap();
	if (Button(ICON_Undo, "Undo (Ctrl+Z)", Document && Document->Editor.CanUndo()))
		Document->Editor.Undo();
	if (Button(ICON_Redo, "Redo (Ctrl+Y)", Document && Document->Editor.CanRedo()))
		Document->Editor.Redo();
	Gap();
	if (Button(ICON_Hammer, "Compile What Has Changed (F7), all open ones with Ctrl+F7", bUncompiled != 0))
		Later([this] { Compile(0); });
	if (Button(ICON_Box, "Save the Compiled Packages", ChangedPackages.Num() > 0))
		Later([this] { SavePackages(); });
	Gap();
	if (Button(ICON_Left, "Back to Where the Cursor Was (Alt+Left)", VisitsDone > 0))
		Visit(-1);
	if (Button(ICON_Right, "Forward (Alt+Right)", VisitsDone < (INT)Visits.size() - 1))
		Visit(1);
	Gap();
	if (Button(ICON_Find, "Find (Ctrl+F), in all scripts with Ctrl+Shift+F"))
		bFindBar = bFindFocus = 1;
	if (Button(ICON_Replace, "Replace (Ctrl+H)", Document && !Document->Editor.bReadOnly))
		bFindBar = bFindFocus = bReplaceBar = 1;
	if (Button(ICON_Bookmark, "Bookmark (Ctrl+F2), to the next one with F2", Document != NULL))
		Document->Editor.Key(ImGuiMod_Ctrl | ImGuiKey_F2);
	if (Button(ICON_List, "Results of the Compiler and of Searches"))
		bShowFound = !bShowFound;
	if (Document)
	{
		Gap();
		ImGui::AlignTextToFramePadding();
		if (Document->Editor.bReadOnly)
			ImGui::TextDisabled("Only a description: there is no script");
		else
			ImGui::TextDisabled("%s", Document->Path.Len() ? *Document->Path : "From the package");
	}
	else
		ImGui::NewLine();
	unguard;
}

void FScriptWindow::ShowFindBar(FScriptDocument& Document)
{
	guard(FScriptWindow::ShowFindBar);
	const FLOAT Width = ImGui::GetFontSize() * 17.f;
	const auto Switch = [](const char* Label, const char* Hint, UBOOL& bValue)
	{
		ImGui::SameLine();
		bool bOn = bValue != 0;
		ImGui::Checkbox(Label, &bOn);
		ImGui::SetItemTooltip("%s", Hint);
		const UBOOL bChanged = bValue != (UBOOL)bOn;
		bValue = bOn;
		return bChanged;
	};
	ImGui::SetNextItemWidth(Width);
	if (bFindFocus)
		ImGui::SetKeyboardFocusHere();
	bFindFocus = 0;
	if (bFindProblem)
		ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.f, 0.42f, 0.36f, 1.f));
	const bool bEnter = ImGui::InputTextWithHint("##find", "Find", FindText, sizeof(FindText), ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
	if (bFindProblem)
		ImGui::PopStyleColor();
	if (bEnter)
	{
		FindNext(ImGui::GetIO().KeyShift);
		bFindFocus = 1;
	}
	else if (ImGui::IsItemEdited())
		bFindProblem = *FindText && !Document.Editor.Find(FromUtf8(FindText), bCase != 0, bWord != 0, false, true);
	if (Switch("Case", "Capital letters are others than small ones", bCase) | Switch("Word", "Only whole words", bWord))
		bFindProblem = 0;
	ImGui::SameLine();
	if (ImGui::Button(ICON_Left "##previous"))
		FindNext(1);
	ImGui::SetItemTooltip("Previous (Shift+F3)");
	ImGui::SameLine();
	if (ImGui::Button(ICON_Right "##next"))
		FindNext(0);
	ImGui::SetItemTooltip("Next (F3)");
	ImGui::SameLine();
	if (ImGui::Button("In All Scripts"))
		Later([this] { FindEverywhere(FromUtf8(FindText)); });
	ImGui::SetItemTooltip("Ctrl+Shift+F");
	ImGui::SameLine();
	if (ImGui::Button(ICON_Close "##close"))
		bFindBar = 0;
	if (!bReplaceBar || Document.Editor.bReadOnly)
		return;
	ImGui::SetNextItemWidth(Width);
	ImGui::InputTextWithHint("##replace", "Replace with", ReplaceText, sizeof(ReplaceText));
	ImGui::SameLine();
	if (ImGui::Button("Replace"))
	{
		// The first press only shows what will go.
		const std::string Chosen = Document.Editor.GetSelection(), Text = FromUtf8(FindText);
		if (Chosen.size() == Text.size() && FTextEditor::FindIn(Chosen, Text, 0, bCase != 0, false) == 0)
			Document.Editor.Insert(FromUtf8(ReplaceText));
		FindNext(0);
	}
	ImGui::SameLine();
	if (ImGui::Button("Replace All"))
	{
		const INT Count = Document.Editor.ReplaceAll(FromUtf8(FindText), FromUtf8(ReplaceText), bCase != 0, bWord != 0);
		Found.clear();
		FoundTitle = FString::Printf(TEXT("Replaced %i times"), Count);
		bShowFound = 1;
	}
	unguard;
}

void FScriptWindow::ShowFound()
{
	guard(FScriptWindow::ShowFound);
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted(FoundTitle.Len() ? *FoundTitle : "Nothing yet");
	ImGui::SameLine(ImGui::GetContentRegionMax().x - ImGui::GetFrameHeight());
	if (ImGui::Button(ICON_Close "##found"))
		bShowFound = 0;
	if (ImGui::BeginTable("##found", 3, ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable))
	{
		ImGui::TableSetupColumn("Class", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 14.f);
		ImGui::TableSetupColumn("Line", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 3.f);
		ImGui::TableSetupColumn("Text");
		ImGuiListClipper Clipper;
		Clipper.Begin((INT)Found.size());
		while (Clipper.Step())
			for (INT Index = Clipper.DisplayStart; Index < Clipper.DisplayEnd; ++Index)
			{
				const FFound& Entry = Found[Index];
				ImGui::PushID(Index);
				ImGui::TableNextRow();
				ImGui::TableNextColumn();
				if (ImGui::Selectable(Entry.Class ? Entry.Class->GetName() : "", false, ImGuiSelectableFlags_SpanAllColumns) && Entry.Class)
				{
					Remember();
					Later([this, Class = Entry.Class, Line = Entry.Line] { Open(Class, Line); });
				}
				ImGui::TableNextColumn();
				if (Entry.Line >= 0)
					ImGui::Text("%i", Entry.Line + 1);
				ImGui::TableNextColumn();
				if (Entry.bError)
					ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.f, 0.42f, 0.36f, 1.f));
				ImGui::TextUnformatted(*Entry.Text);
				if (Entry.bError)
					ImGui::PopStyleColor();
				ImGui::PopID();
			}
		ImGui::EndTable();
	}
	unguard;
}

void FScriptWindow::ShowDocuments()
{
	guard(FScriptWindow::ShowDocuments);
	if (!ImGui::BeginTabBar("##documents", ImGuiTabBarFlags_Reorderable | ImGuiTabBarFlags_AutoSelectNewTabs | ImGuiTabBarFlags_TabListPopupButton | ImGuiTabBarFlags_FittingPolicyScroll))
		return;
	FScriptDocument* const Wanted = WantedDocument;
	WantedDocument = NULL;
	for (INT Index = 0; Index < (INT)Documents.size(); ++Index)
	{
		FScriptDocument& Document = *Documents[Index];
		bool bStays = true;
		const FString Title = FString(Document.Class->GetName()) + (Document.IsUncompiled() ? TEXT("*") : TEXT("")) + TEXT("###") + Document.Class->GetPathName();
		if (ImGui::BeginTabItem(*Title, &bStays, (Wanted == &Document ? ImGuiTabItemFlags_SetSelected : 0) | (Document.IsUnsaved() ? ImGuiTabItemFlags_UnsavedDocument : 0)))
		{
			if (!Wanted || Wanted == &Document)
				CurrentDocument = Index;
			const FLOAT Found = bShowFound ? ImGui::GetFontSize() * 13.f : 0.f;
			if (ImGui::BeginChild("##document", ImVec2(0, -Found)))
			{
				if (bFindBar)
					ShowFindBar(Document);
				const FLOAT Status = ImGui::GetTextLineHeightWithSpacing();
				Document.Editor.Show("##editor", ImVec2(0, -Status), GCodeFont, ImGui::GetStyle().FontSizeBase);
				const FTextPlace Place = Document.Editor.GetCursor();
				std::string Where;
				for (const FScriptPart& Part : Document.GetParts())
					if (Place.Line >= Part.Line && Place.Line <= Part.EndLine && (Part.Kind == PART_Function || Part.Kind == PART_State))
						Where = (Part.State.size() ? Part.State + "." : std::string()) + Part.Name;
				ImGui::TextDisabled("Line %i, column %i", Place.Line + 1, Place.Column + 1);
				ImGui::SameLine(0.f, ImGui::GetFontSize() * 2.f);
				ImGui::TextDisabled("%s", Where.c_str());
			}
			ImGui::EndChild();
			ImGui::EndTabItem();
		}
		if (!bStays)
			Later([this, Gone = &Document] { if (Gone->IsUnsaved()) Closing = Gone; else Close(Gone); });
	}
	ImGui::EndTabBar();
	if (Documents.empty())
		ImGui::TextDisabled("Choose a class at the left");
	if (bShowFound)
		ShowFound();
	unguard;
}

void FScriptWindow::NewClass(UClass* Parent)
{
	appStrncpy(NewParent, Parent ? Parent->GetName() : TEXT("Actor"), ARRAY_COUNT(NewParent));
	appSprintf(NewName, TEXT("My%s"), *FString(NewParent).Left(50));
	NewProblem = TEXT("");
	bAskNew = 1;
	bOpen = 1;
}

void FScriptWindow::ShowQuestions()
{
	guard(FScriptWindow::ShowQuestions);
	const ImVec2 Button(ImGui::GetFontSize() * 7.f, 0), Middle = ImGui::GetMainViewport()->GetCenter();
	const ImGuiWindowFlags Flags = ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings;
	const auto Begin = [&](const char* Title, UBOOL bNow)
	{
		if (bNow && !ImGui::IsPopupOpen(Title))
			ImGui::OpenPopup(Title);
		ImGui::SetNextWindowPos(Middle, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
		return ImGui::BeginPopupModal(Title, NULL, Flags);
	};
	const auto Cancelled = [&]
	{
		ImGui::SameLine();
		return ImGui::Button("Cancel", Button) || ImGui::IsKeyPressed(ImGuiKey_Escape, false);
	};

	if (Begin("New Class", bAskNew))
	{
		const FLOAT Width = ImGui::GetFontSize() * 18.f;
		const auto Field = [&](const char* Label, char* Text, INT Size)
		{
			ImGui::AlignTextToFramePadding();
			ImGui::TextUnformatted(Label);
			ImGui::SameLine(ImGui::GetFontSize() * 6.f);
			ImGui::SetNextItemWidth(Width);
			return ImGui::InputText(*(FString(TEXT("##")) + Label), Text, Size, ImGuiInputTextFlags_EnterReturnsTrue);
		};
		UBOOL bCreate = Field("Name", NewName, sizeof(NewName));
		if (ImGui::IsWindowAppearing())
			ImGui::SetKeyboardFocusHere(-1);
		bCreate |= Field("Extends", NewParent, sizeof(NewParent));
		bCreate |= Field("Package", NewPackage, sizeof(NewPackage));
		if (NewProblem.Len())
			ImGui::TextColored(ImVec4(1.f, 0.42f, 0.36f, 1.f), "%s", *NewProblem);
		ImGui::Spacing();
		bCreate |= ImGui::Button("Create", Button);
		if (bCreate)
		{
			const auto IsName = [](const char* Text)
			{
				const char* Place = Text;
				while (IsWordChar(*Place))
					++Place;
				return *Text && !*Place && !(*Text >= '0' && *Text <= '9');
			};
			UClass* const Parent = FindObject<UClass>(ANY_PACKAGE, NewParent);
			if (!IsName(NewName) || !IsName(NewPackage))
				NewProblem = TEXT("Names are letters, digits and _, with a letter first");
			else if (!Parent)
				NewProblem = TEXT("There is no class to extend with this name");
			else if (FindObject<UClass>(ANY_PACKAGE, NewName))
				NewProblem = TEXT("There is a class with this name already");
			else
			{
				bAskNew = 0;
				ImGui::CloseCurrentPopup();
				Later([this, Parent]
				{
					UClass* const Class = NewScriptClass(NewPackage, NewName, Parent);
					if (!Class)
						return;
					KnownClasses = 0;
					Open(Class);
					FScriptDocument* const Document = FindDocument(Class);
					Document->Editor.bReadOnly = 0;
					Document->Editor.SelectAll();
					Document->Editor.Insert(*FString::Printf(TEXT("class %s extends %s%s;\n\n\ndefaultproperties\n{\n}\n"), NewName, Parent->GetName(),
						Parent->IsChildOf(AActor::StaticClass()) && Parent->ClassFlags & CLASS_Placeable ? TEXT("\n\tplaceable") : TEXT("")));
					Document->Editor.MoveTo(FTextPlace(Parent->ClassFlags & CLASS_Placeable ? 3 : 2, 0));
				});
			}
		}
		if (Cancelled())
		{
			bAskNew = 0;
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
	}

	if (Begin("Go to Line", bAskLine))
	{
		bAskLine = 0;
		if (ImGui::IsWindowAppearing())
			ImGui::SetKeyboardFocusHere();
		ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10.f);
		const bool bGo = ImGui::InputInt("##line", &WantedLine, 0, 0, ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
		if (bGo && Current())
		{
			Remember();
			Current()->Editor.MoveTo(FTextPlace(WantedLine - 1, 0));
			Current()->Editor.Focus();
		}
		if (bGo || ImGui::IsKeyPressed(ImGuiKey_Escape, false))
			ImGui::CloseCurrentPopup();
		ImGui::EndPopup();
	}

	if (Begin("Close the script?", Closing != NULL) && Closing)
	{
		ImGui::Text("%s has changes that are not saved.", Closing->Class->GetName());
		ImGui::Spacing();
		FScriptDocument* const Document = Closing;
		const UBOOL bSave = ImGui::Button("Save", Button);
		ImGui::SameLine();
		const UBOOL bDiscard = ImGui::Button("Discard", Button);
		if (Cancelled() || bSave || bDiscard)
		{
			Closing = NULL;
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
		if (bSave)
			Later([this, Document] { if (Save(*Document)) Close(Document); });
		else if (bDiscard)
			Later([this, Document] { Close(Document); });
	}

	if (Begin("Save a package of the game?", AskedPackage != NULL) && AskedPackage)
	{
		ImGui::Text("%s belongs to the game. Who has changed it cannot play over the network with others,\nand its other classes have no scripts in it. Better extend the class in a package of your own.", AskedPackage->GetName());
		ImGui::Spacing();
		UPackage* const Package = AskedPackage;
		const UBOOL bSave = ImGui::Button("Save Anyway", Button);
		if (Cancelled() || bSave)
		{
			AskedPackage = NULL;
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
		if (bSave)
			Later([Package] { SaveScriptPackage(Package); });
	}

	if (bFileDialog)
	{
		FString Path;
		const FFileDialog::EResult Result = FileDialog.Show(Path);
		if (Result != FFileDialog::Nothing)
			bFileDialog = 0;
		if (Result == FFileDialog::Chosen)
			Later([this, Path] { OpenFile(Path); });
	}
	unguard;
}

void FScriptWindow::Show()
{
	guard(FScriptWindow::Show);
	for (const auto& Document : Documents)
		GTools.Kept.AddItem(Document->Class);
	bActive = 0;
	if (!bOpen)
		return;
	ReadClasses();
	const FLOAT Letter = ImGui::GetFontSize();
	// Above the debugger.
	const ImGuiViewport* const Area = ImGui::GetMainViewport();
	ImGui::SetNextWindowSize(ImVec2(Letter * 84.f, Min(Letter * 50.f, Area->WorkSize.y - Letter * 22.f)), ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowPos(ImVec2(Area->WorkPos.x + Area->WorkSize.x * 0.5f, Area->WorkPos.y + Letter), ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.f));
	if (bWantsFocus && !(Current() && WantedDocument))
		ImGui::SetNextWindowFocus();
	bWantsFocus = 0;
	bool bStays = true;
	if (ImGui::Begin("Scripts", &bStays, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))
	{
		bActive = ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows | ImGuiFocusedFlags_NoPopupHierarchy);
		ShowBar();
		if (ListWidth <= 0.f)
			ListWidth = Letter * 17.f;
		if (ImGui::BeginChild("##lists", ImVec2(ListWidth, 0), ImGuiChildFlags_ResizeX))
		{
			if (ImGui::BeginChild("##classes", ImVec2(0, ImGui::GetContentRegionAvail().y * TreeShare), ImGuiChildFlags_ResizeY))
				ShowClasses();
			ImGui::EndChild();
			if (ImGui::BeginChild("##members"))
				ShowMembers();
			ImGui::EndChild();
		}
		ImGui::EndChild();
		ImGui::SameLine();
		if (ImGui::BeginChild("##texts"))
			ShowDocuments();
		ImGui::EndChild();
		ShowQuestions();
	}
	ImGui::End();
	bOpen = bStays;
	unguard;
}
