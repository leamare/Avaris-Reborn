// What the scripts of the web server cannot do by themselves: base 64, tables of variables, sending files and pages
// with replaced words.
#include "UWeb.h"

IMPLEMENT_PACKAGE(UWeb);
IMPLEMENT_CLASS(UWebRequest);
IMPLEMENT_CLASS(UWebResponse);

enum { TextPart = 512, BinaryPart = 255 };		// The second is the size of the array in WebResponse.SendBinary.

// =====================================================================================================================
//  Requests
// =====================================================================================================================

static INT Base64Value(TCHAR Digit)
{
	return Digit >= 'A' && Digit <= 'Z' ? Digit - 'A'
		: Digit >= 'a' && Digit <= 'z' ? Digit - 'a' + 26
		: Digit >= '0' && Digit <= '9' ? Digit - '0' + 52
		: Digit == '+' ? 62 : Digit == '/' ? 63 : INDEX_NONE;
}

// An empty string if the text is not base 64.
FString UWebRequest::DecodeBase64(const FString& Encoded)
{
	TArray<TCHAR> Decoded;
	DWORD Bits = 0;
	INT BitCount = 0;
	for (const TCHAR* Digit = *Encoded; *Digit && *Digit != '='; ++Digit)
	{
		const INT Value = Base64Value(*Digit);
		if (Value == INDEX_NONE)
			return FString();
		Bits = Bits << 6 | Value;
		BitCount += 6;
		if (BitCount < 8)
			continue;
		BitCount -= 8;
		const TCHAR Letter = (TCHAR)(Bits >> BitCount & 255);
		if (!Letter)
			break;
		Decoded.AddItem(Letter);
	}
	Decoded.AddItem(0);
	return FString(&Decoded(0));
}
SCRIPT_NATIVE(UWebRequest, DecodeBase64)

// A form may send several values with one name.
void UWebRequest::AddVariable(const FString& Name, const FString& Value)
{
	VariableMap.Get().Add(*Name.Caps(), *Value);
}
SCRIPT_NATIVE(UWebRequest, AddVariable)

TArray<FString> UWebRequest::GetValues(const FString& Name)
{
	TArray<FString> Values;
	VariableMap.Get().MultiFind(Name.Caps(), Values);
	return Values;
}

FString UWebRequest::GetVariable(const FString& Name, Script::Optional<FString> Default)
{
	const FString* Value = VariableMap.Get().Find(Name.Caps());
	return Value ? *Value : Default.Or(FString());
}
SCRIPT_NATIVE(UWebRequest, GetVariable)

INT UWebRequest::GetVariableCount(const FString& Name)
{
	return GetValues(Name).Num();
}
SCRIPT_NATIVE(UWebRequest, GetVariableCount)

FString UWebRequest::GetVariableNumber(const FString& Name, INT Number, Script::Optional<FString> Default)
{
	TArray<FString> Values = GetValues(Name);
	return Values.IsValidIndex(Number) ? Values(Number) : Default.Or(FString());
}
SCRIPT_NATIVE(UWebRequest, GetVariableNumber)

// =====================================================================================================================
//  Responses
// =====================================================================================================================

void UWebResponse::SendText(const FString& Text)
{
	guard(UWebResponse::SendText);
	for (INT Sent = 0; Sent < Text.Len(); Sent += TextPart)
		Script::Event<void, FString, BITFIELD>(this, NAME_SendText, Text.Mid(Sent, TextPart), 1);
	unguard;
}

void UWebResponse::SendBinary(const BYTE* Data, INT Count)
{
	guard(UWebResponse::SendBinary);
	for (INT Sent = 0; Sent < Count; Sent += BinaryPart)
	{
		Script::TArrayOf<BYTE, BinaryPart> Part;
		const INT Size = Min<INT>(Count - Sent, BinaryPart);
		appMemcpy(Part.Values, Data + Sent, Size);
		Script::Event<void, INT, Script::TArrayOf<BYTE, BinaryPart> >(this, NAME_SendBinary, Size, Part);
	}
	unguard;
}

// Only files below the directory of the server may be sent.
static UBOOL IsBelowDirectory(const FString& Name)
{
	const TCHAR* Text = *Name;
	if (*Text == '/' || *Text == '\\')
		return 0;
	for (; *Text; ++Text)
		if (*Text == ':' || (Text[0] == '.' && Text[1] == '.' && (Text[2] == '/' || Text[2] == '\\')))
			return 0;
	return 1;
}

static UBOOL Load(TArray<BYTE>& Data, const FString& Path)	{ return appLoadFileToArray(Data, *Path); }
static UBOOL Load(FString& Text, const FString& Path)		{ return appLoadFileToString(Text, *Path); }

template<class T> UBOOL UWebResponse::ReadFile(const FString& Name, T& Data) const
{
	guard(UWebResponse::ReadFile);
	const TCHAR* Problem = NULL;
	if (!IsBelowDirectory(Name))
		Problem = TEXT("is outside of the directory of the server");
	else if (!IncludePath.Len())
		Problem = TEXT("cannot be found, because IncludePath is not set");
	else if (!Load(Data, IncludePath + PATH_SEPARATOR + Name))
		Problem = TEXT("cannot be read");
	if (Problem)
		debugf(NAME_Log, TEXT("WebServer: %s %s"), *Name, Problem);
	return !Problem;
	unguard;
}

void UWebResponse::Subst(const FString& Name, const FString& Value, Script::Optional<UBOOL> Clear)
{
	if (Clear.Or(0))
		ClearSubst();
	ReplacementMap.Get().Set(*Name, *Value);
}
SCRIPT_NATIVE(UWebResponse, Subst)

void UWebResponse::ClearSubst()
{
	ReplacementMap.Empty();
}
SCRIPT_NATIVE(UWebResponse, ClearSubst)

// Sends a page where %name% stands for a value given to Subst, and %% for a percent sign.
void UWebResponse::IncludeUHTM(const FString& Name)
{
	guard(UWebResponse::IncludeUHTM);
	FString Page;
	if (!ReadFile(Name, Page) || !Page.Len())
		return;

	// Of every pair of percent signs, the text between them is a name.
	TCHAR* Text = &Page.GetCharArray()(0);
	while (TCHAR* Start = (TCHAR*)appStrchr(Text, '%'))
	{
		TCHAR* End = (TCHAR*)appStrchr(Start + 1, '%');
		if (!End)
			break;
		*Start = *End = 0;
		SendText(Text);
		if (End == Start + 1)
			SendText(TEXT("%"));
		else if (const FString* Value = ReplacementMap.Get().Find(Start + 1))
			SendText(*Value);
		Text = End + 1;
	}
	SendText(Text);
	unguard;
}
SCRIPT_NATIVE(UWebResponse, IncludeUHTM)

void UWebResponse::IncludeBinaryFile(const FString& Name)
{
	guard(UWebResponse::IncludeBinaryFile);
	TArray<BYTE> Data;
	if (ReadFile(Name, Data) && Data.Num())
		SendBinary(&Data(0), Data.Num());
	unguard;
}
SCRIPT_NATIVE(UWebResponse, IncludeBinaryFile)
