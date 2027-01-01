// How script calls C++.
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#pragma once

typedef void (UObject::*Native)(FFrame& Stack, RESULT_DECL);
extern CORE_API Native GNatives[];		// By the number of the function or instruction,
extern CORE_API Native GCasts[];		// and by ECastToken.
CORE_API BYTE GRegisterNative(INT Number, const Native& Function);
CORE_API BYTE GRegisterCast(INT Number, const Native& Function);
CORE_API void GInitRunaway();			// Before each frame of the game: starts to count what script does.

// Makes a function known by its number, if it has one, and by its name: UFunction looks for the variable in the module.
#if _MSC_VER
	#define IMPLEMENT_FUNCTION(Class, Number, Function) \
		extern "C" DLL_EXPORT Native int##Class##Function = (Native)&Class::Function; \
		static BYTE Class##Function##Temp = GRegisterNative(Number, int##Class##Function);
#else
	#define IMPLEMENT_FUNCTION(Class, Number, Function) \
		extern "C" { Native int##Class##Function = (Native)&Class::Function; } \
		static BYTE Class##Function##Temp = GRegisterNative(Number, int##Class##Function);
#endif

/*-----------------------------------------------------------------------------
	The machine.
-----------------------------------------------------------------------------*/

inline FFrame::FFrame(UObject* InObject)
:	Node(InObject ? InObject->GetClass() : NULL), Object(InObject), Code(NULL), Locals(NULL), PrevFrame(NULL), OutParms(NULL)
{}

inline FFrame::FFrame(UObject* InObject, UStruct* InNode, INT Position, void* InLocals, FFrame* InPrevFrame)
:	Node(InNode), Object(InObject), Code(&InNode->Script(Position)), Locals((BYTE*)InLocals), PrevFrame(InPrevFrame), OutParms(NULL)
{}

inline INT FFrame::Position() const
{
	return (INT)(Code - (const BYTE*)Node->Script.GetData());
}

inline UBOOL FFrame::HasCode() const
{
	return Node && Code && Node->Script.Num() && Code >= (const BYTE*)Node->Script.GetData() && Position() < Node->Script.Num();
}

FORCEINLINE void FFrame::Step(UObject* Context, RESULT_DECL)
{
	const BYTE Token = *Code++;
	(Context->*GNatives[Token])(*this, Result);
}

FORCEINLINE void FFrame::StepDebugInfo()
{
	if (HasCode() && *Code == EX_DebugInfo)
		Step(Object, NULL);
}

inline FName FFrame::ReadName()
{
	FName Name;
	appMemcpy(&Name, Code, sizeof(Name));
	Code += sizeof(Name);
	return Name;
}

// Code has 4 bytes for an object, where pointers are longer that is a number.
inline UObject* FFrame::PeekObject(INT Offset) const
{
#if SERIAL_POINTER_INDEX
	INT Index;
	appMemcpy(&Index, Code + Offset, sizeof(Index));
	check((DWORD)Index < (DWORD)GTotalSerializedPointers);
	return (UObject*)GSerializedPointers[Index];
#else
	return *(UObject**)(Code + Offset);
#endif
}

inline UObject* FFrame::ReadObject()
{
	UObject* const Object = PeekObject();
	Code += sizeof(INT);
	return Object;
}

inline FStateFrame::FStateFrame(UObject* InObject)
:	FFrame(InObject), StateNode(InObject->GetClass()), ProbeMask(~(QWORD)0), LatentAction(0)
{}

inline const TCHAR* FStateFrame::Describe()
{
	return Node ? Node->GetFullName() : TEXT("None");
}

/*-----------------------------------------------------------------------------
	Parameters.
-----------------------------------------------------------------------------*/

// The place of a parameter that the function can change. If that is no variable, Own has the value.
template <class T> FORCEINLINE T* NextReference(FFrame& Stack, T* Own)
{
	GPropAddr = NULL;
	GPropObject = NULL;
	Stack.Step(Stack.Object, Own);
	if (GPropObject)
		GPropObject->NetDirty(GProperty);
	return GPropAddr ? (T*)GPropAddr : Own;
}

// For native functions, in the order of the parameters. The forms with OPTX have the value for one that is left out, those
// with REF give a pointer. P_FINISH stands after the last one.
#define P_GET_STRUCT(Type, Name)				Type Name;						Stack.Step(Stack.Object, &Name);
#define P_GET_STRUCT_OPTX(Type, Name, Default)	Type Name = Default;			Stack.Step(Stack.Object, &Name);
#define P_GET_STRUCT_REF(Type, Name)			Type Name##T;					Type* Name = NextReference<Type>(Stack, &Name##T);
#define P_GET_CLEAR_REF(Type, Name, Default)	Type Name##T = Default;			Type* Name = NextReference<Type>(Stack, &Name##T);

#define P_GET_UBOOL(Name)						P_GET_STRUCT_OPTX(DWORD, Name, 0)
#define P_GET_UBOOL_OPTX(Name, Default)			P_GET_STRUCT_OPTX(DWORD, Name, Default)
#define P_GET_INT(Name)							P_GET_STRUCT_OPTX(INT, Name, 0)
#define P_GET_INT_OPTX(Name, Default)			P_GET_STRUCT_OPTX(INT, Name, Default)
#define P_GET_INT_REF(Name)						P_GET_CLEAR_REF(INT, Name, 0)
#define P_GET_FLOAT(Name)						P_GET_STRUCT_OPTX(FLOAT, Name, 0.f)
#define P_GET_FLOAT_OPTX(Name, Default)			P_GET_STRUCT_OPTX(FLOAT, Name, Default)
#define P_GET_FLOAT_REF(Name)					P_GET_CLEAR_REF(FLOAT, Name, 0.f)
#define P_GET_BYTE(Name)						P_GET_STRUCT_OPTX(BYTE, Name, 0)
#define P_GET_BYTE_OPTX(Name, Default)			P_GET_STRUCT_OPTX(BYTE, Name, Default)
#define P_GET_BYTE_REF(Name)					P_GET_CLEAR_REF(BYTE, Name, 0)
#define P_GET_NAME(Name)						P_GET_STRUCT_OPTX(FName, Name, NAME_None)
#define P_GET_NAME_OPTX(Name, Default)			P_GET_STRUCT_OPTX(FName, Name, Default)
#define P_GET_NAME_REF(Name)					P_GET_CLEAR_REF(FName, Name, NAME_None)
#define P_GET_STR(Name)							P_GET_STRUCT(FString, Name)
#define P_GET_STR_OPTX(Name, Default)			FString Name(Default);			Stack.Step(Stack.Object, &Name);
#define P_GET_STR_REF(Name)						P_GET_STRUCT_REF(FString, Name)
#define P_GET_OBJECT(Class, Name)				Class* Name = NULL;				Stack.Step(Stack.Object, &Name);
#define P_GET_OBJECT_OPTX(Class, Name, Default)	Class* Name = Default;			Stack.Step(Stack.Object, &Name);
#define P_GET_OBJECT_REF(Class, Name)			Class* Name##T = NULL;			Class** Name = NextReference<Class*>(Stack, &Name##T);
#define P_GET_ARRAY_REF(Type, Name)				Type Name##T[256];				Type* Name = NextReference<Type>(Stack, Name##T);
#define P_GET_TARRAY_REF(Name, Type)			TArray<Type> Name##T;			TArray<Type>* Name = NextReference<TArray<Type> >(Stack, &Name##T);

#define P_GET_VECTOR(Name)						P_GET_STRUCT(FVector, Name)
#define P_GET_VECTOR_OPTX(Name, Default)		P_GET_STRUCT_OPTX(FVector, Name, Default)
#define P_GET_VECTOR_REF(Name)					P_GET_STRUCT_REF(FVector, Name)
#define P_GET_ROTATOR(Name)						P_GET_STRUCT(FRotator, Name)
#define P_GET_ROTATOR_OPTX(Name, Default)		P_GET_STRUCT_OPTX(FRotator, Name, Default)
#define P_GET_ROTATOR_REF(Name)					P_GET_STRUCT_REF(FRotator, Name)
#define P_GET_COLOR(Name)						P_GET_STRUCT(FColor, Name)
#define P_GET_COLOR_OPTX(Name, Default)			P_GET_STRUCT_OPTX(FColor, Name, Default)
#define P_GET_ACTOR(Name)						P_GET_OBJECT(AActor, Name)
#define P_GET_ACTOR_OPTX(Name, Default)			P_GET_OBJECT_OPTX(AActor, Name, Default)
#define P_GET_ACTOR_REF(Name)					P_GET_OBJECT_REF(AActor, Name)

// The length of an operand that can be left out.
#define P_GET_SKIP_OFFSET(Name)					checkSlow(*Stack.Code == EX_Skip); ++Stack.Code; const _WORD Name = Stack.Read<_WORD>();

#define P_FINISH								{ ++Stack.Code; Stack.StepDebugInfo(); }

/*-----------------------------------------------------------------------------
	Native functions for foreach.
-----------------------------------------------------------------------------*/

// Around what finds the next object: the loop of the script runs once for each time.
#define PRE_ITERATOR \
	INT wEndOffset = Stack.ReadWord(); \
	BYTE B = 0, Buffer[MAX_CONST_SIZE]; \
	appMemzero(Buffer, sizeof(FString)); \
	BYTE* StartCode = Stack.Code; \
	do {
#define POST_ITERATOR \
		while ((B = *Stack.Code) != EX_IteratorPop && B != EX_IteratorNext) \
		{ \
			if (GDebugger) \
				GDebugger->Statement(Stack); \
			Stack.Step(Stack.Object, Buffer); \
		} \
		++Stack.Code; \
		if (B == EX_IteratorNext) \
			Stack.Code = StartCode; \
	} while (B != EX_IteratorPop);
