// The machine that runs script: expressions, arrays, the way through the code, calls, delegates and script that never ends.
#include <errno.h>
#include "CorePrivate.h"
#include "FConfigCacheIni.h"
#include "Messages.h"
#include "SystemFiles.h"
#include "ScriptTrust.h"

#include <stdio.h>

extern "C" { TCHAR GPackage[] = TEXT("ScriptMachineTests"); }

static INT Failures = 0;
static void Expect(bool Condition, const char* What)
{
	if (Condition)
		return;
	++Failures;
	fprintf(stderr, "FAIL: %s\n", What);
}

class UThing : public UObject
{
	DECLARE_CLASS(UThing, UObject, 0, ScriptMachineTests)

	FScriptDelegate Delegate;
	UThing()	{ appMemzero(&Delegate, sizeof(Delegate)); }
};
IMPLEMENT_CLASS(UThing);

// Counts what is said, and errors come back as exceptions.
struct FCountingLog : public FOutputDeviceError
{
	INT Lines = 0;
	void Serialize(const TCHAR* Text, EName Event)
	{
		++Lines;
		if (this == (FCountingLog*)GError)
			throw Text;
	}
	void HandleError() {}
};
static FCountingLog Log, Errors;

/*-----------------------------------------------------------------------------
	Functions made by hand.
-----------------------------------------------------------------------------*/

// Operands follow their instruction: Code << EX_IntConst << 5.
struct FCode
{
	UFunction* const Function;
	TArray<BYTE>& Script;

	explicit FCode(UFunction* InFunction) : Function(InFunction), Script(InFunction->Script)	{ Script.Empty(); }

	template <class T> FCode& Put(const T& Value)
	{
		const INT Index = Script.Add(sizeof(T));
		appMemcpy(&Script(Index), &Value, sizeof(T));
		return *this;
	}
	FCode& operator<<(EExprToken Token)		{ return Put((BYTE)Token); }
	FCode& operator<<(INT Value)			{ return Put(Value); }
	FCode& operator<<(FLOAT Value)			{ return Put(Value); }
	FCode& operator<<(FName Name)			{ return Put(Name); }
	FCode& operator<<(UObject* Object)		{ return Put((INT)SerialPointerIndex(Object)); }
	FCode& Byte(INT Value)					{ return Put((BYTE)Value); }
	FCode& Word(INT Value)					{ return Put((_WORD)Value); }
	FCode& Text(const ANSICHAR* Text)
	{
		*this << EX_StringConst;
		do
			Byte(*Text);
		while (*Text++);
		return *this;
	}
	FCode& Local(UProperty* Property)		{ return *this << (Cast<UBoolProperty>(Property) ? EX_BoolVariable : EX_Nothing) << EX_LocalVariable << Property; }
	FCode& Get(UProperty* Property)			{ return *this << EX_LocalVariable << Property; }
	FCode& Native(INT Number)				{ return Number < 0x100 ? Byte(Number) : Byte(EX_ExtendedNative + Number / 0x100).Byte(Number % 0x100); }
	FCode& Set(UProperty* Property)			{ return *this << EX_Let << EX_LocalVariable << Property; }
	FCode& End()							{ return *this << EX_EndFunctionParms; }

	// Jumps get their target later.
	INT Here() const						{ return Script.Num(); }
	INT Target()							{ Word(0); return Here() - (INT)sizeof(_WORD); }
	void Aim(INT Place, INT Where)			{ const _WORD Value = Where; appMemcpy(&Script(Place), &Value, sizeof(Value)); }
	void Aim(INT Place)						{ Aim(Place, Here()); }
};

static UFunction* MakeFunction(const TCHAR* Name, DWORD Flags = 0)
{
	UFunction* const Function = new(UThing::StaticClass(), Name, RF_Public) UFunction(NULL);
	Function->FunctionFlags = FUNC_Defined | Flags;
	Function->Func = &UObject::ProcessInternal;
	return Function;
}
template <class T, class... A> static T* Add(UField* Owner, const TCHAR* Name, DWORD Flags = 0, A... Rest)
{
	return new(Owner, Name, RF_Public) T(EC_CppProperty, 0, TEXT("Test"), Flags, Rest...);
}
// The last property that was added is the first one in the list.
static void Finish(UStruct* Struct)
{
	UField* Turned = NULL;
	for (UField* Field = Struct->Children; Field; )
	{
		UField* const Next = Field->Next;
		Field->Next = Turned;
		Turned = Field;
		Field = Next;
	}
	Struct->Children = Turned;
	FArchive Ar;
	Struct->Link(Ar, 1);
	if (UFunction* const Function = Cast<UFunction>(Struct))
		for (UProperty* Parm = (UProperty*)Function->Children; Parm && Parm->PropertyFlags & CPF_Parm; Parm = (UProperty*)Parm->Next)
		{
			++Function->NumParms;
			Function->ParmsSize = Parm->Offset + Parm->GetSize();
			if (Parm->PropertyFlags & CPF_ReturnParm)
				Function->ReturnValueOffset = Parm->Offset;
		}
}

// One function with a variable of each kind. A test writes its code and runs it.
static UFunction* Main;
static UStruct* Pair;
static UIntProperty *A, *B, *PairFirst;
static UBoolProperty* Flag;
static UFloatProperty* Number;
static UByteProperty* Small;
static UStrProperty *Text, *PairText;
static UObjectProperty* Object;
static UStructProperty *Vector, *Both;
static UArrayProperty *Numbers, *Words;
static UDelegateProperty* Handler;
static UThing* Thing;

static BYTE Locals[1024];
template <class T> static T& Value(UProperty* Property)		{ return *(T*)(Locals + Property->Offset); }

static void Clear()
{
	for (UProperty* Property = Main->ConstructorLink; Property; Property = Property->ConstructorLinkNext)
		Property->DestroyValue(Locals + Property->Offset);
	appMemzero(Locals, sizeof(Locals));
	Log.Lines = 0;
	GInitRunaway();
}
// Runs statements until EX_Return.
static void Run(FCode& Code)
{
	Code << EX_Return << EX_Nothing;
	FFrame Stack(Thing, Main, 0, Locals);
	Thing->ProcessInternal(Stack, NULL);
	Expect(Stack.Position() == Code.Here(), "the code is read to its end");
}

static void Build()
{
	UStruct* const VectorType = new(UObject::GetTransientPackage(), TEXT("Vector"), RF_Public) UStruct(NULL);
	Add<UFloatProperty>(VectorType, TEXT("X"));
	Add<UFloatProperty>(VectorType, TEXT("Y"));
	Add<UFloatProperty>(VectorType, TEXT("Z"));
	Finish(VectorType);
	Pair = new(UObject::GetTransientPackage(), TEXT("Pair"), RF_Public) UStruct(NULL);
	PairText = Add<UStrProperty>(Pair, TEXT("PairText"));
	PairFirst = Add<UIntProperty>(Pair, TEXT("First"));
	Finish(Pair);

	Main = MakeFunction(TEXT("Main"));
	A = Add<UIntProperty>(Main, TEXT("A"));
	B = Add<UIntProperty>(Main, TEXT("B"));
	Flag = Add<UBoolProperty>(Main, TEXT("Flag"));
	Number = Add<UFloatProperty>(Main, TEXT("Number"));
	Small = Add<UByteProperty>(Main, TEXT("Small"));
	Text = Add<UStrProperty>(Main, TEXT("Text"));
	Object = Add<UObjectProperty>(Main, TEXT("Object"), 0, UObject::StaticClass());
	Vector = Add<UStructProperty>(Main, TEXT("Place"), 0, VectorType);
	Both = Add<UStructProperty>(Main, TEXT("Both"), 0, Pair);
	Numbers = Add<UArrayProperty>(Main, TEXT("Numbers"));
	Add<UIntProperty>(Numbers, TEXT("Element"));
	Words = Add<UArrayProperty>(Main, TEXT("Words"));
	Add<UStrProperty>(Words, TEXT("Word"));
	Handler = Add<UDelegateProperty>(Main, TEXT("Handler"));
	Finish(Main);
	Main->AddToRoot();
	Thing = new(UObject::GetTransientPackage(), TEXT("Thing")) UThing;
	Thing->AddToRoot();
}

/*-----------------------------------------------------------------------------
	Expressions.
-----------------------------------------------------------------------------*/

static void TestExpressions()
{
	{
		Clear();		// A = 3 + 7 * 1; B = -A; A -= 100
		FCode Code(Main);
		Code.Set(A).Native(146) << EX_IntConst << 3;
		Code.Native(144) << EX_IntConstByte;
		Code.Byte(7) << EX_IntOne;
		Code.End().End().Set(B).Native(143).Get(A).End();
		Code.Native(162).Get(A) << EX_IntConst << 100;
		Code.End();
		Run(Code);
		Expect(Value<INT>(B) == -10 && Value<INT>(A) == -90, "int");
	}
	{
		Clear();		// Number = VSizeSq(vect(1,2,2)): a number of two bytes
		FCode Code(Main);
		Code.Set(Number).Native(1002) << EX_VectorConst << 1.f << 2.f << 2.f;
		Code.End().Set(Vector).Native(0x80 + 87) << EX_VectorConst << 1.f << 2.f << 2.f;
		Code.Get(Vector).End() << EX_LetBool;
		Code.Local(Flag) << EX_True;
		Run(Code);
		Expect(Value<FLOAT>(Number) == 9.f && Value<FVector>(Vector) == FVector(1, 2, 2), "vector");
		Expect(Value<BITFIELD>(Flag) == Flag->BitMask, "bool");
	}
	{
		Clear();		// A = 5 / 0; B = MinInt / -1; Number /= 0; Small /= 0
		Value<FLOAT>(Number) = 5.f;
		Value<BYTE>(Small) = 9;
		FCode Code(Main);
		Code.Set(A).Native(145) << EX_IntConst << 5 << EX_IntZero;
		Code.End().Set(B).Native(145) << EX_IntConst << (INT)0x80000000 << EX_IntConst << -1;
		Code.End().Native(183).Get(Number) << EX_FloatConst << 0.f;
		Code.End().Native(134).Get(Small) << EX_ByteConst;
		Code.Byte(0).End();
		Run(Code);
		Expect(Value<INT>(A) == 0 && Value<INT>(B) == (INT)0x80000000 && Value<FLOAT>(Number) == 0.f && Value<BYTE>(Small) == 9, "division by zero");
		Expect(Log.Lines == 3, "warnings about it");
	}
	{
		Clear();		// Flag = 0 && <not run>; then A = 1 || <not run>
		FCode Code(Main);
		for (const INT Operator : { 130, 132 })
		{
			Code.Set(Operator == 130 ? A : B).Native(Operator) << (Operator == 130 ? EX_False : EX_True) << EX_Skip;
			const INT Length = Code.Target(), Start = Code.Here();
			Code.Native(163).Get(Operator == 130 ? B : A).End().End();
			Code.Aim(Length, Code.Here() - Start);
		}
		Run(Code);
		Expect(Value<INT>(A) == 0 && Value<INT>(B) == 1, "what is not needed does not run");
	}
	{
		Clear();		// Text = "a-b-c"; Text -= "-"; Text -= ""; A = InStr(Text, "c")
		FCode Code(Main);
		Code.Set(Text).Text("a-b-c").Native(324).Get(Text).Text("-").End().Native(324).Get(Text).Text("").End();
		Code.Set(A).Native(126).Get(Text).Text("c").End();
		Code.Set(Vector) << EX_PrimitiveCast;
		Code.Byte(CST_StringToVector).Text("1.5,-2") << EX_Let << EX_StructMember << PairFirst << EX_LocalVariable << Both << EX_PrimitiveCast;
		Code.Byte(CST_StringToInt).Text("12") << EX_Let << EX_StructMember << PairText << EX_LocalVariable << Both << EX_PrimitiveCast;
		Code.Byte(CST_FloatToString) << EX_FloatConst << 0.5f;
		Run(Code);
		Expect(!appStrcmp(*Value<FString>(Text), TEXT("abc")) && Value<INT>(A) == 2, "text");
		Expect(Value<FVector>(Vector) == FVector(1.5f, -2, 0), "text to vector");
		Expect(*(INT*)(Locals + Both->Offset + PairFirst->Offset) == 12 && *(FString*)(Locals + Both->Offset + PairText->Offset) == TEXT("0.5000"), "members of a struct");
	}
	{
		Clear();		// A = Both.First == ...: two structs that are the same, then not
		FCode Code(Main);
		Code.Set(A) << EX_StructCmpEq << Pair << EX_LocalVariable << Both << EX_LocalVariable << Both;
		Code << EX_Let << EX_StructMember << PairText << EX_LocalVariable << Both;
		Code.Text("x").Set(B) << EX_StructCmpNe << Pair << EX_LocalVariable << Both << EX_LocalVariable << Both;
		Run(Code);
		Expect(Value<INT>(A) == 1 && Value<INT>(B) == 0, "structs are compared");
	}
	{
		Clear();		// A = None.<something>
		Value<INT>(A) = 77;
		FCode Code(Main);
		Code.Set(A) << EX_Context << EX_LocalVariable << Object;
		const INT Length = Code.Target();
		Code.Byte(4);
		const INT Start = Code.Here();
		Code << EX_IntConst << 5;
		Code.Aim(Length, Code.Here() - Start);
		Code.Set(B) << EX_Context << EX_Self;
		Code.Word(5).Byte(4) << EX_IntConst << 5;
		Run(Code);
		Expect(Value<INT>(A) == 0 && Value<INT>(B) == 5 && Log.Lines == 1, "something of None is zero");
		Clear();		// The length in front of a bool is one too short in some packages
		FCode Short(Main);
		Short << EX_LetBool << EX_Context << EX_LocalVariable << Object;
		Short.Word(5).Byte(4) << EX_BoolVariable << EX_InstanceVariable << Flag << EX_True;
		Short.Set(B) << EX_IntOne;
		Run(Short);
		Expect(Value<INT>(B) == 1, "a bool of None is skipped");
	}
}

/*-----------------------------------------------------------------------------
	Arrays.
-----------------------------------------------------------------------------*/

static bool Holds(UProperty* Array, std::initializer_list<INT> Expected)
{
	const TArray<INT>& Items = Value<TArray<INT> >(Array);
	if (Items.Num() != (INT)Expected.size())
		return false;
	INT i = 0;
	for (const INT Item : Expected)
		if (Items(i++) != Item)
			return false;
	return true;
}

static void TestArrays()
{
	const auto SetItem = [](FCode& Code, INT Index, INT Item) { Code << EX_Let << EX_DynArrayElement << EX_IntConst << Index << EX_LocalVariable << Numbers << EX_IntConst << Item; };
	{
		Clear();		// Written behind the end, one put in, one taken out
		FCode Code(Main);
		SetItem(Code, 2, 30);
		SetItem(Code, 0, 10);
		Code << EX_DynArrayInsert << EX_LocalVariable << Numbers << EX_IntOne << EX_IntOne << EX_DynArrayRemove << EX_LocalVariable << Numbers << EX_IntConst << 2 << EX_IntOne;
		SetItem(Code, 1, 20);
		Code.Set(A) << EX_DynArrayLength << EX_LocalVariable << Numbers;
		Code.Set(B) << EX_DynArrayElement << EX_IntConst << 2 << EX_LocalVariable << Numbers;
		Run(Code);
		Expect(Holds(Numbers, { 10, 20, 30 }) && Value<INT>(A) == 3 && Value<INT>(B) == 30 && !Log.Lines, "an array grows");
	}
	{
		FCode Code(Main);		// Itself added, read outside, then cut
		Code << EX_DynArrayAppendArray << EX_LocalVariable << Numbers << EX_LocalVariable << Numbers;
		Code.Set(B) << EX_DynArrayElement << EX_IntConst << 6 << EX_LocalVariable << Numbers;
		Run(Code);
		Expect(Holds(Numbers, { 10, 20, 30, 10, 20, 30 }), "an array is added to itself");
		Expect(Value<INT>(B) == 0 && Value<TArray<INT> >(Numbers).Num() == 6 && Log.Lines == 1, "reading does not make it longer");
		FCode Cut(Main);
		Cut << EX_DynArrayRemove << EX_LocalVariable << Numbers << EX_IntConst << 4 << EX_IntConst << 0x7fffffff;
		Cut << EX_Let << EX_DynArrayLength << EX_LocalVariable << Numbers << EX_IntConst << 2;
		Run(Cut);
		Expect(Holds(Numbers, { 10, 20 }), "an array is cut");
		FCode Empty(Main);
		Empty << EX_Let << EX_DynArrayLength << EX_LocalVariable << Numbers << EX_IntConst << -5;
		Run(Empty);
		Expect(Holds(Numbers, {}), "a negative length is none");
	}
	{
		Clear();
		FCode Code(Main);
		Code << EX_Let << EX_DynArrayElement << EX_IntOne << EX_LocalVariable << Words;
		Code.Text("one") << EX_DynArrayAppendArray << EX_LocalVariable << Words << EX_LocalVariable << Words;
		Code << EX_DynArrayRemove << EX_LocalVariable << Words << EX_IntZero << EX_IntConst << 2;
		Run(Code);
		TArray<FString>& Items = Value<TArray<FString> >(Words);
		Expect(Items.Num() == 2 && !Items(0).Len() && Items(1) == TEXT("one"), "an array of texts");
	}
}

/*-----------------------------------------------------------------------------
	The way through the code.
-----------------------------------------------------------------------------*/

static void TestJumps()
{
	{
		Clear();		// while (A < 10) B += ++A
		FCode Code(Main);
		const INT Start = Code.Here();
		Code << EX_JumpIfNot;
		const INT Out = Code.Target();
		Code.Native(150).Get(A) << EX_IntConst << 10;
		Code.End().Native(161).Get(B).Native(163).Get(A).End().End() << EX_Jump;
		Code.Aim(Code.Target(), Start);
		Code.Aim(Out);
		Run(Code);
		Expect(Value<INT>(A) == 10 && Value<INT>(B) == 55, "a loop");
	}
	{
		Clear();		// foreach None.<something>() A = 1; then B = 1
		FCode Code(Main);
		Code << EX_Iterator << EX_Context << EX_LocalVariable << Object;
		Code.Word(3).Byte(0).Native(304).End();
		const INT Out = Code.Target();
		Code.Set(A) << EX_IntOne << EX_IteratorNext;
		Code.Aim(Out);
		Code << EX_IteratorPop;
		Code.Set(B) << EX_IntOne;
		Run(Code);
		Expect(Value<INT>(A) == 0 && Value<INT>(B) == 1, "nothing is in a list of None");
	}
	for (const bool First : { true, false })
	{
		Clear();		// A = First ? 1 : 0; then ++B only once
		FCode Code(Main);
		Code.Set(A) << EX_Conditional << (First ? EX_True : EX_False);
		Code.Word(5) << EX_IntConst << 11;
		Code.Word(5) << EX_IntConst << 22;
		Run(Code);
		Expect(Value<INT>(A) == (First ? 11 : 22), "a condition");
	}
	// Each case adds its number and goes on into the next one.
	const auto Switch = [](INT Size, auto&& Value1, auto&& Value2, auto&& What)
	{
		FCode Code(Main);
		Code << EX_Switch;
		Code.Byte(Size);
		What(Code);
		Code << EX_Case;
		INT Next = Code.Target();
		Value1(Code);
		Code.Native(161).Get(A) << EX_IntConst << 1;
		Code.End();
		Code.Aim(Next);
		Code << EX_Case;
		Next = Code.Target();
		Value2(Code);
		Code.Native(161).Get(A) << EX_IntConst << 10;
		Code.End();
		Code.Aim(Next);
		Code << EX_Case;
		Code.Word(MAXWORD).Native(161).Get(A) << EX_IntConst << 100;
		Code.End();
		Run(Code);
	};
	const auto Word = [](const ANSICHAR* Text) { return [=](FCode& Code) { Code.Text(Text); }; };
	const auto Int = [](INT Number) { return [=](FCode& Code) { Code << EX_IntConst << Number; }; };
	const auto Constant = [](UObject* Object) { return [=](FCode& Code) { Code << EX_ObjectConst << Object; }; };
	Clear();
	Switch(0, Word("a"), Word("b"), Word("B"));
	Expect(Value<INT>(A) == 110, "a switch on a text");
	Clear();
	Switch(4, Int(5), Int(6), Int(5));
	Expect(Value<INT>(A) == 111, "a switch on a number");
	Clear();
	Switch(4, Constant(Main), Constant(Thing), Constant(Pair));
	Expect(Value<INT>(A) == 100, "a switch on an object");
	Clear();
	Switch(4, Constant(Main), Constant(Thing), Constant(Thing));
	Expect(Value<INT>(A) == 110, "a switch finds the object");
}

/*-----------------------------------------------------------------------------
	Calls.
-----------------------------------------------------------------------------*/

static void TestCalls()
{
	// function string Join(int Count, out string List, optional out int Total)
	UFunction* const Join = MakeFunction(TEXT("Join"), FUNC_HasOutParms);
	UIntProperty* const Count = Add<UIntProperty>(Join, TEXT("Count"), CPF_Parm);
	UStrProperty* const List = Add<UStrProperty>(Join, TEXT("List"), CPF_Parm | CPF_OutParm);
	UIntProperty* const Total = Add<UIntProperty>(Join, TEXT("Total"), CPF_Parm | CPF_OutParm | CPF_OptionalParm);
	UStrProperty* const Result = Add<UStrProperty>(Join, TEXT("ReturnValue"), CPF_Parm | CPF_OutParm | CPF_ReturnParm);
	Finish(Join);
	Join->AddToRoot();
	{
		FCode Code(Join);		// List $= "x"; Total = Count; Count = 0; return List $ "!"
		Code.Native(322) << EX_LocalOutVariable << List;
		Code.Text("x").End() << EX_Let << EX_LocalOutVariable << Total << EX_LocalVariable << Count;
		Code.Set(Count) << EX_IntZero << EX_Return;
		Code.Native(112) << EX_LocalOutVariable << List;
		Code.Text("!").End();
	}
	for (const bool bTotal : { true, false })
	{
		Clear();
		Value<FString>(Text) = TEXT("-");
		Value<INT>(A) = 5;
		FCode Code(Main);
		Code << EX_Let << EX_StructMember << PairText << EX_LocalVariable << Both << EX_FinalFunction << Join;
		Code.Get(A).Get(Text);
		if (bTotal)
			Code.Get(B);
		Code.End();
		Run(Code);
		Expect(!appStrcmp(*Value<FString>(Text), TEXT("-x")) && *(FString*)(Locals + Both->Offset + PairText->Offset) == TEXT("-x!"), "the caller gets its parameters back");
		Expect(Value<INT>(A) == 5 && Value<INT>(B) == (bTotal ? 5 : 0), "other parameters are copies");
	}
	{
		// From C++.
		struct { INT Count; BYTE Rest[64]; } Parms;
		appMemzero(&Parms, sizeof(Parms));
		*(INT*)((BYTE*)&Parms + Count->Offset) = 3;
		FString& ParmList = *(FString*)((BYTE*)&Parms + List->Offset);
		ParmList = TEXT("c");
		Thing->ProcessEvent(Join, &Parms);
		FString& ParmResult = *(FString*)((BYTE*)&Parms + Result->Offset);
		Expect(ParmList == TEXT("cx") && ParmResult == TEXT("cx!") && *(INT*)((BYTE*)&Parms + Total->Offset) == 3, "a call from C++");
		ParmList.~FString();
		ParmResult.~FString();
	}
	{
		Clear();		// The value of a statement is thrown away
		FCode Code(Main);
		Code << EX_DestroyReturnValue << Result << EX_FinalFunction << Join;
		Code.Get(A).Get(Text).End();
		Run(Code);
		Expect(Value<FString>(Text) == TEXT("x"), "nobody wants the value");
	}

	// A delegate takes the function of its object, and forgets the object when that is gone.
	Clear();
	FCode Code(Main);
	Code << EX_LetDelegate << EX_LocalVariable << Handler << EX_DelegateProperty << FName(TEXT("Join"));
	Run(Code);
	FScriptDelegate& Delegate = Value<FScriptDelegate>(Handler);
	Expect(Delegate.Object == Thing && Delegate.FunctionName == FName(TEXT("Join")), "a delegate is set");
	FCode Reset(Main);
	Reset << EX_LetDelegate << EX_LocalVariable << Handler << EX_DelegateProperty << FName(NAME_None);
	Run(Reset);
	Expect(!Delegate.Object && Delegate.FunctionName == NAME_None, "a delegate is reset");
}

/*-----------------------------------------------------------------------------
	Script that never ends.
-----------------------------------------------------------------------------*/

static bool IsStopped(FCode& Code)
{
	FOutputDeviceError* const Before = GError;
	GError = &Errors;
	GInitRunaway();
	bool Stopped = false;
	try
	{
		Run(Code);
	}
	catch (const TCHAR*)
	{
		Stopped = true;
	}
	GError = Before;
	GInitRunaway();
	return Stopped;
}

// In the editor script does not run, and there FindFunctionChecked finds nothing.
static void TestEditor()
{
	GIsScriptable = 0;
	Thing->ProcessEvent(Thing->FindFunctionChecked(TEXT("Main")), NULL);
	Thing->ProcessDelegate(TEXT("Main"), &Thing->Delegate, NULL);
	GIsScriptable = 1;
}

// What a script of a server can reach.
static void TestTrust()
{
	UObject* Top = Main;
	while (Top->GetOuter())
		Top = Top->GetOuter();
	UPackage* const Package = CastChecked<UPackage>(Top);
	const auto IsKnown = [](const TCHAR* Text, const TCHAR* Command) { return ParseCommand(&Text, Command) != 0; };
	UStruct* const Own = new(UObject::GetTransientPackage(), TEXT("Own"), RF_Public) UStruct(NULL);
	FFrame Caller(Thing, Main, 0, Locals);
	FFrame Stack(Thing, Own, 0, Locals, &Caller);
	Expect(!IsScriptOfServer(Stack), "own script");
	{
		const FCommandsOfScript Limits(Stack);
		Expect(IsKnown(TEXT("SET INPUT F1 Jump"), TEXT("SET")), "own script may change settings");
	}
	Package->PackageFlags |= PKG_FromServer;
	Expect(IsScriptOfServer(Stack) != 0, "called by a script of a server");
	{
		const FCommandsOfScript Limits(Stack);
		Expect(!IsKnown(TEXT("SET INPUT F1 Jump"), TEXT("SET")) && !IsKnown(TEXT("openlink http://test"), TEXT("OPENLINK")), "a server changes no settings and opens no pages");
		Expect(IsKnown(TEXT("SHOW HUD"), TEXT("SHOW")), "other commands stay");
		FFrame Inner(Thing, Own, 0, Locals);
		Expect(IsScriptOfServer(Inner) != 0, "what a command calls has the same limits");
	}
	Package->PackageFlags &= ~PKG_FromServer;
	Expect(IsKnown(TEXT("SET INPUT F1 Jump"), TEXT("SET")) && !IsScriptOfServer(Stack), "limits end");
}

static void TestEndless()
{
	Clear();
	FCode Loop(Main);
	Loop << EX_Jump;
	Loop.Word(0);
	Expect(IsStopped(Loop), "an endless loop is stopped");
	Clear();
	FCode Calls(Main);
	Calls << EX_FinalFunction << Main << EX_EndFunctionParms;
	Expect(IsStopped(Calls), "an endless recursion is stopped");
	Clear();
	FCode Fine(Main);
	Fine.Set(A) << EX_IntOne;
	Run(Fine);
	Expect(Value<INT>(A) == 1, "other script still runs");
}

int main()
{
	static FSystemFileManager Files;
	static FConsoleErrors Error;
	static FConsoleMessages Warn;
	GIsStarted = 1;
	appInit(TEXT("Test"), TEXT("Test -NOHOMEDIR"), GNull, &Error, &Warn, &Files, FConfigCacheIni::Factory, 0);
	GIsScriptable = 1;
	Build();
	FOutputDevice* const UsualLog = GLog;
	GLog = &Log;
	TestExpressions();
	TestArrays();
	TestJumps();
	TestCalls();
	TestTrust();
		TestEndless();
	TestEditor();
	Clear();
	GLog = UsualLog;
	appPreExit();
	return Failures != 0;
}
