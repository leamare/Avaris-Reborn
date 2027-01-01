// The functions of Core for everyone: messages, texts, files, time, numbers and memory.
#pragma once

/*-----------------------------------------------------------------------------
	Start and end.
-----------------------------------------------------------------------------*/

CORE_API void appInit(const TCHAR* Package, const TCHAR* CommandLine, FOutputDevice* Log, FOutputDeviceError* Error,
	FFeedbackContext* Warn, FFileManager* FileManager, FConfigCache* (*ConfigFactory)(), UBOOL RequireConfig);
CORE_API void appPreExit();
CORE_API void appExit();
CORE_API void appRequestExit(UBOOL Force);

CORE_API const TCHAR* appCmdLine();
CORE_API const TCHAR* appBaseDir();				// The directory of the program.
CORE_API const TCHAR* appPackage();				// Its name.
CORE_API const TCHAR* appComputerName();

/*-----------------------------------------------------------------------------
	Messages and errors.
-----------------------------------------------------------------------------*/

CORE_API void VARARGS debugf(const TCHAR* Format, ...);
CORE_API void VARARGS debugf(EName Event, const TCHAR* Format, ...);
CORE_API void VARARGS appErrorf(const TCHAR* Format, ...);					// Ends the program.
CORE_API void VARARGS appErrorf(EName Event, const TCHAR* Format, ...);
CORE_API void VARARGS appThrowf(const TCHAR* Format, ...);					// Throws a TCHAR*.
CORE_API void VARARGS appUnwindf(const TCHAR* Format, ...);
CORE_API void VARARGS appFailAssert(const ANSICHAR* Expression, const ANSICHAR* File, INT Line);
CORE_API UBOOL VARARGS appMsgf(INT Type, const TCHAR* Format, ...);
#define warnf GWarn->Logf

CORE_API void appGetLastError();
CORE_API const TCHAR* appGetSystemErrorMessage(INT Error = 0);
CORE_API void appDebugBreak();
CORE_API UBOOL appIsDebuggerPresent();

CORE_API void EdClearLoadErrors();
CORE_API void VARARGS EdLoadErrorf(INT Type, const TCHAR* Format, ...);

// The expression of verify is needed also where nothing is checked.
#define check(Expression)	{ if (!(Expression)) appFailAssert(#Expression, __FILE__, __LINE__); }
#define verify				check
#if DO_GUARD_SLOW
	#define checkSlow		check
#else
	#define checkSlow		__noop
#endif

// These stand around the body of a function. When an error leaves it, the function is named in the history of the error.
// Texts that were thrown on purpose pass. On Linux the crash handler shows the functions, and nothing is caught.
#if defined(_WIN32) && !defined(_DEBUG)
	#define guard(Function)		{ static const TCHAR GuardedName[] = TEXT(#Function); try {
	#define unguard				} catch (TCHAR*) { throw; } catch (...) { appUnwindf(TEXT("%s"), GuardedName); throw; } }
	#define unguardf(Message)	} catch (TCHAR*) { throw; } catch (...) { appUnwindf(TEXT("%s"), GuardedName); appUnwindf Message; throw; } }
#else
	#define guard(Function)		{
	#define unguard				}
	#define unguardf(Message)	}
#endif
#define guardSlow(Function)		{
#define unguardSlow				}
#define unguardfSlow(Message)	}

/*-----------------------------------------------------------------------------
	Memory.
-----------------------------------------------------------------------------*/

CORE_API void* appMalloc(SIZE_T Size);						// Never NULL.
CORE_API void* appRealloc(void* Block, SIZE_T Size);		// Size 0 gives the block back.
CORE_API void appFree(void* Block);

inline void* operator new(size_t Size)						{ return appMalloc(Size); }
inline void* operator new[](size_t Size)					{ return appMalloc(Size); }
inline void operator delete(void* Block) noexcept			{ appFree(Block); }
inline void operator delete[](void* Block) noexcept			{ appFree(Block); }
inline void operator delete(void* Block, size_t) noexcept	{ appFree(Block); }
inline void operator delete[](void* Block, size_t) noexcept	{ appFree(Block); }
#define NEW new

CORE_API void* appMemmove(void* Dest, const void* Src, INT Count);
CORE_API INT appMemcmp(const void* A, const void* B, INT Count);
CORE_API void appMemset(void* Dest, INT Value, INT Count);
CORE_API UBOOL appMemIsZero(const void* Data, INT Count);
CORE_API void appMemswap(void* A, void* B, DWORD Size);

typedef int QSORT_RETURN;
typedef QSORT_RETURN (CDECL* QSORT_COMPARE)(const void* A, const void* B);
CORE_API void appQsort(void* Base, INT Num, INT Width, QSORT_COMPARE Compare);

/*-----------------------------------------------------------------------------
	Checksums.
-----------------------------------------------------------------------------*/

// With the polynomial 04C11DB7, the highest bit first. It is there before anything of the program runs.
struct FChecksumTable
{
	DWORD Values[256];
	constexpr FChecksumTable() : Values()
	{
		for (DWORD i = 0; i < 256; i++)
		{
			DWORD Value = i << 24;
			for (int Bit = 0; Bit < 8; Bit++)
				Value = Value & 0x80000000 ? (Value << 1) ^ 0x04c11db7 : Value << 1;
			Values[i] = Value;
		}
	}
	DWORD operator[](DWORD i) const { return Values[i]; }
};
CORE_API extern const FChecksumTable GCRCTable;

CORE_API DWORD appMemCrc(const void* Data, INT Length, DWORD Checksum = 0);
CORE_API DWORD appStrCrc(const TCHAR* Text);
CORE_API DWORD appStrCrcCaps(const TCHAR* Text);		// The same for all ways to write it.

/*-----------------------------------------------------------------------------
	Letters, in the code page 1252.
-----------------------------------------------------------------------------*/

// Capitals are 32 below the small letters, except for two pairs. Eth is not known to be a pair: the names of old packages
// are sorted that way.
inline TCHAR appToUpper(TCHAR Letter)
{
	const BYTE Code = Letter;
	if ((Code >= 'a' && Code <= 'z') || (Code >= 0xe0 && Code != 0xf0 && Code != 0xf7 && Code != 0xff))
		return Code - 32;
	return Code == 0xff ? 0x9f : Code == 0x9c ? 0x8c : Letter;
}
inline TCHAR appToLower(TCHAR Letter)
{
	const BYTE Code = Letter;
	if ((Code >= 'A' && Code <= 'Z') || (Code >= 0xc0 && Code < 0xdf && Code != 0xd0 && Code != 0xd7))
		return Code + 32;
	return Code == 0x9f ? 0xff : Code == 0x8c ? 0x9c : Letter;
}

// Texts are in the code page of the language: 1251 for Russian and its relatives, else 1252. These are for what is shown
// or comes from outside. Names keep to the functions above, whatever the language is.
CORE_API INT appLetterToUnicode(TCHAR Letter);				// 0 if there is no such letter.
CORE_API TCHAR appLetterFromUnicode(INT Code);				// 0 if the code page does not have it.
CORE_API TCHAR appTextToUpper(TCHAR Letter);
CORE_API TCHAR appTextToLower(TCHAR Letter);
CORE_API INT appCodePage();

// A letter that the code page does not have, such as those of a player with another language, has a mark before it. These
// two characters are one letter. In the network every letter above 127 is marked, whoever gets it takes off what it can.
enum { LETTER_Cyrillic = 14, LETTER_Western = 15 };
inline UBOOL appIsMarked(const TCHAR* Text)		{ return (*Text == LETTER_Cyrillic || *Text == LETTER_Western) && (BYTE)Text[1] >= 128; }
CORE_API FString appMarkLetters(const TCHAR* Text);
CORE_API FString appUnmarkLetters(const TCHAR* Text);
CORE_API FString appMarkedLetter(INT Code);				// Empty if neither of the code pages has it.

// The code page that the functions above use now: the one of a mark as long as there is a FLetterPage, else the own one.
CORE_API INT appLetterPage();
CORE_API INT appSetLetterPage(INT Page);				// 0 for the own one. Returns what was set.

// For a loop over the letters of a text: steps over a mark and sets the code page for the letter after it.
struct FLetterPage
{
	explicit FLetterPage(const TCHAR*& Text) : Before(appSetLetterPage(appIsMarked(Text) ? (*Text == LETTER_Cyrillic ? 1251 : 1252) : 0))
	{
		Text += appIsMarked(Text);
	}
	~FLetterPage()								{ appSetLetterPage(Before); }
	FLetterPage(const FLetterPage&) = delete;
	FLetterPage& operator=(const FLetterPage&) = delete;
private:
	const INT Before;
};
CORE_API INT appDecodeUtf8(const BYTE*& Text, const BYTE* End);

inline UBOOL appIsUpper(TCHAR Letter)	{ return appToLower(Letter) != Letter; }
inline UBOOL appIsDigit(TCHAR Letter)	{ return Letter >= '0' && Letter <= '9'; }
inline UBOOL appIsAlpha(TCHAR Letter)
{
	const BYTE Code = Letter;
	return (Code >= 'a' && Code <= 'z') || (Code >= 'A' && Code <= 'Z') || Code >= 0xc0 || Code == 0x8c || Code == 0x9c || Code == 0x9f;
}
inline UBOOL appIsAlnum(TCHAR Letter)	{ return appIsAlpha(Letter) || appIsDigit(Letter); }
inline UBOOL appIsSpace(TCHAR Letter)	{ return isspace((BYTE)Letter); }

/*-----------------------------------------------------------------------------
	Texts.
-----------------------------------------------------------------------------*/

CORE_API INT appStrlen(const TCHAR* Text);
CORE_API INT appStrcmp(const TCHAR* A, const TCHAR* B);
CORE_API INT appStrncmp(const TCHAR* A, const TCHAR* B, INT Count);
CORE_API INT appStricmp(const TCHAR* A, const TCHAR* B);
CORE_API INT appStrnicmp(const TCHAR* A, const TCHAR* B, INT Count);
CORE_API TCHAR* appStrstr(const TCHAR* Text, const TCHAR* Find);
CORE_API TCHAR* appStrchr(const TCHAR* Text, INT Letter);
CORE_API TCHAR* appStrrchr(const TCHAR* Text, INT Letter);
CORE_API const TCHAR* appStrfind(const TCHAR* Text, const TCHAR* Find);		// Only at the start of a word.

CORE_API TCHAR* appStrcpy(TCHAR* Dest, const TCHAR* Src);
CORE_API TCHAR* appStrcat(TCHAR* Dest, const TCHAR* Src);
CORE_API TCHAR* appStrncpy(TCHAR* Dest, const TCHAR* Src, INT Size);		// Size is that of Dest here.
CORE_API TCHAR* appStrncat(TCHAR* Dest, const TCHAR* Src, INT Size);
CORE_API TCHAR* appStrdup(const TCHAR* Text);
CORE_API TCHAR* appStrupr(TCHAR* Text);
CORE_API void appTrimSpaces(ANSICHAR* Text);
CORE_API INT VARARGS appSprintf(TCHAR* Dest, const TCHAR* Format, ...);
CORE_API INT VARARGS appSnprintf(TCHAR* Dest, INT Size, const TCHAR* Format, ...);
#define appSSCANF sscanf

CORE_API INT appAtoi(const TCHAR* Text);
CORE_API SQWORD appAtoi64(const TCHAR* Text);
CORE_API FLOAT appAtof(const TCHAR* Text);
CORE_API INT appStrtoi(const TCHAR* Text, TCHAR** End, INT Base);
CORE_API TCHAR* appItoa(const INT Number);
CORE_API TCHAR* appI64toa(const SQWORD Number);

CORE_API const TCHAR* appSpc(INT Count);			// So many spaces.
CORE_API TCHAR* appStaticString1024();				// A place for a text that is used soon.
CORE_API FString appFormat(FString Text, const TMultiMap<FName, FString>& Values);

CORE_API const ANSICHAR* appToAnsi(const TCHAR* Text, ANSICHAR* Result = NULL);
CORE_API const TCHAR* appFromAnsi(const ANSICHAR* Text, TCHAR* Result = NULL);
CORE_API const UNICHAR* appToUnicode(const TCHAR* Text, UNICHAR* Result = NULL);
CORE_API const TCHAR* appFromUnicode(const UNICHAR* Text);
CORE_API UBOOL appIsPureAnsi(const TCHAR* Text);

// For maps with texts. The same for all ways to write one.
inline DWORD appStrihash(const TCHAR* Text)
{
	DWORD Hash = 0;
	for (; *Text; ++Text)
		Hash = Hash >> 8 ^ GCRCTable[(BYTE)(Hash ^ (BYTE)appToUpper(*Text))];
	return Hash;
}

/*-----------------------------------------------------------------------------
	Reading of commands: words, and values as in "Name=Value".
-----------------------------------------------------------------------------*/

CORE_API UBOOL ParseCommand(const TCHAR** Text, const TCHAR* Command);
CORE_API UBOOL ParseParam(const TCHAR* Text, const TCHAR* Name);			// Is "-Name" there?
CORE_API void ParseNext(const TCHAR** Text);
CORE_API UBOOL ParseLine(const TCHAR** Text, TCHAR* Result, INT Size, UBOOL Exact = 0);
CORE_API UBOOL ParseLine(const TCHAR** Text, FString& Result, UBOOL Exact = 0);
CORE_API UBOOL ParseToken(const TCHAR*& Text, TCHAR* Result, INT Size, UBOOL UseEscape);
CORE_API UBOOL ParseToken(const TCHAR*& Text, FString& Result, UBOOL UseEscape);
CORE_API FString ParseToken(const TCHAR*& Text, UBOOL UseEscape);

CORE_API UBOOL Parse(const TCHAR* Text, const TCHAR* Match, BYTE& Value);
CORE_API UBOOL Parse(const TCHAR* Text, const TCHAR* Match, SBYTE& Value);
CORE_API UBOOL Parse(const TCHAR* Text, const TCHAR* Match, _WORD& Value);
CORE_API UBOOL Parse(const TCHAR* Text, const TCHAR* Match, SWORD& Value);
CORE_API UBOOL Parse(const TCHAR* Text, const TCHAR* Match, DWORD& Value);
CORE_API UBOOL Parse(const TCHAR* Text, const TCHAR* Match, INT& Value);
CORE_API UBOOL Parse(const TCHAR* Text, const TCHAR* Match, QWORD& Value);
CORE_API UBOOL Parse(const TCHAR* Text, const TCHAR* Match, SQWORD& Value);
CORE_API UBOOL Parse(const TCHAR* Text, const TCHAR* Match, FLOAT& Value);
CORE_API UBOOL Parse(const TCHAR* Text, const TCHAR* Match, TCHAR* Value, INT Size);
CORE_API UBOOL Parse(const TCHAR* Text, const TCHAR* Match, FString& Value);
CORE_API UBOOL Parse(const TCHAR* Text, const TCHAR* Match, FName& Value);
CORE_API UBOOL Parse(const TCHAR* Text, const TCHAR* Match, FGuid& Value);
CORE_API UBOOL ParseUBOOL(const TCHAR* Text, const TCHAR* Match, UBOOL& Value);
CORE_API UBOOL ParseObject(const TCHAR* Text, const TCHAR* Match, UClass* Class, UObject*& Value, UObject* Outer);

/*-----------------------------------------------------------------------------
	Files, modules and the desktop.
-----------------------------------------------------------------------------*/

CORE_API const TCHAR* appFExt(const TCHAR* Filename);
CORE_API UBOOL appLoadFileToArray(TArray<BYTE>& Result, const TCHAR* Filename, FFileManager* Files = GFileManager);
CORE_API UBOOL appLoadFileToString(FString& Result, const TCHAR* Filename, FFileManager* Files = GFileManager);
CORE_API UBOOL appSaveArrayToFile(const TArray<BYTE>& Data, const TCHAR* Filename, FFileManager* Files = GFileManager);
CORE_API UBOOL appSaveStringToFile(const FString& Text, const TCHAR* Filename, FFileManager* Files = GFileManager);
CORE_API UBOOL appFindPackageFile(const TCHAR* Name, const FGuid* Guid, TCHAR* Result);
CORE_API void appCreateTempFilename(const TCHAR* Path, TCHAR* Result);
CORE_API void appCleanFileCache();
CORE_API UBOOL appCreateBitmap(const TCHAR* Pattern, INT Width, INT Height, DWORD* Data, FFileManager* Files = GFileManager);
CORE_API UBOOL appSaveBitmap(const TCHAR* Filename, INT Width, INT Height, DWORD* Data, FFileManager* Files = GFileManager);

CORE_API void* appGetDllHandle(const TCHAR* Name);
CORE_API void* appGetDllExport(void* Handle, const TCHAR* Name);
CORE_API void appFreeDllHandle(void* Handle);

CORE_API void appLaunchURL(const TCHAR* URL, const TCHAR* Parameters = NULL, FString* Error = NULL);
CORE_API void appClipboardCopy(const TCHAR* Text);
CORE_API FString appClipboardPaste();

// Set by the window driver. Without them a text only stays in the program, except on Windows.
CORE_API extern void (*GWriteClipboard)(const TCHAR*);
CORE_API extern FString (*GReadClipboard)();

/*-----------------------------------------------------------------------------
	Time.
-----------------------------------------------------------------------------*/

CORE_API void appSystemTime(INT& Year, INT& Month, INT& DayOfWeek, INT& Day, INT& Hour, INT& Min, INT& Sec, INT& MSec);
CORE_API const TCHAR* appTimestamp();
CORE_API void appSleep(FLOAT Seconds);

// A clock that starts with the object. The second one adds its time to a statistic at the end.
class FLocalStat
{
public:
	FLocalStat() : Start(appCycles()) {}
	DWORD GetCurrent() const		{ return appCycles() - Start; }

private:
	DWORD Start;
};
class FScopedStat : public FLocalStat
{
public:
	FScopedStat(DWORD* InTotal) : Total(InTotal) {}
	~FScopedStat()					{ *Total += GetCurrent(); }

private:
	DWORD* Total;
};

#define FUNC_CLOCK(Name, Total)		FScopedStat ScopedStat_##Name((DWORD*)&Total);
#define CLOCK(Name, Total)			{ FUNC_CLOCK(Name, Total)
#define UNCLOCK()					}
#define LOCAL_CLOCK(Name)			FLocalStat LocalStat##Name;
#define LOCAL_UNCLOCK(Name)			LocalStat##Name.GetCurrent()

#define STAT_INC(Value)				Value++
#define STAT_INC_BY(Value, Amount)	Value += Amount

/*-----------------------------------------------------------------------------
	Numbers.
-----------------------------------------------------------------------------*/

CORE_API DOUBLE appExp(DOUBLE Value);
CORE_API DOUBLE appLoge(DOUBLE Value);
CORE_API DOUBLE appFmod(DOUBLE A, DOUBLE B);
CORE_API DOUBLE appPow(DOUBLE A, DOUBLE B);
CORE_API DOUBLE appSqrt(DOUBLE Value);
CORE_API DOUBLE appSin(DOUBLE Value);
CORE_API DOUBLE appCos(DOUBLE Value);
CORE_API DOUBLE appTan(DOUBLE Value);
CORE_API DOUBLE appAsin(DOUBLE Value);
CORE_API DOUBLE appAcos(DOUBLE Value);
CORE_API DOUBLE appAtan(DOUBLE Value);
CORE_API DOUBLE appAtan2(DOUBLE Y, DOUBLE X);
CORE_API DOUBLE appCopySign(DOUBLE Value, DOUBLE Sign);
CORE_API UBOOL appIsNan(DOUBLE Value);

CORE_API FLOAT appExp(FLOAT Value);
CORE_API FLOAT appLoge(FLOAT Value);
CORE_API FLOAT appFmod(FLOAT A, FLOAT B);
CORE_API FLOAT appPow(FLOAT A, FLOAT B);
CORE_API FLOAT appSin(FLOAT Value);
CORE_API FLOAT appCos(FLOAT Value);
CORE_API FLOAT appTan(FLOAT Value);
CORE_API FLOAT appAsin(FLOAT Value);
CORE_API FLOAT appAcos(FLOAT Value);
CORE_API FLOAT appAtan(FLOAT Value);
CORE_API FLOAT appAtan2(FLOAT Y, FLOAT X);

CORE_API INT appRound(FLOAT Value);
CORE_API INT appFloor(FLOAT Value);
CORE_API INT appCeil(FLOAT Value);
CORE_API FLOAT appFractional(FLOAT Value);
CORE_API BYTE appCeilLogTwo(DWORD Value);			// The smallest N with (1 << N) >= Value.

CORE_API void appRandInit(INT Seed);
CORE_API INT appRand();
CORE_API FLOAT appFrand();							// From 0 to 1.
CORE_API void appSRandInit(INT Seed);				// The same numbers on every computer after the same seed.
CORE_API FLOAT appSRand();
CORE_API FGuid appCreateGuid();
