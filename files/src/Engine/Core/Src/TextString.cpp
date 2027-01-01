// Texts.
#include "CorePrivate.h"

void FString::Assign(const TCHAR* Text, INT Length)
{
	if (Length <= 0)
	{
		Chars.Empty();
		return;
	}
	TArray<TCHAR> Old(std::move(Chars));		// The text may be a part of this one.
	Chars.Empty(Length + 1);
	Chars.Add(Length + 1);
	appMemcpy(&Chars(0), Text, Length * sizeof(TCHAR));
	Chars(Length) = 0;
}

void FString::Append(const TCHAR* Text, INT Length)
{
	if (Length <= 0)
		return;
	const INT OldLength = Len();
	const TCHAR* const OldChars = **this;
	const bool bOwn = Text >= OldChars && Text <= OldChars + OldLength;
	Chars.Add(OldLength + Length + 1 - Chars.Num());
	if (bOwn)
		Text = &Chars(0) + (Text - OldChars);
	appMemmove(&Chars(OldLength), Text, Length * sizeof(TCHAR));
	Chars(OldLength + Length) = 0;
}

FString& FString::operator*=(const TCHAR* Text)
{
	if (Len() && Chars(Len() - 1) != PATH_SEPARATOR[0])
	{
		const FString Name(Text);
		*this += PATH_SEPARATOR;
		return *this += Name;
	}
	return *this += Text;
}

FString FString::Mid(INT Start, INT Count) const
{
	// Scripts rely on it: a negative start gives nothing, and so does a negative count, unless it reaches to before
	// the start of the text. Then the rest of the text comes out.
	const DWORD Size = Len(), From = Min((DWORD)Start, Size);
	const DWORD To = Clamp((DWORD)Start + (DWORD)Count, From, Size);
	return Part(From, To - From);
}

INT FString::InStr(const TCHAR* Text, UBOOL bRight) const
{
	if (!bRight)
	{
		const TCHAR* const Found = appStrstr(**this, Text);
		return Found ? (INT)(Found - **this) : -1;
	}
	const INT Length = appStrlen(Text);
	for (INT Start = Min(Len() - 1, Len() - Length); Start >= 0; --Start)
		if (!appStrncmp(**this + Start, Text, Length))
			return Start;
	return -1;
}

UBOOL FString::Split(const FString& Separator, FString* LeftPart, FString* RightPart, UBOOL bRight) const
{
	const INT Found = InStr(Separator, bRight);
	if (Found < 0)
		return 0;
	FString Before = Left(Found), After = Mid(Found + Separator.Len());		// This text may be one of the two.
	if (LeftPart)
		*LeftPart = std::move(Before);
	if (RightPart)
		*RightPart = std::move(After);
	return 1;
}

FString FString::Replace(const FString& Old, const FString& New) const
{
	if (!Old.Len())
		return *this;
	FString Result;
	const TCHAR* Rest = **this;
	while (const TCHAR* const Found = appStrstr(Rest, *Old))
	{
		Result.Append(Rest, (INT)(Found - Rest));
		Result += New;
		Rest = Found + Old.Len();
	}
	return Result += Rest;
}

FString FString::RemoveSpaces() const
{
	return Replace(TEXT(" "), TEXT(""));
}

INT FString::ParseIntoArray(const TCHAR* Separator, TArray<FString>* Parts) const
{
	check(Parts);
	const TCHAR* Rest = **this;
	for (const TCHAR* Found; (Found = appStrstr(Rest, Separator)) != NULL && Found != Rest; Rest = Found + 1)
	{
		FString& Part = *new(*Parts) FString;
		Part.Assign(Rest, (INT)(Found - Rest));
	}
	new(*Parts) FString(Rest);
	return Parts->Num();
}

static void ForEachLetter(const TCHAR* Text, TCHAR (*Change)(TCHAR))
{
	while (*Text)
	{
		const FLetterPage Page(Text);
		TCHAR& Letter = const_cast<TCHAR&>(*Text++);
		Letter = Change(Letter);
	}
}

FString FString::Caps() const
{
	FString Result(*this);
	ForEachLetter(*Result, appTextToUpper);
	return Result;
}

FString FString::Locs() const
{
	FString Result(*this);
	ForEachLetter(*Result, appTextToLower);
	return Result;
}

FString FString::Reverse() const
{
	FString Result(*this);
	for (INT Low = 0, High = Len() - 1; Low < High; ++Low, --High)
		Exchange(Result.Chars(Low), Result.Chars(High));
	return Result;
}

FString FString::LeftPad(INT Size) const
{
	FString Result;
	while (Result.Len() < Size - Len())
		Result += TCHAR(' ');
	return Result += *this;
}

FString FString::RightPad(INT Size) const
{
	FString Result(*this);
	while (Result.Len() < Size)
		Result += TCHAR(' ');
	return Result;
}

FString FString::Printf(const TCHAR* Format, ...)
{
	TCHAR Text[4096];
	GET_VARARGS(Text, ARRAY_COUNT(Text), Format, Format);
	return FString(Text);
}

FString FString::Chr(TCHAR Char)
{
	FString Result;
	Result += Char;
	return Result;
}

FString FString::FormatAsNumber(INT Number)
{
	FString Result = Printf(TEXT("%i"), Number);
	const INT Sign = Number < 0;
	for (INT Place = Result.Len() - 3; Place > Sign; Place -= 3)
		Result = Result.Left(Place) + TEXT(",") + Result.Mid(Place);
	return Result;
}

// A negative length says that the characters have two bytes.
CORE_API FArchive& operator<<(FArchive& Ar, FString& Text)
{
	TArray<TCHAR>& Chars = Text.Chars;
	Chars.CountBytes(Ar);
	if (!Ar.IsLoading())
	{
		INT Count = Chars.Num();
		Ar << AR_INDEX(Count);
		Ar.Serialize(Chars.GetData(), Count);
		return Ar;
	}

	INT Count = 0;
	Ar << AR_INDEX(Count);
	const SQWORD Size = Abs((SQWORD)Count), Bytes = Ar.TotalSize();
	if (Size > MAXINT || (Ar.ArMaxSerializeSize && Size > Ar.ArMaxSerializeSize) || (Bytes >= 0 && Size > Bytes))
	{
		// A broken file or a hostile packet.
		Ar.SetInError();
		return Ar;
	}
	Chars.Empty((INT)Size);
	Chars.Add((INT)Size);
	if (Count > 0)
		Ar.Serialize(&Chars(0), Count);
	else
		for (TCHAR& Char : Chars)
		{
			_WORD Wide = 0;
			Ar << Wide;
			Char = FromUnicode(Wide);
		}

	// Whoever wrote it may have left out the zero.
	if (Size)
		Chars.Last() = 0;
	if (Size == 1)
		Chars.Empty();
	return Ar;
}
