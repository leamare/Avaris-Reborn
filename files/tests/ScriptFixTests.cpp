// Functions of script that get a handler in C++, and new ones.
#include "ScriptFixes.h"
#include "FConfigCacheIni.h"
#include "Messages.h"
#include "SystemFiles.h"

#include <stdio.h>

extern "C" { TCHAR GPackage[] = TEXT("ScriptFixTests"); }

static INT Failures = 0;
static void Expect(bool Condition, const char* What)
{
	if (Condition)
		return;
	++Failures;
	fprintf(stderr, "FAIL: %s\n", What);
}

class UBase : public UObject
{
	DECLARE_CLASS(UBase, UObject, 0, ScriptFixTests)
	INT Old, New;
	UBase() : Old(0), New(0) {}
};
IMPLEMENT_CLASS(UBase);

class UHeir : public UBase
{
	DECLARE_CLASS(UHeir, UBase, 0, ScriptFixTests)
	UHeir() {}
};
IMPLEMENT_CLASS(UHeir);

struct FHandlers : public UObject
{
	void Around(FFrame& Stack, RESULT_DECL)
	{
		((UBase*)this)->New += ((UBase*)this)->Old * 10 + 1;
		ProcessInternal(Stack, Result);
		((UBase*)this)->New += ((UBase*)this)->Old * 100;
	}
	void Instead(FFrame& Stack, RESULT_DECL)
	{
		++((UBase*)this)->New;
	}
};

static INT CountFunctions(UClass* Class)
{
	INT Count = 0;
	for (UField* Field = Class->Children; Field; Field = Field->Next)
		Count += Field->IsA(UFunction::StaticClass());
	return Count;
}

int main()
{
	static FSystemFileManager Files;
	static FConsoleErrors Errors;
	static FConsoleMessages Messages;
	GIsStarted = 1;
	appInit(TEXT("Avaris"), TEXT("Test -NOHOMEDIR"), GNull, &Errors, &Messages, &Files, FConfigCacheIni::Factory, 0);
	GIsScriptable = 1;

	// function Count() { Old = 1; }
	UClass* const Base = UBase::StaticClass();
	UIntProperty* const Old = new(Base, TEXT("Old"), RF_Public) UIntProperty(EC_CppProperty, STRUCT_OFFSET(UBase, Old), TEXT("Test"), 0);
	UFunction* const Count = new(Base, TEXT("Count"), RF_Public) UFunction(NULL);
	Count->FunctionFlags = FUNC_Defined;
	Count->ReturnValueOffset = MAXWORD;
	Count->Func = &UObject::ProcessInternal;
	Count->Script.AddItem(EX_Let);
	Count->Script.AddItem(EX_InstanceVariable);
	const INT Index = SerialPointerIndex(Old);
	const INT Place = Count->Script.Add(sizeof(Index));
	appMemcpy(&Count->Script(Place), &Index, sizeof(Index));
	Count->Script.AddItem(EX_IntOne);
	Count->Script.AddItem(EX_Return);
	Count->Script.AddItem(EX_Nothing);
	Count->Next = Base->Children;
	Base->Children = Count;
	Base->FuncMap.Set(Count->GetFName(), Count);

	Expect(!ApplyScriptFix({TEXT("ScriptFixTests.Nobody.Count"), (Native)&FHandlers::Around, 0}), "a class that is not there");
	Expect(!ApplyScriptFix({TEXT("ScriptFixTests.Nobody.Count"), (Native)&FHandlers::Around, 1}), "a new function for a class that is not there");
	Expect(!ApplyScriptFix({TEXT("ScriptFixTests.Heir.Count"), (Native)&FHandlers::Around, 0}), "a function that is only inherited is not made without asking");
	Expect(CountFunctions(UHeir::StaticClass()) == 0, "nothing was made");

	UBase* const Thing = ConstructObject<UBase>(Base);
	Thing->ProcessEvent(Thing->FindFunctionChecked(TEXT("Count")), NULL);
	Expect(Thing->Old == 1 && Thing->New == 0, "the old function");

	for (INT Times = 0; Times < 2; Times++)
	{
		Expect(ApplyScriptFix({TEXT("ScriptFixTests.Base.Count"), (Native)&FHandlers::Around, 0}), "a function that is there");
		Expect(ApplyScriptFix({TEXT("ScriptFixTests.Heir.Count"), (Native)&FHandlers::Instead, 1}), "a new function in place of the inherited one");
		Expect(ApplyScriptFix({TEXT("ScriptFixTests.Heir.Extra"), (Native)&FHandlers::Instead, 1}), "a new function");
		Expect(CountFunctions(UHeir::StaticClass()) == 2, "each is made once");

		Thing->Old = Thing->New = 0;
		Thing->ProcessEvent(Thing->FindFunctionChecked(TEXT("Count")), NULL);
		Expect(Thing->Old == 1 && Thing->New == 101, "before and after the old code");

		UBase* const Heir = ConstructObject<UHeir>(UHeir::StaticClass());
		Heir->ProcessEvent(Heir->FindFunctionChecked(TEXT("Count")), NULL);
		Heir->ProcessEvent(Heir->FindFunctionChecked(TEXT("Extra")), NULL);
		Expect(Heir->Old == 0 && Heir->New == 2, "new functions");
		Expect(!Thing->FindFunction(TEXT("Extra")), "the class above does not get them");
	}
	Expect(UHeir::StaticClass()->FuncMap.FindRef(TEXT("Count"))->GetSuperFunction() == Count, "a new function knows the one above");
	ApplyScriptFixes();		// Without the packages of the game there is nothing to do.

	printf("%s\n", Failures ? "FAILED" : "PASS");
	fflush(NULL);
	_exit(Failures != 0);
}
