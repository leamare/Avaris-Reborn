// Conversions between the types of script.
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "CorePrivate.h"
#include "ScriptLimits.h"
#include "ScriptNatives.h"

/*-----------------------------------------------------------------------------
	Numbers. A bool is one bit of its variable, so only the lowest one counts.
-----------------------------------------------------------------------------*/

SCRIPT_CAST(CST_ByteToInt, ByteToInt, INT, (BYTE Value), Value)
SCRIPT_CAST(CST_ByteToBool, ByteToBool, UBOOL, (BYTE Value), Value != 0)
SCRIPT_CAST(CST_ByteToFloat, ByteToFloat, FLOAT, (BYTE Value), Value)
SCRIPT_CAST(CST_IntToByte, IntToByte, BYTE, (INT Value), (BYTE)Value)
SCRIPT_CAST(CST_IntToBool, IntToBool, UBOOL, (INT Value), Value != 0)
SCRIPT_CAST(CST_IntToFloat, IntToFloat, FLOAT, (INT Value), (FLOAT)Value)
SCRIPT_CAST(CST_BoolToByte, BoolToByte, BYTE, (UBOOL Value), Value & 1)
SCRIPT_CAST(CST_BoolToInt, BoolToInt, INT, (UBOOL Value), Value & 1)
SCRIPT_CAST(CST_BoolToFloat, BoolToFloat, FLOAT, (UBOOL Value), (FLOAT)(Value & 1))
SCRIPT_CAST(CST_FloatToByte, FloatToByte, BYTE, (FLOAT Value), (BYTE)Value)
SCRIPT_CAST(CST_FloatToInt, FloatToInt, INT, (FLOAT Value), (INT)Value)
SCRIPT_CAST(CST_FloatToBool, FloatToBool, UBOOL, (FLOAT Value), Value != 0.f)

/*-----------------------------------------------------------------------------
	Objects, names, vectors and rotations.
-----------------------------------------------------------------------------*/

SCRIPT_CAST(CST_ObjectToBool, ObjectToBool, UBOOL, (UObject* Object), Object != NULL)
SCRIPT_CAST(CST_NameToBool, NameToBool, UBOOL, (FName Name), Name != NAME_None)
SCRIPT_CAST(CST_VectorToBool, VectorToBool, UBOOL, (FVector Vector), !Vector.IsZero())
SCRIPT_CAST(CST_RotatorToBool, RotatorToBool, UBOOL, (FRotator Rotation), !Rotation.IsZero())
SCRIPT_CAST(CST_VectorToRotator, VectorToRotator, FRotator, (FVector Vector), Vector.Rotation())
SCRIPT_CAST(CST_RotatorToVector, RotatorToVector, FVector, (FRotator Rotation), Rotation.Vector())

/*-----------------------------------------------------------------------------
	To text.
-----------------------------------------------------------------------------*/

// A variable of an enumeration gives the name of its value.
SCRIPT_CODE(INDEX_NONE, ByteToString)
{
	GProperty = NULL;
	P_GET_BYTE(Value);
	const UByteProperty* const Property = Cast<UByteProperty>(GProperty);
	const UEnum* const Enum = Property ? Property->Enum : NULL;
	*(FString*)Result = Enum && Value < Enum->Names.Num() ? FString(*Enum->Names(Value)) : FString::Printf(TEXT("%i"), Value);
}
static BYTE ByteToStringRegistered = GRegisterCast(CST_ByteToString, intUObjectexecByteToString);

SCRIPT_CAST(CST_IntToString, IntToString, FString, (INT Value), FString::Printf(TEXT("%i"), Value))
SCRIPT_CAST(CST_BoolToString, BoolToString, FString, (UBOOL Value), Value ? GTrue : GFalse)
SCRIPT_CAST(CST_FloatToString, FloatToString, FString, (FLOAT Value), FString::Printf(TEXT("%.4f"), Value))
SCRIPT_CAST(CST_ObjectToString, ObjectToString, FString, (UObject* Object), Object ? Object->GetPathName() : TEXT("None"))
SCRIPT_CAST(CST_NameToString, NameToString, FString, (FName Name), *Name)
SCRIPT_CAST(CST_VectorToString, VectorToString, FString, (FVector Vector),
	FString::Printf(TEXT("[X=%2.2f,Y=%2.2f,Z=%2.2f]"), Vector.X, Vector.Y, Vector.Z))
SCRIPT_CAST(CST_RotatorToString, RotatorToString, FString, (FRotator Rotation),
	FString::Printf(TEXT("[P=%i,Y=%i,R=%i]"), Rotation.Pitch, Rotation.Yaw, Rotation.Roll))
SCRIPT_CAST(CST_RangeToString, RangeToString, FString, (FRange Range),
	FString::Printf(TEXT("[Min=%2.2f,Max=%2.2f]"), Range.Min, Range.Max))

/*-----------------------------------------------------------------------------
	From text.
-----------------------------------------------------------------------------*/

static UBOOL TextToBool(const TCHAR* Text)
{
	if (!appStricmp(Text, TEXT("True")) || !appStricmp(Text, GTrue))
		return 1;
	if (!appStricmp(Text, TEXT("False")) || !appStricmp(Text, GFalse))
		return 0;
	return appAtoi(Text) != 0;
}

// Three numbers with commas between them. The missing ones are zero.
template <class TResult, class TNumber> static TResult TextToNumbers(const TCHAR* Text, TNumber (*Convert)(const TCHAR*))
{
	TNumber Numbers[3] = {};
	for (TNumber& Number : Numbers)
	{
		Number = Convert(Text);
		Text = appStrchr(Text, ',');
		if (!Text)
			break;
		++Text;
	}
	return TResult(Numbers[0], Numbers[1], Numbers[2]);
}

SCRIPT_CAST(CST_StringToByte, StringToByte, BYTE, (const FString& Text), (BYTE)appAtoi(*Text))
SCRIPT_CAST(CST_StringToInt, StringToInt, INT, (const FString& Text), appAtoi(*Text))
SCRIPT_CAST(CST_StringToBool, StringToBool, UBOOL, (const FString& Text), TextToBool(*Text))
SCRIPT_CAST(CST_StringToFloat, StringToFloat, FLOAT, (const FString& Text), appAtof(*Text))
SCRIPT_CAST(CST_StringToName, StringToName, FName, (const FString& Text), FName(*Text, FNAME_Intrinsic))
SCRIPT_CAST(CST_StringToVector, StringToVector, FVector, (const FString& Text),
	TextToNumbers<FVector, FLOAT>(*Text, [](const TCHAR* Number) -> FLOAT { return appAtof(Number); }))
SCRIPT_CAST(CST_StringToRotator, StringToRotator, FRotator, (const FString& Text),
	TextToNumbers<FRotator, INT>(*Text, [](const TCHAR* Number) -> INT { return appAtoi(Number); }))
