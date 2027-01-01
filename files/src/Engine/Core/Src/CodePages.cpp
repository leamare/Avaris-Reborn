// The letters above 127, which depend on the language.
#include "CorePrivate.h"

// The characters from 128 to 159 of the code page 1252. All others have the same number in Unicode.
static const _WORD WesternCodes[32] =
{
	0x20ac, 0, 0x201a, 0x0192, 0x201e, 0x2026, 0x2020, 0x2021, 0x02c6, 0x2030, 0x0160, 0x2039, 0x0152, 0, 0x017d, 0,
	0, 0x2018, 0x2019, 0x201c, 0x201d, 0x2022, 0x2013, 0x2014, 0x02dc, 0x2122, 0x0161, 0x203a, 0x0153, 0, 0x017e, 0x0178
};

// From 128 to 191 of 1251. What follows is the alphabet from U+0410 on.
static const _WORD CyrillicCodes[64] =
{
	0x0402, 0x0403, 0x201a, 0x0453, 0x201e, 0x2026, 0x2020, 0x2021, 0x20ac, 0x2030, 0x0409, 0x2039, 0x040a, 0x040c, 0x040b, 0x040f,
	0x0452, 0x2018, 0x2019, 0x201c, 0x201d, 0x2022, 0x2013, 0x2014, 0, 0x2122, 0x0459, 0x203a, 0x045a, 0x045c, 0x045b, 0x045f,
	0x00a0, 0x040e, 0x045e, 0x0408, 0x00a4, 0x0490, 0x00a6, 0x00a7, 0x0401, 0x00a9, 0x0404, 0x00ab, 0x00ac, 0x00ad, 0x00ae, 0x0407,
	0x00b0, 0x00b1, 0x0406, 0x0456, 0x0491, 0x00b5, 0x00b6, 0x00b7, 0x0451, 0x2116, 0x0454, 0x00bb, 0x0458, 0x0405, 0x0455, 0x0457
};

INT appCodePage()
{
	static const TCHAR* const Cyrillic[] = { TEXT("rus"), TEXT("ukr"), TEXT("bel"), TEXT("bul"), TEXT("mkd"), TEXT("srp") };
	for (const TCHAR* const Language : Cyrillic)
		if (!appStricmp(UObject::GetLanguage(), Language))
			return 1251;
	return 1252;
}

static INT GLetterPage = 0;

INT appLetterPage()
{
	return GLetterPage ? GLetterPage : appCodePage();
}

INT appSetLetterPage(INT Page)
{
	const INT Before = GLetterPage;
	GLetterPage = Page;
	return Before;
}

static INT ToUnicode(BYTE Code, INT Page)
{
	if (Code < 128)
		return Code;
	if (Page == 1251)
		return Code < 192 ? CyrillicCodes[Code - 128] : 0x0410 + Code - 192;
	return Code < 160 ? WesternCodes[Code - 128] : Code;
}

static TCHAR FromUnicode(INT Code, INT Page)
{
	if (Code > 0 && Code < 128)
		return Code;
	for (INT Letter = 128; Letter < 256; ++Letter)
		if (Code > 0 && ToUnicode(Letter, Page) == Code)
			return (TCHAR)Letter;
	return 0;
}

INT appLetterToUnicode(TCHAR Letter)
{
	return ToUnicode(Letter, appLetterPage());
}

TCHAR appLetterFromUnicode(INT Code)
{
	return FromUnicode(Code, appLetterPage());
}

FString appMarkLetters(const TCHAR* Text)
{
	const TCHAR Mark = appCodePage() == 1251 ? LETTER_Cyrillic : LETTER_Western;
	TArray<TCHAR> Result;
	for (; *Text; ++Text)
	{
		if (appIsMarked(Text))
			Result.AddItem(*Text++);
		else if ((BYTE)*Text >= 128)
			Result.AddItem(Mark);
		Result.AddItem(*Text);
	}
	Result.AddItem(0);
	return &Result(0);
}

FString appUnmarkLetters(const TCHAR* Text)
{
	TArray<TCHAR> Result;
	for (; *Text; ++Text)
	{
		if (appIsMarked(Text))
		{
			const TCHAR Mark = *Text++;
			if (const TCHAR Own = FromUnicode(ToUnicode(*Text, Mark == LETTER_Cyrillic ? 1251 : 1252), appCodePage()))
			{
				Result.AddItem(Own);
				continue;
			}
			Result.AddItem(Mark);
		}
		Result.AddItem(*Text);
	}
	Result.AddItem(0);
	return &Result(0);
}

FString appMarkedLetter(INT Code)
{
	for (const INT Page : { 1251, 1252 })
		if (const TCHAR Letter = Code >= 128 ? FromUnicode(Code, Page) : 0)
		{
			const TCHAR Marked[] = { (TCHAR)(Page == 1251 ? LETTER_Cyrillic : LETTER_Western), Letter, 0 };
			return Marked;
		}
	return FString();
}

// In 1251 the pairs of the alphabet are 32 apart, and those of the other languages have no order.
static TCHAR ChangeSize(TCHAR Letter, INT From, INT To)
{
	static const INT Capitals[] = { 0x0401, 0x0402, 0x0403, 0x0404, 0x0405, 0x0406, 0x0407, 0x0408, 0x0409, 0x040a, 0x040b, 0x040c, 0x040e, 0x040f };
	const INT Code = appLetterToUnicode(Letter);
	if (Code == 0x0490 + From || (Code >= 0x0410 + 32 * From && Code < 0x0430 + 32 * From))
		return appLetterFromUnicode(Code == 0x0490 + From ? 0x0490 + To : Code + 32 * (To - From));
	for (const INT Capital : Capitals)
		if (Code == Capital + 80 * From)
			return appLetterFromUnicode(Capital + 80 * To);
	return Letter;
}

TCHAR appTextToUpper(TCHAR Letter)
{
	return (BYTE)Letter < 128 || appLetterPage() != 1251 ? appToUpper(Letter) : ChangeSize(Letter, 1, 0);
}

TCHAR appTextToLower(TCHAR Letter)
{
	return (BYTE)Letter < 128 || appLetterPage() != 1251 ? appToLower(Letter) : ChangeSize(Letter, 0, 1);
}

// One letter of a text in UTF-8, and where the next one is. Wrong bytes give U+FFFD.
INT appDecodeUtf8(const BYTE*& Text, const BYTE* End)
{
	const BYTE First = *Text++;
	if (First < 0x80)
		return First;
	const INT More = First >= 0xf0 && First < 0xf8 ? 3 : First >= 0xe0 ? 2 : First >= 0xc2 ? 1 : 0;
	if (!More || First >= 0xf8 || End - Text < More)
		return 0xfffd;
	INT Code = First & (0x3f >> More);
	for (INT i = 0; i < More; ++i)
	{
		if ((Text[i] & 0xc0) != 0x80)
			return 0xfffd;
		Code = Code << 6 | (Text[i] & 0x3f);
	}
	Text += More;
	return Code;
}
