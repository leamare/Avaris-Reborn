// Native functions with ordinary parameters: reading them from the bytecode, and the frames of events.
#ifndef _WIN32
#include <errno.h>
#endif
#include "CorePrivate.h"
#include "NativeBinding.h"
#include "FConfigCacheIni.h"
#include "Messages.h"
#include "SystemFiles.h"

#include <stdio.h>

static INT Failures = 0;

static void Expect(bool Condition, const ANSICHAR* What)
{
	if (!Condition)
	{
		fprintf(stderr, "FAIL: %s\n", What);
		++Failures;
	}
}

// Bytecode as the compiler of the scripts writes it.
class FCode
{
public:
	BYTE	Data[512];
	INT		Size;

	FCode() : Size(0)									{}
	FCode& Op(BYTE Token)								{ Data[Size++] = Token; return *this; }
	FCode& Int(INT Value)								{ Op(EX_IntConst); return Put(&Value, sizeof(Value)); }
	FCode& Float(FLOAT Value)							{ Op(EX_FloatConst); return Put(&Value, sizeof(Value)); }
	FCode& String(const ANSICHAR* Text)					{ Op(EX_StringConst); return Put(Text, strlen(Text) + 1); }
	FCode& Local(UProperty* Property)
	{
		Op(EX_LocalVariable);
#if SERIAL_POINTER_INDEX
		const INT Index = SerialPointerIndex(Property);
		return Put(&Index, sizeof(Index));
#else
		return Put(&Property, sizeof(Property));
#endif
	}

private:
	FCode& Put(const void* From, INT Bytes)				{ memcpy(Data + Size, From, Bytes); Size += Bytes; return *this; }
};

struct FReceiver
{
	INT				Whole;
	FLOAT			Broken;
	UBOOL			WasGiven;
	FString			Text;
	UObject*		Object;

	void Plain(INT InWhole, FLOAT InBroken, const FString& InText)	{ Whole = InWhole; Broken = InBroken; Text = InText; }
	INT Defaults(INT InWhole, Script::Optional<FLOAT> Scale)		{ WasGiven = Scale.Given; Broken = Scale.Or(7.f); return InWhole + 1; }
	FString Doubled(const FString& InText) const					{ return InText + InText; }
	void Out(INT& Value, INT Add)									{ Value += Add; }
	UBOOL Flag(UBOOL Value, UObject* InObject)						{ Object = InObject; return !Value; }
	void Nothing()													{ Whole = 99; }
	void Place(INT InWhole, FVector InPlace)						{ Whole = InWhole; Where[0] = InPlace.X; Where[1] = InPlace.Y; Where[2] = InPlace.Z; }

	FLOAT			Where[3];
};

// Leaves something behind where the next function has its variables.
static void DirtyStack()
{
	volatile BYTE Bytes[4096];
	for (INT Index = 0; Index < 4096; ++Index)
		Bytes[Index] = 0x41;
}

template<class M> static const BYTE* Run(FReceiver& Receiver, M Method, FCode& Code, void* Result, BYTE* Locals = NULL)
{
	Code.Op(EX_EndFunctionParms);
	Code.Op(EX_Return);
	FFrame Stack(UObject::StaticClass());
	Stack.Code = Code.Data;
	Stack.Locals = Locals;
	Script::Detail::Invoke(&Receiver, Method, Stack, Result);
	return Stack.Code;
}

static void TestArguments()
{
	FReceiver R;
	{
		FCode Code;
		Code.Int(5).Float(2.5f).String("abc");
		const BYTE* End = Run(R, &FReceiver::Plain, Code, NULL);
		Expect(R.Whole == 5 && R.Broken == 2.5f && R.Text == TEXT("abc"), "values are read from the left to the right");
		Expect(End == Code.Data + Code.Size - 1, "the code goes on behind the parameters");
	}
	{
		FCode Given, Omitted;
		INT Result = 0;
		Given.Int(1).Float(3.f);
		Run(R, &FReceiver::Defaults, Given, &Result);
		Expect(Result == 2 && R.WasGiven && R.Broken == 3.f, "an optional parameter that is given");
		Omitted.Int(4).Op(EX_Nothing);
		Run(R, &FReceiver::Defaults, Omitted, &Result);
		Expect(Result == 5 && !R.WasGiven && R.Broken == 7.f, "an optional parameter that is left out");
	}
	{
		// The compiler writes nothing at all for the last parameters.
		FCode Code;
		INT Result = 0;
		Code.Int(6);
		const BYTE* End = Run(R, &FReceiver::Defaults, Code, &Result);
		Expect(Result == 7 && !R.WasGiven && R.Broken == 7.f, "an optional parameter at the end that is left out");
		Expect(End == Code.Data + Code.Size - 1, "the code goes on behind the parameters that are left out");
	}
	{
		FCode Code;
		FString Result;
		Code.String("xy");
		Run(R, &FReceiver::Doubled, Code, &Result);
		Expect(Result == TEXT("xyxy"), "a string as the result");
	}
	{
		FCode Code;
		DWORD Result = 5;
		Code.Op(EX_True).Op(EX_NoObject);
		R.Object = UObject::StaticClass();
		Run(R, &FReceiver::Flag, Code, &Result);
		Expect(Result == 0 && !R.Object, "a flag and no object");
	}
	{
		FCode Code;
		Code.Int(8);
		DirtyStack();
		Run(R, &FReceiver::Place, Code, NULL);
		Expect(R.Whole == 8 && R.Where[0] == 0 && R.Where[1] == 0 && R.Where[2] == 0, "a vector that is left out is zero");
	}
	{
		FCode Code;
		const BYTE* End = Run(R, &FReceiver::Nothing, Code, NULL);
		Expect(R.Whole == 99 && End == Code.Data + 1, "a function without parameters");
	}
}

static void TestReferences()
{
	FReceiver R;
	INT Locals[4] = { 10, 20, 30, 40 };
	UIntProperty* Property = new(UObject::StaticClass(), TEXT("NativeBindingTestValue"), RF_Public) UIntProperty(EC_CppProperty, 8, TEXT(""), 0);
	Property->ElementSize = sizeof(INT);
	FCode Variable, Constant;
	Variable.Local(Property).Int(3);
	Run(R, &FReceiver::Out, Variable, NULL, (BYTE*)Locals);
	Expect(Locals[2] == 33 && Locals[1] == 20 && Locals[3] == 40, "a reference changes the variable of the caller");
	Constant.Int(1).Int(3);
	Run(R, &FReceiver::Out, Constant, NULL, (BYTE*)Locals);
	Expect(Locals[2] == 33, "a reference to a value that is not a variable");
}

#pragma pack(push, 4)
struct FExpectedFrame
{
	BYTE		First, Second;
	FLOAT		Number GCC_PACK(4);
	BYTE		Third;
	UObject*	Object GCC_PACK(4);
	FString		Text GCC_PACK(4);
	FVector		Place;
	BITFIELD	Flag;
	INT			ReturnValue;
};
#pragma pack(pop)

static void TestEvents()
{
	FString Text(TEXT("in"));
	FVector Place(1.f, 2.f, 3.f);
	const INT Result = Script::Detail::Launch<INT, BYTE, BYTE, FLOAT, BYTE, UObject*, FString&, FVector, BITFIELD>([](void* Memory)
	{
		FExpectedFrame& Frame = *(FExpectedFrame*)Memory;
		Expect(Frame.First == 1 && Frame.Second == 2 && Frame.Number == 4.f && Frame.Third == 3 && Frame.Object == UObject::StaticClass()
			&& Frame.Text == TEXT("in") && Frame.Place == FVector(1.f, 2.f, 3.f) && Frame.Flag == 1 && Frame.ReturnValue == 0,
			"the parameters of an event are where the script looks for them");
		Frame.Text = TEXT("out");
		Frame.Place = FVector(0.f, 0.f, 0.f);
		Frame.ReturnValue = 12;
	}, 1, 2, 4.f, 3, UObject::StaticClass(), Text, Place, 1);
	Expect(Result == 12, "the result of an event");
	Expect(Text == TEXT("out"), "a reference gets the new value");
	Expect(Place == FVector(1.f, 2.f, 3.f), "a value does not get the new value");

	UBOOL Ran = 0;
	Script::Detail::Launch<void>([&](void*) { Ran = 1; });
	Expect(Ran, "an event without parameters");
}

int main()
{
	static FConsoleMessages Warn;
	static FSystemFileManager FileManager;
	GFileManager = &FileManager;
	GWarn = &Warn;
	GLog = GNull;
	FName::StaticInit();
	GConfig = new FConfigCacheIni;
	GConfig->Init(TEXT("Default.ini"), TEXT("User.ini"), 0);
	UObject::StaticInit();

	TestArguments();
	TestReferences();
	TestEvents();
	if (!Failures)
		puts("Native functions: passed");
	UObject::StaticExit();
	return Failures != 0;
}
