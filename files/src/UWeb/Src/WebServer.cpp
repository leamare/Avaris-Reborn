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

// An empty string if the text is not base 64.
static FString DecodeBase64(const FString& Encoded)
{
	guard(DecodeBase64);
	static const TCHAR Digits[] = TEXT("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/");
	FString Decoded;
	DWORD Bits = 0;
	INT BitCount = 0;
	for (const TCHAR* Char = *Encoded; *Char && *Char != '='; ++Char)
	{
		const TCHAR* Digit = appStrchr(Digits, *Char);
		if (!Digit)
			return TEXT("");
		Bits = Bits << 6 | (DWORD)(Digit - Digits);
		BitCount += 6;
		if (BitCount >= 8)
		{
			BitCount -= 8;
			const TCHAR Byte[2] = { (TCHAR)(Bits >> BitCount & 255), 0 };
			if (!Byte[0])
				break;
			Decoded += Byte;
		}
	}
	return Decoded;
	unguard;
}

void UWebRequest::execDecodeBase64(FFrame& Stack, RESULT_DECL)
{
	guard(UWebRequest::execDecodeBase64);
	P_GET_STR(Encoded);
	P_FINISH;
	*(FString*)Result = DecodeBase64(Encoded);
	unguardexec;
}
IMPLEMENT_FUNCTION(UWebRequest, INDEX_NONE, execDecodeBase64);

void UWebRequest::execAddVariable(FFrame& Stack, RESULT_DECL)
{
	guard(UWebRequest::execAddVariable);
	P_GET_STR(VariableName);
	P_GET_STR(Value);
	P_FINISH;
	VariableMap.Get().Add(*VariableName.Caps(), *Value);
	unguardexec;
}
IMPLEMENT_FUNCTION(UWebRequest, INDEX_NONE, execAddVariable);

void UWebRequest::execGetVariable(FFrame& Stack, RESULT_DECL)
{
	guard(UWebRequest::execGetVariable);
	P_GET_STR(VariableName);
	P_GET_STR_OPTX(DefaultValue, TEXT(""));
	P_FINISH;
	const FString* Value = VariableMap.Get().Find(VariableName.Caps());
	*(FString*)Result = Value ? *Value : DefaultValue;
	unguardexec;
}
IMPLEMENT_FUNCTION(UWebRequest, INDEX_NONE, execGetVariable);

void UWebRequest::execGetVariableCount(FFrame& Stack, RESULT_DECL)
{
	guard(UWebRequest::execGetVariableCount);
	P_GET_STR(VariableName);
	P_FINISH;
	TArray<FString> Values;
	VariableMap.Get().MultiFind(VariableName.Caps(), Values);
	*(INT*)Result = Values.Num();
	unguardexec;
}
IMPLEMENT_FUNCTION(UWebRequest, INDEX_NONE, execGetVariableCount);

void UWebRequest::execGetVariableNumber(FFrame& Stack, RESULT_DECL)
{
	guard(UWebRequest::execGetVariableNumber);
	P_GET_STR(VariableName);
	P_GET_INT(Number);
	P_GET_STR_OPTX(DefaultValue, TEXT(""));
	P_FINISH;
	TArray<FString> Values;
	VariableMap.Get().MultiFind(VariableName.Caps(), Values);
	*(FString*)Result = Values.IsValidIndex(Number) ? Values(Number) : DefaultValue;
	unguardexec;
}
IMPLEMENT_FUNCTION(UWebRequest, INDEX_NONE, execGetVariableNumber);

// =====================================================================================================================
//  Responses
// =====================================================================================================================

void UWebResponse::SendText(const FString& Text)
{
	guard(UWebResponse::SendText);
	struct
	{
		FString		Text;
		BITFIELD	bNoCRLF;
	} Parms;
	for (INT Sent = 0; Sent < Text.Len(); Sent += TextPart)
	{
		Parms.Text = Text.Mid(Sent, TextPart);
		Parms.bNoCRLF = 1;
		ProcessEvent(FindFunctionChecked(NAME_SendText), &Parms);
	}
	unguard;
}

void UWebResponse::SendBinary(const BYTE* Data, INT Count)
{
	guard(UWebResponse::SendBinary);
	struct
	{
		INT		Count;
		BYTE	B[BinaryPart];
	} Parms;
	for (INT Sent = 0; Sent < Count; Sent += BinaryPart)
	{
		Parms.Count = Min<INT>(Count - Sent, BinaryPart);
		appMemzero(Parms.B, sizeof(Parms.B));
		appMemcpy(Parms.B, Data + Sent, Parms.Count);
		ProcessEvent(FindFunctionChecked(NAME_SendBinary), &Parms);
	}
	unguard;
}

// Only files below the directory of the server may be sent.
UBOOL UWebResponse::FindFile(const FString& Name, FString& Path) const
{
	guard(UWebResponse::FindFile);
	const FString Start = Name.Left(1);
	if (Start == TEXT("/") || Start == TEXT("\\") || Name.InStr(TEXT("../")) >= 0 || Name.InStr(TEXT("..\\")) >= 0 || Name.InStr(TEXT(":")) >= 0)
	{
		debugf(NAME_Log, TEXT("WebServer: %s is outside of the directory of the server"), *Name);
		return 0;
	}
	if (IncludePath == TEXT(""))
	{
		debugf(NAME_Log, TEXT("WebServer: IncludePath is not set"));
		return 0;
	}
	Path = IncludePath + PATH_SEPARATOR + Name;
	return 1;
	unguard;
}

void UWebResponse::execSubst(FFrame& Stack, RESULT_DECL)
{
	guard(UWebResponse::execSubst);
	P_GET_STR(Variable);
	P_GET_STR(Value);
	P_GET_UBOOL_OPTX(bClear, 0);
	P_FINISH;
	if (bClear)
		ReplacementMap.Empty();
	ReplacementMap.Get().Set(*Variable, *Value);
	unguardexec;
}
IMPLEMENT_FUNCTION(UWebResponse, INDEX_NONE, execSubst);

void UWebResponse::execClearSubst(FFrame& Stack, RESULT_DECL)
{
	guard(UWebResponse::execClearSubst);
	P_FINISH;
	ReplacementMap.Empty();
	unguardexec;
}
IMPLEMENT_FUNCTION(UWebResponse, INDEX_NONE, execClearSubst);

// Sends a page where %name% stands for a value given to Subst, and %% for a percent sign.
void UWebResponse::execIncludeUHTM(FFrame& Stack, RESULT_DECL)
{
	guard(UWebResponse::execIncludeUHTM);
	P_GET_STR(Filename);
	P_FINISH;

	FString Path, Page;
	if (!FindFile(Filename, Path))
		return;
	if (!appLoadFileToString(Page, *Path))
	{
		debugf(NAME_Log, TEXT("WebServer: %s cannot be read"), *Path);
		return;
	}

	while (Page.Len())
	{
		const INT Start = Page.InStr(TEXT("%"));
		if (Start < 0)
			break;
		SendText(Page.Left(Start));
		Page = Page.Mid(Start + 1);
		const INT End = Page.InStr(TEXT("%"));
		if (End < 0)
		{
			// Not the start of a name.
			SendText(TEXT("%"));
			break;
		}
		if (End == 0)
			SendText(TEXT("%"));
		else if (const FString* Value = ReplacementMap.Get().Find(Page.Left(End)))
			SendText(*Value);
		Page = Page.Mid(End + 1);
	}
	SendText(Page);
	unguardexec;
}
IMPLEMENT_FUNCTION(UWebResponse, INDEX_NONE, execIncludeUHTM);

void UWebResponse::execIncludeBinaryFile(FFrame& Stack, RESULT_DECL)
{
	guard(UWebResponse::execIncludeBinaryFile);
	P_GET_STR(Filename);
	P_FINISH;

	FString Path;
	TArray<BYTE> Data;
	if (!FindFile(Filename, Path))
		return;
	if (!appLoadFileToArray(Data, *Path))
	{
		debugf(NAME_Log, TEXT("WebServer: %s cannot be read"), *Path);
		return;
	}
	if (Data.Num())
		SendBinary(&Data(0), Data.Num());
	unguardexec;
}
IMPLEMENT_FUNCTION(UWebResponse, INDEX_NONE, execIncludeBinaryFile);
