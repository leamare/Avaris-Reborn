// The scripts of classes for the windows of the editor.
#include "ScriptTools.h"
#include "TypeNames.h"

#include <algorithm>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <stdlib.h>

// OldEditor.cpp.
EDITOR_API void SetScriptFolders(const TArray<FString>& Folders);
EDITOR_API UBOOL SetScript(UClass* Class, const FString& Text, FFeedbackContext* Warn);
EDITOR_API UBOOL CompileScript(UClass* Class, FFeedbackContext* Warn, FTransactionBase* Transaction, UBOOL Subclasses,
	const std::function<void(UStruct*, INT, INT)>* Statement = NULL);

/*-----------------------------------------------------------------------------
	Files.
-----------------------------------------------------------------------------*/

static FString ClassesFolder(const TCHAR* Package)
{
	return FString(TEXT("..")) * Package * TEXT("Classes");
}

// Folders with sources of packages that are not beside the game.
static void FindScriptFolders(TArray<FString>& Folders)
{
	GConfig->GetArray(TEXT("AvarisEditor"), TEXT("ScriptFolders"), Folders);
	// What run.sh takes the content from has the scripts of the game as well.
	if (const char* const Content = getenv("AVARIS_ASSETS_DIR"))
		if (*Content)
			new(Folders) FString(appFromAnsi(Content));
}

UBOOL FindScriptFile(const TCHAR* Package, const TCHAR* Class, FString& Path)
{
	guard(FindScriptFile);
	const FString File = FString(Class) + TEXT(".uc");
	TArray<FString> Folders, Others;
	Folders.AddItem(appPackageSource(Package));
	Folders.AddItem(FString(TEXT("..")) * Package);
	FindScriptFolders(Others);
	for (INT Index = 0; Index < Others.Num(); ++Index)
		Folders.AddItem(Others(Index) * Package);
	for (INT Index = 0; Index < Folders.Num(); ++Index)
	{
		Path = Folders(Index) * TEXT("Classes") * File;
		if (GFileManager->Exists(*Path))
			return 1;
	}
	Path = TEXT("");
	return 0;
	unguard;
}

FString ScriptFileToWrite(const TCHAR* Package, const TCHAR* Class)
{
	return ClassesFolder(Package) * Class + TEXT(".uc");
}

/*-----------------------------------------------------------------------------
	Declarations.
-----------------------------------------------------------------------------*/

struct FFlagWord
{
	DWORD			Flag;
	const TCHAR*	Word;
};

static FString WordsOf(DWORD Flags, const FFlagWord* Words, INT Count)
{
	FString Result;
	for (INT Index = 0; Index < Count; ++Index)
		if (Flags & Words[Index].Flag)
			Result = Result + Words[Index].Word + TEXT(" ");
	return Result;
}

static FString DescribeVariable(const UProperty* Property)
{
	static const FFlagWord Words[] =
	{
		{ CPF_Const, TEXT("const") }, { CPF_Input, TEXT("input") }, { CPF_Native, TEXT("native") }, { CPF_Transient, TEXT("transient") },
		{ CPF_Config, TEXT("config") }, { CPF_GlobalConfig, TEXT("globalconfig") }, { CPF_Localized, TEXT("localized") }, { CPF_Travel, TEXT("travel") },
		{ CPF_Deprecated, TEXT("deprecated") }, { (DWORD)CPF_Automated, TEXT("automated") }, { CPF_ExportObject, TEXT("export") }, { CPF_EditConst, TEXT("editconst") },
		{ CPF_EditInline, TEXT("editinline") }, { CPF_EditInlineUse, TEXT("editinlineuse") }, { CPF_EditInlineNotify, TEXT("editinlinenotify") },
	};
	FString Result = TEXT("var");
	if (Property->PropertyFlags & CPF_Edit)
		Result += Property->Category != NAME_None && Property->GetOwnerClass() && Property->Category != Property->GetOwnerClass()->GetFName()
			? FString::Printf(TEXT("(%s)"), *Property->Category) : FString(TEXT("()"));
	Result = Result + TEXT(" ") + WordsOf(Property->PropertyFlags & ~(Property->PropertyFlags & CPF_GlobalConfig ? CPF_Config : 0), Words, ARRAY_COUNT(Words));
	Result = Result + DescribeType(Property) + TEXT(" ") + Property->GetName();
	return Property->ArrayDim > 1 ? Result + FString::Printf(TEXT("[%i]"), Property->ArrayDim) : Result;
}

static FString DescribeFunction(const UFunction* Function)
{
	static const FFlagWord Words[] =
	{
		{ FUNC_Native, TEXT("native") }, { FUNC_Private, TEXT("private") }, { FUNC_Protected, TEXT("protected") }, { FUNC_Final, TEXT("final") },
		{ FUNC_Static, TEXT("static") }, { FUNC_Latent, TEXT("latent") }, { FUNC_Iterator, TEXT("iterator") }, { FUNC_Singular, TEXT("singular") },
		{ FUNC_Simulated, TEXT("simulated") }, { FUNC_Exec, TEXT("exec") },
	};
	FString Result = WordsOf(Function->FunctionFlags, Words, ARRAY_COUNT(Words));
	if (Function->FunctionFlags & FUNC_Native && Function->iNative)
		Result = FString::Printf(TEXT("native(%i) "), Function->iNative) + Result.Mid(7);
	Result += Function->FunctionFlags & FUNC_Delegate ? TEXT("delegate ") : Function->FunctionFlags & FUNC_Event ? TEXT("event ")
		: Function->FunctionFlags & FUNC_PreOperator ? TEXT("preoperator ")
		: Function->FunctionFlags & FUNC_Operator ? Function->OperPrecedence ? *FString::Printf(TEXT("operator(%i) "), Function->OperPrecedence) : TEXT("postoperator ") : TEXT("function ");
	FString Parameters;
	for (TFieldIterator<UProperty> It((UFunction*)Function); It && It.GetStruct() == Function; ++It)
	{
		if (!(It->PropertyFlags & CPF_Parm))
			continue;
		if (It->PropertyFlags & CPF_ReturnParm)
		{
			Result = Result + DescribeType(*It) + TEXT(" ");
			continue;
		}
		static const FFlagWord Kinds[] =
			{ { CPF_OptionalParm, TEXT("optional") }, { CPF_OutParm, TEXT("out") }, { CPF_SkipParm, TEXT("skip") }, { CPF_CoerceParm, TEXT("coerce") } };
		Parameters = Parameters + (Parameters.Len() ? TEXT(", ") : TEXT("")) + WordsOf(It->PropertyFlags, Kinds, ARRAY_COUNT(Kinds)) + DescribeType(*It) + TEXT(" ") + It->GetName();
		if (It->ArrayDim > 1)
			Parameters += FString::Printf(TEXT("[%i]"), It->ArrayDim);
	}
	return Result + (Function->FriendlyName != NAME_None ? *Function->FriendlyName : Function->GetName()) + TEXT("(") + Parameters + TEXT(")");
}

FString DescribeField(const UField* Field)
{
	guard(DescribeField);
	if (const UProperty* const Property = As<UProperty>(Field))
		return Property->PropertyFlags & CPF_Parm || As<UFunction>(Property->GetOuter()) ? DescribeType(Property) + TEXT(" ") + Property->GetName() : DescribeVariable(Property);
	if (const UFunction* const Function = As<UFunction>(Field))
		return DescribeFunction(Function);
	if (const UConst* const Constant = As<UConst>(Field))
		return FString::Printf(TEXT("const %s = %s"), Constant->GetName(), *Constant->Value);
	if (const UEnum* const Enum = As<UEnum>(Field))
	{
		FString Result = FString::Printf(TEXT("enum %s { "), Enum->GetName());
		for (INT Index = 0; Index < Enum->Names.Num(); ++Index)
			Result = Result + (Index ? TEXT(", ") : TEXT("")) + *Enum->Names(Index);
		return Result + TEXT(" }");
	}
	if (const UClass* const Class = As<UClass>(Field))
		return FString::Printf(TEXT("class %s"), Class->GetName()) + (Class->GetSuperClass() ? FString(TEXT(" extends ")) + Class->GetSuperClass()->GetName() : FString());
	if (const UState* const State = As<UState>(Field))
		return FString(State->StateFlags & STATE_Auto ? TEXT("auto ") : TEXT("")) + (State->StateFlags & STATE_Simulated ? TEXT("simulated ") : TEXT(""))
			+ TEXT("state ") + State->GetName() + (State->GetSuperState() && State->GetSuperState()->GetFName() != State->GetFName() ? FString(TEXT(" extends ")) + State->GetSuperState()->GetName() : FString());
	if (const UStruct* const Struct = As<UStruct>(Field))
		return FString::Printf(TEXT("struct %s"), Struct->GetName()) + (Struct->GetSuperStruct() ? FString(TEXT(" extends ")) + Struct->GetSuperStruct()->GetName() : FString());
	return Field->GetFullName();
	unguard;
}

FString DescribeClass(UClass* Class)
{
	guard(DescribeClass);
	static const FFlagWord Words[] =
	{
		{ CLASS_Abstract, TEXT("abstract") }, { CLASS_Transient, TEXT("transient") }, { CLASS_Placeable, TEXT("placeable") },
		{ CLASS_PerObjectConfig, TEXT("perobjectconfig") }, { CLASS_EditInlineNew, TEXT("editinlinenew") }, { CLASS_Deprecated, TEXT("deprecated") },
	};
	static const TCHAR* const End = TEXT("\r\n");
	FString Text = FString(TEXT("// The script of this class was not found. This is what its package tells of it.")) + End + DescribeField(Class);
	if (Class->GetFlags() & RF_Native)
		Text += TEXT(" native");
	const FString Flags = WordsOf(Class->ClassFlags, Words, ARRAY_COUNT(Words));
	if (Flags.Len())
		Text = Text + TEXT(" ") + Flags.LeftChop(1);
	if (Class->ClassFlags & CLASS_Config)
		Text += FString::Printf(TEXT(" config(%s)"), *Class->ClassConfigName);
	Text = Text + TEXT(";") + End + End;

	const auto List = [&](UStruct* Owner, UClass* Kind, const TCHAR* Indent, const TCHAR* Behind)
	{
		UBOOL bAny = 0;
		for (UField* Field = Owner->Children; Field; Field = Field->Next)
			if (Field->IsA(Kind) && !(Kind == UStruct::StaticClass() && Field->GetClass() != UStruct::StaticClass()))
			{
				Text = Text + Indent + DescribeField(Field) + Behind + End;
				bAny = 1;
			}
		if (bAny && !*Indent)
			Text += End;
	};
	List(Class, UConst::StaticClass(), TEXT(""), TEXT(";"));
	List(Class, UEnum::StaticClass(), TEXT(""), TEXT(";"));
	for (UField* Field = Class->Children; Field; Field = Field->Next)
		if (Field->GetClass() == UStruct::StaticClass())
		{
			Text = Text + DescribeField(Field) + End + TEXT("{") + End;
			List((UStruct*)Field, UProperty::StaticClass(), TEXT("\t"), TEXT(";"));
			Text = Text + TEXT("};") + End + End;
		}
	List(Class, UProperty::StaticClass(), TEXT(""), TEXT(";"));
	List(Class, UFunction::StaticClass(), TEXT(""), TEXT(";"));
	for (UField* Field = Class->Children; Field; Field = Field->Next)
		if (Field->GetClass() == UState::StaticClass())
		{
			Text = Text + DescribeField(Field) + End + TEXT("{") + End;
			List((UStruct*)Field, UFunction::StaticClass(), TEXT("\t"), TEXT(";"));
			Text = Text + TEXT("}") + End + End;
		}
	FStringOutputDevice Values;
	if (Class->Defaults.Num())
		UObject::ExportProperties(Values, Class, Class->GetDefaultsSafe(0), 1, Class->GetSuperClass(), Class->GetSuperClass() ? Class->GetSuperClass()->GetDefaultsSafe(0) : NULL);
	return Text + TEXT("defaultproperties") + End + TEXT("{") + End + Values + TEXT("}") + End;
	unguardf((TEXT("(%s)"), Class->GetName()));
}

/*-----------------------------------------------------------------------------
	Compiling.
-----------------------------------------------------------------------------*/

namespace
{
	// Keeps what the compiler says, and passes it on to the log.
	class FScriptMessages : public FFeedbackContext
	{
	public:
		explicit FScriptMessages(std::vector<FScriptProblem>& InProblems, UBOOL bInSilent = 0) : Problems(InProblems), bSilent(bInSilent) {}

		void Serialize(const TCHAR* Text, EName Event)
		{
			if (bSilent)
				return;
			if (Event != NAME_Error && Event != NAME_Warning && Event != NAME_ExecWarning && Event != NAME_ScriptWarning)
			{
				if (Event != NAME_Log)			// "Parsing ..." for each class.
					GWarn->Serialize(Text, Event);
				return;
			}
			FScriptProblem Problem;
			Problem.bError = Event == NAME_Error;
			++(Problem.bError ? ErrorCount : WarningCount);
			Problem.Text = Text;
			// "...\Classes\Name.uc(12)", or "Name(12): text" if the class is not being compiled yet.
			FString Place = Context ? Context->GetContext() : FString(Text);
			INT Bracket = Place.InStr(TEXT("("), 0);
			FString Name = Bracket > 0 ? Place.Left(Bracket) : FString();
			if (Name.Right(3) == TEXT(".uc"))
				Name = Name.LeftChop(3);
			for (INT Slash; (Slash = Max(Name.InStr(TEXT("\\")), Name.InStr(TEXT("/")))) != INDEX_NONE; )
				Name = Name.Mid(Slash + 1);
			if (Name.Len())
				Problem.Class = FindObject<UClass>(ANY_PACKAGE, *Name);
			if (Problem.Class)
			{
				Problem.Line = Max(appAtoi(*Place.Mid(Bracket + 1)) - 1, 0);
				Problem.bInDefaults = Context && Place.InStr(TEXT("defaultproperties")) != INDEX_NONE;
				if (!Context && Place.InStr(TEXT("): ")) != INDEX_NONE)
					Problem.Text = Place.Mid(Place.InStr(TEXT("): ")) + 3);
			}
			Problems.push_back(Problem);
			debugf(Event, TEXT("%s%s"), Problem.Class ? *FString::Printf(TEXT("%s, line %i: "), Problem.Class->GetName(), Problem.Line + 1) : TEXT(""), *Problem.Text);
		}
		UBOOL VARARGS YesNof(const TCHAR* Format, ...)										{ return 0; }
		void BeginSlowTask(const TCHAR* Task, UBOOL StatusWindow)							{ GWarn->BeginSlowTask(Task, StatusWindow); }
		void EndSlowTask()																	{ GWarn->EndSlowTask(); }
		UBOOL VARARGS StatusUpdatef(INT Numerator, INT Denominator, const TCHAR* Format, ...)	{ return 1; }
		void SetContext(FContextSupplier* Supplier)											{ Context = Supplier; }

	private:
		std::vector<FScriptProblem>&	Problems;
		const UBOOL						bSilent;
		FContextSupplier*				Context = NULL;
	};

	struct FOldTexts
	{
		UClass*			Class;
		FString			Script;
		TArray<FName>	DependentOn;
		DWORD			Flags;

		explicit FOldTexts(UClass* InClass) : Class(InClass), DependentOn(InClass->DependentOn), Flags(InClass->ClassFlags)
		{
			if (Class->ScriptText)
				Script = Class->ScriptText->Text;
		}

		void Restore() const
		{
			if (Class->ScriptText)
				Class->ScriptText->Text = Script;
			Class->DependentOn = DependentOn;
			Class->ClassFlags |= Flags & (CLASS_Parsed | CLASS_Compiled);
			Class->DefaultPropText = TEXT("");
			Class->ScriptTextCRC = 0;
		}
	};

	// Default values as they were, for the classes that extend this one and only have its values.
	struct FOldDefaults
	{
		explicit FOldDefaults(UClass* InClass) : Class(InClass), Values(InClass->GetPropertiesSize(), 0)
		{
			for (TFieldIterator<UProperty> It(Class); It; ++It)
				It->CopyCompleteValue(&Values[It->Offset], Class->GetDefaultsSafe(0) + It->Offset);
		}
		~FOldDefaults()
		{
			for (TFieldIterator<UProperty> It(Class); It; ++It)
				if (It->PropertyFlags & CPF_NeedCtorLink)
					It->DestroyValue(&Values[It->Offset]);
		}
		FOldDefaults(const FOldDefaults&) = delete;

		void PassOn()
		{
			for (TObjectIterator<UClass> Other; Other; ++Other)
			{
				if (*Other == Class || !Other->IsChildOf(Class) || Other->Defaults.Num() < (INT)Values.size())
					continue;
				for (TFieldIterator<UProperty> It(Class); It; ++It)
				{
					BYTE* const New = Class->GetDefaultsSafe(0) + It->Offset;
					BYTE* const Place = Other->GetDefaultsSafe(0) + It->Offset;
					for (INT Element = 0; Element < It->ArrayDim; ++Element)
					{
						const INT Start = Element * It->ElementSize;
						if (It->GetFName() != NAME_Class && It->GetOuter() != UObject::StaticClass() && !It->Identical(&Values[It->Offset + Start], New + Start)
							&& It->Identical(&Values[It->Offset + Start], Place + Start))
							It->CopySingleValue(Place + Start, New + Start);
					}
				}
			}
		}

		UClass*				Class;
		std::vector<BYTE>	Values;
	};

	// The objects that scripts make in their default properties. The next ones take their names, so they step aside.
	class FOldObjects
	{
	public:
		void Add(UClass* Class)
		{
			if (!Classes.insert(Class).second)
				return;
			for (TObjectIterator<UObject> It; It; ++It)
				if (It->GetOuter() == Class && !It->IsA(UField::StaticClass()) && !It->IsA(UTextBuffer::StaticClass()))
					Objects.push_back({ *It, It->GetFName() });
		}

		void StepAside()
		{
			for (const FOldObject& Old : Objects)
				Old.Object->Rename();
		}

		void Restore() const
		{
			for (const FOldObject& Old : Objects)
			{
				if (UObject* const New = FindNew(Old))
					New->Rename();
				Old.Object->Rename(*Old.Name);
			}
		}

		// Who had an old one gets the new one.
		void Replace() const
		{
			if (Objects.empty())
				return;
			class FReplacing : public FArchive
			{
			public:
				std::map<UObject*, UObject*> News;
				FArchive& operator<<(UObject*& Object)
				{
					const auto Found = News.find(Object);
					if (Found != News.end())
						Object = Found->second;
					return *this;
				}
			} Replacing;
			for (const FOldObject& Old : Objects)
				if (UObject* const New = FindNew(Old))
					Replacing.News[Old.Object] = New;
			for (TObjectIterator<UObject> It; It; ++It)
				It->Serialize(Replacing);
		}

	private:
		struct FOldObject
		{
			UObject*	Object;
			FName		Name;
		};

		static UObject* FindNew(const FOldObject& Old)
		{
			UObject* const New = UObject::StaticFindObject(NULL, Old.Object->GetOuter(), *Old.Name);
			return New == Old.Object ? NULL : New;
		}

		std::set<UClass*>		Classes;
		std::vector<FOldObject>	Objects;
	};

	struct FVariablePlace
	{
		FName	Name;
		INT		Offset, Size;
	};
}

static void AddProblem(std::vector<FScriptProblem>& Problems, UClass* Class, const FString& Text)
{
	FScriptProblem Problem;
	Problem.Class = Class;
	Problem.bError = 1;
	Problem.Text = Text;
	Problems.push_back(Problem);
	debugf(NAME_Error, TEXT("%s: %s"), Class->GetName(), *Text);
}

static std::vector<FVariablePlace> PlacesOf(UClass* Class)
{
	std::vector<FVariablePlace> Result;
	for (TFieldIterator<UProperty> It(Class); It && It.GetStruct() == Class; ++It)
		Result.push_back({ It->GetFName(), It->Offset, It->GetSize() });
	std::sort(Result.begin(), Result.end(), [](const FVariablePlace& A, const FVariablePlace& B) { return A.Name.GetIndex() < B.Name.GetIndex(); });
	return Result;
}

static UBOOL HasObjects(UClass* Class)
{
	for (TObjectIterator<UObject> It; It; ++It)
		if (It->IsA(Class) && !It->IsPendingKill())
			return 1;
	return 0;
}

UBOOL NeedsNewObjects(const std::vector<FChangedScript>& Scripts)
{
	for (const FChangedScript& Script : Scripts)
		if (Script.Change == CHANGE_Variables && !(Script.Class->GetFlags() & RF_Native) && HasObjects(Script.Class))
			return 1;
	return 0;
}

static UBOOL HasText(const UClass* Class)
{
	return Class->ScriptText && Class->ScriptText->Text.Len() > 1;
}

UBOOL CompileChangedScripts(std::vector<FChangedScript>& Scripts, std::vector<FScriptProblem>& Problems)
{
	guard(CompileChangedScripts);
	const size_t OldProblems = Problems.size();
	const auto Failed = [&]
	{
		for (size_t Index = OldProblems; Index < Problems.size(); ++Index)
			if (Problems[Index].bError)
				return true;
		return false;
	};
	const auto Depth = [](const UClass* Class)
	{
		INT Count = 0;
		for (; Class; Class = Class->GetSuperClass())
			++Count;
		return Count;
	};
	std::stable_sort(Scripts.begin(), Scripts.end(), [&](const FChangedScript& A, const FChangedScript& B) { return Depth(A.Class) < Depth(B.Class); });

	FScriptMessages Messages(Problems);
	TArray<FString> Folders;
	FindScriptFolders(Folders);
	SetScriptFolders(Folders);
	std::vector<FOldTexts> Old;
	std::set<UClass*> Given;
	const auto GiveText = [&](UClass* Class, const FString& Text)
	{
		if (!Given.insert(Class).second)
			return true;
		Old.push_back(FOldTexts(Class));
		return SetScript(Class, Text, &Messages) != 0;
	};
	for (const FChangedScript& Script : Scripts)
		GiveText(Script.Class, Script.Text);

	// The others that have to follow.
	for (const FChangedScript& Script : Scripts)
	{
		if (Script.Change == CHANGE_Code || Failed())
			continue;
		if (Script.Change == CHANGE_Variables && !(Script.Class->GetFlags() & RF_Native) && HasObjects(Script.Class))
			AddProblem(Problems, Script.Class, TEXT("The editor itself has objects of this class, so its variables can't change"));
		for (TObjectIterator<UClass> It; It; ++It)
		{
			UClass* const Class = *It;
			if (Class == Script.Class || !Class->IsChildOf(Script.Class) || Given.count(Class) || HasText(Class))
				continue;
			FString Path, Text;
			if (!FindScriptFile(Class->GetOuter()->GetName(), Class->GetName(), Path) || !appLoadFileToString(Text, *Path))
			{
				AddProblem(Problems, Script.Class, FString::Printf(TEXT("%s extends this class and has no script here, so only the code of functions can change"), Class->GetPathName()));
				break;
			}
			GiveText(Class, Text);
		}
	}

	std::vector<std::vector<FVariablePlace>> Places;
	std::vector<INT> Sizes;
	for (const FChangedScript& Script : Scripts)
	{
		Places.push_back(PlacesOf(Script.Class));
		Sizes.push_back(Script.Class->GetPropertiesSize());
	}
	if (!Failed())
	{
		FTransactionBase* const Transaction = GUnrealEd->Trans->CreateInternalTransaction();
		UBOOL bDone = 1;
		FOldObjects Objects;
		for (const FChangedScript& Script : Scripts)
		{
			Objects.Add(Script.Class);
			for (TObjectIterator<UClass> It; It && Script.Change != CHANGE_Code; ++It)
				if (It->IsChildOf(Script.Class))
					Objects.Add(*It);
		}
		Objects.StepAside();
		std::vector<std::unique_ptr<FOldDefaults>> Defaults;
		for (size_t Index = 0; Index < Scripts.size() && bDone; ++Index)
		{
			const FChangedScript& Script = Scripts[Index];
			if (Script.Change == CHANGE_Code)
				Defaults.push_back(std::make_unique<FOldDefaults>(Script.Class));
			bDone = CompileScript(Script.Class, &Messages, Transaction, Script.Change != CHANGE_Code);
			if (!bDone || !(Script.Class->GetFlags() & RF_Native))
				continue;
			const std::vector<FVariablePlace> Now = PlacesOf(Script.Class);
			const std::vector<FVariablePlace>& Before = Places[Index];
			if (Sizes[Index] != Script.Class->GetPropertiesSize() || Now.size() != Before.size()
				|| !std::equal(Now.begin(), Now.end(), Before.begin(), [](const FVariablePlace& A, const FVariablePlace& B) { return A.Name == B.Name && A.Offset == B.Offset && A.Size == B.Size; }))
			{
				AddProblem(Problems, Script.Class, TEXT("The program itself has the variables of this class, so a script can't change them"));
				bDone = 0;
			}
		}
		if (!bDone)
		{
			Transaction->Apply();
			Objects.Restore();
			if (!Failed())
				AddProblem(Problems, Scripts[0].Class, TEXT("The compiler gave up"));
		}
		delete Transaction;
		if (bDone)
		{
			for (const auto& Old : Defaults)
				Old->PassOn();
			Objects.Replace();
		}
	}
	if (Failed())
	{
		for (const FOldTexts& Kept : Old)
			Kept.Restore();
		return 0;
	}
	// Steps that can be undone know places in the classes as they were.
	GUnrealEd->Trans->Reset(TEXT("compiling scripts"));
	for (const FChangedScript& Script : Scripts)
	{
		Script.Class->SetFlags(RF_SourceModified);
		if (UPackage* const Package = Cast<UPackage>(Script.Class->GetOuter()))
			Package->bDirty = 1;
	}
	GUnrealEd->RedrawLevel(GUnrealEd->Level);
	return 1;
	unguard;
}

UBOOL FindStatements(UClass* Class, const FString& Text, std::vector<FStatements>& Result)
{
	guard(FindStatements);
	std::vector<FScriptProblem> Problems;
	FScriptMessages Messages(Problems, 1);
	TArray<FString> Folders;
	FindScriptFolders(Folders);
	SetScriptFolders(Folders);
	const FOldTexts Old(Class);
	std::map<UStruct*, std::vector<FStatements::FPlace>> Seen;
	const std::function<void(UStruct*, INT, INT)> Note = [&Seen](UStruct* Node, INT Offset, INT Line) { Seen[Node].push_back({ Offset, Line - 1 }); };
	FTransactionBase* const Transaction = GUnrealEd->Trans->CreateInternalTransaction();
	FOldObjects Objects;
	Objects.Add(Class);
	Objects.StepAside();
	const UBOOL bDone = SetScript(Class, Text, &Messages) && CompileScript(Class, &Messages, Transaction, 0, &Note);
	if (bDone)
		for (auto& Node : Seen)
		{
			std::stable_sort(Node.second.begin(), Node.second.end(), [](const FStatements::FPlace& A, const FStatements::FPlace& B) { return A.Offset < B.Offset; });
			Result.push_back({ Node.first->GetPathName(), Node.first->Script.Num(), Node.second });
		}
	Transaction->Apply();
	delete Transaction;
	Objects.Restore();
	Old.Restore();
	return bDone;
	unguard;
}

UClass* NewScriptClass(const TCHAR* Package, const TCHAR* Name, UClass* Parent)
{
	guard(NewScriptClass);
	UPackage* const Outer = UObject::CreatePackage(NULL, Package);
	if (!Outer || FindObject<UClass>(ANY_PACKAGE, Name))
		return NULL;
	Outer->bDirty = 1;
	UClass* const Class = new(Outer, Name, RF_Public | RF_Standalone | RF_Transactional) UClass(Parent);
	Class->ScriptText = new(Class, TEXT("ScriptText"), RF_NotForClient | RF_NotForServer) UTextBuffer;
	return Class;
	unguard;
}

UBOOL SaveScriptPackage(UPackage* Package)
{
	guard(SaveScriptPackage);
	// The same numbers as for "ucc make".
	for (TObjectIterator<UClass> It; It; ++It)
		It->ClearFlags(RF_TagImp | RF_TagExp);
	const FString File = FString(TEXT("../System/")) + Package->GetName() + TEXT(".u");
	if (!UObject::SavePackage(Package, NULL, RF_Standalone, *File, GWarn))
	{
		debugf(NAME_Error, TEXT("%s was not saved"), *File);
		return 0;
	}
	Package->bDirty = 0;
	debugf(TEXT("Saved %s"), *File);
	TArray<FString> Loaded;
	GConfig->GetArray(TEXT("Editor.EditorEngine"), TEXT("EditPackages"), Loaded);
	for (INT Index = 0; Index < Loaded.Num(); ++Index)
		if (!appStricmp(*Loaded(Index), Package->GetName()))
			return 1;
	new(Loaded) FString(Package->GetName());
	GConfig->SetArray(TEXT("Editor.EditorEngine"), TEXT("EditPackages"), Loaded);
	GConfig->Flush(0);
	debugf(TEXT("The editor loads %s from now on"), Package->GetName());
	return 1;
	unguard;
}
