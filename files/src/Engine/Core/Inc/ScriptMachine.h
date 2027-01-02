// The instructions of script, and where the machine that runs them stands.
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#pragma once

class UStruct;
class UState;
class UProperty;

#define RESULT_DECL void* const Result		// Where an instruction leaves its value, NULL when only the place of a variable is wanted.

enum { MAX_STRING_CONST_SIZE = 1024 };		// Of a text in a script, with the zero at its end.
enum { MAX_CONST_SIZE = 1024 };				// Room for the value of a statement that nobody asks for.

// The end of a native function: says in the message about a crash where the script was.
#define unguardexec			unguardf((TEXT("(%s @ %s : %04X)"), Stack.Object->GetFullName(), Stack.Node->GetFullName(), Stack.Position()))
#define unguardexecSlow		unguardfSlow((TEXT("(%s @ %s : %04X)"), Stack.Object->GetFullName(), Stack.Node->GetFullName(), Stack.Position()))

/*-----------------------------------------------------------------------------
	What packages hold.
-----------------------------------------------------------------------------*/

enum EStateFlags
{
	STATE_Editable			= 0x00000001,
	STATE_Auto				= 0x00000002,	// Objects start in it.
	STATE_Simulated			= 0x00000004,	// Runs on clients.
};

enum EFunctionFlags
{
	FUNC_Final				= 0x00000001,
	FUNC_Defined			= 0x00000002,	// Has a body.
	FUNC_Iterator			= 0x00000004,	// For foreach.
	FUNC_Latent				= 0x00000008,	// Takes time, so only the code of states can call it.
	FUNC_PreOperator		= 0x00000010,	// Stands before its only operand.
	FUNC_Singular			= 0x00000020,	// Does nothing while it runs already.
	FUNC_Net				= 0x00000040,	// Can run on the other side,
	FUNC_NetReliable		= 0x00000080,	// and the call is repeated until it arrives.
	FUNC_Simulated			= 0x00000100,	// Runs on clients.
	FUNC_Exec				= 0x00000200,	// Is a command of the console.
	FUNC_Native				= 0x00000400,	// Is C++.
	FUNC_Event				= 0x00000800,	// Is called by C++.
	FUNC_Operator			= 0x00001000,
	FUNC_Static				= 0x00002000,
	FUNC_NoExport			= 0x00004000,	// Is left out of the headers for C++.
	FUNC_Const				= 0x00008000,
	FUNC_Invariant			= 0x00010000,	// Gives the same for the same parameters.
	FUNC_Public				= 0x00020000,
	FUNC_Private			= 0x00040000,
	FUNC_Protected			= 0x00080000,
	FUNC_Delegate			= 0x00100000,
	FUNC_DebugOnly			= 0x00200000,
	FUNC_Multicast			= 0x00400000,	// Runs on all clients.
	FUNC_HasOutParms		= 0x00800000,

	// What functions of derived classes take over, what has to be the same in them, and what is about the net.
	FUNC_FuncInherit		= FUNC_Exec | FUNC_Event,
	FUNC_FuncOverrideMatch	= FUNC_Exec | FUNC_Final | FUNC_Latent | FUNC_PreOperator | FUNC_Iterator | FUNC_Static | FUNC_Public | FUNC_Protected,
	FUNC_NetFuncFlags		= FUNC_Net | FUNC_NetReliable,
};

// The first byte of each instruction.
enum EExprToken
{
	// Variables.
	EX_LocalVariable		= 0x00,
	EX_InstanceVariable		= 0x01,
	EX_DefaultVariable		= 0x02,
	EX_LocalOutVariable		= 0x49,		// A parameter that belongs to the caller.
	EX_BoolVariable			= 0x2D,		// Before the instruction for a variable that is one bit.
	EX_StructMember			= 0x36,
	EX_ArrayElement			= 0x1A,
	EX_NativeParm			= 0x29,

	// Arrays that grow.
	EX_DynArrayElement		= 0x10,
	EX_DynArrayLength		= 0x37,
	EX_DynArrayInsert		= 0x40,
	EX_DynArrayRemove		= 0x41,
	EX_DynArrayShuffle		= 0x46,
	EX_DynArrayAppendArray	= 0x50,

	// The way through the code.
	EX_Return				= 0x04,
	EX_Switch				= 0x05,
	EX_Jump					= 0x06,
	EX_JumpIfNot			= 0x07,
	EX_Stop					= 0x08,
	EX_Assert				= 0x09,
	EX_Case					= 0x0A,
	EX_Nothing				= 0x0B,
	EX_LabelTable			= 0x0C,
	EX_GotoLabel			= 0x0D,
	EX_Skip					= 0x18,		// Before an operand that is not always needed: its length.
	EX_Conditional			= 0x47,
	EX_Iterator				= 0x2F,
	EX_IteratorPop			= 0x30,
	EX_IteratorNext			= 0x31,

	// Assignments.
	EX_Let					= 0x0F,
	EX_LetBool				= 0x14,
	EX_LetDelegate			= 0x45,

	// Objects.
	EX_Self					= 0x17,
	EX_Context				= 0x19,		// Something of another object.
	EX_ClassContext			= 0x12,		// Something of the defaults of a class.
	EX_New					= 0x11,
	EX_DynamicCast			= 0x2E,
	EX_MetaCast				= 0x13,

	// Calls.
	EX_VirtualFunction		= 0x1B,		// By name.
	EX_FinalFunction		= 0x1C,
	EX_GlobalFunction		= 0x38,		// By name, without the functions of the state.
	EX_DelegateFunction		= 0x43,
	EX_FinalDelegate		= 0x48,
	EX_DelegateProperty		= 0x44,
	EX_EndFunctionParms		= 0x16,
	EX_DestroyReturnValue	= 0x0E,		// Before a call whose value nobody wants.

	// Values.
	EX_IntConst				= 0x1D,
	EX_FloatConst			= 0x1E,
	EX_StringConst			= 0x1F,
	EX_ObjectConst			= 0x20,
	EX_NameConst			= 0x21,
	EX_RotationConst		= 0x22,
	EX_VectorConst			= 0x23,
	EX_ByteConst			= 0x24,
	EX_IntZero				= 0x25,
	EX_IntOne				= 0x26,
	EX_True					= 0x27,
	EX_False				= 0x28,
	EX_NoObject				= 0x2A,
	EX_IntConstByte			= 0x2C,		// A small number.
	EX_UnicodeStringConst	= 0x34,
	EX_RangeConst			= 0x35,

	EX_StructCmpEq			= 0x32,
	EX_StructCmpNe			= 0x33,
	EX_PrimitiveCast		= 0x39,		// One of ECastToken follows.

	// For debuggers.
	EX_LineNumber			= 0x15,
	EX_DebugInfo			= 0x42,

	// Native functions by their number: from EX_FirstNative on in one byte, the others in two.
	EX_ExtendedNative		= 0x60,
	EX_FirstNative			= 0x70,
	EX_Max					= 0x1000,
};

enum ECastToken
{
	CST_RotatorToVector		= 0x39,
	CST_ByteToInt			= 0x3A,
	CST_ByteToBool			= 0x3B,
	CST_ByteToFloat			= 0x3C,
	CST_IntToByte			= 0x3D,
	CST_IntToBool			= 0x3E,
	CST_IntToFloat			= 0x3F,
	CST_BoolToByte			= 0x40,
	CST_BoolToInt			= 0x41,
	CST_BoolToFloat			= 0x42,
	CST_FloatToByte			= 0x43,
	CST_FloatToInt			= 0x44,
	CST_FloatToBool			= 0x45,
	CST_ObjectToBool		= 0x47,
	CST_NameToBool			= 0x48,
	CST_StringToByte		= 0x49,
	CST_StringToInt			= 0x4A,
	CST_StringToBool		= 0x4B,
	CST_StringToFloat		= 0x4C,
	CST_StringToVector		= 0x4D,
	CST_StringToRotator		= 0x4E,
	CST_VectorToBool		= 0x4F,
	CST_VectorToRotator		= 0x50,
	CST_RotatorToBool		= 0x51,
	CST_ByteToString		= 0x52,
	CST_IntToString			= 0x53,
	CST_BoolToString		= 0x54,
	CST_FloatToString		= 0x55,
	CST_ObjectToString		= 0x56,
	CST_NameToString		= 0x57,
	CST_VectorToString		= 0x58,
	CST_RotatorToString		= 0x59,
	CST_StringToName		= 0x5A,
	CST_RangeToString		= 0x5B,
	CST_Max					= 0xFF,
};

// Native functions that look whether something that takes time is over.
enum EPollSlowFuncs
{
	EPOLL_FinishInterpolation	= 302,
	EPOLL_Sleep					= 384,
	EPOLL_FinishAnim			= 385,
};

enum ERuntimeUCFlags
{
	RUC_ArrayLengthSet		= 0x01,		// The variable of an assignment is the length of an array.
};

// Gives the address of an element beyond a fixed array that a script reads, or NULL.
CORE_API extern BYTE* (*GArrayOverflow)(UProperty* Property, INT Index);

/*-----------------------------------------------------------------------------
	The machine.
-----------------------------------------------------------------------------*/

// Where a parameter is that belongs to the caller.
struct FOutParmRec
{
	UProperty*		Property;
	BYTE*			PropAddr;
	FOutParmRec*	NextOutParm;
};

// A function that runs. As a log it takes warnings and adds where the script is.
struct CORE_API FFrame : public FOutputDevice
{
	UStruct*		Node;				// Whose code it is,
	UObject*		Object;				// and for which object it runs.
	BYTE*			Code;				// The next instruction, NULL when there is none.
	BYTE*			Locals;				// Parameters and variables of the function.
	FFrame*			PrevFrame;			// The caller.
	FOutParmRec*	OutParms;

	FFrame(UObject* InObject);
	FFrame(UObject* InObject, UStruct* InNode, INT Position, void* InLocals, FFrame* InPrevFrame = NULL);

	void Serialize(const TCHAR* Text, enum EName Event);

	UBOOL HasCode() const;
	INT Position() const;				// Of Code in the code of Node.

	void Step(UObject* Context, RESULT_DECL);		// Runs an instruction with all it needs, for a variable of Context.
	void StepDebugInfo();							// If one of these comes next.

	// Operands. They stand where the instruction before has ended.
	template <class T> T Read()
	{
		T Value;
		memcpy(&Value, Code, sizeof(T));
		Code += sizeof(T);
		return Value;
	}
	INT ReadInt()						{ return Read<INT>(); }
	INT ReadWord()						{ return Read<_WORD>(); }
	FLOAT ReadFloat()					{ return Read<FLOAT>(); }
	FName ReadName();
	UObject* ReadObject();
	UObject* PeekObject(INT Offset = 0) const;		// Leaves it for others.
};

// The code of a state. It goes on over many frames of the game.
struct CORE_API FStateFrame : public FFrame
{
	UState*			StateNode;
	QWORD			ProbeMask;			// Which of the events with a low name number the object wants.
	_WORD			LatentAction;		// The number of a native function that is not over, or 0.

	FStateFrame(UObject* InObject);
	const TCHAR* Describe();
};

// A list that lives on the stack of a function for foreach.
struct FIteratorList
{
	FIteratorList* Next;

	FIteratorList() {}
	FIteratorList(FIteratorList* InNext) : Next(InNext) {}
	FIteratorList* GetNext()			{ return Next; }
};
