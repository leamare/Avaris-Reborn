// Reads, writes and walks through the code of functions, states and replication conditions.
// VM/Bytecode of SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "CorePrivate.h"

// What follows an instruction, one letter for each part:
//	e	another expression				b	1 byte
//	p	expressions up to the end		w	2 bytes
//		of the parameters				i	4 bytes, a number
//	o	an object						s	text
//	n	a name							u	text with 2 bytes for a letter
//	c	where the next case is, and the value of this one unless it is the default
//	l	labels
static const ANSICHAR* PartsOf(BYTE Token)
{
	if (Token >= EX_FirstNative)
		return "p";
	if (Token >= EX_ExtendedNative)
		return "bp";
	switch (Token)
	{
	case EX_Nothing:
	case EX_Stop:
	case EX_EndFunctionParms:
	case EX_IteratorPop:
	case EX_IteratorNext:
	case EX_Self:
	case EX_NoObject:
	case EX_IntZero:
	case EX_IntOne:
	case EX_True:
	case EX_False:					return "";

	case EX_LocalVariable:
	case EX_LocalOutVariable:
	case EX_InstanceVariable:
	case EX_DefaultVariable:
	case EX_NativeParm:
	case EX_DestroyReturnValue:
	case EX_ObjectConst:			return "o";
	case EX_StructMember:
	case EX_DynamicCast:
	case EX_MetaCast:				return "oe";
	case EX_StructCmpEq:
	case EX_StructCmpNe:			return "oee";

	case EX_ByteConst:
	case EX_IntConstByte:			return "b";
	case EX_IntConst:
	case EX_FloatConst:				return "i";
	case EX_RangeConst:				return "ii";
	case EX_VectorConst:
	case EX_RotationConst:			return "iii";
	case EX_NameConst:
	case EX_DelegateProperty:		return "n";
	case EX_StringConst:			return "s";
	case EX_UnicodeStringConst:		return "u";

	case EX_Return:
	case EX_GotoLabel:
	case EX_BoolVariable:
	case EX_DynArrayLength:
	case EX_DynArrayShuffle:		return "e";
	case EX_Let:
	case EX_LetBool:
	case EX_LetDelegate:
	case EX_ArrayElement:
	case EX_DynArrayElement:
	case EX_DynArrayAppendArray:	return "ee";
	case EX_DynArrayInsert:
	case EX_DynArrayRemove:			return "eee";
	case EX_New:					return "eeee";
	case EX_Context:
	case EX_ClassContext:			return "ewbe";
	case EX_PrimitiveCast:
	case EX_Switch:					return "be";

	case EX_Jump:					return "w";
	case EX_JumpIfNot:
	case EX_Assert:
	case EX_LineNumber:				// With what it belongs to, it can stand inside of an expression.
	case EX_Skip:					return "we";
	case EX_Iterator:				return "ew";
	case EX_Conditional:			return "ewewe";
	case EX_Case:					return "c";
	case EX_LabelTable:				return "l";

	case EX_FinalFunction:			return "op";
	case EX_VirtualFunction:
	case EX_GlobalFunction:			return "np";
	case EX_DelegateFunction:		return "on";
	case EX_FinalDelegate:			return "ono";

	case EX_DebugInfo:				return "iiib";
	}
	return NULL;
}

// One part of the code after the other through an archive.
struct FCodeWalker
{
	TArray<BYTE>&	Script;
	INT&			iCode;
	FArchive&		Ar;

	BYTE* Take(INT Bytes)
	{
		check(iCode >= 0 && iCode + Bytes <= Script.Num());
		iCode += Bytes;
		return (BYTE*)Script.GetData() + iCode - Bytes;
	}

	// The code has no room between its parts, so none of them needs to be where the processor would like it.
	template <class T> T Value()
	{
		BYTE* const Place = Take(sizeof(T));
		T Copy;
		appMemcpy(&Copy, Place, sizeof(T));
		Ar << Copy;
		appMemcpy(Place, &Copy, sizeof(T));
		return Copy;
	}

	void Object()
	{
		BYTE* const Place = Take(sizeof(INT));
		INT Number;
		appMemcpy(&Number, Place, sizeof(INT));
		// What is there before loading is no number.
		UObject* Object = Ar.IsLoading() ? NULL : (UObject*)appPointerFromIndex(Number);
		Ar << Object;
		Number = appPointerIndex(Object);
		appMemcpy(Place, &Number, sizeof(INT));
	}

	// A class compiled for the debugger has the line behind each call. Nothing else says so, and the version tells it
	// from another instruction.
	UBOOL DebugInfoFollows()
	{
		enum { DebugVersion = 100 };
		if (iCode >= Script.Num())
			return 0;
		BYTE Token;
		INT Version = 0;
		if (Ar.IsLoading())
		{
			const INT Start = Ar.Tell();
			Ar << Token;
			if (Token == EX_DebugInfo)
				Ar << Version;
			Ar.Seek(Start);
		}
		else
		{
			Token = Script(iCode);
			if (Token == EX_DebugInfo && iCode + 1 + (INT)sizeof(INT) <= Script.Num())
				appMemcpy(&Version, &Script(iCode + 1), sizeof(INT));
		}
		return Token == EX_DebugInfo && Version == DebugVersion;
	}
};

EExprToken UStruct::SerializeExpr(INT& iCode, FArchive& Ar)
{
	BYTE Token = 0;
	guard(UStruct::SerializeExpr);

	FCodeWalker Code = { Script, iCode, Ar };
	Token = Code.Value<BYTE>();
	const ANSICHAR* Part = PartsOf(Token);
	if (!Part)
		appErrorf(TEXT("%s has code with the unknown instruction %02x"), GetFullName(), Token);
	for (; *Part; ++Part)
		switch (*Part)
		{
		case 'e':	SerializeExpr(iCode, Ar);	break;
		case 'b':	Code.Value<BYTE>();			break;
		case 'w':	Code.Value<_WORD>();		break;
		case 'i':	Code.Value<INT>();			break;
		case 'n':	Code.Value<FName>();		break;
		case 'o':	Code.Object();				break;
		case 's':	while (Code.Value<BYTE>());	break;
		case 'u':	while (Code.Value<_WORD>());	break;
		case 'p':
			while (SerializeExpr(iCode, Ar) != EX_EndFunctionParms);
			if (Code.DebugInfoFollows())
				SerializeExpr(iCode, Ar);
			break;
		case 'c':
			if (Code.Value<_WORD>() != MAXWORD)
				SerializeExpr(iCode, Ar);
			break;
		case 'l':
			check(iCode % 4 == 0);
			for (FName Name; ; )
			{
				Name = Code.Value<FName>();
				Code.Value<INT>();
				if (Name == NAME_None)
					break;
			}
			break;
		}

	unguardf((TEXT("(%02X)"), Token));
	return (EExprToken)Token;
}
