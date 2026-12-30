// Texts. They compare without regard to upper and lower case.
#pragma once

// Scripts see a text as an array of characters with a zero at the end. An empty text has no characters, not even the zero.
class CORE_API FString
{
public:
	FString() {}
	FString(ENoInit) : Chars(E_NoInit) {}
	FString(const FString& Other) : Chars(Other.Chars) {}
	FString(FString&& Other) noexcept : Chars(std::move(Other.Chars)) {}
	FString(const TCHAR* Text)						{ Assign(Text, appStrlen(Text)); }

	FString& operator=(const FString& Other)		{ Chars = Other.Chars; return *this; }
	FString& operator=(FString&& Other) noexcept	{ Chars = std::move(Other.Chars); return *this; }
	FString& operator=(const TCHAR* Text)			{ Assign(Text, appStrlen(Text)); return *this; }

	const TCHAR* operator*() const					{ return Chars.Num() ? &Chars(0) : TEXT(""); }
	TCHAR& operator[](INT Index)					{ return Chars(Index); }
	const TCHAR& operator[](INT Index) const		{ return Chars(Index); }
	INT Len() const									{ return Chars.Num() ? Chars.Num() - 1 : 0; }
	operator UBOOL() const							{ return Chars.Num() != 0; }
	void Empty()									{ Chars.Empty(); }
	void Shrink()									{ Chars.Shrink(); }

	// Who changes the characters has to keep the zero at the end.
	TArray<TCHAR>& GetCharArray()					{ return Chars; }

	FString& operator+=(const TCHAR* Text)			{ Append(Text, appStrlen(Text)); return *this; }
	FString& operator+=(const FString& Text)		{ Append(*Text, Text.Len()); return *this; }
	FString& operator+=(const TCHAR Char)			{ Append(&Char, Char ? 1 : 0); return *this; }
	FString operator+(const TCHAR* Text) const		{ FString Sum(*this); Sum += Text; return Sum; }
	FString operator+(const FString& Text) const	{ FString Sum(*this); Sum += Text; return Sum; }
	FString operator+(const TCHAR Char) const		{ FString Sum(*this); Sum += Char; return Sum; }

	// Joins the parts of a path, with a separator between them.
	FString& operator*=(const TCHAR* Text);
	FString& operator*=(const FString& Text)		{ return *this *= *Text; }
	FString operator*(const TCHAR* Text) const		{ FString Path(*this); Path *= Text; return Path; }
	FString operator*(const FString& Text) const	{ return *this * *Text; }

	UBOOL operator==(const TCHAR* Text) const		{ return Compare(Text) == 0; }
	UBOOL operator==(const FString& Text) const		{ return Compare(*Text) == 0; }
	UBOOL operator!=(const TCHAR* Text) const		{ return Compare(Text) != 0; }
	UBOOL operator!=(const FString& Text) const		{ return Compare(*Text) != 0; }
	UBOOL operator<(const TCHAR* Text) const		{ return Compare(Text) < 0; }
	UBOOL operator<(const FString& Text) const		{ return Compare(*Text) < 0; }
	UBOOL operator>(const TCHAR* Text) const		{ return Compare(Text) > 0; }
	UBOOL operator>(const FString& Text) const		{ return Compare(*Text) > 0; }
	UBOOL operator<=(const TCHAR* Text) const		{ return Compare(Text) <= 0; }
	UBOOL operator<=(const FString& Text) const		{ return Compare(*Text) <= 0; }
	UBOOL operator>=(const TCHAR* Text) const		{ return Compare(Text) >= 0; }
	UBOOL operator>=(const FString& Text) const		{ return Compare(*Text) >= 0; }

	// Parts of the text. Numbers outside of it are brought back to its ends.
	FString Left(INT Count) const					{ return Part(0, Clamp(Count, 0, Len())); }
	FString LeftChop(INT Count) const				{ return Left(Len() - Count); }
	FString Right(INT Count) const					{ const INT Size = Clamp(Count, 0, Len()); return Part(Len() - Size, Size); }
	FString Mid(INT Start, INT Count = MAXINT) const;

	// These look at the case. A search from the right finds the last place. -1 when there is none.
	INT InStr(const TCHAR* Text, UBOOL bRight = 0) const;
	INT InStr(const FString& Text, UBOOL bRight = 0) const	{ return InStr(*Text, bRight); }
	UBOOL Split(const FString& Separator, FString* LeftPart, FString* RightPart, UBOOL bRight = 0) const;
	FString Replace(const FString& Old, const FString& New) const;
	FString RemoveSpaces() const;

	// Adds the parts between the separators to the array and gives its size. Only the first character of a separator is
	// taken away, and a separator at the start of what is left ends the search.
	INT ParseIntoArray(const TCHAR* Separator, TArray<FString>* Parts) const;

	FString Caps() const;
	FString Locs() const;
	FString Reverse() const;
	FString LeftPad(INT Size) const;				// Fills up with spaces on the left.
	FString RightPad(INT Size) const;

	static FString Printf(const TCHAR* Format, ...);
	static FString Chr(TCHAR Char);
	static FString FormatAsNumber(INT Number);		// 12345 gives 12,345.

	CORE_API friend FArchive& operator<<(FArchive& Ar, FString& Text);

private:
	TArray<TCHAR> Chars;

	INT Compare(const TCHAR* Text) const			{ return appStricmp(**this, Text); }
	void Assign(const TCHAR* Text, INT Length);
	void Append(const TCHAR* Text, INT Length);
	FString Part(INT Start, INT Length) const		{ FString Result; Result.Assign(**this + Start, Length); return Result; }
};

// For the members of classes whose objects are filled before their constructor runs.
struct CORE_API FStringNoInit : public FString
{
	FStringNoInit() : FString(E_NoInit) {}
	FStringNoInit& operator=(const FStringNoInit& Other)	{ FString::operator=(Other); return *this; }
	FStringNoInit& operator=(const FString& Other)			{ FString::operator=(Other); return *this; }
	FStringNoInit& operator=(const TCHAR* Text)				{ FString::operator=(Text); return *this; }
};

inline DWORD GetTypeHash(const FString& Text)		{ return appStrihash(*Text); }

// Collects what is written to a log.
class FStringOutputDevice : public FString, public FOutputDevice
{
public:
	FStringOutputDevice(const TCHAR* Text = TEXT("")) : FString(Text) {}
	void Serialize(const TCHAR* Text, EName Event)	{ *this += Text; }
};
