// The machine that runs script: native functions by number, calls and states.
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "CorePrivate.h"
#include "DebugCodes.h"
#include "ScriptLimits.h"

/*-----------------------------------------------------------------------------
	Native functions by number.
-----------------------------------------------------------------------------*/

CORE_API Native	GNatives[EX_Max];
CORE_API Native	GCasts[CST_Max];
CORE_API INT	GNativeDuplicate = 0;		// A number that two functions wanted.
CORE_API INT	GCastDuplicate = 0;
CORE_API INT	GLineNumber = INDEX_NONE;	// In the source, if the code has that for debuggers.

// The constructors of the modules call this before anything else runs.
template <INT Count> static void Register(Native (&Table)[Count], INT Number, const Native& Function, INT& Duplicate)
{
	const Native Nothing = &UObject::execUndefined;
	if (Table[0] == Native(NULL))
		for (INT i = 0; i < Count; ++i)
			Table[i] = Nothing;
	if (Number == INDEX_NONE)
		return;
	if (Number < 0 || Number >= Count)
	{
		Duplicate = Number;
		return;
	}
	if (Table[Number] != Nothing)
		Duplicate = Number;
	Table[Number] = Function;
}

BYTE GRegisterNative(INT Number, const Native& Function)
{
	Register(GNatives, Number, Function, GNativeDuplicate);
	return 0;
}

BYTE GRegisterCast(INT Number, const Native& Function)
{
	Register(GCasts, Number, Function, GCastDuplicate);
	return 0;
}

/*-----------------------------------------------------------------------------
	Warnings, and script that never ends.
-----------------------------------------------------------------------------*/

void FFrame::Serialize(const TCHAR* Text, EName Event)
{
	guard(FFrame::Serialize);
	const FString Message = FString::Printf(TEXT("%s (%s:%04X) "), Object->GetFullName(), Node->GetFullName(), Position()) + Text;
	if (Event == NAME_Critical || GIsStrict)
		appErrorf(TEXT("%s"), *Message);
	debugf(NAME_ScriptWarning, TEXT("%s"), *Message);
	unguard;
}

INT GJumps = 0;
static INT CallDepth = 0;

void GInitRunaway()
{
	GJumps = CallDepth = 0;
}

void StopEndlessScript(FFrame& Stack)
{
	if (!ParseParam(appCmdLine(), TEXT("norunaway")) && (!GDebugger || !GDebugger->NotifyInfiniteLoop()))
		Stack.Logf(NAME_Critical, TEXT("Runaway loop detected (over %i iterations)"), MaxJumps);
	GJumps = 0;
}

static void EnterCall(FFrame& Stack)
{
#if DO_GUARD
	if (++CallDepth <= MaxCallDepth)
		return;
	if (GDebugger && GDebugger->NotifyInfiniteLoop())
		CallDepth = 0;
	else
		Stack.Logf(NAME_Critical, TEXT("Infinite script recursion (%i calls) detected"), MaxCallDepth);
#endif
}

/*-----------------------------------------------------------------------------
	Calls.
-----------------------------------------------------------------------------*/

// The parameters of a call that belong to the caller. The memory for each comes from the stack of the C++ function.
class FOutParmList
{
public:
	FOutParmList(FFrame& Stack) : End(&Stack.OutParms)	{ *End = NULL; }

	void Add(void* Memory, UProperty* Property, BYTE* Place)
	{
		FOutParmRec* const Parm = (FOutParmRec*)Memory;
		Parm->Property = Property;
		Parm->PropAddr = Place;
		Parm->NextOutParm = NULL;
		*End = Parm;
		End = &Parm->NextOutParm;
	}

private:
	FOutParmRec** End;
};

// Calls a function with the parameters that come next in the code of the caller.
void UObject::CallFunction(FFrame& Stack, RESULT_DECL, UFunction* Function)
{
	guard(UObject::CallFunction);
	const DWORD Flags = Function->FunctionFlags;
	UBOOL Runs = Flags & FUNC_Defined;
	if (Function->iNative || Flags & FUNC_Native)
	{
		// It takes its parameters itself, unless it only runs on the other side.
		BYTE Parms[1024];
		if (Function->iNative || !ProcessRemoteFunction(Function, Parms, &Stack))
		{
			(this->*Function->Func)(Stack, Result);
			return;
		}
		Runs = 0;
	}

	BYTE* const Locals = (BYTE*)appAlloca(Function->PropertiesSize);
	appMemzero(Locals, Function->PropertiesSize);
	FFrame Callee(this, Function, 0, Locals, &Stack);
	FOutParmList OutParms(Callee);
	UProperty* Parm = (UProperty*)Function->Children;
	for (; *Stack.Code != EX_EndFunctionParms; Parm = (UProperty*)Parm->Next)
	{
		BYTE* const Local = Locals + Parm->Offset;
		GPropAddr = NULL;
		GPropObject = NULL;
		if (!(Parm->PropertyFlags & CPF_OutParm))
		{
			Stack.Step(Stack.Object, Local);
			continue;
		}
		// What is left out or no variable gets its place in the locals.
		Stack.Step(Stack.Object, NULL);
		OutParms.Add(appAlloca(sizeof(FOutParmRec)), Parm, GPropAddr ? GPropAddr : Local);
		if (GPropObject && GProperty && GProperty->PropertyFlags & CPF_Net && !(Parm->PropertyFlags & CPF_Const))
			GPropObject->NetDirty(GProperty);
	}
	++Stack.Code;
	for (; Parm && Parm->PropertyFlags & CPF_OptionalParm; Parm = (UProperty*)Parm->Next)
		if (Parm->PropertyFlags & CPF_OutParm)
			OutParms.Add(appAlloca(sizeof(FOutParmRec)), Parm, Locals + Parm->Offset);
	Stack.StepDebugInfo();		// Before the function runs, debuggers want it in this order.

	if (Runs)
		(this->*Function->Func)(Callee, Result);

	// Nothing was put into the locals of parameters that belong to the caller, except of those that can be left out.
	for (UProperty* Property = Function->ConstructorLink; Property; Property = Property->ConstructorLinkNext)
		if ((Property->PropertyFlags & (CPF_OutParm | CPF_OptionalParm)) != CPF_OutParm)
			Property->DestroyValue(Locals + Property->Offset);
	unguardf((TEXT("function [%s]"), Function ? Function->GetFullName() : TEXT("NULL")));
}

// Runs a function of script: UFunction::Func of all that are not native.
void UObject::ProcessInternal(FFrame& Stack, RESULT_DECL)
{
	UFunction* const Function = (UFunction*)Stack.Node;
	const DWORD Singular = Function->FunctionFlags & FUNC_Singular;		// The flag of the object has the same value.
	if (ProcessRemoteFunction(Function, Stack.Locals, NULL) || !IsProbing(Function->GetFName()) || ObjectFlags & Singular)
		return;
	ObjectFlags |= Singular;
	EnterCall(Stack);

	BYTE Unused[MAX_CONST_SIZE];
	appMemzero(Unused, sizeof(FString));
	if (GDebugger)
		GDebugger->Enter(Stack);
	while (*Stack.Code != EX_Return)
	{
		if (GDebugger)
			GDebugger->Statement(Stack);
		Stack.Step(Stack.Object, Unused);
	}
	if (GDebugger)
		GDebugger->Statement(Stack);
	++Stack.Code;
	Stack.Step(Stack.Object, Result);
	Stack.StepDebugInfo();
	if (GDebugger)
		GDebugger->Leave();

	ObjectFlags &= ~Singular;
	--CallDepth;
}

// Counts the time that script needs, without the calls inside of calls.
struct FScriptClock
{
	FScriptClock()		{ if (++GScriptEntryTag == 1) GScriptCycles -= appCycles(); }
	~FScriptClock()		{ if (--GScriptEntryTag == 0) GScriptCycles += appCycles(); }
};

// Calls a function from C++. Parms has the parameters and then the result, laid out like in script.
void UObject::ProcessEvent(UFunction* Function, void* Parms, void* UnusedResult)
{
	guard(UObject::ProcessEvent);
	if (!GIsScriptable)
		return;		// In the editor there may be no function.
	const DWORD Flags = Function->FunctionFlags;
	if (Function->iNative || !(Flags & (FUNC_Native | FUNC_Defined)) || !IsProbing(Function->GetFName()) || IsPendingKill())
		return;
	if (Flags & FUNC_Native && ProcessRemoteFunction(Function, Parms, NULL))
		return;
	checkSlow(!Function->ParmsSize || Parms);

	FScriptClock Clock;
	BYTE* const Locals = (BYTE*)appAlloca(Function->PropertiesSize);
	appMemcpy(Locals, Parms, Function->ParmsSize);
	appMemzero(Locals + Function->ParmsSize, Function->PropertiesSize - Function->ParmsSize);
	FFrame Stack(this, Function, 0, Locals);
	if (Flags & FUNC_HasOutParms)
	{
		FOutParmList OutParms(Stack);
		for (UProperty* Parm = (UProperty*)Function->Children; Parm && (Parm->PropertyFlags & (CPF_Parm | CPF_ReturnParm)) == CPF_Parm; Parm = (UProperty*)Parm->Next)
			if (Parm->PropertyFlags & CPF_OutParm)
				OutParms.Add(appAlloca(sizeof(FOutParmRec)), Parm, (BYTE*)Parms + Parm->Offset);
	}
	(this->*Function->Func)(Stack, (BYTE*)Parms + Function->ReturnValueOffset);

	// Parameters go back to C++, which destroys them: the function may have changed its copy.
	for (UProperty* Property = Function->ConstructorLink; Property; Property = Property->ConstructorLinkNext)
		if (Property->Offset >= Function->ParmsSize)
			Property->DestroyValue(Locals + Property->Offset);
		else if (!(Property->PropertyFlags & CPF_OutParm))
			appMemcpy((BYTE*)Parms + Property->Offset, Locals + Property->Offset, Property->ArrayDim * Property->ElementSize);
	unguardf((TEXT("(%s, %s)"), GetFullName(), Function->GetFullName()));
}

UObject* DelegateTarget(FScriptDelegate& Delegate)
{
	if (Delegate.Object && Delegate.Object->IsPendingKill())
	{
		Delegate.Object = NULL;
		Delegate.FunctionName = NAME_None;
	}
	return Delegate.Object;
}

// Without a target the function with the name of the delegate runs.
void UObject::ProcessDelegate(FName DelegateName, FScriptDelegate* Delegate, void* Parms, void* UnusedResult)
{
	guard(UObject::ProcessDelegate);
	if (!GIsScriptable)
		return;
	UFunction* const Default = FindFunctionChecked(DelegateName);
	UObject* const Target = Default->FunctionFlags & FUNC_Delegate ? DelegateTarget(*Delegate) : NULL;
	if (Target)
		Target->ProcessEvent(Target->FindFunctionChecked(Delegate->FunctionName), Parms, UnusedResult);
	else
		ProcessEvent(Default, Parms, UnusedResult);
	unguard;
}

// Only actors have code of states that goes on by itself, and another side.
void UObject::ProcessState(FLOAT DeltaSeconds)
{}

UBOOL UObject::ProcessRemoteFunction(UFunction* Function, void* Parms, FFrame* Stack)
{
	return 0;
}

/*-----------------------------------------------------------------------------
	States.
-----------------------------------------------------------------------------*/

static UState* FindAutoState(UClass* Class)
{
	if (Class->StateFlags & STATE_Auto)		// The class itself, it has no such state.
		return NULL;
	for (TFieldIterator<UState, CLASS_IsAUState> It(Class); It; ++It)
		if (It->StateFlags & STATE_Auto)
			return *It;
	debugf(NAME_Warning, TEXT("Class %s not marked as auto but should be"), Class->GetName());
	return NULL;
}

// Goes to a state, to that with STATE_Auto or to none, but not to a label in it. EndState and BeginState are called when it is
// another state, BeginState also with bReset. If one of them goes to a state itself, the result says that.
EGotoState UObject::GotoState(FName NewState, UBOOL bReset, UBOOL bSkipNotifications)
{
	guard(UObject::GotoState);
	if (!StateFrame)
		return GOTOSTATE_NotFound;
	StateFrame->LatentAction = 0;
	const FName OldState = StateFrame->StateNode != Class ? StateFrame->StateNode->GetFName() : FName(NAME_None);
	UState* Node = NewState == NAME_Auto ? FindAutoState(Class) : FindState(NewState);
	NewState = Node ? Node->GetFName() : FName(NAME_None);
	if (!Node)
		Node = Class;

	if (OldState != NAME_None && NewState != OldState && !(ObjectFlags & RF_InEndState))
	{
		if (IsProbing(NAME_EndState))
		{
			ClearFlags(RF_StateChanged);
			if (!bSkipNotifications)
			{
				SetFlags(RF_InEndState);
				eventEndState();
				ClearFlags(RF_InEndState);
				if (ObjectFlags & RF_StateChanged)
					return GOTOSTATE_Preempted;
			}
		}
		// Debuggers have to forget the state, before its code is gone.
		if (bSkipNotifications)
		{
			if (GDebugger)
				GDebugger->DebugInfo(this, StateFrame, DI_PrevStackState, 0, 0);
		}
		else if (StateFrame->Node == StateFrame->StateNode)
			StateFrame->StepDebugInfo();
	}

	StateFrame->Node = StateFrame->StateNode = Node;
	StateFrame->Code = NULL;
	StateFrame->ProbeMask = (Node->ProbeMask | Class->ProbeMask) & Node->IgnoreMask;
	if (NewState == NAME_None)
		return GOTOSTATE_NotFound;
	if ((NewState != OldState || bReset) && IsProbing(NAME_BeginState))
	{
		ClearFlags(RF_StateChanged);
		if (!bSkipNotifications)
		{
			eventBeginState();
			if (ObjectFlags & RF_StateChanged)
				return GOTOSTATE_Preempted;
		}
	}
	SetFlags(RF_StateChanged);
	return GOTOSTATE_Success;
	unguard;
}

// Lets the code of the state go on at a label. Without it the code stops, and the result is 0.
UBOOL UObject::GotoLabel(FName Label)
{
	guard(UObject::GotoLabel);
	if (!StateFrame)
		return 0;
	StateFrame->LatentAction = 0;
	StateFrame->Code = NULL;
	if (Label == NAME_None)
		return 0;
	for (UState* State = StateFrame->StateNode; State; State = State->GetSuperState())
		if (State->LabelTableOffset != MAXWORD)
			for (const FLabelEntry* Entry = (const FLabelEntry*)&State->Script(State->LabelTableOffset); Entry->Name != NAME_None; ++Entry)
				if (Entry->Name == Label)
				{
					StateFrame->Node = State;
					StateFrame->Code = &State->Script(Entry->iCode);
					return 1;
				}
	return 0;
	unguard;
}
