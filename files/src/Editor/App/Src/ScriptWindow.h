// The window with the scripts: the tree of all classes, a tab for each open one, search and what the compiler says.
#pragma once

#include <memory>

#include "FileDialog.h"
#include "ScriptTools.h"
#include "TextEditor.h"

struct FScriptDocument
{
	UClass*					Class = NULL;
	FTextEditor				Editor;
	FString					Path;					// Empty if there is only a description.
	INT						SavedRevision = 0;
	INT						CompiledRevision = 0;
	std::string				CompiledText;
	UBOOL					bUtf8 = 0;				// The file had letters in it.
	std::vector<FScriptPart>	Parts;
	INT						PartsRevision = 0;

	UBOOL IsUnsaved() const			{ return Editor.GetRevision() != SavedRevision; }
	UBOOL IsUncompiled() const		{ return Editor.GetRevision() != CompiledRevision; }
	const std::vector<FScriptPart>& GetParts();
};

// The type of an expression in a script.
struct FScriptType
{
	UStruct*	Struct = NULL;		// The class of an object, or a structure.
	UClass*		Meta = NULL;		// The expression is a class itself: this one or one that extends it.
	UProperty*	Item = NULL;		// Of an array.
	UBOOL		bArray = 0;
};

class FScriptWindow
{
public:
	UBOOL	bOpen = 0;

	// What it asks of the window of the editor.
	std::function<void(std::function<void()> Task)>	Later;
	std::function<void(UClass* Class)>				ShowDefaults;
	std::function<UBOOL(std::function<UBOOL()> Task)>	WithoutMap;		// Puts the map away while the task runs.

	void LoadSettings();
	void SaveSettings() const;
	void Open(UClass* Class, INT Line = -1);
	void Show();
	UBOOL Key(ImGuiKeyChord Keys);				// Gives 1 if the key was for the scripts.
	UBOOL Type(const char* Text);
	UBOOL IsActive() const						{ return bActive; }

	UBOOL HasUnsaved() const;
	UBOOL SaveAll();
	UBOOL Compile(UBOOL bAll);					// All that are open and changed, or all that are open.
	void NewClass(UClass* Parent);

	// For the debugger.
	FScriptDocument* FindDocument(const UClass* Class);
	FScriptDocument* Current()					{ return Documents.empty() || CurrentDocument >= (INT)Documents.size() ? NULL : Documents[CurrentDocument].get(); }
	void ForEachDocument(const std::function<void(FScriptDocument& Document)>& Task)	{ for (const auto& Document : Documents) Task(*Document); }
	std::string GetCompiledText(UClass* Class);	// That its code is of. Empty if there is none.
	UBOOL PrepareToRun();						// Compiles and saves what the game needs. Gives 0 if that fails.
	std::function<void(FScriptDocument& Document, INT Line)>	ClickMargin;
	std::function<void(FScriptDocument& Document)>				Opened;
	std::function<std::string(FScriptDocument& Document, const FTextPlace& Place)>	DescribeValue;

private:
	struct FFound
	{
		UClass*		Class;
		INT			Line;
		FString		Text;
		UBOOL		bError;
	};
	struct FVisit
	{
		UClass*		Class;
		FTextPlace	Place;
	};

	std::vector<std::unique_ptr<FScriptDocument>>	Documents;
	INT							CurrentDocument = 0;
	FScriptDocument*			WantedDocument = NULL;	// Comes to the front.
	UBOOL						bActive = 0, bWantsFocus = 0;

	// The tree.
	std::map<UClass*, std::vector<UClass*>>	Children;
	std::vector<UClass*>		AllClasses;
	INT							KnownClasses = 0;
	ImGuiTextFilter				ClassFilter, MemberFilter;
	UClass*						Revealed = NULL;
	FLOAT						ListWidth = 0.f, TreeShare = 0.55f;

	// Search.
	char						FindText[256] = "", ReplaceText[256] = "";
	UBOOL						bFindBar = 0, bReplaceBar = 0, bFindFocus = 0, bCase = 0, bWord = 0, bFindProblem = 0;
	UBOOL						bAskLine = 0;
	INT							WantedLine = 1;

	// Results.
	std::vector<FFound>			Found;
	FString						FoundTitle;
	UBOOL						bShowFound = 0;

	std::vector<FVisit>			Visits;
	INT							VisitsDone = 0;			// How many lie behind.

	FScriptDocument*			Closing = NULL;
	FFileDialog					FileDialog;
	UBOOL						bFileDialog = 0;
	char						NewName[64] = "", NewPackage[64] = "", NewParent[64] = "";
	UBOOL						bAskNew = 0;
	FString						NewProblem;
	TArray<UPackage*>			ChangedPackages;
	UPackage*					AskedPackage = NULL;

	void ReadClasses();
	void ShowBar();
	void ShowClasses();
	void ShowClass(UClass* Class);
	void ShowClassMenu(UClass* Class);
	void ShowMembers();
	void ShowDocuments();
	void ShowFindBar(FScriptDocument& Document);
	void ShowFound();
	void ShowQuestions();
	UBOOL Save(FScriptDocument& Document);
	void SavePackages();
	void OpenFile(const FString& Path);
	void Close(FScriptDocument* Document);
	void Remember();
	void Visit(INT Direction);
	void FindNext(UBOOL bBack);
	void FindEverywhere(const std::string& Text);
	void Update(FScriptDocument& Document);
	static std::string LoadText(UClass* Class, FString& Path, UBOOL* bUtf8 = NULL);

	// What the words mean.
	FScriptType TypeOf(const UProperty* Property) const;
	FScriptType TypeNamed(const std::string& Name, const std::string& Inner) const;
	FScriptType TypeBefore(FScriptDocument& Document, const FTextPlace& Place, UBOOL& bMember);
	UField* FindMeaning(FScriptDocument& Document, const FTextPlace& Place, FScriptLocal& Local, UBOOL& bLocal);
	void FindCompletions(FScriptDocument& Document, std::vector<FCompletion>& List);
	std::string Describe(FScriptDocument& Document, const FTextPlace& Place);
	void GoToDeclaration(FScriptDocument& Document, const FTextPlace& Place);
	void GoToField(UField* Field);
};
