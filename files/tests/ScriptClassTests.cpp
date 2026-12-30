// The parts of script as objects: numbers for pointers, variables with their names, code in packages and lists of variables.
#include <errno.h>
#include "CorePrivate.h"
#include "FConfigCacheIni.h"
#include "Messages.h"
#include "SystemFiles.h"

#include <stdio.h>
#include <vector>

static INT Failures = 0;
static void Expect(bool Condition, const char* What)
{
	if (Condition)
		return;
	++Failures;
	fprintf(stderr, "FAIL: %s\n", What);
}

// A package in memory. Names and objects take 4 bytes.
struct FBytes : public FArchive
{
	std::vector<BYTE> Data;
	INT Pos = 0;

	FBytes(INT Version = PACKAGE_FILE_VERSION)		{ ArVer = Version; Save(); }
	void Save()										{ ArIsSaving = ArIsPersistent = 1; ArIsLoading = 0; }
	FBytes& Load()									{ ArIsSaving = 0; ArIsLoading = ArIsPersistent = 1; Pos = 0; return *this; }
	void Serialize(void* Value, INT Bytes)
	{
		if (ArIsSaving)
			Data.insert(Data.end(), (BYTE*)Value, (BYTE*)Value + Bytes);
		else if (Pos + Bytes <= (INT)Data.size())
			appMemcpy(Value, &Data[Pos], Bytes);
		else
			appThrowf(TEXT("Read past the end"));
		Pos += Bytes;
	}
	FArchive& operator<<(FName& Name)				{ Serialize(&Name, sizeof(Name)); return *this; }
	FArchive& operator<<(UObject*& Object)
	{
		INT Number = appPointerIndex(Object);
		Serialize(&Number, sizeof(Number));
		Object = (UObject*)appPointerFromIndex(Number);
		return *this;
	}
	INT MapName(FName* Name)						{ return 0; }
	INT MapObject(UObject* Object)					{ return 0; }
	INT Tell()										{ return Pos; }
	void Seek(INT InPos)							{ Pos = InPos; }
	bool AtTheEnd() const							{ return Pos == (INT)Data.size(); }
};

static UStruct* MakeStruct(const TCHAR* Name, UStruct* Base = NULL)
{
	return new(UObject::GetTransientPackage(), Name, RF_Public) UStruct(Base);
}
template <class T, class... A> static T* Add(UField* Owner, const TCHAR* Name, INT ArrayDim = 1, DWORD Flags = 0, A... Rest)
{
	T* const Property = new(Owner, Name, RF_Public) T(EC_CppProperty, 0, TEXT("Test"), Flags, Rest...);
	Property->ArrayDim = ArrayDim;
	return Property;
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

struct FValues
{
	UStruct* const Struct;
	BYTE Data[2048];

	explicit FValues(UStruct* InStruct) : Struct(InStruct)	{ appMemzero(Data, sizeof(Data)); }
	template <class T> T& Get(const TCHAR* Name, INT Element = 0)
	{
		for (UProperty* Property = Struct->PropertyLink; Property; Property = Property->PropertyLinkNext)
			if (!appStricmp(Property->GetName(), Name))
				return *(T*)(Data + Property->Offset + Element * Property->ElementSize);
		appErrorf(TEXT("No %s"), Name);
		return *(T*)Data;
	}
	void Save(FArchive& Ar)		{ Struct->SerializeTaggedProperties(Ar, Data, NULL); }
	void Load(FBytes& Ar)		{ Struct->SerializeTaggedProperties(Ar.Load(), Data, NULL); }
};

static void TestPointers()
{
#if SERIAL_POINTER_INDEX
	Expect(!appPointerIndex(NULL) && !appPointerFromIndex(0), "nothing is number 0");
	enum { Count = 20000 };
	static INT Numbers[Count];
	static BYTE Places[Count * 8];
	for (INT i = 0; i < Count; ++i)
		Numbers[i] = appPointerIndex(Places + i * 8);
	const INT Total = GTotalSerializedPointers;
	// Every third one goes, the others must still be found where they are.
	for (INT i = 0; i < Count; i += 3)
		appPointerClear(Numbers[i]);
	bool Kept = true, Gone = true;
	for (INT i = 0; i < Count; ++i)
		if (i % 3)
			Kept &= appPointerIndex(Places + i * 8) == Numbers[i] && appPointerFromIndex(Numbers[i]) == Places + i * 8;
		else
			Gone &= !appPointerFromIndex(Numbers[i]);
	Expect(Kept, "the others keep their numbers");
	Expect(Gone, "a freed number stands for nothing");
	Expect(!appPointerIndex(NULL), "nothing stays number 0");
	appPointerClear(Numbers[0]);
	appPointerClear(0);
	appPointerClear(-5);
	bool Reused = true;
	for (INT i = 0; i < Count; i += 3)
		Reused &= appPointerIndex(Places + i * 8) == Numbers[i];
	Expect(Reused && GTotalSerializedPointers == Total, "freed numbers are used again, the oldest first");
	for (INT i = 0; i < Count; ++i)
		appPointerClear(Numbers[i]);
#endif
}

static void TestTags()
{
	UStruct* const Inner = MakeStruct(TEXT("TagInner"));
	Add<UIntProperty>(Inner, TEXT("X"));
	Add<UStrProperty>(Inner, TEXT("Y"), 1, CPF_NeedCtorLink);
	Finish(Inner);
	UStruct* const Old = MakeStruct(TEXT("TagOld"));
	Add<UBoolProperty>(Old, TEXT("First"));
	Add<UBoolProperty>(Old, TEXT("Second"));
	Add<UByteProperty>(Old, TEXT("Kind"));
	Add<UIntProperty>(Old, TEXT("Gone"));
	Add<UIntProperty>(Old, TEXT("Row"), 200);
	Add<UStrProperty>(Old, TEXT("Title"), 1, CPF_NeedCtorLink);
	Add<UByteProperty>(Old, TEXT("Size"));
	Add<UStructProperty>(Old, TEXT("Part"), 1, CPF_NeedCtorLink, Inner);
	Add<UStructProperty>(Old, TEXT("Other"), 1, CPF_NeedCtorLink, Inner);
	Finish(Old);

	FValues From(Old);
	From.Get<BITFIELD>(TEXT("Second")) = 2;		// The second bit.
	From.Get<BYTE>(TEXT("Kind")) = 7;
	From.Get<INT>(TEXT("Gone")) = 1234;
	for (INT i = 0; i < 200; ++i)
		From.Get<INT>(TEXT("Row"), i) = i * 10;
	From.Get<FString>(TEXT("Title")) = TEXT("A title");
	From.Get<BYTE>(TEXT("Size")) = 3;
	From.Get<INT>(TEXT("Part")) = 5;
	From.Get<INT>(TEXT("Other")) = 6;

	for (INT Version : { 147, PACKAGE_FILE_VERSION })
	{
		FBytes Package(Version);
		From.Save(Package);
		FValues Same(Old);
		Same.Load(Package);
		bool Row = true;
		for (INT i = 0; i < 200; ++i)
			Row &= Same.Get<INT>(TEXT("Row"), i) == i * 10;
		Expect(Row, "elements of a fixed array come back");
		Expect(Same.Get<BITFIELD>(TEXT("First")) == 2 && Same.Get<BYTE>(TEXT("Kind")) == 7, "bits and bytes come back");
		Expect(Same.Get<FString>(TEXT("Title")) == TEXT("A title") && Same.Get<INT>(TEXT("Other")) == 6, "texts and structures come back");
		Expect(Package.AtTheEnd(), "the whole list was read");
	}

	// The form of the first ones, which other programs read too: version 147 has no byte in front of names.
	FBytes Raw(147);
	From.Save(Raw);
	FName Name;
	Raw.Load() << Name;
	Expect(Name == FName(TEXT("First")) && Raw.Data[4] == (0x50 | NAME_BoolProperty) && !Raw.Data[5], "a false bool has no bytes");
	Expect(Raw.Data[10] == (0xD0 | NAME_BoolProperty) && !Raw.Data[11], "a true bool has its value in the highest bit");
	Expect(Raw.Data[16] == NAME_ByteProperty && Raw.Data[17] == 7, "a byte has the length in the same byte as the kind");
	Expect(Raw.Data[22] == (0x20 | NAME_IntProperty), "a number has 4 bytes");
	// "Row": 9 bytes for the first element, then 10 with a number below 128, behind it 11.
	const INT Row = 27;
	Expect(Raw.Data[Row + 9 + 4] == (0xA0 | NAME_IntProperty) && Raw.Data[Row + 9 + 5] == 1, "the number of an element is one byte");
	const INT Far = Row + 9 + 127 * 10;
	Expect(Raw.Data[Far + 5] == 0x80 && Raw.Data[Far + 6] == 128, "from 128 on it is two");

	// A newer version of the structure: another order, a variable less, others of another kind.
	UStruct* const New = MakeStruct(TEXT("TagNew"));
	UStruct* const NewInner = MakeStruct(TEXT("TagNewInner"));
	Add<UIntProperty>(NewInner, TEXT("X"));
	Finish(NewInner);
	Add<UStructProperty>(New, TEXT("Other"), 1, CPF_NeedCtorLink, Inner);
	Add<UFloatProperty>(New, TEXT("Size"));
	Add<UStrProperty>(New, TEXT("Title"), 1, CPF_NeedCtorLink);
	UArrayProperty* const Array = Add<UArrayProperty>(New, TEXT("Row"), 1, CPF_NeedCtorLink);
	Array->Inner = new(Array, TEXT("RowInner"), RF_Public) UIntProperty(EC_CppProperty, 0, TEXT("Test"), 0);
	Add<UStrProperty>(New, TEXT("Kind"), 1, CPF_NeedCtorLink);
	Add<UStructProperty>(New, TEXT("Part"), 1, 0, NewInner);
	Add<UBoolProperty>(New, TEXT("Second"));
	Add<UBoolProperty>(New, TEXT("First"));
	Finish(New);
	FBytes Package;
	From.Save(Package);
	FValues To(New);
	To.Load(Package);
	Expect(Package.AtTheEnd(), "what does not fit is skipped to its end");
	Expect(To.Get<INT>(TEXT("Other")) == 6 && To.Get<FString>(TEXT("Title")) == TEXT("A title"), "another order does no harm");
	Expect(To.Get<FLOAT>(TEXT("Size")) == 3.f, "a byte becomes a float");
	TArray<INT>& Numbers = To.Get<TArray<INT>>(TEXT("Row"));
	Expect(Numbers.Num() == 200 && Numbers(0) == 0 && Numbers(199) == 1990, "a fixed array becomes one of any length");
	Expect(!To.Get<FString>(TEXT("Kind")).Len(), "a variable of another kind stays");
	Expect(!To.Get<INT>(TEXT("Part")), "a variable of another structure stays");
	Expect(To.Get<BITFIELD>(TEXT("First")) == 1, "a bool finds its new bit");

	// Too many elements.
	UStruct* const Short = MakeStruct(TEXT("TagShort"));
	Add<UIntProperty>(Short, TEXT("Row"), 3);
	Add<UIntProperty>(Short, TEXT("Behind"));
	Finish(Short);
	FValues Few(Short);
	Few.Load(Package);
	Expect(Few.Get<INT>(TEXT("Row"), 2) == 20 && !Few.Get<INT>(TEXT("Behind")), "elements that are not there any more are left out");

	// Texts around the limits of the length.
	UStruct* const Long = MakeStruct(TEXT("TagLong"));
	Add<UStrProperty>(Long, TEXT("Text"), 1, CPF_NeedCtorLink);
	Add<UIntProperty>(Long, TEXT("Mark"));
	Finish(Long);
	for (INT Length : { 1, 9, 13, 249, 250, 251, 252, 65529, 65530, 65531, 65532, 65533, 100000 })
	{
		FValues Text(Long), Back(Long);
		FString& Value = Text.Get<FString>(TEXT("Text"));
		Value = TEXT("x");
		while (Value.Len() * 2 < Length)
			Value += FString(*Value);
		while (Value.Len() < Length)
			Value += FString(Value.Left(Min(Length - Value.Len(), Value.Len())));
		Text.Get<INT>(TEXT("Mark")) = 99;
		FBytes Bytes;
		Text.Save(Bytes);
		// Without the text, so that its bytes are skipped by the length in front of it.
		UStruct* Only = FindObject<UStruct>(UObject::GetTransientPackage(), TEXT("TagOnly"));
		if (!Only)
		{
			Only = MakeStruct(TEXT("TagOnly"));
			Add<UIntProperty>(Only, TEXT("Mark"));
			Finish(Only);
		}
		FValues Mark(Only);
		Mark.Load(Bytes);
		Back.Load(Bytes);
		Expect(Mark.Get<INT>(TEXT("Mark")) == 99 && Bytes.AtTheEnd(), "a long value is skipped to its end");
		Expect(Back.Get<FString>(TEXT("Text")).Len() == Length && Back.Get<INT>(TEXT("Mark")) == 99, "a long value comes back");
	}
}

static void TestCode()
{
	UStruct* const Struct = MakeStruct(TEXT("CodeStruct"));
	UObject* const Object = Struct;
	TArray<BYTE>& Script = Struct->Script;
	auto Put = [&](auto Value) { const INT Index = Script.Add(sizeof(Value)); appMemcpy(&Script(Index), &Value, sizeof(Value)); };
	auto Op = [&](INT Token) { Put((BYTE)Token); };
	// Called for debugging: Object.Function("Hi", 5);
	Op(EX_Context);
		Op(EX_ObjectConst); Put(appPointerIndex(Object));
		Put((_WORD)30); Put((BYTE)4);
		Op(EX_VirtualFunction); Put(FName(TEXT("SomeFunction")));
			Op(EX_StringConst); Op('H'); Op('i'); Op(0);
			Op(EX_IntConst); Put(5);
		Op(EX_EndFunctionParms);
		Op(EX_DebugInfo); Put(100); Put(12); Put(3); Op(0);
	const INT First = Script.Num();
	Op(EX_Case); Put((_WORD)MAXWORD);
	Op(EX_Case); Put((_WORD)7); Op(EX_IntOne);
	Op(EX_UnicodeStringConst); Put((_WORD)'a'); Put((_WORD)0x416); Put((_WORD)0);
	// The number behind this call looks like the start of a line, but is of no known version.
	Op(EX_ExtendedNative + 1); Op(2); Op(EX_EndFunctionParms);
	Op(EX_DebugInfo); Put(7); Put(0); Put(0); Op(0);
	while (Script.Num() % 4 != 3)
		Op(EX_Nothing);
	Op(EX_LabelTable); Put(FName(TEXT("Begin"))); Put(1); Put(FName(NAME_None)); Put(0);
	const TArray<BYTE> Before = Script;

	FArchive Nowhere;
	INT iCode = 0;
	Expect(Struct->SerializeExpr(iCode, Nowhere) == EX_Context && iCode == First, "a call for the debugger has its line");

	FBytes Package;
	for (iCode = 0; iCode < Script.Num(); )
		Struct->SerializeExpr(iCode, Package);
	Expect(iCode == Script.Num() && (INT)Package.Data.size() == iCode, "all of the code is saved");
	appMemset(Script.GetData(), 0xCD, Script.Num());
	Package.Load();
	for (iCode = 0; iCode < Script.Num(); )
		Struct->SerializeExpr(iCode, Package);
	Expect(Package.AtTheEnd() && !appMemcmp(Script.GetData(), Before.GetData(), Script.Num()), "code comes back like it was");
	Script.Empty();
}

static void TestLists()
{
	UStruct* const Base = MakeStruct(TEXT("ListBase"));
	UIntProperty* const Plain = Add<UIntProperty>(Base, TEXT("Plain"));
	UStrProperty* const Text = Add<UStrProperty>(Base, TEXT("Text"), 1, CPF_NeedCtorLink);
	UObjectProperty* const Held = Add<UObjectProperty>(Base, TEXT("Held"), 2, 0, UObject::StaticClass());
	Finish(Base);
	UStruct* const Struct = MakeStruct(TEXT("ListStruct"), Base);
	UByteProperty* const Byte = Add<UByteProperty>(Struct, TEXT("Byte"));
	UBoolProperty* const One = Add<UBoolProperty>(Struct, TEXT("One"));
	UBoolProperty* const Two = Add<UBoolProperty>(Struct, TEXT("Two"));
	UArrayProperty* const Array = Add<UArrayProperty>(Struct, TEXT("Array"), 1, CPF_NeedCtorLink);
	Array->Inner = new(Array, TEXT("ArrayInner"), RF_Public) UByteProperty(EC_CppProperty, 0, TEXT("Test"), 0);
	Finish(Struct);

	Expect(Struct->PropertyLink == Byte && Array->PropertyLinkNext == Plain && !Held->PropertyLinkNext, "variables of the base come last");
	Expect(Struct->RefLink == Array && Array->NextRef == Held && !Held->NextRef, "only some variables hold objects");
	Expect(Struct->ConstructorLink == Array && Array->ConstructorLinkNext == Text && !Text->ConstructorLinkNext, "only some variables need to be made");
	Expect(Base->PropertyLink == Plain && Base->RefLink == Held && Base->ConstructorLink == Text, "the lists of the base stay");
	Expect(Byte->Offset == Base->PropertiesSize && One->Offset == Byte->Offset + 4 && Two->Offset == One->Offset && Two->BitMask == One->BitMask << 1,
		"bools share 4 bytes");
	Expect(Struct->PropertiesSize % 4 == 0 && Struct->IsChildOf(Base) && !Base->IsChildOf(Struct), "a structure has its base in front");

	UFunction* const Function = new(UObject::StaticClass(), TEXT("ListFunction"), RF_Public) UFunction(NULL);
	Add<UIntProperty>(Function, TEXT("In"), 1, CPF_Parm);
	UProperty* const Result = Add<UIntProperty>(Function, TEXT("Result"), 1, CPF_Parm | CPF_ReturnParm);
	Add<UIntProperty>(Function, TEXT("Local"));
	Finish(Function);
	Expect(Function->GetReturnProperty() == Result, "a function knows its result");

	UClass* const Class = UPackage::StaticClass();
	const INT Before = Class->Dependencies.Num();
	Class->AddDependency(UObject::StaticClass(), 0);
	Class->AddDependency(UObject::StaticClass(), 1);
	Expect(Class->Dependencies.Num() == Before + 1 && Class->Dependencies(Before).Deep, "a class is needed only once");
	Class->Dependencies.Remove(Before);
	Expect(!appStrcmp(Class->GetNameCPP(), TEXT("UPackage")) && !appStrcmp(Struct->GetNameCPP(), TEXT("FListStruct")), "names in C++");
}

int main()
{
	static FSystemFileManager Files;
	static FConsoleErrors Error;
	static FConsoleMessages Warn;
	GIsStarted = 1;
	appInit(TEXT("Test"), TEXT("Test -NOHOMEDIR"), GNull, &Error, &Warn, &Files, FConfigCacheIni::Factory, 0);
	TestPointers();
	TestTags();
	TestCode();
	TestLists();
	appPreExit();
	return Failures != 0;
}
