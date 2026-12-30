// Functions of script about objects: messages, classes, states, properties, delegates and what is loaded by name.
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "CorePrivate.h"
#include "DebugCodes.h"
#include "ScriptLimits.h"
#include "ScriptNatives.h"

/*-----------------------------------------------------------------------------
	Messages.
-----------------------------------------------------------------------------*/

SCRIPT_CODE(231, Log)
{
	P_GET_STR(Text);
	P_GET_NAME_OPTX(Tag, NAME_ScriptLog);
	P_FINISH;
	debugf((EName)Tag.GetIndex(), TEXT("%s"), *Text);
}

SCRIPT_CODE(232, Warn)
{
	P_GET_STR(Text);
	P_FINISH;
	Stack.Logf(TEXT("%s"), *Text);
}

static void LogCallers(const FFrame* Frame, INT& Indent)
{
	if (Frame->PrevFrame)
		LogCallers(Frame->PrevFrame, Indent);
	debugf(TEXT("%*s - %s"), Indent, TEXT(""), Frame->Node->GetFullName());
	Indent += 2;
}

SCRIPT_CODE(INDEX_NONE, ScriptTrace)
{
	P_FINISH;
	INT Indent = 2;
	debugf(TEXT("Script trace for %s..."), GetName());
	LogCallers(&Stack, Indent);
	debugf(TEXT("...all done"));
}

SCRIPT_CODE(INDEX_NONE, GetFuncName)
{
	P_FINISH;
	*(FString*)Result = Stack.Node->GetName();
}

/*-----------------------------------------------------------------------------
	Classes.
-----------------------------------------------------------------------------*/

SCRIPT_FUNCTION(258, ClassIsChildOf, UBOOL, (UClass* Class, UClass* Base), Class && Base && Class->IsChildOf(Base))
SCRIPT_FUNCTION(INDEX_NONE, ClassIsAbstract, UBOOL, (UClass* Class), Class && Class->ClassFlags & CLASS_Abstract)

SCRIPT_CODE(303, IsA)
{
	P_GET_NAME(Name);
	P_FINISH;
	const UClass* Test = GetClass();
	while (Test && Test->GetFName() != Name)
		Test = Test->GetSuperClass();
	*(UBOOL*)Result = Test != NULL;
}

SCRIPT_CODE(INDEX_NONE, GetSuperClass)
{
	P_FINISH;
	*(UClass**)Result = GetClass()->GetSuperClass();
}

static FName EnumName(UObject* Object, INT Index)
{
	const UEnum* const Enum = Cast<UEnum>(Object);
	return Enum && Enum->Names.IsValidIndex(Index) ? Enum->Names(Index) : FName(NAME_None);
}
SCRIPT_FUNCTION(INDEX_NONE, GetEnum, FName, (UObject* Object, INT Index), EnumName(Object, Index))

/*-----------------------------------------------------------------------------
	States.
-----------------------------------------------------------------------------*/

static FName StateName(const FStateFrame* Frame)
{
	return Frame && Frame->StateNode ? Frame->StateNode->GetFName() : FName(NAME_None);
}

// Without a name of a state it stays in the one it has, and only goes to the label.
SCRIPT_CODE(113, GotoState)
{
	const FName Current = StateFrame && StateFrame->StateNode != Class ? StateName(StateFrame) : FName(NAME_None);
	P_GET_NAME_OPTX(State, Current);
	P_GET_NAME(Label);
	P_GET_UBOOL(bReset);
	P_FINISH;
	switch (State != Current || bReset ? GotoState(State, bReset, 0) : GOTOSTATE_Success)
	{
		case GOTOSTATE_Success:
			if (!GotoLabel(Label == NAME_None ? FName(NAME_Begin) : Label) && Label != NAME_None)
				Stack.Logf(TEXT("GotoState (%s %s): Label not found"), *State, *Label);
			break;
		case GOTOSTATE_NotFound:
			if (State == NAME_None)
			{
				if (GDebugger)
					GDebugger->DebugInfo(this, &Stack, DI_PrevStackState, 0, 0);
			}
			else if (State != NAME_Auto)
				Stack.Logf(TEXT("GotoState (%s %s): State not found"), *State, *Label);
			break;
		default:			// Went to another one meanwhile.
			break;
	}
}

SCRIPT_CODE(281, IsInState)
{
	P_GET_NAME(Name);
	P_FINISH;
	const UState* State = StateFrame ? StateFrame->StateNode : NULL;
	while (State && State->GetFName() != Name)
		State = State->GetSuperState();
	*(UBOOL*)Result = State != NULL;
}

SCRIPT_CODE(284, GetStateName)
{
	P_FINISH;
	*(FName*)Result = StateName(StateFrame);
}

// Whether an object hears of an event. The bit for it, or 0 when the name is none of these events.
static QWORD ProbeBit(FFrame& Stack, const FStateFrame* Frame, FName Name, const TCHAR* Function)
{
	const INT Index = Name.GetIndex();
	if (Frame && Index >= NAME_PROBEMIN && Index < NAME_PROBEMAX)
		return (QWORD)1 << (Index - NAME_PROBEMIN);
	Stack.Logf(TEXT("%s: '%s' is not a probe function"), Function, *Name);
	return 0;
}

SCRIPT_CODE(117, Enable)
{
	P_GET_NAME(Name);
	P_FINISH;
	if (const QWORD Bit = ProbeBit(Stack, StateFrame, Name, TEXT("Enable")))
	{
		const UState* const State = StateFrame->StateNode;
		StateFrame->ProbeMask |= Bit & (State->ProbeMask | GetClass()->ProbeMask) & State->IgnoreMask;
	}
}

SCRIPT_CODE(118, Disable)
{
	P_GET_NAME(Name);
	P_FINISH;
	if (const QWORD Bit = ProbeBit(Stack, StateFrame, Name, TEXT("Disable")))
		StateFrame->ProbeMask &= ~Bit;
}

/*-----------------------------------------------------------------------------
	Properties.
-----------------------------------------------------------------------------*/

static UProperty* FindPublic(UClass* Class, const FString& Name)
{
	UProperty* const Property = FindField<UProperty>(Class, *Name);
	return Property && Property->GetFlags() & RF_Public ? Property : NULL;
}

SCRIPT_CODE(INDEX_NONE, GetPropertyText)
{
	P_GET_STR(Name);
	P_FINISH;
	FString& Text = *(FString*)Result;
	Text = TEXT("");
	if (UProperty* const Property = FindPublic(Class, Name))
	{
		static TCHAR Buffer[0x10000];		// Lists can be long.
		Buffer[0] = 0;
		Property->ExportText(0, Buffer, (BYTE*)this, (BYTE*)this, PPF_Localized);
		Text = Buffer;
	}
}

SCRIPT_CODE(INDEX_NONE, SetPropertyText)
{
	P_GET_STR(Name);
	P_GET_STR(Text);
	P_FINISH;
	UProperty* const Property = FindPublic(Class, Name);
	if (Property && !(Property->PropertyFlags & CPF_Const))
		Property->ImportText(*Text, (BYTE*)this + Property->Offset, PPF_Localized);
}

SCRIPT_CODE(INDEX_NONE, CopyObject)
{
	P_GET_OBJECT(UObject, Source);
	P_GET_OBJECT(UObject, Dest);
	P_FINISH;
	const UBOOL Both = Source && Dest;
	if (Both)
	{
		UClass* const SourceClass = Source->GetClass();
		const INT Size = SourceClass->GetPropertiesSize();
		InitProperties((BYTE*)Dest, Size, SourceClass, (BYTE*)Source, Size, Dest, Source->GetOuter());
	}
	*(UBOOL*)Result = Both;
}

// The game writes no settings when a script asks for it.
SCRIPT_CODE(536, SaveConfig)				{ P_FINISH; }
SCRIPT_CODE(INDEX_NONE, StaticSaveConfig)	{ P_FINISH; }
SCRIPT_CODE(543, ResetConfig)				{ P_FINISH; }

SCRIPT_CODE(INDEX_NONE, GetConfigValue)
{
	P_GET_STR(File);
	P_GET_STR(Section);
	P_GET_STR(Name);
	P_GET_STR_REF(Value);
	P_FINISH;
	*(UBOOL*)Result = 0;
	const TCHAR* const Missing = !File.Len() ? TEXT("filename") : !Section.Len() ? TEXT("SectionName") : !Name.Len() ? TEXT("PropertyName") : NULL;
	if (Missing)
		debugf(TEXT("GetConfigValue: No %s specified!"), Missing);
	else
		*(UBOOL*)Result = GConfig->GetString(*Section, *Name, *Value, *File);
}

/*-----------------------------------------------------------------------------
	Delegates.
-----------------------------------------------------------------------------*/

// The variable that belongs to a delegate, the compiler makes it with a longer name.
static FScriptDelegate* FindDelegate(UObject* Object, FName Name)
{
	const FName VariableName(*FString::Printf(TEXT("__%s__Delegate"), *Name));
	for (UProperty* Property = Object->GetClass()->PropertyLink; Property; Property = Property->PropertyLinkNext)
		if (Property->GetFName() == VariableName && Property->IsA(UDelegateProperty::StaticClass()))
			return (FScriptDelegate*)((BYTE*)Object + Property->Offset);
	return NULL;
}

SCRIPT_CODE(INDEX_NONE, GetDelegateInfo)
{
	P_GET_NAME(Name);
	P_GET_NAME_REF(FunctionName);
	P_GET_OBJECT_REF(UObject, Target);
	P_FINISH;
	if (const FScriptDelegate* const Delegate = FindDelegate(this, Name))
	{
		UObject* const Object = Delegate->Object;
		*FunctionName = Delegate->FunctionName;
		*Target = Object ? Object : this;
	}
}

// Without a function and an object the delegate gets its default back.
SCRIPT_CODE(INDEX_NONE, SetDelegateInfo)
{
	P_GET_NAME(Name);
	P_GET_NAME(FunctionName);
	P_GET_OBJECT(UObject, Target);
	P_FINISH;
	if (!Target && FunctionName != NAME_None)
		Target = this;
	FScriptDelegate* const Delegate = FindDelegate(this, Name);
	if (!Delegate)
		debugf(TEXT("Failed to find delegate property %s"), *Name);
	else if (!Target)
	{
		Delegate->FunctionName = NAME_None;
		Delegate->Object = NULL;
	}
	else if (Target->FindFunction(FunctionName))
	{
		Delegate->FunctionName = FunctionName;
		Delegate->Object = Target;
	}
	else
		debugf(TEXT("Failed to find function %s"), *FunctionName);
}

/*-----------------------------------------------------------------------------
	Objects by name.
-----------------------------------------------------------------------------*/

SCRIPT_FUNCTION(INDEX_NONE, FindObject, UObject*, (const FString& Name, UClass* Class), UObject::StaticFindObject(Class, ANY_PACKAGE, *Name))

static UObject* LoadForScript(const FFrame& Stack, UClass* Class, UObject* Outer, const FString& Name, UBOOL bMayFail)
{
	UObject* const Object = UObject::StaticLoadObject(Class, Outer, *Name, NULL, LOAD_NoWarn | (bMayFail ? LOAD_Quiet : 0), NULL);
	if (!Object && !bMayFail)
		debugf(TEXT("Failed DLO Class=%s Name=%s from script function %s"), Class->GetFullName(), *Name, Stack.Node->GetFullName());
	return Object;
}

SCRIPT_CODE(INDEX_NONE, DynamicLoadObject)
{
	P_GET_STR(Name);
	P_GET_OBJECT(UClass, Class);
	P_GET_UBOOL(bMayFail);
	P_FINISH;
	*(UObject**)Result = Name.Len() ? LoadForScript(Stack, Class, NULL, Name, bMayFail) : NULL;
}

// Looks first whether the object is there already. Classes stand right in their package, others can be in a group.
SCRIPT_CODE(INDEX_NONE, DynamicLoadObjectFast)
{
	P_GET_STR(PackageName);
	P_GET_STR(Name);
	P_GET_OBJECT(UClass, Class);
	P_GET_UBOOL(bMayFail);
	P_FINISH;
	UObject* Object = NULL;
	if (Name.Len() && PackageName.Len())
	{
		UObject* const Package = StaticFindObjectFast(UPackage::StaticClass(), NULL, FName(*PackageName));
		Object = Class == UClass::StaticClass()
			? StaticFindObjectFast(Class, Package, FName(*Name))
			: StaticFindObject(Class, ANY_PACKAGE, *Name);
		if (!Object)
			Object = LoadForScript(Stack, Class, Package, PackageName + TEXT(".") + Name, bMayFail);
	}
	*(UObject**)Result = Object;
}

static INT Compare(const FRegistryObjectInfo& A, const FRegistryObjectInfo& B)
{
	return appStricmp(*A.Object, *B.Object);
}

// The classes that the .int files list for a base class, in the order of the alphabet.
SCRIPT_CODE(INDEX_NONE, GetRegistryObjects)
{
	P_GET_STR(BaseName);
	P_GET_TARRAY_REF(Classes, FString);
	P_GET_TARRAY_REF(Descriptions, FString);
	P_FINISH;
	Classes->Empty();
	Descriptions->Empty();
	if (!BaseName.Len())
	{
		debugf(NAME_Warning, TEXT("No metaclass specified for GetRegistryObjects!"));
		return;
	}
	UClass* const Base = LoadObject<UClass>(NULL, *BaseName, NULL, 0, NULL);
	if (!Base)
	{
		debugf(NAME_Warning, TEXT("Failed loading class '%s' in GetRegistryObjects()"), *BaseName);
		return;
	}
	TArray<FRegistryObjectInfo> Entries;
	GetRegistryObjects(Entries, UClass::StaticClass(), Base, 0);
	Sort((FRegistryObjectInfo*)Entries.GetData(), Entries.Num());
	for (const FRegistryObjectInfo& Entry : Entries)
	{
		new(*Classes) FString(Entry.Object);
		new(*Descriptions) FString(Entry.Description);
	}
}

// Gives an object back that a script has made with new.
SCRIPT_CODE(INDEX_NONE, delete)
{
	P_GET_OBJECT(UObject, Object);
	P_FINISH;
#ifndef FINAL_RELEASE
	if (!(Object->GetClass()->ClassFlags & CLASS_Poolable))
		debugf(TEXT("Attempt to delete a non-poolable object: %s"), Object->GetFullName());
#endif
	Object->ConditionalDestroy();
	delete Object;
}

/*-----------------------------------------------------------------------------
	Lists of texts.
-----------------------------------------------------------------------------*/

static INT Compare(const FString& A, const FString& B)
{
	return appStricmp(*A, *B);
}

struct FReverseText
{
	FString Text;
};
static INT Compare(const FReverseText& A, const FReverseText& B)
{
	return appStricmp(*B.Text, *A.Text);
}

SCRIPT_CODE(INDEX_NONE, SortStringArray)
{
	P_GET_TARRAY_REF(Texts, FString);
	P_GET_UBOOL(bReverse);
	P_FINISH;
	if (bReverse)
		Sort((FReverseText*)Texts->GetData(), Texts->Num());
	else
		Sort((FString*)Texts->GetData(), Texts->Num());
}
