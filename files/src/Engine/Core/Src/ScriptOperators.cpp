// Operators and functions of script for bool, byte, int, float, text, names and objects.
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "CorePrivate.h"
#include "ScriptLimits.h"
#include "ScriptNatives.h"

/*-----------------------------------------------------------------------------
	Bool.
-----------------------------------------------------------------------------*/

SCRIPT_FUNCTION(129, Not_PreBool, UBOOL, (UBOOL A), !A)
SCRIPT_FUNCTION(242, EqualEqual_BoolBool, UBOOL, (UBOOL A, UBOOL B), !A == !B)
SCRIPT_FUNCTION(243, NotEqual_BoolBool, UBOOL, (UBOOL A, UBOOL B), !A != !B)
SCRIPT_FUNCTION(131, XorXor_BoolBool, UBOOL, (UBOOL A, UBOOL B), !A != !B)

// The second operand only runs when the first is not enough. The length in front of it counts the end of the parameters too.
static UBOOL FirstOrSecond(FFrame& Stack, UBOOL Enough)
{
	P_GET_UBOOL(A);
	P_GET_SKIP_OFFSET(Length);
	if (!A == !Enough)
	{
		Stack.Code += Length;
		return Enough;
	}
	P_GET_UBOOL(B);
	++Stack.Code;
	return B != 0;
}
SCRIPT_CODE(130, AndAnd_BoolBool)	{ *(UBOOL*)Result = FirstOrSecond(Stack, 0); }
SCRIPT_CODE(132, OrOr_BoolBool)		{ *(UBOOL*)Result = FirstOrSecond(Stack, 1); }

/*-----------------------------------------------------------------------------
	Byte.
-----------------------------------------------------------------------------*/

static BYTE DivideByte(BYTE& A, BYTE B, FFrame& Stack)
{
	const BYTE Quotient = DivideOrWarn<BYTE>(Stack, A, B, 0);
	return B ? A = Quotient : 0;		// By zero it stays what it was.
}

SCRIPT_FUNCTION(133, MultiplyEqual_ByteByte, BYTE, (BYTE& A, BYTE B), A *= B)
SCRIPT_FUNCTION(134, DivideEqual_ByteByte, BYTE, (BYTE& A, BYTE B, FFrame& Stack), DivideByte(A, B, Stack))
SCRIPT_FUNCTION(135, AddEqual_ByteByte, BYTE, (BYTE& A, BYTE B), A += B)
SCRIPT_FUNCTION(136, SubtractEqual_ByteByte, BYTE, (BYTE& A, BYTE B), A -= B)
SCRIPT_FUNCTION(137, AddAdd_PreByte, BYTE, (BYTE& A), ++A)
SCRIPT_FUNCTION(138, SubtractSubtract_PreByte, BYTE, (BYTE& A), --A)
SCRIPT_FUNCTION(139, AddAdd_Byte, BYTE, (BYTE& A), A++)
SCRIPT_FUNCTION(140, SubtractSubtract_Byte, BYTE, (BYTE& A), A--)

/*-----------------------------------------------------------------------------
	Int. What does not fit loses its upper bits, for C++ only DWORD does that.
-----------------------------------------------------------------------------*/

static INT DivideInt(INT A, INT B, FFrame& Stack)
{
	return B == -1 ? (INT)(0u - (DWORD)A) : DivideOrWarn<INT>(Stack, A, B, 0);
}

// Gives what was there.
static INT Replaced(INT& Place, INT Value)
{
	Exchange(Place, Value);
	return Value;
}

SCRIPT_FUNCTION(141, Complement_PreInt, INT, (INT A), ~A)
SCRIPT_FUNCTION(143, Subtract_PreInt, INT, (INT A), 0u - (DWORD)A)
SCRIPT_FUNCTION(144, Multiply_IntInt, INT, (INT A, INT B), (DWORD)A * (DWORD)B)
SCRIPT_FUNCTION(145, Divide_IntInt, INT, (INT A, INT B, FFrame& Stack), DivideInt(A, B, Stack))
SCRIPT_FUNCTION(146, Add_IntInt, INT, (INT A, INT B), (DWORD)A + (DWORD)B)
SCRIPT_FUNCTION(147, Subtract_IntInt, INT, (INT A, INT B), (DWORD)A - (DWORD)B)
SCRIPT_FUNCTION(148, LessLess_IntInt, INT, (INT A, INT B), (DWORD)A << (B & 31))
SCRIPT_FUNCTION(149, GreaterGreater_IntInt, INT, (INT A, INT B), A >> (B & 31))
SCRIPT_FUNCTION(196, GreaterGreaterGreater_IntInt, INT, (INT A, INT B), (DWORD)A >> (B & 31))
SCRIPT_FUNCTION(150, Less_IntInt, UBOOL, (INT A, INT B), A < B)
SCRIPT_FUNCTION(151, Greater_IntInt, UBOOL, (INT A, INT B), A > B)
SCRIPT_FUNCTION(152, LessEqual_IntInt, UBOOL, (INT A, INT B), A <= B)
SCRIPT_FUNCTION(153, GreaterEqual_IntInt, UBOOL, (INT A, INT B), A >= B)
SCRIPT_FUNCTION(154, EqualEqual_IntInt, UBOOL, (INT A, INT B), A == B)
SCRIPT_FUNCTION(155, NotEqual_IntInt, UBOOL, (INT A, INT B), A != B)
SCRIPT_FUNCTION(156, And_IntInt, INT, (INT A, INT B), A & B)
SCRIPT_FUNCTION(157, Xor_IntInt, INT, (INT A, INT B), A ^ B)
SCRIPT_FUNCTION(158, Or_IntInt, INT, (INT A, INT B), A | B)
SCRIPT_FUNCTION(159, MultiplyEqual_IntFloat, INT, (INT& A, FLOAT B), A = (INT)(A * B))
SCRIPT_FUNCTION(160, DivideEqual_IntFloat, INT, (INT& A, FLOAT B, FFrame& Stack), A = (INT)DivideOrWarn<FLOAT>(Stack, A, B, 0.f))
SCRIPT_FUNCTION(161, AddEqual_IntInt, INT, (INT& A, INT B), A = (DWORD)A + (DWORD)B)
SCRIPT_FUNCTION(162, SubtractEqual_IntInt, INT, (INT& A, INT B), A = (DWORD)A - (DWORD)B)
SCRIPT_FUNCTION(163, AddAdd_PreInt, INT, (INT& A), A = (DWORD)A + 1)
SCRIPT_FUNCTION(164, SubtractSubtract_PreInt, INT, (INT& A), A = (DWORD)A - 1)
SCRIPT_FUNCTION(165, AddAdd_Int, INT, (INT& A), Replaced(A, (INT)((DWORD)A + 1)))
SCRIPT_FUNCTION(166, SubtractSubtract_Int, INT, (INT& A), Replaced(A, (INT)((DWORD)A - 1)))
SCRIPT_FUNCTION(167, Rand, INT, (INT Count), Count > 0 ? appRand() % Count : 0)
SCRIPT_FUNCTION(249, Min, INT, (INT A, INT B), Min(A, B))
SCRIPT_FUNCTION(250, Max, INT, (INT A, INT B), Max(A, B))
SCRIPT_FUNCTION(251, Clamp, INT, (INT Value, INT Low, INT High), Clamp(Value, Low, High))

/*-----------------------------------------------------------------------------
	Float.
-----------------------------------------------------------------------------*/

static FLOAT LerpAtLeast(FLOAT Alpha, FLOAT A, FLOAT B, FLOAT MinStep)
{
	const FLOAT Step = Alpha * (B - A);
	if (MinStep != 0.f && Step != 0.f && Abs(Step) < MinStep)
		return A + MinStep * Step / Abs(Step);
	return A + Step;
}

SCRIPT_FUNCTION(169, Subtract_PreFloat, FLOAT, (FLOAT A), -A)
SCRIPT_FUNCTION(170, MultiplyMultiply_FloatFloat, FLOAT, (FLOAT A, FLOAT B), appPow(A, B))
SCRIPT_FUNCTION(171, Multiply_FloatFloat, FLOAT, (FLOAT A, FLOAT B), A * B)
SCRIPT_FUNCTION(172, Divide_FloatFloat, FLOAT, (FLOAT A, FLOAT B, FFrame& Stack), DivideOrWarn(Stack, A, B, 0.f))
SCRIPT_FUNCTION(173, Percent_FloatFloat, FLOAT, (FLOAT A, FLOAT B), appFmod(A, B))
SCRIPT_FUNCTION(174, Add_FloatFloat, FLOAT, (FLOAT A, FLOAT B), A + B)
SCRIPT_FUNCTION(175, Subtract_FloatFloat, FLOAT, (FLOAT A, FLOAT B), A - B)
SCRIPT_FUNCTION(176, Less_FloatFloat, UBOOL, (FLOAT A, FLOAT B), A < B)
SCRIPT_FUNCTION(177, Greater_FloatFloat, UBOOL, (FLOAT A, FLOAT B), A > B)
SCRIPT_FUNCTION(178, LessEqual_FloatFloat, UBOOL, (FLOAT A, FLOAT B), A <= B)
SCRIPT_FUNCTION(179, GreaterEqual_FloatFloat, UBOOL, (FLOAT A, FLOAT B), A >= B)
SCRIPT_FUNCTION(180, EqualEqual_FloatFloat, UBOOL, (FLOAT A, FLOAT B), A == B)
SCRIPT_FUNCTION(181, NotEqual_FloatFloat, UBOOL, (FLOAT A, FLOAT B), A != B)
SCRIPT_FUNCTION(210, ComplementEqual_FloatFloat, UBOOL, (FLOAT A, FLOAT B), Abs(A - B) < 1.e-4)
SCRIPT_FUNCTION(182, MultiplyEqual_FloatFloat, FLOAT, (FLOAT& A, FLOAT B), A *= B)
SCRIPT_FUNCTION(183, DivideEqual_FloatFloat, FLOAT, (FLOAT& A, FLOAT B, FFrame& Stack), A = DivideOrWarn(Stack, A, B, 0.f))
SCRIPT_FUNCTION(184, AddEqual_FloatFloat, FLOAT, (FLOAT& A, FLOAT B), A += B)
SCRIPT_FUNCTION(185, SubtractEqual_FloatFloat, FLOAT, (FLOAT& A, FLOAT B), A -= B)
SCRIPT_FUNCTION(186, Abs, FLOAT, (FLOAT A), Abs(A))
SCRIPT_FUNCTION(187, Sin, FLOAT, (FLOAT A), appSin(A))
SCRIPT_FUNCTION(INDEX_NONE, Asin, FLOAT, (FLOAT A), appAsin(A))
SCRIPT_FUNCTION(188, Cos, FLOAT, (FLOAT A), appCos(A))
SCRIPT_FUNCTION(INDEX_NONE, Acos, FLOAT, (FLOAT A), appAcos(A))
SCRIPT_FUNCTION(189, Tan, FLOAT, (FLOAT A), appTan(A))
SCRIPT_FUNCTION(190, Atan, FLOAT, (FLOAT Y, FLOAT X), appAtan2(Y, X))
SCRIPT_FUNCTION(191, Exp, FLOAT, (FLOAT A), appExp(A))
SCRIPT_FUNCTION(192, Loge, FLOAT, (FLOAT A), appLoge(A))
SCRIPT_FUNCTION(193, Sqrt, FLOAT, (FLOAT A), appSqrt(A))
SCRIPT_FUNCTION(194, Square, FLOAT, (FLOAT A), Square(A))
SCRIPT_FUNCTION(195, FRand, FLOAT, (), appFrand())
SCRIPT_FUNCTION(244, FMin, FLOAT, (FLOAT A, FLOAT B), Min(A, B))
SCRIPT_FUNCTION(245, FMax, FLOAT, (FLOAT A, FLOAT B), Max(A, B))
SCRIPT_FUNCTION(246, FClamp, FLOAT, (FLOAT Value, FLOAT Low, FLOAT High), Clamp(Value, Low, High))
SCRIPT_FUNCTION(247, Lerp, FLOAT, (FLOAT Alpha, FLOAT A, FLOAT B, FLOAT MinStep), LerpAtLeast(Alpha, A, B, MinStep))
SCRIPT_FUNCTION(248, Smerp, FLOAT, (FLOAT Alpha, FLOAT A, FLOAT B), A + (3.f * Alpha * Alpha - 2.f * Alpha * Alpha * Alpha) * (B - A))
SCRIPT_FUNCTION(INDEX_NONE, FCeil, INT, (FLOAT A), appCeil(A))
SCRIPT_FUNCTION(INDEX_NONE, FFloor, INT, (FLOAT A), appFloor(A))
SCRIPT_FUNCTION(INDEX_NONE, FRound, INT, (FLOAT A), appRound(A))

/*-----------------------------------------------------------------------------
	Text. Comparisons look at upper and lower case, only ~= does not.
-----------------------------------------------------------------------------*/

// Takes every place away where Part stands. What meets then can be the same again, it stays.
static FString& Remove(FString& Text, const FString& Part)
{
	const INT Length = Part.Len();
	if (!Length)
		return Text;
	FString Kept;
	for (INT Place; (Place = Text.InStr(Part)) != INDEX_NONE; Text = Text.Mid(Place + Length))
		Kept += Text.Left(Place);
	if (Kept.Len())
		Text = Kept + Text;
	return Text;
}

// For scripts a letter of another alphabet and the mark before it are one character, so that none of them cuts it in two.
static UBOOL HasMarks(const FString& Text)
{
	for (const TCHAR* Char = *Text; *Char; ++Char)
		if (appIsMarked(Char))
			return 1;
	return 0;
}
static INT CountLetters(const TCHAR* Text, INT Length)
{
	INT Count = 0;
	for (INT i = 0; i < Length; i += 1 + appIsMarked(Text + i))
		++Count;
	return Count;
}
static INT LettersOf(const FString& Text)				{ return CountLetters(*Text, Text.Len()); }
static FString Letters(const FString& Text, INT Start, INT Count)
{
	if (!HasMarks(Text))
		return Text.Mid(Start, Count);
	const TCHAR* First = *Text;
	INT Left = Count;
	for (INT Skipped = 0; Skipped < Start && *First; ++Skipped)
		First += 1 + appIsMarked(First);
	const TCHAR* End = First;
	for (; Left > 0 && *End; --Left)
		End += 1 + appIsMarked(End);
	return Text.Mid((INT)(First - *Text), (INT)(End - First));
}
static INT PlaceOf(const FString& Text, const FString& Part)
{
	const INT Place = Text.InStr(Part);
	return Place > 0 ? CountLetters(*Text, Place) : Place;
}

SCRIPT_FUNCTION(112, Concat_StringString, FString, (const FString& A, const FString& B), A + B)
SCRIPT_FUNCTION(168, At_StringString, FString, (const FString& A, const FString& B), A + TEXT(" ") + B)
SCRIPT_FUNCTION(322, ConcatEqual_StringString, FString, (FString& A, const FString& B), A += B)
SCRIPT_FUNCTION(323, AtEqual_StringString, FString, (FString& A, const FString& B), A += FString(TEXT(" ")) + B)
SCRIPT_FUNCTION(324, SubtractEqual_StringString, FString, (FString& A, const FString& B), Remove(A, B))
SCRIPT_FUNCTION(115, Less_StringString, UBOOL, (const FString& A, const FString& B), appStrcmp(*A, *B) < 0)
SCRIPT_FUNCTION(116, Greater_StringString, UBOOL, (const FString& A, const FString& B), appStrcmp(*A, *B) > 0)
SCRIPT_FUNCTION(120, LessEqual_StringString, UBOOL, (const FString& A, const FString& B), appStrcmp(*A, *B) <= 0)
SCRIPT_FUNCTION(121, GreaterEqual_StringString, UBOOL, (const FString& A, const FString& B), appStrcmp(*A, *B) >= 0)
SCRIPT_FUNCTION(122, EqualEqual_StringString, UBOOL, (const FString& A, const FString& B), appStrcmp(*A, *B) == 0)
SCRIPT_FUNCTION(123, NotEqual_StringString, UBOOL, (const FString& A, const FString& B), appStrcmp(*A, *B) != 0)
SCRIPT_FUNCTION(124, ComplementEqual_StringString, UBOOL, (const FString& A, const FString& B), appStricmp(*A, *B) == 0)
SCRIPT_FUNCTION(125, Len, INT, (const FString& Text), LettersOf(Text))
SCRIPT_FUNCTION(126, InStr, INT, (const FString& Text, const FString& Part), PlaceOf(Text, Part))
SCRIPT_FUNCTION(128, Left, FString, (const FString& Text, INT Count), HasMarks(Text) ? Letters(Text, 0, Count) : Text.Left(Count))
SCRIPT_FUNCTION(234, Right, FString, (const FString& Text, INT Count), HasMarks(Text) ? Letters(Text, LettersOf(Text) - Count, Count) : Text.Right(Count))
SCRIPT_FUNCTION(235, Caps, FString, (const FString& Text), Text.Caps())
SCRIPT_FUNCTION(INDEX_NONE, Locs, FString, (const FString& Text), Text.Locs())
SCRIPT_FUNCTION(236, Chr, FString, (INT Code), FString::Chr((TCHAR)Code))
SCRIPT_FUNCTION(237, Asc, INT, (const FString& Text), (*Text)[appIsMarked(*Text)])
SCRIPT_FUNCTION(INDEX_NONE, ReplaceSubstr, FString, (const FString& Text, const FString& Old, const FString& New), Text.Replace(Old, New))
SCRIPT_FUNCTION(INDEX_NONE, Localize, FString, (const FString& Section, const FString& Key, const FString& Package), Localize(*Section, *Key, *Package))

SCRIPT_CODE(127, Mid)
{
	P_GET_STR(Text);
	P_GET_INT(Start);
	P_GET_INT_OPTX(Count, 65535);
	P_FINISH;
	*(FString*)Result = Letters(Text, Start, Count);
}

/*-----------------------------------------------------------------------------
	Names and objects.
-----------------------------------------------------------------------------*/

SCRIPT_FUNCTION(254, EqualEqual_NameName, UBOOL, (FName A, FName B), A == B)
SCRIPT_FUNCTION(255, NotEqual_NameName, UBOOL, (FName A, FName B), A != B)
SCRIPT_FUNCTION(114, EqualEqual_ObjectObject, UBOOL, (UObject* A, UObject* B), A == B)
SCRIPT_FUNCTION(119, NotEqual_ObjectObject, UBOOL, (UObject* A, UObject* B), A != B)
