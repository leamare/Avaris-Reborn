// The instructions of script: variables, constants, assignments, calls and the way through the code.
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
//
// An instruction for a variable says where it is: GPropAddr has its place, GProperty what it is, and GPropObject has the object
// if others over the net have to hear of changes. Without a place there is no variable. Result can be NULL for these only.
#include "CorePrivate.h"
#include "ScriptLimits.h"
#include "ScriptNatives.h"

static void SetPlace(BYTE* Place, UProperty* Property, UObject* Object)
{
	GPropAddr = Place;
	GProperty = Property;
	GPropObject = Object;
}

static void CopyPlace(RESULT_DECL)
{
	if (Result)
		GProperty->CopyCompleteValue(Result, GPropAddr);
}

/*-----------------------------------------------------------------------------
	Variables.
-----------------------------------------------------------------------------*/

SCRIPT_CODE(EX_LocalVariable, LocalVariable)
{
	UProperty* const Property = (UProperty*)Stack.ReadObject();
	SetPlace(Stack.Locals + Property->Offset, Property, NULL);
	CopyPlace(Result);
}

SCRIPT_CODE(EX_LocalOutVariable, LocalOutVariable)
{
	UProperty* const Property = (UProperty*)Stack.ReadObject();
	const FOutParmRec* Parm = Stack.OutParms;
	while (Parm->Property != Property)
		Parm = Parm->NextOutParm;
	SetPlace(Parm->PropAddr, Property, NULL);
	CopyPlace(Result);
}

SCRIPT_CODE(EX_InstanceVariable, InstanceVariable)
{
	UProperty* const Property = (UProperty*)Stack.ReadObject();
	SetPlace((BYTE*)this + Property->Offset, Property, this);
	CopyPlace(Result);
}

SCRIPT_CODE(EX_DefaultVariable, DefaultVariable)
{
	UProperty* const Property = (UProperty*)Stack.ReadObject();
	SetPlace((BYTE*)GetClass()->GetDefaultsSafe(Property->Offset), Property, NULL);
	CopyPlace(Result);
}

SCRIPT_CODE(EX_NativeParm, NativeParm)
{
	UProperty* const Property = (UProperty*)Stack.ReadObject();
	if (!Result)
		return;
	GPropAddr = Stack.Locals + Property->Offset;
	GPropObject = NULL;
	Property->CopyCompleteValue(Result, GPropAddr);
}

SCRIPT_CODE(EX_BoolVariable, BoolVariable)
{
	UProperty* const Property = (UProperty*)Stack.PeekObject(1);
	Stack.Step(this, NULL);
	GProperty = Property;
	GPropObject = this;
	if (Result)
		*(BITFIELD*)Result = GPropAddr && *(BITFIELD*)GPropAddr & ((UBoolProperty*)Property)->BitMask;
}

// Gives its place without a copy of the value.
static UBOOL IsPlainVariable(BYTE Token)
{
	switch (Token)
	{
		case EX_LocalVariable:
		case EX_LocalOutVariable:
		case EX_InstanceVariable:
		case EX_DefaultVariable:
		case EX_StructMember:
			return 1;
	}
	return 0;
}

SCRIPT_CODE(EX_StructMember, StructMember)
{
	UProperty* const Member = (UProperty*)Stack.ReadObject();
	UStruct* const Struct = CastChecked<UStruct>(Member->GetOuter());
	GPropAddr = NULL;
	if (IsPlainVariable(*Stack.Code))
		Stack.Step(this, NULL);
	else
	{
		BYTE* const Value = (BYTE*)appAlloca(Struct->PropertiesSize);
		appMemzero(Value, Struct->PropertiesSize);
		Stack.Step(this, Value);
		BYTE* const Place = GPropAddr;
		if (Result)
			Member->CopyCompleteValue(Result, Value + Member->Offset);
		for (UProperty* Property = Struct->ConstructorLink; Property; Property = Property->ConstructorLinkNext)
			Property->DestroyValue(Value + Property->Offset);
		SetPlace(Place ? Place + Member->Offset : NULL, Member, this);
		return;
	}
	if (!GPropAddr)			// A member of a struct that is not there.
	{
		SetPlace(NULL, Member, this);
		if (Result)
			appMemzero(Result, Member->ElementSize * Member->ArrayDim);
		return;
	}
	SetPlace(GPropAddr + Member->Offset, Member, this);
	CopyPlace(Result);
}

CORE_API BYTE* (*GArrayOverflow)(UProperty* Property, INT Index) = NULL;

SCRIPT_CODE(EX_ArrayElement, ArrayElement)
{
	INT Index = 0;
	Stack.Step(Stack.Object, &Index);
	GProperty = NULL;
	Stack.Step(this, NULL);
	GPropObject = this;
	if (!GProperty || !GPropAddr)
		return;
	const INT Count = GProperty->ArrayDim;
	if (Index >= Count && GArrayOverflow)
	{
		// Some fixed arrays have further elements elsewhere.
		if (BYTE* const Further = GArrayOverflow(GProperty, Index))
		{
			GPropAddr = Further;
			if (Result)
				GProperty->CopySingleValue(Result, GPropAddr);
			return;
		}
	}
	if (Index < 0 || Index >= Count)
	{
		Stack.Logf(NAME_Error, TEXT("Accessed array '%s' out of bounds (%i/%i)"), GProperty->GetName(), Index, Count);
		Index = Clamp(Index, 0, Count - 1);
	}
	GPropAddr += Index * GProperty->ElementSize;
	if (Result)
		GProperty->CopySingleValue(Result, GPropAddr);
}

/*-----------------------------------------------------------------------------
	Arrays that grow.
-----------------------------------------------------------------------------*/

// The array that the next instruction names. NULL when the object that has it is None.
static FArray* NextArray(FFrame& Stack, UObject* Context, UProperty*& Inner)
{
	GProperty = NULL;
	GPropAddr = NULL;
	Stack.Step(Context, NULL);
	GPropObject = Context;
	UArrayProperty* const Property = GPropAddr ? Cast<UArrayProperty>(GProperty) : NULL;
	Inner = Property ? Property->Inner : NULL;
	return Property ? (FArray*)GPropAddr : NULL;
}

static void DestroyItems(FArray* Array, UProperty* Inner, INT Index, INT Count)
{
	if (Inner->PropertyFlags & CPF_NeedCtorLink)
		for (INT i = Index + Count - 1; i >= Index; --i)
			Inner->DestroyValue((BYTE*)Array->GetData() + i * Inner->ElementSize);
	Array->Remove(Index, Count, Inner->ElementSize);
}

SCRIPT_CODE(EX_DynArrayElement, DynArrayElement)
{
	INT Index = 0;
	Stack.Step(Stack.Object, &Index);
	UProperty* Inner;
	FArray* const Array = NextArray(Stack, this, Inner);
	if (!Array)
		return;
	if (Index < 0 || Index >= Array->Num())
	{
		// Only an assignment makes the array longer.
		if (Result || Index < 0)
		{
			Stack.Logf(TEXT("Accessed array '%s' out of bounds (%i/%i)"), GProperty->GetName(), Index, Array->Num());
			GPropAddr = NULL;
			GPropObject = NULL;
			if (Result)
				appMemzero(Result, Inner->ElementSize);
			return;
		}
		Array->AddZeroed(Inner->ElementSize, Index - Array->Num() + 1);
	}
	GPropAddr = (BYTE*)Array->GetData() + Index * Inner->ElementSize;
	if (Result)
		Inner->CopySingleValue(Result, GPropAddr);
}

SCRIPT_CODE(EX_DynArrayLength, DynArrayLength)
{
	UProperty* Inner;
	const FArray* const Array = NextArray(Stack, this, Inner);
	if (!Array)
		return;
	if (Result)
		*(INT*)Result = Array->Num();
	else
		GRuntimeUCFlags |= RUC_ArrayLengthSet;
}

SCRIPT_CODE(EX_DynArrayInsert, DynArrayInsert)
{
	UProperty* Inner;
	FArray* const Array = NextArray(Stack, this, Inner);
	P_GET_INT(Index);
	P_GET_INT(Count);
	if (!Array || !Count)
		return;
	if (Count < 0)
	{
		Stack.Logf(TEXT("Attempt to insert a negative number of elements"));
		return;
	}
	if (Index < 0 || Index > Array->Num())
	{
		Stack.Logf(TEXT("Attempt to insert %i elements at %i an %i-element array"), Count, Index, Array->Num());
		Index = Clamp(Index, 0, Array->Num());
	}
	Array->InsertZeroed(Index, Count, Inner->ElementSize);
}

SCRIPT_CODE(EX_DynArrayRemove, DynArrayRemove)
{
	UProperty* Inner;
	FArray* const Array = NextArray(Stack, this, Inner);
	P_GET_INT(Index);
	P_GET_INT(Count);
	if (!Array || !Count)
		return;
	const INT Num = Array->Num();
	if (Count < 0)
	{
		Stack.Logf(TEXT("Attempt to remove a negative number of elements"));
		return;
	}
	if (Index < 0 || Index >= Num || Count > Num - Index)
	{
		if (Count == 1)
			Stack.Logf(TEXT("Attempt to remove element %i in an %i-element array"), Index, Num);
		else
			Stack.Logf(TEXT("Attempt to remove elements %i through %i in an %i-element array"), Index, (INT)((DWORD)Index + Count - 1), Num);
		Index = Clamp(Index, 0, Num);
		Count = Min(Count, Num - Index);
	}
	DestroyItems(Array, Inner, Index, Count);
}

SCRIPT_CODE(EX_DynArrayShuffle, DynArrayShuffle)
{
	UProperty* Inner;
	FArray* const Array = NextArray(Stack, this, Inner);
	const INT Num = Array ? Array->Num() : 0;
	for (INT i = 0; i < Num; ++i)
		Array->SwapElements(i, i + appRand() % (Num - i), Inner->ElementSize);
}

SCRIPT_CODE(EX_DynArrayAppendArray, DynArrayAppendArray)
{
	UProperty* Inner;
	UProperty* OtherInner;
	FArray* const Array = NextArray(Stack, this, Inner);
	const FArray* const Other = NextArray(Stack, this, OtherInner);
	const INT Count = Array && Other ? Other->Num() : 0;		// Now, it can be the same array.
	if (!Count)
		return;
	const INT Size = Inner->ElementSize, First = Array->Num();
	Array->AddZeroed(Size, Count);
	BYTE* const Dest = (BYTE*)Array->GetData() + First * Size;
	const BYTE* const Source = (const BYTE*)Other->GetData();
	if (Inner->PropertyFlags & CPF_NeedCtorLink)
		for (INT i = 0; i < Count; ++i)
			Inner->CopyCompleteValue(Dest + i * Size, (void*)(Source + i * Size));
	else
		appMemcpy(Dest, Source, Count * Size);
}

/*-----------------------------------------------------------------------------
	Something of another object.
-----------------------------------------------------------------------------*/

SCRIPT_CODE(EX_Self, Self)
{
	*(UObject**)Result = this;
}

// How much of the result has to become zero when the expression at Code is skipped. Packages have the size for pointers of 4
// bytes.
static INT SkippedSize(const FFrame& Stack, INT Size)
{
#if SERIAL_POINTER_INDEX
	const UProperty* Property = NULL;
	if (Size)
		switch (*Stack.Code)
		{
			case EX_InstanceVariable:
			case EX_DefaultVariable:
			case EX_StructMember:
				Property = Cast<UProperty>(Stack.PeekObject(1));
				break;
			case EX_FinalFunction:
				Property = CastChecked<UFunction>(Stack.PeekObject(1))->GetReturnProperty();
				break;
		}
	if (Property)
		return Property->ElementSize;
#endif
	return Size;
}

static const BYTE* SkippedTo = NULL;		// Where the code went on, when the last value was one of None.

// The object of the expression is None.
static void SkipContext(FFrame& Stack, RESULT_DECL)
{
	if (GDebugger)
		GDebugger->NotifyAccessedNone();
	INT Length = Stack.ReadWord();
	const INT PackageSize = *Stack.Code++;
	const INT Size = SkippedSize(Stack, PackageSize);
	// For a bool of the object around, where the script does not write Outer, the compiler forgot to count EX_BoolVariable.
	if (*Stack.Code == EX_BoolVariable)
		Length = Max<INT>(Length, 2 + sizeof(INT));
	Stack.Code += Length;
	SkippedTo = Stack.Code;
	SetPlace(NULL, NULL, NULL);
	if (Result)
		appMemzero(Result, Size);
}

enum { ContextHeaderSize = sizeof(_WORD) + 1 };		// The length of the expression and the size of its value.

SCRIPT_CODE(EX_Context, Context)
{
	UObject* Other = NULL;
	Stack.Step(this, &Other);
	if (Other)
	{
		Stack.Code += ContextHeaderSize;
		Stack.Step(Other, Result);
		return;
	}
	const TCHAR* const Name = GProperty ? GProperty->GetName() : TEXT("Unknown");
	if (GLineNumber != INDEX_NONE)
		Stack.Logf(TEXT("Accessed None '%s' on line %d"), Name, GLineNumber);
	else
		Stack.Logf(TEXT("Accessed None [%s]"), Name);
	SkipContext(Stack, Result);
}

SCRIPT_CODE(EX_ClassContext, ClassContext)
{
	UClass* Class = NULL;
	Stack.Step(Stack.Object, &Class);
	if (Class)
	{
		Stack.Code += ContextHeaderSize;
		Stack.Step(Class->GetDefaultObject(), Result);
		return;
	}
	if (GProperty)
		Stack.Logf(NAME_Error, TEXT("Accessed null class context '%s'"), GProperty->GetName());
	else
		Stack.Logf(NAME_Error, TEXT("Accessed null class context"));
	SkipContext(Stack, Result);
}

SCRIPT_CODE(EX_DynamicCast, DynamicCast)
{
	UClass* const Class = (UClass*)Stack.ReadObject();
	UObject* Object = NULL;
	Stack.Step(Stack.Object, &Object);
	*(UObject**)Result = Object && Object->IsA(Class) ? Object : NULL;
}

SCRIPT_CODE(EX_MetaCast, MetaCast)
{
	UClass* const Base = (UClass*)Stack.ReadObject();
	UObject* Object = NULL;
	Stack.Step(Stack.Object, &Object);
	UClass* const Class = Cast<UClass>(Object);
	*(UObject**)Result = Class && Class->IsChildOf(Base) ? Class : NULL;
}

SCRIPT_CODE(EX_PrimitiveCast, PrimitiveCast)
{
	const BYTE Cast = *Stack.Code++;
	(Stack.Object->*GCasts[Cast])(Stack, Result);
}

SCRIPT_CODE(EX_New, New)
{
	P_GET_OBJECT(UObject, Outer);
	P_GET_STR(Name);
	P_GET_INT(Flags);
	P_GET_OBJECT(UClass, Class);
#ifndef FINAL_RELEASE
	if (Flags & ~RF_ScriptMask)
		Stack.Logf(TEXT("new: Flags %08X not allowed"), Flags & ~RF_ScriptMask);
	if (Class && !(Class->ClassFlags & CLASS_Poolable))
		debugf(NAME_Warning, TEXT("Use of new() with a class (%s) that is not poolable"), Class->GetName());
#endif
	*(UObject**)Result = StaticConstructObject(Class, Outer ? Outer : GetTransientPackage(),
		Name.Len() ? FName(*Name) : FName(NAME_None), Flags & RF_ScriptMask, NULL, &Stack);
}

/*-----------------------------------------------------------------------------
	Assignments.
-----------------------------------------------------------------------------*/

static void SetLength(FFrame& Stack, FArray* Array, UProperty* Inner)
{
	INT Length = 0;
	Stack.Step(Stack.Object, &Length);
	Length = Max(Length, 0);
	const INT Num = Array->Num();
	if (Length > Num)
		Array->AddZeroed(Inner->ElementSize, Length - Num);
	else if (Length < Num)
		DestroyItems(Array, Inner, Length, Num - Length);
}

SCRIPT_CODE(EX_Let, Let)
{
	static BYTE Nowhere[MAX_CONST_SIZE];
	GPropAddr = NULL;
	Stack.Step(Stack.Object, NULL);
	BYTE* Place = GPropAddr;
	UProperty* const Property = GProperty;
	if (!Place)
	{
		if (GLineNumber != INDEX_NONE)
			Stack.Logf(NAME_ScriptWarning, TEXT("Attempt to assign variable through None on line %d"), GLineNumber);
		else
			Stack.Logf(NAME_ScriptWarning, TEXT("Attempt to assign variable through None"));
		appMemzero(Nowhere, sizeof(Nowhere));
		Place = GPropAddr = Nowhere;
	}
	else if (GPropObject && Property && Property->PropertyFlags & CPF_Net)
		GPropObject->NetDirty(Property);

	if (GRuntimeUCFlags & RUC_ArrayLengthSet)
	{
		GRuntimeUCFlags &= ~RUC_ArrayLengthSet;
		SetLength(Stack, (FArray*)Place, ((UArrayProperty*)Property)->Inner);
		return;
	}
	SkippedTo = NULL;
	Stack.Step(Stack.Object, Place);
#if SERIAL_POINTER_INDEX
	// Half of a pointer became zero, see SkippedSize: it is None.
	DWORD Halves[2];
	if (SkippedTo && Property && Place != Nowhere)
	{
		const UArrayProperty* const Array = Cast<UArrayProperty>(Property);
		if (const UObjectProperty* const Object = Cast<UObjectProperty>(Array ? Array->Inner : Property))
			if (appMemcpy(Halves, Place, sizeof(Halves)), !Halves[0] && Halves[1])
				appMemzero(Place, sizeof(Halves));
	}
#endif
}

SCRIPT_CODE(EX_LetBool, LetBool)
{
	SetPlace(NULL, NULL, NULL);
	Stack.Step(Stack.Object, NULL);
	BITFIELD* const Place = (BITFIELD*)GPropAddr;
	const UBoolProperty* const Property = (UBoolProperty*)GProperty;
	if (GPropObject && GProperty && GProperty->PropertyFlags & CPF_Net)
		GPropObject->NetDirty(GProperty);
	INT Value = 0;
	Stack.Step(Stack.Object, &Value);
	if (!Place)
		return;
	if (Value)
		*Place |= Property->BitMask;
	else
		*Place &= ~Property->BitMask;
}

SCRIPT_CODE(EX_LetDelegate, LetDelegate)
{
	SetPlace(NULL, NULL, NULL);
	Stack.Step(Stack.Object, NULL);
	FScriptDelegate* const Place = (FScriptDelegate*)GPropAddr;
	FScriptDelegate Value;
	Stack.Step(Stack.Object, &Value);
	if (Place)
		*Place = Value;
}

/*-----------------------------------------------------------------------------
	Calls.
-----------------------------------------------------------------------------*/

SCRIPT_CODE(EX_VirtualFunction, VirtualFunction)
{
	CallFunction(Stack, Result, FindFunctionChecked(Stack.ReadName()));
}

SCRIPT_CODE(EX_GlobalFunction, GlobalFunction)
{
	CallFunction(Stack, Result, FindFunctionChecked(Stack.ReadName(), 1));
}

SCRIPT_CODE(EX_FinalFunction, FinalFunction)
{
	CallFunction(Stack, Result, (UFunction*)Stack.ReadObject());
}

static FScriptDelegate& NextDelegate(FFrame& Stack, UObject* Object)
{
	return *(FScriptDelegate*)((BYTE*)Object + ((UProperty*)Stack.ReadObject())->Offset);
}

SCRIPT_CODE(EX_DelegateFunction, DelegateFunction)
{
	FScriptDelegate& Delegate = NextDelegate(Stack, this);
	UFunction* const Default = FindFunctionChecked(Stack.ReadName());
	UObject* const Target = Default->FunctionFlags & FUNC_Delegate ? DelegateTarget(Delegate) : NULL;
	if (Target)
		Target->CallFunction(Stack, Result, Target->FindFunctionChecked(Delegate.FunctionName));
	else
		CallFunction(Stack, Result, Default);
}

SCRIPT_CODE(EX_FinalDelegate, FinalDelegate)
{
	FScriptDelegate& Delegate = NextDelegate(Stack, this);
	Stack.ReadName();
	UFunction* const Default = (UFunction*)Stack.ReadObject();
	UObject* const Target = DelegateTarget(Delegate);
	if (Target)
		Target->CallFunction(Stack, Result, Target->FindFunctionChecked(Delegate.FunctionName));
	else
		CallFunction(Stack, Result, Default);
}

SCRIPT_CODE(EX_DelegateProperty, DelegateProperty)
{
	FScriptDelegate& Delegate = *(FScriptDelegate*)Result;
	Delegate.FunctionName = Stack.ReadName();
	Delegate.Object = Delegate.FunctionName == NAME_None ? NULL : this;
}

// Stands where a parameter was left out, and stays there for the next one.
SCRIPT_CODE(EX_EndFunctionParms, EndFunctionParms)
{
	GPropObject = NULL;
	--Stack.Code;
}

SCRIPT_CODE(EX_DestroyReturnValue, DestroyReturnValue)
{
	UProperty* const Property = (UProperty*)Stack.ReadObject();
	const INT Size = Property->ArrayDim * Property->ElementSize;
	BYTE* const Value = (BYTE*)appAlloca(Size);
	appMemzero(Value, Size);
	Stack.Step(Stack.Object, Value);
	Property->DestroyValue(Value);
}

// Native functions with a number above one byte.
#define HIGH_NATIVE(n) \
	SCRIPT_CODE(EX_ExtendedNative + n, HighNative##n) \
	{ \
		const BYTE Number = *Stack.Code++; \
		(this->*GNatives[n * 0x100 + Number])(Stack, Result); \
	}
HIGH_NATIVE(0)
HIGH_NATIVE(1)
HIGH_NATIVE(2)
HIGH_NATIVE(3)
HIGH_NATIVE(4)
HIGH_NATIVE(5)
HIGH_NATIVE(6)
HIGH_NATIVE(7)
HIGH_NATIVE(8)
HIGH_NATIVE(9)
HIGH_NATIVE(10)
HIGH_NATIVE(11)
HIGH_NATIVE(12)
HIGH_NATIVE(13)
HIGH_NATIVE(14)
HIGH_NATIVE(15)
#undef HIGH_NATIVE

/*-----------------------------------------------------------------------------
	The way through the code.
-----------------------------------------------------------------------------*/

void UObject::execUndefined(FFrame& Stack, RESULT_DECL)
{
	Stack.Logf(NAME_Critical, TEXT("Unknown code token %02X"), Stack.Code[-1]);
}

SCRIPT_CODE(EX_Nothing, Nothing)
{}

// Foreach. The native function that comes next runs the whole loop. For None there is none, the code goes on behind the loop.
SCRIPT_CODE(EX_Iterator, Iterator)
{
	BYTE Unused[MAX_CONST_SIZE];
	appMemzero(Unused, sizeof(FString));
	SkippedTo = NULL;
	Stack.Step(Stack.Object, Unused);
	if (Stack.Code && Stack.Code == SkippedTo)
	{
		const INT End = Stack.ReadWord();
		checkSlow(Stack.Node->Script(End) == EX_IteratorPop);
		Stack.Code = &Stack.Node->Script(End + 1);
	}
}

SCRIPT_CODE(EX_Stop, Stop)
{
	Stack.Code = NULL;
}

SCRIPT_CODE(EX_Jump, Jump)
{
	CountJump(Stack);
	Stack.Code = &Stack.Node->Script(Stack.ReadWord());
}

SCRIPT_CODE(EX_JumpIfNot, JumpIfNot)
{
	CountJump(Stack);
	const INT Target = Stack.ReadWord();
	UBOOL Value = 0;
	Stack.Step(Stack.Object, &Value);
	if (!Value)
		Stack.Code = &Stack.Node->Script(Target);
}

SCRIPT_CODE(EX_GotoLabel, GotoLabel)
{
	P_GET_NAME(Label);
	if (!GotoLabel(Label))
		Stack.Logf(TEXT("GotoLabel (%s): Label not found"), *Label);
}

SCRIPT_CODE(EX_Conditional, Conditional)
{
	UBOOL Value = 0;
	Stack.Step(Stack.Object, &Value);
	const INT FirstLength = Stack.ReadWord();
	if (!Value)
	{
		Stack.Code += FirstLength + sizeof(_WORD);
		Stack.Step(Stack.Object, Result);
		return;
	}
	Stack.Step(Stack.Object, Result);
	const INT SecondLength = Stack.ReadWord();
	Stack.Code += SecondLength;
}

// Values up to the size of a text, that is what the compiler lets through.
struct FSwitchValue
{
	BYTE Data[MAX_CONST_SIZE];

	void Read(FFrame& Stack)
	{
		appMemzero(Data, sizeof(FString));
		Stack.Step(Stack.Object, Data);
	}
	FString& Text()						{ return *(FString*)Data; }
};

SCRIPT_CODE(EX_Switch, Switch)
{
	// Texts have the size 0. For 4 bytes that are an object the whole pointer counts, else the rest is zero.
	INT Size = *Stack.Code++;
	const UBOOL IsText = !Size;
	if (Size == sizeof(INT))
		Size = sizeof(void*);
	FSwitchValue Value, Case;
	Value.Read(Stack);
	for (;;)
	{
		++Stack.Code;
		const INT Next = Stack.ReadWord();
		if (Next == MAXWORD)			// The default, or the end.
			break;
		Case.Read(Stack);
		UBOOL Same;
		if (IsText)
		{
			Same = Value.Text() == Case.Text();
			Case.Text().~FString();
		}
		else
			Same = !appMemcmp(Value.Data, Case.Data, Size);
		if (Same)
			break;
		Stack.Code = &Stack.Node->Script(Next);
	}
	if (IsText)
		Value.Text().~FString();
}

// Reached from the case before it.
SCRIPT_CODE(EX_Case, Case)
{
	if (Stack.ReadWord() == MAXWORD)
		return;
	const UBOOL IsText = *Stack.Code == EX_StringConst || *Stack.Code == EX_UnicodeStringConst;
	FSwitchValue Value;
	Value.Read(Stack);
	if (IsText)
		Value.Text().~FString();
}

SCRIPT_CODE(EX_Assert, Assert)
{
	const INT Line = Stack.ReadWord();
	UBOOL Value = 0;
	Stack.Step(Stack.Object, &Value);
	if (!Value && (!GDebugger || !GDebugger->NotifyAssertionFailed(Line)))
		Stack.Logf(NAME_Critical, TEXT("Assertion failed, line %i"), Line);
}

// In front of a call or a jump, for messages with the number of the line.
SCRIPT_CODE(EX_LineNumber, LineNumber)
{
	GLineNumber = Stack.ReadWord();
	Stack.Step(Stack.Object, Result);
}

SCRIPT_CODE(EX_DebugInfo, DebugInfo)
{
	const INT Version = 100;
	if (Stack.ReadInt() != Version)
	{
		Stack.Code -= sizeof(INT) + 1;		// The byte was something else.
		return;
	}
	GLineNumber = Stack.ReadInt();
	const INT Position = Stack.ReadInt();
	const BYTE Kind = *Stack.Code++;
	if (GDebugger)
		GDebugger->DebugInfo(this, &Stack, Kind, GLineNumber, Position);
}

/*-----------------------------------------------------------------------------
	Values.
-----------------------------------------------------------------------------*/

SCRIPT_CODE(EX_IntConst, IntConst)			{ *(INT*)Result = Stack.ReadInt(); }
SCRIPT_CODE(EX_IntConstByte, IntConstByte)	{ *(INT*)Result = *Stack.Code++; }
SCRIPT_CODE(EX_IntZero, IntZero)			{ *(INT*)Result = 0; }
SCRIPT_CODE(EX_IntOne, IntOne)				{ *(INT*)Result = 1; }
SCRIPT_CODE(EX_True, True)					{ *(INT*)Result = 1; }
SCRIPT_CODE(EX_False, False)				{ *(INT*)Result = 0; }
SCRIPT_CODE(EX_ByteConst, ByteConst)		{ *(BYTE*)Result = *Stack.Code++; }
SCRIPT_CODE(EX_FloatConst, FloatConst)		{ *(FLOAT*)Result = Stack.ReadFloat(); }
SCRIPT_CODE(EX_NameConst, NameConst)		{ *(FName*)Result = Stack.ReadName(); }
SCRIPT_CODE(EX_ObjectConst, ObjectConst)	{ *(UObject**)Result = Stack.ReadObject(); }
SCRIPT_CODE(EX_NoObject, NoObject)			{ *(UObject**)Result = NULL; }

// Numbers one after the other in the code.
template <INT Count> static void ReadNumbers(FFrame& Stack, RESULT_DECL)
{
	appMemcpy(Result, Stack.Code, Count * sizeof(INT));
	Stack.Code += Count * sizeof(INT);
}
SCRIPT_CODE(EX_VectorConst, VectorConst)		{ ReadNumbers<3>(Stack, Result); }
SCRIPT_CODE(EX_RotationConst, RotationConst)	{ ReadNumbers<3>(Stack, Result); }
SCRIPT_CODE(EX_RangeConst, RangeConst)			{ ReadNumbers<2>(Stack, Result); }

SCRIPT_CODE(EX_StringConst, StringConst)
{
	*(FString*)Result = appFromAnsi((const ANSICHAR*)Stack.Code);
	while (*Stack.Code++)
		;
}

SCRIPT_CODE(EX_UnicodeStringConst, UnicodeStringConst)
{
	*(FString*)Result = appFromUnicode((const UNICHAR*)Stack.Code);
	while (Stack.ReadWord())
		;
}

static UBOOL SameStructs(FFrame& Stack, UObject* Context)
{
	UStruct* const Struct = (UStruct*)Stack.ReadObject();
	BYTE* const Values = (BYTE*)appAlloca(2 * Struct->PropertiesSize + 16);
	BYTE* const A = Align(Values, 16);
	BYTE* const B = A + Struct->PropertiesSize;
	appMemzero(A, 2 * Struct->PropertiesSize);
	Stack.Step(Context, A);
	Stack.Step(Context, B);
	const UBOOL Same = Struct->StructCompare(A, B);
	for (UProperty* Property = Struct->ConstructorLink; Property; Property = Property->ConstructorLinkNext)
	{
		Property->DestroyValue(A + Property->Offset);
		Property->DestroyValue(B + Property->Offset);
	}
	return Same;
}
SCRIPT_CODE(EX_StructCmpEq, StructCmpEq)	{ *(DWORD*)Result = SameStructs(Stack, this); }
SCRIPT_CODE(EX_StructCmpNe, StructCmpNe)	{ *(DWORD*)Result = !SameStructs(Stack, this); }
