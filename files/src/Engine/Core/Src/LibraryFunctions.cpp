// The functions of the C library under the names of the engine, and small ones for texts, memory and checksums.
#include "CorePrivate.h"

#include <string.h>
#include <time.h>

// ---- Memory ----

// From the C library of the system. Today's are quick with small blocks, and tools that look for mistakes with memory know them.
static void* Resize(void* Block, SIZE_T Size)
{
	void* const Result = realloc(Block, Size ? Size : 1);
	if (!Result)
		appErrorf(TEXT("Out of memory: %.0f more bytes are needed"), (DOUBLE)Size);
	return Result;
}
void* appMalloc(SIZE_T Size)										{ return Resize(NULL, Size); }
void* appRealloc(void* Block, SIZE_T Size)
{
	if (Size)
		return Resize(Block, Size);
	free(Block);
	return NULL;
}
void appFree(void* Block)											{ free(Block); }

void* appMemmove(void* Dest, const void* Src, INT Count)			{ return memmove(Dest, Src, Count); }
INT appMemcmp(const void* A, const void* B, INT Count)				{ return memcmp(A, B, Count); }
void appMemset(void* Dest, INT Value, INT Count)					{ memset(Dest, Value, Count); }

UBOOL appMemIsZero(const void* Data, INT Count)
{
	for (INT i = 0; i < Count; ++i)
		if (((const BYTE*)Data)[i])
			return 0;
	return 1;
}

void appMemswap(void* A, void* B, DWORD Size)
{
	BYTE Part[256];
	for (DWORD Done = 0, Count; Done < Size; Done += Count)
	{
		Count = Min<DWORD>(Size - Done, sizeof(Part));
		memcpy(Part, (BYTE*)A + Done, Count);
		memcpy((BYTE*)A + Done, (BYTE*)B + Done, Count);
		memcpy((BYTE*)B + Done, Part, Count);
	}
}

void appQsort(void* Base, INT Num, INT Width, QSORT_COMPARE Compare)	{ qsort(Base, Num, Width, Compare); }

// Bits that are needed for the numbers below Value, so the smallest N with (1 << N) >= Value.
BYTE appCeilLogTwo(DWORD Value)
{
	BYTE Bits = 0;
	for (DWORD Last = Value ? Value - 1 : 0; Last; Last >>= 1)
		++Bits;
	return Bits;
}

// ---- Checksums ----

const FChecksumTable GCRCTable;

DWORD appMemCrc(const void* Data, INT Length, DWORD Checksum)
{
	Checksum = ~Checksum;
	for (INT i = 0; i < Length; ++i)
		Checksum = (Checksum << 8) ^ GCRCTable[(Checksum >> 24) ^ ((const BYTE*)Data)[i]];
	return ~Checksum;
}
DWORD appStrCrc(const TCHAR* Text)
{
	return appMemCrc(Text, appStrlen(Text));
}
DWORD appStrCrcCaps(const TCHAR* Text)
{
	DWORD Checksum = 0;
	for (; *Text; ++Text)
	{
		const BYTE Letter = appToUpper(*Text);
		Checksum = appMemCrc(&Letter, 1, Checksum);
	}
	return Checksum;
}

// ---- Texts ----

INT appStrlen(const TCHAR* Text)									{ return strlen(Text); }
INT appStrcmp(const TCHAR* A, const TCHAR* B)						{ return strcmp(A, B); }
INT appStrncmp(const TCHAR* A, const TCHAR* B, INT Count)			{ return strncmp(A, B, Count); }
INT appStricmp(const TCHAR* A, const TCHAR* B)						{ return stricmp(A, B); }
INT appStrnicmp(const TCHAR* A, const TCHAR* B, INT Count)			{ return strnicmp(A, B, Count); }
TCHAR* appStrstr(const TCHAR* Text, const TCHAR* Find)				{ return const_cast<TCHAR*>(strstr(Text, Find)); }
TCHAR* appStrchr(const TCHAR* Text, INT Letter)						{ return const_cast<TCHAR*>(strchr(Text, Letter)); }
TCHAR* appStrrchr(const TCHAR* Text, INT Letter)					{ return const_cast<TCHAR*>(strrchr(Text, Letter)); }
TCHAR* appStrcat(TCHAR* Dest, const TCHAR* Src)						{ return strcat(Dest, Src); }
TCHAR* appStrdup(const TCHAR* Text)									{ return strdup(Text); }
TCHAR* appStrupr(TCHAR* Text)										{ return strupr(Text); }

// The two may overlap.
TCHAR* appStrcpy(TCHAR* Dest, const TCHAR* Src)
{
	return (TCHAR*)memmove(Dest, Src, appStrlen(Src) + 1);
}

// These two always end the text, unlike those of the C library. MaxLen is the size of Dest.
TCHAR* appStrncpy(TCHAR* Dest, const TCHAR* Src, INT MaxLen)
{
	strncpy(Dest, Src, MaxLen);
	Dest[MaxLen - 1] = 0;
	return Dest;
}
TCHAR* appStrncat(TCHAR* Dest, const TCHAR* Src, INT MaxLen)
{
	const INT Length = appStrlen(Dest);
	if (Length < MaxLen)
		appStrncpy(Dest + Length, Src, MaxLen - Length);
	return Dest;
}

INT appSnprintf(TCHAR* Dest, INT Size, const TCHAR* Format, ...)
{
	va_list Arguments;
	va_start(Arguments, Format);
	const INT Result = VSNPRINTF(Dest, Size, Format, Arguments);
	va_end(Arguments);
	// It is not ended on Windows if it is too long.
	if (Size > 0 && (Result < 0 || Result >= Size))
		Dest[Size - 1] = 0;
	return Result;
}
// The size of Dest is not known here. All who call it have to have 1024.
INT appSprintf(TCHAR* Dest, const TCHAR* Format, ...)
{
	const INT Size = 1024;
	va_list Arguments;
	va_start(Arguments, Format);
	const INT Result = VSNPRINTF(Dest, Size, Format, Arguments);
	va_end(Arguments);
	if (Result < 0 || Result >= Size)
		Dest[Size - 1] = 0;
	return Result;
}

INT appAtoi(const TCHAR* Text)										{ return atoi(Text); }
SQWORD appAtoi64(const TCHAR* Text)									{ return strtoll(Text, NULL, 10); }
FLOAT appAtof(const TCHAR* Text)									{ return atof(Text); }
INT appStrtoi(const TCHAR* Text, TCHAR** End, INT Base)				{ return strtoul(Text, End, Base); }

// Both keep the last number only.
TCHAR* appItoa(const INT Number)
{
	static TCHAR Text[16];
	appSnprintf(Text, ARRAY_COUNT(Text), TEXT("%i"), Number);
	return Text;
}
TCHAR* appI64toa(const SQWORD Number)
{
	static TCHAR Text[24];
	TCHAR* Start = Text + ARRAY_COUNT(Text) - 1;
	*Start = 0;
	QWORD Rest = Number < 0 ? 0 - (QWORD)Number : Number;
	do
		*--Start = '0' + Rest % 10;
	while (Rest /= 10);
	if (Number < 0)
		*--Start = '-';
	return Start;
}

// A text that starts with Find, in capitals or not, and does not follow a letter or a digit.
const TCHAR* appStrfind(const TCHAR* Text, const TCHAR* Find)
{
	const INT Length = appStrlen(Find);
	if (!Length)
		return NULL;
	for (UBOOL InWord = 0; *Text; ++Text)
	{
		if (!InWord && !appStrnicmp(Text, Find, Length))
			return Text;
		InWord = (*Text >= 'a' && *Text <= 'z') || (*Text >= 'A' && *Text <= 'Z') || appIsDigit(*Text);
	}
	return NULL;
}

// What is behind the last point of a file name, or all of the name if there is none.
const TCHAR* appFExt(const TCHAR* Filename)
{
	const TCHAR* Result = Filename;
	for (const TCHAR* Text = Filename; *Text; ++Text)
		if (*Text == '/' || *Text == '\\' || *Text == ':' || *Text == '.')
			Result = Text + 1;
	return Result;
}

// Valid until it is called again with another number.
const TCHAR* appSpc(INT Num)
{
	static TCHAR Spaces[256];
	Num = Clamp<INT>(Num, 0, ARRAY_COUNT(Spaces) - 1);
	memset(Spaces, ' ', Num);
	Spaces[Num] = 0;
	return Spaces;
}

// Removes the spaces at the end. One is left of a text that has nothing else.
void appTrimSpaces(ANSICHAR* Text)
{
	for (INT Last = appStrlen(Text) - 1; Last > 0 && Text[Last] == ' '; --Last)
		Text[Last] = 0;
}

// A text for a short time: after 16 calls it is used again.
TCHAR* appStaticString1024()
{
	static TCHAR Texts[16][1024];
	static DWORD Count = 0;
	TCHAR* const Text = Texts[Count++ % ARRAY_COUNT(Texts)];
	*Text = 0;
	return Text;
}

// The time as "Wed Dec 30 15:29:11 2026".
const TCHAR* appTimestamp()
{
	TCHAR* const Text = appStaticString1024();
	const time_t Now = time(NULL);
	strftime(Text, 1024, "%a %b %d %H:%M:%S %Y", localtime(&Now));
	return Text;
}

// Replaces %Name% by what the map has for it. Unknown names stay.
FString appFormat(FString Text, const TMultiMap<FName, FString>& Map)
{
	FString Result;
	for (INT Start; (Start = Text.InStr(TEXT("%"))) >= 0; )
	{
		Result += Text.Left(Start);
		Text = Text.Mid(Start + 1);
		const INT End = Text.InStr(TEXT("%"));
		const FString* const Value = End >= 0 ? Map.Find(FName(*Text.Left(End))) : NULL;
		if (Value)
			Result += *Value;
		else
			Result += FString(TEXT("%")) + (End >= 0 ? Text.Left(End + 1) : Text);
		Text = End >= 0 ? Text.Mid(End + 1) : FString();
	}
	return Result + Text;
}

// ---- Letters of one and of two bytes. Texts of the engine have one. ----

UBOOL appIsPureAnsi(const TCHAR* Text)
{
	return 1;
}
const ANSICHAR* appToAnsi(const TCHAR* Text, ANSICHAR* Result)
{
	return Text && Result ? appStrcpy(Result, Text) : Text;
}
const TCHAR* appFromAnsi(const ANSICHAR* Text, TCHAR* Result)
{
	return Text && Result ? appStrcpy(Result, Text) : Text;
}
// Without a place for the result, 1023 letters fit, and they are valid until the next call.
const UNICHAR* appToUnicode(const TCHAR* Text, UNICHAR* Result)
{
	static UNICHAR Buffer[1024];
	if (!Text)
		return NULL;
	const INT Length = Result ? appStrlen(Text) : Min<INT>(appStrlen(Text), ARRAY_COUNT(Buffer) - 1);
	if (!Result)
		Result = Buffer;
	for (INT i = 0; i < Length; ++i)
		Result[i] = ToUnicode(Text[i]);
	Result[Length] = 0;
	return Result;
}
const TCHAR* appFromUnicode(const UNICHAR* Text)
{
	if (!Text)
		return NULL;
	TCHAR* const Result = appStaticString1024();
	INT Length = 0;
	for (; Length < 1023 && Text[Length]; ++Length)
		Result[Length] = FromUnicode(Text[Length]);
	Result[Length] = 0;
	return Result;
}

// ---- Mathematics ----

DOUBLE appExp(DOUBLE Value)											{ return exp(Value); }
DOUBLE appLoge(DOUBLE Value)										{ return log(Value); }
DOUBLE appFmod(DOUBLE A, DOUBLE B)									{ return fmod(A, B); }
DOUBLE appSin(DOUBLE Value)											{ return sin(Value); }
DOUBLE appAsin(DOUBLE Value)										{ return asin(Value); }
DOUBLE appCos(DOUBLE Value)											{ return cos(Value); }
DOUBLE appAcos(DOUBLE Value)										{ return acos(Value); }
DOUBLE appTan(DOUBLE Value)											{ return tan(Value); }
DOUBLE appAtan(DOUBLE Value)										{ return atan(Value); }
DOUBLE appAtan2(DOUBLE Y, DOUBLE X)									{ return atan2(Y, X); }
DOUBLE appSqrt(DOUBLE Value)										{ return sqrt(Value); }
DOUBLE appPow(DOUBLE A, DOUBLE B)									{ return pow(A, B); }
DOUBLE appCopySign(DOUBLE A, DOUBLE B)								{ return copysign(A, B); }

FLOAT appExp(FLOAT Value)											{ return exp(Value); }
FLOAT appLoge(FLOAT Value)											{ return log(Value); }
FLOAT appFmod(FLOAT A, FLOAT B)										{ return fmod(A, B); }
FLOAT appSin(FLOAT Value)											{ return sin(Value); }
FLOAT appAsin(FLOAT Value)											{ return asin(Value); }
FLOAT appCos(FLOAT Value)											{ return cos(Value); }
FLOAT appAcos(FLOAT Value)											{ return acos(Value); }
FLOAT appTan(FLOAT Value)											{ return tan(Value); }
FLOAT appAtan(FLOAT Value)											{ return atan(Value); }
FLOAT appAtan2(FLOAT Y, FLOAT X)									{ return atan2(Y, X); }
FLOAT appSqrt(FLOAT Value)											{ return sqrt(Value); }
FLOAT appPow(FLOAT A, FLOAT B)										{ return pow(A, B); }

INT appFloor(FLOAT Value)											{ return (INT)floor(Value); }
INT appCeil(FLOAT Value)											{ return (INT)ceil(Value); }
INT appRound(FLOAT Value)											{ return (INT)floor(Value + 0.5); }
FLOAT appFractional(FLOAT Value)									{ return Value - appFloor(Value); }
UBOOL appIsNan(DOUBLE Value)										{ return Value != Value; }

INT appRand()														{ return rand(); }
void appRandInit(INT Seed)											{ srand(Seed); }
FLOAT appFrand()
{
	return rand() * (1.f / (FLOAT)RAND_MAX);
}

// Random numbers that are the same on all computers for the same seed.
static DWORD SeededRandom = 0;
void appSRandInit(INT Seed)											{ SeededRandom = Seed; }
FLOAT appSRand()
{
	SeededRandom = SeededRandom * 196314165u + 907633515u;
	// The lower 23 bits are the fraction of a number from 1 to 2.
	const DWORD Bits = 0x3f800000 | (SeededRandom & 0x007fffff);
	FLOAT Number;
	memcpy(&Number, &Bits, sizeof(Number));
	return Number - 1.f;
}
