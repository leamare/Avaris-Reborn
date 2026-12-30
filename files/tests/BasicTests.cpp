// The basic headers of Core: letters, colours, archives, messages, numbers of the cache.
#include "CorePrivate.h"
#include "Color.h"

#include <stdio.h>

static INT Failures = 0;
static void Expect(bool Condition, const char* What)
{
	if (Condition)
		return;
	++Failures;
	fprintf(stderr, "FAIL: %s\n", What);
}

// A file in memory, of any version of packages.
class FMemoryFile : public FArchive
{
public:
	BYTE Data[64];
	INT Used, Position;
	explicit FMemoryFile(INT Version) : Used(0), Position(0)	{ ArVer = Version; ArIsSaving = 1; }
	void Read()													{ ArIsSaving = 0; ArIsLoading = 1; Position = 0; }
	void Serialize(void* Memory, INT Size)
	{
		check(Position + Size <= (INT)sizeof(Data));
		appMemcpy(ArIsSaving ? &Data[Position] : Memory, ArIsSaving ? Memory : &Data[Position], Size);
		Position += Size;
		Used = Max(Used, Position);
	}
	INT Tell()													{ return Position; }
	INT TotalSize()												{ return Used; }
};

// Keeps the last message.
class FKeeper : public FOutputDeviceError
{
public:
	TCHAR Text[4096];
	EName Event;
	FKeeper() : Event(NAME_None)								{ Text[0] = 0; }
	void Serialize(const TCHAR* InText, EName InEvent)			{ appStrncpy(Text, InText, ARRAY_COUNT(Text)); Event = InEvent; }
	void HandleError()											{}
};

static void TestLetters()
{
	// The capitals and small letters of the code page 1252 with a partner in it, except for eth.
	static const BYTE Capitals[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ\x8c\x9f\xc0\xc1\xc2\xc3\xc4\xc5\xc6\xc7\xc8\xc9\xca\xcb\xcc\xcd\xce\xcf"
		"\xd1\xd2\xd3\xd4\xd5\xd6\xd8\xd9\xda\xdb\xdc\xdd\xde";
	static const BYTE Small[] = "abcdefghijklmnopqrstuvwxyz\x9c\xff\xe0\xe1\xe2\xe3\xe4\xe5\xe6\xe7\xe8\xe9\xea\xeb\xec\xed\xee\xef"
		"\xf1\xf2\xf3\xf4\xf5\xf6\xf8\xf9\xfa\xfb\xfc\xfd\xfe";
	bool Same = sizeof(Capitals) == sizeof(Small);
	for (INT Code = 0; Code < 256; ++Code)
	{
		const void* const Capital = Code ? memchr(Capitals, Code, sizeof(Capitals) - 1) : NULL;
		const void* const Little = Code ? memchr(Small, Code, sizeof(Small) - 1) : NULL;
		const TCHAR Letter = (TCHAR)Code;
		Same &= (BYTE)appToLower(Letter) == (Capital ? Small[(const BYTE*)Capital - Capitals] : Code);
		Same &= (BYTE)appToUpper(Letter) == (Little ? Capitals[(const BYTE*)Little - Small] : Code);
		Same &= !!appIsUpper(Letter) == !!Capital;
	}
	Expect(Same, "capitals and small letters");
	Expect(appIsAlpha('z') && appIsAlpha('\xdf') && !appIsAlpha('5') && !appIsAlpha('_') && appIsAlnum('5') && appIsSpace('\t'), "kinds of letters");
	Expect(appStrihash("Ab\xc4") == appStrihash("aB\xe4") && appStrihash("ab") != appStrihash("ba"), "a text has one number however it is written");
}

static void TestColors()
{
	const FColor Color(10, 20, 30, 40);
	Expect(Color.DWColor() == 0x280a141e && FColor(0x280a141eu) == Color, "alpha is the highest byte, blue the lowest");
	bool Same = true;
	for (INT i = 0; i < 256; ++i)
		Same &= Abs(FColor(FColor(i, i, i, i).Plane()).R - i) <= 1;
	Expect(Same, "a colour survives the way to numbers and back");
	Expect(FColor(FPlane(-1, 0.5f, 2, 1)) == FColor(0, 127, 255, 255), "numbers outside are held");
	Expect(FColor(255, 255, 255).HiColor565() == 0xffff && FColor(255, 0, 0).HiColor565() == 0xf800, "16 bits");
	Expect(FColor(255, 255, 255).Brightness() == 191 && FColor(0, 8, 0).Brightness() == 3, "brightness");
	FColor Sum(200, 100, 0, 255);
	Sum += FColor(100, 100, 5, 5);
	Expect(Sum == FColor(255, 200, 5, 255), "a sum ends at white");
	FColor Middle;
	Middle.Lerp(FColor(0, 100, 200, 0), FColor(100, 0, 200, 255), 0.5f);
	Expect(Middle == FColor(50, 50, 200, 127), "halfway");
	Middle.Lerp(FColor(1, 2, 3, 4), 7);
	Expect(Middle == FColor(1, 2, 3, 4), "never past the end");

	FMemoryFile File(PACKAGE_FILE_VERSION);
	FColor Saved = Color, Loaded(0);
	File << Saved;
	Expect(File.Used == 4 && File.Data[0] == 10 && File.Data[2] == 30 && File.Data[3] == 40, "red comes first in packages");
	File.Read();
	File << Loaded;
	Expect(Loaded == Color, "a colour is read again");
}

static void TestArchives()
{
	FArchive Nothing;
	Expect(!Nothing.IsLoading() && !Nothing.IsSaving() && !Nothing.IsError() && Nothing.Ver() == PACKAGE_FILE_VERSION && !Nothing.AtEnd(), "an archive in the beginning");

	// How old packages write numbers.
	const struct { INT Number, Size; BYTE Bytes[5]; } Known[] =
	{
		{ 0,			1, { 0x00 } },
		{ 63,			1, { 0x3f } },
		{ 64,			2, { 0x40, 0x01 } },
		{ -1,			1, { 0x81 } },
		{ -100,			2, { 0xe4, 0x01 } },
		{ 8191,			2, { 0x7f, 0x7f } },
		{ 8192,			3, { 0x40, 0x80, 0x01 } },
		{ 0x7fffffff,	5, { 0x7f, 0xff, 0xff, 0xff, 0x0f } },
	};
	for (INT i = 0; i < ARRAY_COUNT(Known); ++i)
	{
		FMemoryFile File(144);
		INT Number = Known[i].Number;
		File << AR_INDEX(Number);
		Expect(File.Used == Known[i].Size && !appMemcmp(File.Data, Known[i].Bytes, Known[i].Size) && Number == Known[i].Number, "a short number has the known form");
	}
	bool Same = true;
	DWORD Random = 1;
	for (INT i = 0; i < 200000; ++i)
	{
		Random = Random * 1664525u + 1013904223u;
		INT Number = (INT)Random >> (i % 32), Loaded = 12345;
		if (Number == (INT)0x80000000)
			continue;			// Has no positive partner. No number of a thing in a package is like that.
		FMemoryFile File(i & 1 ? 100 : 145);
		File << AR_INDEX(Number);
		File.Read();
		File << AR_INDEX(Loaded);
		Same &= Loaded == Number && File.AtEnd() && (i & 1 || File.Used == 4);
	}
	Expect(Same, "short numbers are read again");

	FMemoryFile Bits(PACKAGE_FILE_VERSION);
	appMemset(Bits.Data, 0xff, sizeof(Bits.Data));
	Bits.Used = sizeof(Bits.Data);
	Bits.Read();
	BYTE Read[3] = { 0, 0, 0x55 };
	Bits.SerializeBits(Read, 11);
	Expect(Read[0] == 0xff && Read[1] == 0x07 && Read[2] == 0x55, "bits that were not asked for are empty");
	Read[1] = 0x55;
	Bits.SerializeBits(Read, 8);
	Expect(Read[0] == 0xff && Read[1] == 0x55, "nothing behind the bits is changed");
}

static void TestMessages()
{
	FKeeper Log, Error;
	GLog = &Log;
	GError = &Error;
	debugf(TEXT("%i %s"), 5, TEXT("words"));
	Expect(!appStrcmp(Log.Text, TEXT("5 words")) && Log.Event == NAME_Log, "a line of the log");
	debugf(NAME_Warning, TEXT("%.1f"), 0.5);
	Expect(!appStrcmp(Log.Text, TEXT("0.5")) && Log.Event == NAME_Warning, "a line has a kind");
	const FString Long(FString(TEXT("12345678")) + appSpc(200));
	FString Longer;
	for (INT i = 0; i < 30; ++i)
		Longer += Long;
	debugf(TEXT("%s"), *Longer);
	Expect(appStrlen(Log.Text) == ARRAY_COUNT(Log.Text) - 1, "a long line is cut");
	appErrorf(TEXT("%s is gone"), TEXT("It"));
	Expect(!appStrcmp(Error.Text, TEXT("It is gone")), "an error goes to its own device");
	bool Caught = false;
	try
	{
		GThrow->Logf(TEXT("%s"), TEXT("100%s"));
	}
	catch (TCHAR* Text)
	{
		Caught = !appStrcmp(Text, TEXT("100%s"));
	}
	Expect(Caught, "a message can be thrown");
	GLog = GNull;
	GLog->Logf(TEXT("nobody hears it"));

	const QWORD First = MakeCacheID(CID_RenderTexture), Second = MakeCacheID(CID_RenderTexture);
	Expect(First != Second && (First & 0xff) == CID_RenderTexture && (Second & 0xff) == CID_RenderTexture, "each number of the cache is new");
}

int main()
{
	FName::StaticInit();
	TestLetters();
	TestColors();
	TestArchives();
	TestMessages();
	return Failures != 0;
}
