// The variables of scripts: places in memory, texts, copies, files and packets.
#include <errno.h>
#include "CorePrivate.h"
#include "FConfigCacheIni.h"
#include "Messages.h"
#include "SystemFiles.h"

#include <stdio.h>
#include <string>
#include <vector>

static INT Failures = 0;
static void Expect(bool Condition, const char* What)
{
	if (Condition)
		return;
	++Failures;
	fprintf(stderr, "FAIL: %s\n", What);
}

// What the script would call
//
//	struct Inner { var int A; var string B; };
//	struct Sample { var bool First, Second; var byte Kind; var int Row[3]; var string Title; var name Tag; var float Size;
//		var Vector Place; var Inner Part; var array<int> Numbers; var array<string> Words; var array<Inner> Parts; var class<Object> Type; };
#pragma pack(push, 4)
struct FInner
{
	INT		A;
	FString	B;
};
struct FSample
{
	BITFIELD		First:1, Second:1, :0;
	BYTE			Kind;
	INT				Row[3];
	FString			Title;
	FName			Tag;
	FLOAT			Size;
	FVector			Place;
	FInner			Part;
	TArray<INT>		Numbers;
	TArray<FString>	Words;
	TArray<FInner>	Parts;
	UClass*			Type;
};
#pragma pack(pop)

static UStruct* MakeStruct(const TCHAR* Name)	{ return new(UObject::GetTransientPackage(), Name, RF_Public) UStruct(NULL); }
template <class T, class... A> static T* Add(UField* Owner, const TCHAR* Name, A... Rest)
{
	return new(Owner, Name, RF_Public) T(EC_CppProperty, 0, TEXT("Test"), 0, Rest...);
}
static void Finish(UStruct* Struct)
{
	// The last one that was added is the first one in the list.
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
}

static UStructProperty* Whole;
static std::string Write(const FSample& Value, const FSample* Default = NULL)
{
	static TCHAR Text[65536];
	Whole->ExportTextItem(Text, (BYTE*)&Value, (BYTE*)Default, 0);
	return Text;
}
// How far the text was read, -1 for a broken one.
static INT Read(FSample& Value, const TCHAR* Text, INT Flags = 0)
{
	const TCHAR* const End = Whole->ImportText(Text, (BYTE*)&Value, Flags);
	return End ? End - Text : -1;
}
static FSample Empty()		{ FSample Value; appMemzero(&Value, sizeof(Value)); return Value; }

static UStruct* Build()
{
	UStruct* const Vector = MakeStruct(TEXT("Vector"));
	for (const TCHAR* Name : { TEXT("X"), TEXT("Y"), TEXT("Z") })
		Add<UFloatProperty>(Vector, Name);
	Finish(Vector);

	UStruct* const Inner = MakeStruct(TEXT("Inner"));
	Add<UIntProperty>(Inner, TEXT("A"));
	Add<UStrProperty>(Inner, TEXT("B"));
	Finish(Inner);

	UEnum* const Kinds = new(Inner, TEXT("Kinds"), RF_Public) UEnum(NULL);
	for (const TCHAR* Name : { TEXT("K_None"), TEXT("K_Small"), TEXT("K_Large"), TEXT("K_Huge"), TEXT("K_Max") })
		Kinds->Names.AddItem(FName(Name));

	UStruct* const Sample = MakeStruct(TEXT("Sample"));
	Add<UBoolProperty>(Sample, TEXT("First"));
	Add<UBoolProperty>(Sample, TEXT("Second"));
	Add<UByteProperty>(Sample, TEXT("Kind"), Kinds);
	Add<UIntProperty>(Sample, TEXT("Row"))->ArrayDim = 3;
	Add<UStrProperty>(Sample, TEXT("Title"));
	Add<UNameProperty>(Sample, TEXT("Tag"));
	Add<UFloatProperty>(Sample, TEXT("Size"));
	Add<UStructProperty>(Sample, TEXT("Place"), Vector);
	Add<UStructProperty>(Sample, TEXT("Part"), Inner);
	Add<UIntProperty>(Add<UArrayProperty>(Sample, TEXT("Numbers")), TEXT("Number"));
	Add<UStrProperty>(Add<UArrayProperty>(Sample, TEXT("Words")), TEXT("Word"));
	Add<UStructProperty>(Add<UArrayProperty>(Sample, TEXT("Parts")), TEXT("Element"), Inner);
	Add<UClassProperty>(Sample, TEXT("Type"), UField::StaticClass());
	Finish(Sample);

	// Constants for indices are looked up in the class around it.
	UStruct* const Owner = new(UField::StaticClass(), TEXT("Owner"), RF_Public) UStruct(NULL);
	Whole = Add<UStructProperty>(Owner, TEXT("Whole"), Sample);
	Finish(Owner);
	return Sample;
}

static void TestPlaces(UStruct* Sample)
{
	const auto At = [&](const TCHAR* Name) { return FindField<UProperty>(Sample, Name); };
	Expect(At(TEXT("First"))->Offset == 0 && At(TEXT("Second"))->Offset == 0 && ((UBoolProperty*)At(TEXT("Second")))->BitMask == 2, "neighbouring bits share a number");
	Expect(At(TEXT("Kind"))->Offset == offsetof(FSample, Kind), "a byte lies behind them");
	Expect(At(TEXT("Row"))->GetSize() == 12 && At(TEXT("Title"))->Offset - At(TEXT("Row"))->Offset == 12, "a static array has room for all");
	Expect(At(TEXT("Title"))->PropertyFlags & CPF_NeedCtorLink && At(TEXT("Part"))->PropertyFlags & CPF_NeedCtorLink
		&& At(TEXT("Numbers"))->PropertyFlags & CPF_NeedCtorLink && !(At(TEXT("Place"))->PropertyFlags & CPF_NeedCtorLink), "who owns memory is known");
	Expect(!At(TEXT("Missing")) && At(TEXT("Type"))->GetID() == NAME_ObjectProperty && At(TEXT("Words"))->GetID() == NAME_ArrayProperty, "properties are found by name");
	Expect(Sample->PropertiesSize == sizeof(FSample), "scripts and C++ agree about the size");
}

static void TestTexts()
{
	FSample Value = Empty();
	Expect(Write(Value) == "", "zeros give no text");

	const char* const Full = "(First=True,Kind=K_Large,Row[1]=-5,Title=\"One, (two)\",Tag=\"Three\",Size=1.500000,Place=(Y=2.000000),Part=(A=7,B=\"x\"),"
		"Numbers=(1,0,3),Words=(\"a\",,\"c\"),Parts=((A=1),(B=\"b\")),Type=Class'Core.Class')";
	Expect(Read(Value, Full) == (INT)strlen(Full), "a structure is read to its end");
	Expect(Value.First && !Value.Second && Value.Kind == 2 && Value.Row[1] == -5 && Value.Title == TEXT("One, (two)") && Value.Tag == FName(TEXT("Three"))
		&& Value.Size == 1.5f && Value.Place == FVector(0, 2, 0) && Value.Part.A == 7 && Value.Part.B == TEXT("x"), "the members have their values");
	Expect(Value.Numbers.Num() == 3 && Value.Numbers(2) == 3 && Value.Words.Num() == 3 && Value.Words(1) == TEXT("") && Value.Words(2) == TEXT("c")
		&& Value.Parts.Num() == 2 && Value.Parts(0).A == 1 && Value.Parts(1).B == TEXT("b") && Value.Type == UClass::StaticClass(), "the lists have their items");
	Expect(Write(Value) == Full, "it is written as it was read");

	FSample Default = Empty();
	Read(Default, "(First=True,Kind=K_Large,Title=\"ONE, (TWO)\",Numbers=(1,0,3))");
	Expect(Write(Value, &Default).find("(Row[1]=-5,Tag=") == 0, "what is like the default is left out");

	Read(Value, "(Title=,Numbers=,Words[1]=\"b\",Words[4]=\"e\",Row[2]=9)");
	Expect(Value.Title == TEXT("One, (two)") && Value.Numbers.Num() == 3, "a member without a value stays");
	Expect(Value.Words.Num() == 5 && Value.Words(1) == TEXT("b") && Value.Words(3) == TEXT("") && Value.Words(4) == TEXT("e") && Value.Row[2] == 9, "single items can be set");
	Read(Value, "(Title=\"\",Numbers=(),Type=None)");
	Expect(!Value.Title.Len() && !Value.Numbers.Num() && !Value.Type, "a value can be emptied");
	Read(Value, "(Words=(,\"B\"))", PPF_LocalizedOnly);
	Expect(Value.Words.Num() == 2 && Value.Words(0) == TEXT("a") && Value.Words(1) == TEXT("B"), "a translation keeps the items that it leaves out");
	Read(Value, "(Type=Class'Core.Object')");
	Expect(!Value.Type, "a class of another kind is refused");

	Expect(Read(Value, "(Nobody=(1,\"),(\",(2)),Size=3)") > 0 && Value.Size == 3, "an unknown member is skipped");
	Expect(Read(Value, "(Row[Many]=4,Size=4)") > 0 && Value.Size == 4 && Value.Row[0] == 0, "an unknown index is skipped");
	for (const char* Broken : { "", "Size=1", "(Size=1", "(Size", "(Row[1=2)", "(Row[3]=1)", "(Kind=K_Unknown)", "(First=Perhaps)", "(Tag=\"open)", "(Size=1;Row[0]=1)", "(Nobody=((1)", "(Numbers=1)" })
		Expect(Read(Value, Broken) == -1, Broken);
	Whole->DestroyValue(&Value);
	Whole->DestroyValue(&Default);
	Expect(!Value.Words.Num() && !Value.Words.GetData() && !Value.Part.B.Len(), "nothing is left of a destroyed value");
}

static void TestCopies()
{
	FSample Value = Empty(), Copy = Empty();
	Read(Value, "(Second=True,Title=\"T\",Numbers=(1,2),Words=(\"a\",\"b\"),Parts=((A=1,B=\"c\")))");
	Read(Copy, "(First=True,Words=(\"old\"))");
	Whole->CopyCompleteValue(&Copy, &Value);
	Expect(Whole->Identical(&Copy, &Value) && !Copy.First && Copy.Second && Copy.Words(1) == TEXT("b"), "a copy is the same");
	Expect(Copy.Words.GetData() != Value.Words.GetData() && Copy.Parts(0).B == TEXT("c"), "and has memory of its own");
	Whole->CopyCompleteValue(&Copy, &Copy);
	Expect(Whole->Identical(&Copy, &Value), "copying onto itself changes nothing");
	Copy.Parts(0).B = TEXT("d");
	Expect(!Whole->Identical(&Copy, &Value) && !Whole->Identical(&Copy, NULL) && Whole->HasValue((BYTE*)&Copy), "a small difference is seen");
	Whole->ClearValue((BYTE*)&Copy);
	Expect(!Whole->HasValue((BYTE*)&Copy) && Whole->Identical(&Copy, NULL), "a cleared value has nothing");
	Whole->DestroyValue(&Value);
	Whole->DestroyValue(&Copy);
}

static void TestObjects(UStruct* Sample)
{
	UStruct* const Holder = MakeStruct(TEXT("Holder"));
	Add<UObjectProperty>(Add<UArrayProperty>(Holder, TEXT("List")), TEXT("Entry"), UObject::StaticClass());
	Finish(Holder);
	UObject* const A = MakeStruct(TEXT("A")), *const B = MakeStruct(TEXT("B"));
	TArray<UObject*> List;
	List.AddItem(A);
	List.AddItem(B);
	List.AddItem(A);
	UProperty* const Property = FindField<UArrayProperty>(Holder, TEXT("List"));
	Expect(!Property->CleanupDestroyed((BYTE*)&List) && List(0) == A, "living objects stay");
	Expect(Property->CleanupDestroyed((BYTE*)&List, A) && !List(0) && List(1) == B && !List(2), "references to an object are removed");
	Expect(!Property->CleanupDestroyed((BYTE*)&List, A), "then there are none");

	static TCHAR Text[1024];
	Property->ExportText(0, Text, (BYTE*)&List, NULL, PPF_Delimited);
	Expect(std::string(Text) == "(None,Struct'Package.B',None)", Text);
	Expect(Property->ImportText("(B,A)", (BYTE*)&List, 0) && List.Num() == 2 && List(0) == B && List(1) == A, "objects are found by a plain name");
}

static void TestPackets(UStruct* Sample)
{
	const auto Send = [&](const TCHAR* Name, void* From, void* To)
	{
		UProperty* const Property = FindField<UProperty>(Sample, Name);
		FBitWriter Writer(100);
		Property->NetSerializeItem(Writer, NULL, From);
		FBitReader Reader(Writer.GetData(), Writer.GetNumBits());
		Property->NetSerializeItem(Reader, NULL, To);
		Expect(!Reader.IsError() && Reader.AtEnd(), "a packet is read to its end");
		return Writer.GetNumBits();
	};
	BYTE Kind = 3, GotKind = 0;
	Expect(Send(TEXT("Kind"), &Kind, &GotKind) == 3 && GotKind == 3, "an enumeration takes as few bits as it needs");
	BITFIELD Bits = 2, GotBits = 1;
	Expect(Send(TEXT("Second"), &Bits, &GotBits) == 1 && GotBits == 3, "a bool takes one bit");
	FVector Place(100.4f, -7.6f, 0), GotPlace;
	Expect(Send(TEXT("Place"), &Place, &GotPlace) == 4 + 3 * 8 && GotPlace == FVector(100, -8, 0), "a vector is rounded");
}

static void TestHeaders(UStruct* Sample)
{
	const auto Cpp = [&](const TCHAR* Name, UBOOL IsLocal, UBOOL IsParm, UBOOL IsStruct)
	{
		FStringOutputDevice Out;
		FindField<UProperty>(Sample, Name)->ExportCpp(Out, IsLocal, IsParm, 0, IsStruct);
		return std::string(*Out);
	};
	Expect(Cpp(TEXT("Row"), 0, 0, 0) == "INT Row[3]" && Cpp(TEXT("Row"), 0, 1, 0) == "INT* Row", "arrays in headers");
	Expect(Cpp(TEXT("First"), 0, 0, 0) == "BITFIELD First:1" && Cpp(TEXT("First"), 1, 0, 0) == "BITFIELD First", "bits in headers");
	Expect(Cpp(TEXT("Title"), 0, 0, 0) == "FStringNoInit Title" && Cpp(TEXT("Title"), 0, 0, 1) == "FString Title" && Cpp(TEXT("Title"), 0, 1, 0) == "const FString& Title", "texts in headers");
	Expect(Cpp(TEXT("Words"), 0, 0, 0) == "TArrayNoInit<FString> Words" && Cpp(TEXT("Part"), 0, 0, 0) == "FInner Part" && Cpp(TEXT("Type"), 0, 0, 0) == "class UClass* Type", "other types in headers");
}

int main()
{
	static FSystemFileManager Files;
	static FConsoleErrors Error;
	static FConsoleMessages Warn;
	GIsStarted = 1;
	appInit(TEXT("Test"), TEXT("Test -NOHOMEDIR"), GNull, &Error, &Warn, &Files, FConfigCacheIni::Factory, 0);
	UStruct* const Sample = Build();
	TestPlaces(Sample);
	TestTexts();
	TestCopies();
	TestObjects(Sample);
	TestPackets(Sample);
	TestHeaders(Sample);
	appPreExit();
	return Failures != 0;
}
