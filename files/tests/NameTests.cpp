// The table of names: spelling, numbers, deleting, growing, files.
#include "CorePrivate.h"
#include "SystemMalloc.h"

#include <cstdio>
#include <string>

static INT Failures = 0;
static void Expect(bool Condition, const char* What)
{
	if (Condition)
		return;
	++Failures;
	std::fprintf(stderr, "FAIL: %s\n", What);
}

// A file in memory.
class FMemoryFile : public FArchive
{
public:
	TArray<BYTE> Data;
	INT Position = 0;
	explicit FMemoryFile(bool Loading) { (Loading ? ArIsLoading : ArIsSaving) = 1; ArIsPersistent = 1; }
	void Serialize(void* Memory, INT Size)
	{
		if (ArIsSaving)
			Data.Add(Size);
		check(Position + Size <= Data.Num());
		appMemcpy(ArIsSaving ? &Data(Position) : Memory, ArIsSaving ? Memory : &Data(Position), Size);
		Position += Size;
	}
};

int main()
{
	static FSystemMalloc Malloc;
	GMalloc = &Malloc;
	GMalloc->Init();
	GLog = GNull;
	Expect(!appStrcmp(FName::SafeString(NAME_Log), TEXT("Uninitialized")) && !FName::SafeSuppressed(NAME_Log), "the log works without names");
	FName::StaticInit();

	const struct { INT Number; const TCHAR* Text; } Fixed[] = {
#define NAME(Number, Text) { Number, TEXT(#Text) },
#define WORD(Number, Text) { Number, TEXT(#Text) },
#include "NameList.h"
#undef NAME
#undef WORD
	};
	for (const auto& Name : Fixed)
		Expect(FName(Name.Text, FNAME_Find).GetIndex() == Name.Number && !appStrcmp(*FName((EName)Name.Number), Name.Text), Name.Text);
	Expect(NAME_ByteProperty == 1 && NAME_FixedArrayProperty == 15 && NAME_PROBEMIN == 300 && NAME_PROBEMAX == 364, "the numbers in packages are the old ones");
	Expect(!FName::GetEntry(16), "a number between them is free");
	Expect(FName(TEXT("")) == NAME_None && FName(TEXT("none")) == NAME_None, "nothing is None");

	const FName Word(TEXT("SomeName"));
	Expect(FName(TEXT("SOMEname")) == Word && !appStrcmp(*FName(TEXT("somename")), TEXT("SomeName")), "the case is ignored, the first spelling stays");
	Expect(FName(TEXT("OtherName"), FNAME_Find) == NAME_None && FName(TEXT("OtherName")) != NAME_None, "a search adds nothing");
	Expect(!(Word.GetFlags() & RF_Native) && (FName(TEXT("SomeName"), FNAME_Intrinsic).GetFlags() & RF_Native), "a name can be made to stay");
	FName(NAME_Log).SetFlags(RF_Suppress);
	Expect(FName::SafeSuppressed(NAME_Log), "a message is suppressed");
	FName(NAME_Log).ClearFlags(RF_Suppress);
	Expect(!FName::SafeSuppressed(NAME_Log), "and not any more");

	const std::string Long(300, 'x');
	Expect(!appStrcmp(*FName(Long.c_str()), Long.c_str()), "a long name keeps its text");

	enum { Many = 100000 };
	static INT Numbers[Many];
	for (INT i = 0; i < Many; ++i)
		Numbers[i] = FName(*FString::Printf(TEXT("Grown%i"), i)).GetIndex();
	bool Right = true;
	for (INT i = 0; i < Many; ++i)
		Right = Right && FName(*FString::Printf(TEXT("GROWN%i"), i), FNAME_Find).GetIndex() == Numbers[i];
	Expect(Right && FName(TEXT("somename"), FNAME_Find) == Word, "nothing is lost when the table grows");
	for (INT i = 0; i < Many; i += 2)
		FName::DeleteEntry(Numbers[i]);
	const INT Max = FName::GetMaxNames();
	Right = true;
	for (INT i = 0; i < Many; ++i)
		Right = Right && (FName(*FString::Printf(TEXT("Grown%i"), i), FNAME_Find) == NAME_None) == !(i & 1);
	Expect(Right && !FName::GetEntry(Numbers[0]), "only the deleted names are gone");
	for (INT i = 0; i < Many; i += 2)
		FName(*FString::Printf(TEXT("Again%i"), i));
	Expect(FName::GetMaxNames() == Max, "free numbers are used again");

	FMemoryFile Out(false);
	FString LongText(Long.c_str());
	DWORD Flags = 7;
	Out << *FName::GetEntry(Word.GetIndex()) << LongText << Flags;
	FMemoryFile In(true);
	In.Data = Out.Data;
	FNameEntry First, Second;
	In << First << Second;
	Expect(!appStrcmp(First.GetName(), TEXT("SomeName")) && First.Flags == Word.GetFlags(), "a name comes back from a file");
	Expect(appStrlen(Second.GetName()) == NAME_SIZE - 1 && Second.Flags == 7 && In.Position == In.Data.Num(), "a text that is too long is cut");

	FName::StaticExit();
	Expect(!appStrcmp(FName::SafeString(NAME_Log), TEXT("Uninitialized")), "the log works after the names are gone");
	if (!Failures)
		std::puts("NameTests: passed");
	return Failures != 0;
}
