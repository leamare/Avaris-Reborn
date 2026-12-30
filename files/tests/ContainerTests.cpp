// Arrays, maps, texts and sorting. The numbers of the long runs are those of the containers the engine had before.
#ifndef _WIN32
#include <errno.h>
#endif
#include "CorePrivate.h"
#include "SystemMalloc.h"
#include "FFeedbackContextAnsi.h"
#ifdef _WIN32
#include "FFileManagerWindows.h"
#else
#include "FFileManagerLinux.h"
#endif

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

// The same numbers in every run and on every system.
static DWORD RandomState = 1;
static INT Random(INT Max)
{
	RandomState = RandomState * 1664525 + 1013904223;
	return (RandomState >> 8) % Max;
}

// Everything that a run sees goes into one number.
static DWORD Trace;
static void See(DWORD Value)			{ Trace = (Trace ^ Value) * 16777619u; }
static void See(const TCHAR* Text)		{ do See((DWORD)(BYTE)*Text); while (*Text++); }
static void Begin()						{ Trace = 2166136261u; RandomState = 1; }
static void End(DWORD Wanted, const ANSICHAR* What)
{
	if (Trace != Wanted)
	{
		fprintf(stderr, "FAIL: %s: %08x\n", What, Trace);
		++Failures;
	}
}

static FString RandomText()
{
	static const TCHAR Letters[] = TEXT("aAbB ,/.");
	FString Text;
	for (INT Length = Random(12); Length; --Length)
		Text += Letters[Random(8)];
	return Text;
}

static void SeeAll(TArray<INT>& Numbers)
{
	See(Numbers.Num());
	for (INT Index = 0; Index < Numbers.Num(); ++Index)
		See(Numbers(Index));
}
static void SeeAll(TArray<FString>& Texts)
{
	See(Texts.Num());
	for (INT Index = 0; Index < Texts.Num(); ++Index)
		See(*Texts(Index));
}

static void TestArrays()
{
	Begin();
	TArray<INT> Numbers;
	TArray<FString> Texts;
	for (INT Step = 0; Step < 20000; ++Step)
	{
		const INT Num = Numbers.Num(), Value = Random(50);
		switch (Random(Num > 300 ? 14 : 10))
		{
		case 0: case 1: case 2:
			See(Numbers.AddItem(Value));
			new(Texts) FString(RandomText());
			break;
		case 3:
			See(Numbers.AddUniqueItem(Value));
			while (Texts.Num() < Numbers.Num())
				new(Texts) FString;
			break;
		case 4:
		{
			const INT Index = Random(Num + 1);
			Numbers.Insert(Index);
			Numbers(Index) = Value;
			new(Texts, Index) FString(RandomText());
			break;
		}
		case 5:
		{
			const INT Index = Random(Num + 1), Count = Random(5);
			Numbers.InsertZeroed(Index, Count);
			Texts.InsertZeroed(Index, Count);
			break;
		}
		case 6:
			See(Numbers.AddZeroed(Value % 7));
			Texts.AddZeroed(Value % 7);
			break;
		case 7:
			See(Numbers.FindItemIndex(Value));
			See(Texts.FindItemIndex(FString(TEXT("a"))));
			break;
		case 8:
			if (Num)
			{
				const INT A = Random(Num), B = Random(Num);
				Numbers.SwapElements(A, B);
				Texts.SwapElements(A, B);
				See(Numbers.Last());
			}
			break;
		case 9:
			if (Num)
			{
				See(Numbers.Pop());
				See(*Texts.Pop());
			}
			break;
		case 10: case 11:
		{
			const INT Index = Random(Num), Count = Random(Num - Index);
			Numbers.Remove(Index, Count);
			Texts.Remove(Index, Count);
			break;
		}
		case 12:
		{
			TArray<INT> NumbersCopy(Numbers), NumbersOther;
			NumbersOther = NumbersCopy;
			TArray<FString> TextsCopy(Texts), TextsOther;
			TextsOther = TextsCopy;
			See(NumbersCopy.RemoveItem(Value));
			SeeAll(NumbersCopy);
			SeeAll(NumbersOther);
			SeeAll(TextsOther);
			break;
		}
		case 13:
		{
			TArray<BYTE> Bytes;
			FBufferWriter Writer(Bytes);
			Writer << Numbers << Texts;
			for (INT Index = 0; Index < Bytes.Num(); ++Index)
				See((DWORD)Bytes(Index));
			Numbers.Empty();
			FBufferReader Reader(Bytes);
			Reader << Numbers << Texts;
			break;
		}
		}
	}
	SeeAll(Numbers);
	SeeAll(Texts);
	for (TArray<INT>::TIterator It(Numbers); It; ++It)
		if (*It & 1)
			It.RemoveCurrent();
	SeeAll(Numbers);
	End(0x9be7b255, "a long run of arrays");
}

static void TestMaps()
{
	Begin();
	TMap<INT, FString> Map;
	TMultiMap<FString, INT> Multi;
	for (INT Step = 0; Step < 20000; ++Step)
	{
		const INT Key = Random(400), Value = Random(4);
		const FString Name = FString::Printf(TEXT("%c%i"), Key & 1 ? 'x' : 'X', Key / 4);
		switch (Random(8))
		{
		case 0: case 1:
			See(*Map.Set(Key, *RandomText()));
			See(Multi.Add(*Name, Value));
			break;
		case 2:
			Map.Add(Key, *RandomText());		// The key may be there already.
			Multi.Add(*Name, Value + 10);
			break;
		case 3:
			See(Map.Remove(Key));
			See(Multi.RemovePair(*Name, Value));
			break;
		case 4:
		{
			const FString* const Found = Map.Find(Key);
			See(Found ? **Found : TEXT("none"));
			const INT* const Number = Multi.Find(Name);
			See(Number ? *Number : 99);
			break;
		}
		case 5:
		{
			TArray<INT> Values;
			Multi.MultiFind(Name, Values);
			SeeAll(Values);
			break;
		}
		case 6:
			See(Multi.AddUnique(*Name, Value));
			break;
		case 7:
			if (Random(60) == 0)
			{
				for (TMap<INT, FString>::TIterator It(Map); It; ++It)
					if (It.Key() % 3 == 0)
						It.RemoveCurrent();
				TMap<INT, FString> Copy(Map);
				Map = Copy;
				TArray<BYTE> Bytes;
				FBufferWriter Writer(Bytes);
				Writer << Map << Multi;
				for (INT Index = 0; Index < Bytes.Num(); ++Index)
					See((DWORD)Bytes(Index));
				Map.Empty();
				FBufferReader Reader(Bytes);
				Reader << Map << Multi;
			}
			break;
		}
	}
	See(Map.Num());
	for (TMap<INT, FString>::TIterator It(Map); It; ++It)
	{
		See(It.Key());
		See(*It.Value());
	}
	for (TMultiMap<FString, INT>::TIterator It(Multi); It; ++It)
	{
		See(*It.Key());
		See(It.Value());
	}
	End(0x78c4d1ff, "a long run of maps");
}

static void TestTexts()
{
	Begin();
	for (INT Step = 0; Step < 20000; ++Step)
	{
		FString A = RandomText(), B = RandomText(), C = RandomText().Left(2);
		const INT Start = Random(40) - 15, Count = Random(40) - 15;
		See(A.Len());
		See(*A.Left(Count));
		See(*A.LeftChop(Count));
		See(*A.Right(Count));
		See(*A.Mid(Start, Count));
		See(*A.Mid(Start));
		See(A.InStr(C));
		See(A.InStr(*C, 1));
		See(A == B);
		See(A == *A.Caps());
		See((A < B) + 2 * (A > B) + 4 * (A <= B) + 8 * (A >= B) + 16 * (A != B));
		See(*A.Locs());
		See(*A.Reverse());
		See(*A.RemoveSpaces());
		See(*A.LeftPad(Count));
		See(*A.RightPad(Count));
		See(*(A + B));
		See(*(A + *C + TEXT('z')));
		See(*(A * B));
		See(*A.Replace(C, B));
		FString Before(TEXT("before")), After(TEXT("after"));
		See(A.Split(C, &Before, &After, Step & 1));
		See(*Before);
		See(*After);
		TArray<FString> Parts;
		See(A.ParseIntoArray(TEXT(" "), &Parts));
		SeeAll(Parts);
		A = *B;
		A += C;
		See(*A);
		See(A ? 1 : 0);
	}
	See(*FString::Printf(TEXT("%s %i %.3f"), TEXT("text"), -5, 1.5f));
	See(*FString::Chr('q'));
	See(*FString::FormatAsNumber(1234567));
	End(0xf9d92b46, "a long run of texts");
}

struct FSorted
{
	INT Key, Order;
};
static INT Compare(const FSorted& A, const FSorted& B)		{ return A.Key - B.Key; }

static void TestSorting()
{
	for (INT Num = 0; Num < 200; ++Num)
	{
		TArray<FSorted> Items;
		for (INT Index = 0; Index < Num; ++Index)
		{
			const FSorted Item = {Random(Num / 3 + 1), Index};
			Items.AddItem(Item);
		}
		Sort(&Items(0), Num);
		bool bSorted = true;
		for (INT Index = 1; Index < Num; ++Index)
			bSorted &= Items(Index - 1).Key < Items(Index).Key || (Items(Index - 1).Key == Items(Index).Key && Items(Index - 1).Order < Items(Index).Order);
		Expect(bSorted, "sorted, equal items in their order");
	}
}

// Notes what the undo buffer of the editor would be told.
class FUndoTrace : public FTransactionBase
{
public:
	void SaveObject(UObject* Object) {}
	void SaveArray(UObject* Object, FArray* Array, INT Index, INT Count, INT Oper, INT ElementSize, STRUCT_AR Serializer, STRUCT_DTOR Destructor)
	{
		See(Array->Num());
		See(Index);
		See(Count);
		See(Oper);
		See(ElementSize);
	}
	void Apply() {}
};

static void TestUndo()
{
	Begin();
	FUndoTrace Undo;
	GUndo = &Undo;
	{
		TTransArray<INT> Numbers((UObject*)1);
		Numbers.AddItem(5);
		Numbers.AddZeroed(3);
		new(Numbers) INT(7);
		new(Numbers, 2) INT(8);
		Numbers.AddUniqueItem(8);
		Numbers.AddUniqueItem(9);
		Numbers.Insert(1, 2);
		Numbers(1) = Numbers(2) = 4;
		Numbers.ModifyItem(1);
		Numbers.ModifyAllItems();
		Numbers.Remove(0, 2);
		See(Numbers.RemoveItem(9));
		SeeAll(Numbers);
		Numbers.Empty();
	}
	GUndo = NULL;
	End(0xc41e5c67, "what an array tells the undo buffer");
}

#ifndef OLD_CONTAINERS
static INT CompareWrong = 0;
struct FWrong
{
	INT Value;
};
static INT Compare(const FWrong&, const FWrong&)			{ return ++CompareWrong % 3 - 1; }

// The properties of a script object destroy its texts and arrays, then the object does it again.
struct FHolder
{
	FString Text;
	TArray<FString> Texts;
};
static void TestDestroyedTwice()
{
	FHolder* Holder = new FHolder;
	Holder->Text = TEXT("some text");
	Holder->Texts.AddItem(TEXT("one more"));
	Holder->Text.~FString();
	Holder->Texts.~TArray();
	delete Holder;
}

static void TestLimits()
{
	// An item or a text that lies in the thing it is added to.
	TArray<FString> Texts;
	new(Texts) FString(TEXT("first"));
	for (INT Index = 0; Index < 500; ++Index)
		Texts.AddItem(Texts(0));
	Expect(Texts.Last() == TEXT("first"), "an array takes a copy of its own item while it grows");
	Expect(Texts.RemoveItem(Texts(3)) == 501 && !Texts.Num(), "removes all items like one of its own");
	FString Text(TEXT("0123456789"));
	for (INT Index = 0; Index < 4; ++Index)
		Text += *Text;
	Expect(Text.Len() == 160 && Text.Right(10) == TEXT("0123456789"), "a text added to itself");
	Text = *Text + 155;
	Expect(Text == TEXT("56789"), "a text set to a part of itself");
	Expect(FString::FormatAsNumber(-123) == TEXT("-123") && FString::FormatAsNumber(-1234) == TEXT("-1,234"), "negative numbers with commas");

	// Broken files.
	for (const INT Count : {-1, 100000, (INT)MAXINT, (INT)0x80000000})
	{
		TArray<BYTE> Bytes;
		FBufferWriter Writer(Bytes);
		INT Written = Count;
		Writer << AR_INDEX(Written);
		Bytes.AddZeroed(8);
		FBufferReader NumbersReader(Bytes), TextReader(Bytes);
		TArray<INT> Numbers;
		NumbersReader << Numbers;
		Expect(NumbersReader.IsError() && !Numbers.Num(), "an array with an impossible number of items is an error");
		if (Count != -1)		// One character of two bytes.
		{
			FString Broken;
			TextReader << Broken;
			Expect(TextReader.IsError() && !Broken.Len(), "a text of an impossible length is an error");
		}
	}

	TArray<FWrong> Wrong;
	Wrong.AddZeroed(1000);
	for (INT Index = 0; Index < 1000; ++Index)
		Wrong(Index).Value = Index;
	Sort(&Wrong(0), 1000);
	INT Sum = 0;
	for (const FWrong& Item : Wrong)
		Sum += Item.Value;
	Expect(Sum == 499500, "a Compare that contradicts itself loses no items");

	Expect(sizeof(FArray) == sizeof(void*) + 8 && sizeof(FString) == sizeof(FArray) && sizeof(TArray<INT>) == sizeof(FArray), "the layout that scripts expect");
}
#endif

static FSystemMalloc Malloc;
static FFeedbackContextAnsi Warn;

int main()
{
	GMalloc = &Malloc;
	GWarn = &Warn;
	TestArrays();
	TestMaps();
	TestTexts();
	TestUndo();
	TestDestroyedTwice();
#ifndef OLD_CONTAINERS
	TestSorting();
	TestLimits();
#endif
	return Failures != 0;
}
