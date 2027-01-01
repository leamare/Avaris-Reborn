// What the old editor asks of the compiler and gives to it. Belongs to the module of the editor and leaves with it.
#include "EditorPrivate.h"
#include "ScriptCompiler.h"

#include <functional>

/*-----------------------------------------------------------------------------
	Files with classes.
-----------------------------------------------------------------------------*/

void UClassFactoryUC::StaticConstructor()
{
	SupportedClass = UClass::StaticClass();
	new(Formats) FString(TEXT("uc;Unreal class definitions"));
	bCreateNew = 0;
	bText = bMulti = 1;
}

UClassFactoryUC::UClassFactoryUC()
{
}

UObject* UClassFactoryUC::FactoryCreateText(ULevel* InLevel, UClass* Class, UObject* InParent, FName Name, DWORD Flags,
	UObject* Context, const TCHAR* Type, const TCHAR*& Buffer, const TCHAR* BufferEnd, FFeedbackContext* Warn)
{
	guard(UClassFactoryUC::FactoryCreateText);
	if (Class != UClass::StaticClass() || appStricmp(Type, TEXT("uc")))
	{
		Warn->Logf(TEXT("Can't import a %s from a file of the type '%s'"), Class->GetName(), Type);
		return NULL;
	}
	UPackage* const Package = Cast<UPackage>(InParent);
	return Package ? ImportScriptClass(Package, *Name, FString(Buffer), Flags, Warn) : NULL;
	unguard;
}
IMPLEMENT_CLASS(UClassFactoryUC);

/*-----------------------------------------------------------------------------
	What the compiler can't do alone.
-----------------------------------------------------------------------------*/

namespace
{
	class FEditorHost : public FCompilerHost
	{
	public:
		explicit FEditorHost(FTransactionBase* InTransaction = NULL, const std::function<void(UStruct*, INT, INT)>* InSeen = NULL)
		:	Transaction(InTransaction), Seen(InSeen) {}

		void BeforeChange(UClass* Class)
		{
			if (Transaction)
				SaveFields(Class);
		}

		void Statement(UStruct* Node, INT Place, INT Line)
		{
			if (Seen)
				(*Seen)(Node, Place, Line);
		}

		UBOOL Exec(const TCHAR* Line, UPackage* Package, FOutputDevice& Out)
		{
			return GEditor && GEditor->SafeExec(Line, Out);
		}

		UBOOL ImportPart(const TCHAR* Header, ULevel* Level, UObject* Outer, const TCHAR*& Text)
		{
			TCHAR Name[NAME_SIZE];
			if (!Parse(Header, TEXT("Name="), Name, NAME_SIZE))
				return 0;
			const TCHAR* Start = Header;
			if (GetBEGIN(&Start, TEXT("Brush")))
				Import(new UModelFactory, UModel::StaticClass(), Name, Level, Outer, Text);
			else
				Import(new UStaticMeshFactory, UStaticMesh::StaticClass(), Name, Level, Outer, Text);
			return 1;
		}

		void FinishBrush(ABrush* Brush)
		{
			if (!Brush->bStatic)
				GEditor->csgPrepMovingBrush(Brush);
			else
			{
				Brush->SetFlags(RF_NotForClient | RF_NotForServer);
				if (Brush->Brush)
					Brush->Brush->SetFlags(RF_NotForClient | RF_NotForServer);
			}
		}

	private:
		FTransactionBase* const Transaction;
		const std::function<void(UStruct*, INT, INT)>* const Seen;

		void SaveFields(UField* Field)
		{
			Transaction->SaveObject(Field);
			if (UStruct* const Struct = Cast<UStruct>(Field))
				for (TFieldIterator<UField> It(Struct); It && It.GetStruct() == Struct; ++It)
					SaveFields(*It);
		}

		// The new part needs its name, the properties of the actor behind it name it.
		void Import(UFactory* Factory, UClass* Class, const TCHAR* Name, ULevel* Level, UObject* Outer, const TCHAR*& Text)
		{
			if (UObject* const Old = UObject::StaticFindObject(Class, Outer, Name))
				Old->Rename();
			Factory->FactoryCreateText(Level, Class, Outer, FName(Name), 0, NULL, TEXT("t3d"), Text, Text + appStrlen(Text), GWarn);
			delete Factory;
		}
	};
}

EDITOR_API const TCHAR* ImportProperties(UClass* Class, BYTE* Data, ULevel* Level, const TCHAR* Text, UObject* Outer,
	FFeedbackContext* Warn, INT Depth)
{
	FEditorHost Host;
	return ImportPropertyText(Class, Data, Level, Text, Outer, Warn, Depth, &Host, 0);
}

/*-----------------------------------------------------------------------------
	Commands of the editor.
-----------------------------------------------------------------------------*/

// Classes that do not compile become again what they were.
UBOOL UEditorEngine::MakeScripts(UClass* BaseClass, FFeedbackContext* Warn, UBOOL MakeAll, UBOOL Booting, UBOOL MakeSubclasses)
{
	guard(UEditorEngine::MakeScripts);
	FTransactionBase* const Transaction = Trans ? Trans->CreateInternalTransaction() : NULL;
	FEditorHost Host(Transaction);
	FCompileOptions Options;
	if (BaseClass)
		Options.Base = BaseClass;
	Options.Subclasses = MakeSubclasses;
	Options.All = MakeAll;
	Options.RunExec = Booting;
	Options.Results = Results;
	Options.Host = &Host;
	const UBOOL Succeeded = CompileScripts(Options, Warn);
	if (Transaction)
	{
		if (!Succeeded)
			Transaction->Apply();
		delete Transaction;
	}
	return Succeeded;
	unguard;
}

EDITOR_API void SetScriptFolders(const TArray<FString>& Folders)
{
	GScriptFolders = Folders;
}

EDITOR_API UBOOL SetScript(UClass* Class, const FString& Text, FFeedbackContext* Warn)
{
	return SetClassScript(Class, Text, Warn);
}

EDITOR_API UBOOL CompileScript(UClass* Class, FFeedbackContext* Warn, FTransactionBase* Transaction, UBOOL Subclasses,
	const std::function<void(UStruct*, INT, INT)>* Statement)
{
	guard(CompileScript);
	FEditorHost Host(Transaction, Statement);
	FCompileOptions Options;
	Options.Base = Class;
	Options.Subclasses = Subclasses;
	Options.Silent = 1;
	Options.Host = &Host;
	return CompileScripts(Options, Warn);
	unguard;
}

UBOOL UEditorEngine::CheckScripts(FFeedbackContext* Warn, UClass* Class, FOutputDevice& Ar)
{
	return AreScriptsUpToDate(Class, Ar);
}
