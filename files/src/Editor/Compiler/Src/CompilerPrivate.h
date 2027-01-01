// The parts of the script compiler: tokens, types, trees of expressions and the code that comes out.
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#pragma once

#include <deque>
#include <map>
#include <string>
#include <vector>

#include "Engine.h"
#include "ScriptMachine.h"
#include "DebugCodes.h"
#include "ScriptCompiler.h"

// Runs the macros of a script. File is only for messages.
FString PreprocessScript(const FString& Text, const TCHAR* Package, const FString& File, FFeedbackContext* Warn);

// The name of a file without folders and ending.
FString GetFileTitle(const FString& Path);

// "Begin What" and "End What" at the start of a line of properties. Move Text behind it if it is there.
UBOOL ReadBegin(const TCHAR** Text, const TCHAR* What);
UBOOL ReadEnd(const TCHAR** Text, const TCHAR* What);

// Runs one line of #exec in the folder of the package.
void RunScriptExec(const TCHAR* Line, UPackage* Package, FFeedbackContext* Warn, FCompilerHost* Host);

// What stands behind "TEXTURE IMPORT" in a line. Returns whether there is a new texture.
UBOOL ImportScriptTexture(const TCHAR* Line, UPackage* Package, FFeedbackContext* Warn);

/*-----------------------------------------------------------------------------
	Tokens.
-----------------------------------------------------------------------------*/

enum EScriptToken
{
	TOK_End,
	TOK_Word,
	TOK_Symbol,
	TOK_Number,
	TOK_Name,			// 'Text'
	TOK_Text,			// "Text"
	TOK_Directive,		// #Text up to the end of the line.
};

struct FScriptToken
{
	EScriptToken	Kind;
	FString			Text;
	INT				Line;
	INT				Start, End;		// In the text of the class.

	UBOOL Is(const TCHAR* Symbol) const			{ return Kind == TOK_Symbol && !appStrcmp(*Text, Symbol); }
	UBOOL IsWord(const TCHAR* Word) const		{ return Kind == TOK_Word && !appStricmp(*Text, Word); }
};

enum { MAX_ARRAY_SIZE = 2048 };

typedef std::vector<FScriptToken> FTokenList;		// The last one is TOK_End.

// Throws a message, after it has set Line to where that is. The header ends behind the declaration of the class.
void TokenizeScript(const TCHAR* Text, FTokenList& Tokens, INT& Line, UBOOL OnlyHeader = 0);

/*-----------------------------------------------------------------------------
	Types.
-----------------------------------------------------------------------------*/

enum EScriptType
{
	TYPE_None,
	TYPE_Byte,
	TYPE_Int,
	TYPE_Bool,
	TYPE_Float,
	TYPE_Object,
	TYPE_Name,
	TYPE_Delegate,
	TYPE_Text,
	TYPE_Struct,

	// Structures with conversions of their own. A type is never one of these, see FScriptType::GetSpecial.
	TYPE_Vector,
	TYPE_Rotator,
	TYPE_Range,
};

// What happens to the value of a local variable, for the warnings.
enum EUse
{
	USE_None,
	USE_Write,
	USE_Look,			// Reads it where an unset value may be fine, as in conditions.
	USE_Read,
	USE_Change,			// Reads and writes.
};

struct FScriptType
{
	EScriptType	Kind;
	INT			Dim;			// 1 for single values, 0 for arrays that grow.
	DWORD		Flags;			// Those of properties. CPF_OutParm says that it is a variable.
	EUse		Use;
	UEnum*		Enum;			// Of a byte.
	UClass*		Class;			// Of an object, NULL for None.
	UClass*		MetaClass;		// If Class is that of classes.
	UStruct*	Struct;
	UFunction*	Function;		// Of a delegate.

	FScriptType(EScriptType InKind = TYPE_None, EUse InUse = USE_None)
		: Kind(InKind), Dim(1), Flags(0), Use(InUse), Enum(NULL), Class(NULL), MetaClass(NULL), Struct(NULL), Function(NULL) {}
	explicit FScriptType(UProperty* Property, EUse InUse = USE_None);

	static FScriptType Object(UClass* Class, UClass* MetaClass = NULL, EUse Use = USE_None);
	static FScriptType Structure(UStruct* Struct);
	static FScriptType Enumeration(UEnum* Enum);

	UBOOL IsBool() const { return Kind == TYPE_Bool && Dim == 1; }
	EScriptType GetSpecial() const;		// Vector, rotator and range apart from other structures.
	const TCHAR* GetName() const;		// As a part of the names of operators.
	INT GetPackageSize() const;			// With pointers of 4 bytes.

	// Whether a value of the other type fits without a conversion.
	UBOOL Accepts(const FScriptType& Other, UBOOL Exactly) const;
};

enum
{
	CONVERT_Automatic	= 0x100,
	CONVERT_Loses		= 0x200,	// A part of the value may be lost.
	CONVERT_Impossible	= 0xFF,
	CONVERT_CodeMask	= 0xFF,
};
DWORD FindConversion(const FScriptType& To, const FScriptType& From);
enum { COST_Impossible = MAXINT };
INT GetConversionCost(const FScriptType& To, const FScriptType& From);

UProperty* NewProperty(UObject* Outer, FName Name, DWORD ObjectFlags, const FScriptType& Type, FName Category);
void AppendProperty(UStruct* Struct, UProperty* Property);		// Behind the other variables.
FName GetDelegateVariable(const TCHAR* Function);

/*-----------------------------------------------------------------------------
	Values and code.
-----------------------------------------------------------------------------*/

// A value that is known already.
struct FScriptConstant
{
	FScriptType	Type;			// TYPE_None if there is none.
	INT			Int;			// Also bytes and bools.
	FLOAT		Float;
	FName		Name;
	FString		Text;
	UObject*	Object;
	FVector		Vector;
	FRotator	Rotator;
	FRange		Range;

	FScriptConstant() : Int(0), Float(0.f), Name(NAME_None), Object(NULL), Vector(0.f, 0.f, 0.f), Rotator(0, 0, 0), Range(0.f, 0.f) {}
	UBOOL IsSet() const								{ return Type.Kind != TYPE_None; }
	void SetInt(INT Value)							{ Type = FScriptType(TYPE_Int); Int = Value; }
	void SetByte(UEnum* Enum, INT Value)			{ Type = FScriptType::Enumeration(Enum); Int = Value; }
	void SetBool(UBOOL Value)						{ Type = FScriptType(TYPE_Bool); Int = Value; }
	void SetFloat(FLOAT Value)						{ Type = FScriptType(TYPE_Float); Float = Value; }
	void SetObject(UObject* Value);
	UBOOL GetInt(INT& Value) const;
	UBOOL GetFloat(FLOAT& Value) const;
	void ConvertTo(const FScriptType& Wanted);		// If that is easy, otherwise nothing changes.
};

// Instructions. Every place in them is relative to the start.
class FScriptCode
{
public:
	std::vector<BYTE> Bytes;

	INT Num() const									{ return (INT)Bytes.size(); }
	UBOOL IsEmpty() const							{ return Bytes.empty(); }
	void Op(INT Code)								{ Bytes.push_back((BYTE)Code); }
	void Word(INT Value)							{ _WORD W = (_WORD)Value; Raw(&W, sizeof(W)); }
	void Int(INT Value)								{ Raw(&Value, sizeof(Value)); }
	void Float(FLOAT Value)							{ Raw(&Value, sizeof(Value)); }
	void Name(FName Value)							{ Int(Value.GetIndex()); }
	void Object(UObject* Value)						{ Int(appPointerIndex(Value)); }
	void Add(const FScriptCode& Other)				{ Bytes.insert(Bytes.end(), Other.Bytes.begin(), Other.Bytes.end()); }
	void SetWord(INT Place, INT Value)				{ _WORD W = (_WORD)Value; appMemcpy(&Bytes[Place], &W, sizeof(W)); }
	void Constant(const FScriptConstant& Value);

private:
	void Raw(const void* Data, INT Size)			{ Bytes.insert(Bytes.end(), (const BYTE*)Data, (const BYTE*)Data + Size); }
};

/*-----------------------------------------------------------------------------
	Expressions.
-----------------------------------------------------------------------------*/

enum EScriptNode
{
	NODE_Constant,
	NODE_Self,
	NODE_Field,				// A name, maybe with parameters.
	NODE_Member,			// The same in the value of A.
	NODE_Element,			// A[B]
	NODE_Brackets,			// (A)
	NODE_Convert,			// Type(A)
	NODE_ClassCast,			// class<Name>(A)
	NODE_New,				// new(Parms) A
	NODE_ArrayCount,
	NODE_Prefix,
	NODE_Postfix,
	NODE_Binary,
	NODE_Choice,			// A ? B : C
};

enum EQualifier
{
	QUAL_None,
	QUAL_Default,
	QUAL_Static,
	QUAL_Const,
	QUAL_Global,
	QUAL_Super,				// With the name of a class or state, or without.
};

struct FScriptNode
{
	EScriptNode					Kind;
	INT							First, Next;	// Tokens: where it starts, and behind it. For operators First is the sign.
	FScriptConstant				Value;
	FString						Name;			// Of a field, type, class or operator.
	FString						SuperName;
	EQualifier					Qualifier;
	UBOOL						IsCall;
	UBOOL						MayBeVariable;	// In spite of that: "new Object.Variable()".
	std::vector<FScriptNode*>	Parms;			// NULL for those left out.
	FScriptNode					*A, *B, *C;

	FScriptNode() : Kind(NODE_Constant), First(0), Next(0), Qualifier(QUAL_None), IsCall(0), MayBeVariable(0), A(NULL), B(NULL), C(NULL) {}
};

// What the code of an expression gives.
struct FScriptValue
{
	FScriptType		Type;
	FScriptCode		Code;
	UBOOL			IsConstant;
	FScriptConstant	Constant;
	UProperty*		Variable;		// If it is nothing but this.

	FScriptValue() : IsConstant(0), Variable(NULL) {}
};

/*-----------------------------------------------------------------------------
	The compiler of one class.
-----------------------------------------------------------------------------*/

class FScriptBuild;

class FClassCompiler : public FContextSupplier
{
public:
	UClass* const		Class;
	UBOOL				InDefaults;			// For messages.

	FClassCompiler(FScriptBuild& InBuild, UClass* InClass);
	FString GetContext();

	// The first pass makes the members and throws a message if it can't, see GetLine. The second one makes the code.
	void Declare();
	UBOOL GenerateCode();
	INT GetLine() const						{ return ErrorLine; }
	INT GetLineCount() const				{ return Tokens.empty() ? 0 : Tokens.back().Line; }

private:
	// A block of statements, from the innermost one to that of the function or state.
	enum EBlock { BLOCK_Body, BLOCK_If, BLOCK_Loop, BLOCK_For, BLOCK_Switch, BLOCK_ForEach };
	struct FBlock
	{
		EBlock				Kind;
		FBlock*				Outer;
		std::vector<INT>	Breaks, Continues;		// Jumps with a place that is not known yet.

		// Labels belong to the body, but nobody jumps into or out of a foreach.
		struct FLabel	{ FName Name; INT Place; };
		struct FGoto	{ FName Name; INT Place; INT Line; };
		std::vector<FLabel>	Labels;
		std::vector<FGoto>	Gotos;

		FBlock(EBlock InKind, FBlock* InOuter) : Kind(InKind), Outer(InOuter) {}
	};
	struct FLocal
	{
		INT		Line, FirstRead, FirstWrite;
		UBOOL	IsUsed, IsRead, IsWritten, IsReadUnset;
	};
	struct FParameter { FString Name; FScriptType Type; DWORD ObjectFlags; };
	struct FOperator
	{
		INT						Precedence, Operands;
		UBOOL					ChangesLeft;
		std::vector<UFunction*>	Functions;
		FOperator() : Precedence(0), Operands(0), ChangesLeft(0) {}
	};

	FScriptBuild&			Build;
	FFeedbackContext* const	Warn;
	FTokenList				Tokens;
	INT						Pos;				// The next token.
	INT						ErrorLine;
	std::map<UStruct*, INT>	BodyStarts;			// First token of the code of functions, states and of the replication (the class).
	std::map<UProperty*, INT> LocalLines;
	UBOOL					HasFunctions;		// No more variables of the class then.

	// Of the function, state or class whose code is made.
	UStruct*				Node;
	UFunction*				Function;
	UState*					State;
	FScriptCode				Code;
	FBlock*					Block;
	std::map<UProperty*, FLocal> Locals;
	std::deque<FScriptNode>	Nodes;
	std::map<std::pair<INT, UBOOL>, FOperator> Operators;	// By name, and whether they stand in front.
	UBOOL					HasReturnValue;		// There is a return with a value.
	UBOOL					HasEffect;			// The expression does something,
	UProperty*				EffectResult;		// and this is what the function gives.
	UBOOL					WantsIterator;		// The expression is that of a foreach.
	INT						SkipMarks;			// Of the debugger.

	// Tokens: ScriptReader.cpp.
	const FScriptToken& Peek(INT Ahead = 0) const;
	const FScriptToken& Next();
	UBOOL Match(const TCHAR* Symbol);
	UBOOL MatchWord(const TCHAR* Word);
	void Require(const TCHAR* Symbol, const TCHAR* Where);
	FString RequireWord(const TCHAR* What);
	void SkipBlock(const TCHAR* What);			// Up to the closing brace.
	void SkipDirective();
	UBOOL ReadNumber(FScriptConstant& Value);	// With its sign.
	INT RequireInt(const TCHAR* What);
	FLOAT RequireFloat(const TCHAR* What);
	UBOOL ReadConstant(FScriptConstant& Value);	// Everything that is one without a look at variables.
	UBOOL ReadConstantText(const FString& Text, const FScriptType& Wanted, FScriptConstant& Value);

	// Members: Declarations.cpp.
	void DeclareHeader();
	void DeclareModifiers();
	UBOOL DeclareMember(UState* Owner);
	void DeclareVariables(UStruct* Owner, UBOOL IsLocal);
	void DeclareFunction(UState* Owner);
	std::vector<FParameter> ReadDeclaredParameters(UState* Owner);
	void DeclareParameters(UFunction* NewFunction, const std::vector<FParameter>& Parms, UBOOL IsOperator);
	void DeclareState();
	void DeclareIgnores(UState* Owner);
	void DeclareReplication();
	UEnum* DeclareEnum(UStruct* Owner);
	UStruct* DeclareStruct(UStruct* Owner);
	void DeclareConst(UStruct* Owner);
	void FindOverridden(UFunction* NewFunction, UState* Owner, INT NameToken, const TCHAR* Kind);
	UBOOL IgnoreFunction(UState* Owner, FName Name);
	void WarnUnlessSimulated(UStruct* Struct, const TCHAR* Kind, UBOOL IsSimulated, UStruct* Super);
	void FinishClass(INT NativeSize);
	void FinishStruct(UStruct* Struct, INT TextPos, INT Line);
	DWORD ReadTypeFlags(DWORD& ObjectFlags);
	FScriptType ReadType(UStruct* Scope, DWORD& ObjectFlags, DWORD Forbidden, const TCHAR* What);
	FString ReadName(UStruct* Scope, FScriptType& Type, const TCHAR* What);		// With the size of an array.
	UProperty* AddVariable(UStruct* Owner, const FString& Name, const FScriptType& Type, DWORD ObjectFlags, const TCHAR* What, FName Category);
	UClass* ReadClassName(const TCHAR* What);
	UClass* FindClass(const TCHAR* Name);
	UField* FindField(UStruct* Scope, const TCHAR* Name, UClass* Kind = NULL);
	void CheckNewName(UStruct* Owner, const FString& Name, const TCHAR* What);
	void WarnAboutObscured(UStruct* Owner, const FString& Name, UBOOL IsVariable = 0);

	// Trees: ExpressionTrees.cpp.
	enum { PRECEDENCE_All = MAXINT };
	FScriptNode* NewNode(EScriptNode Kind, INT First);
	FScriptNode* ReadExpression(INT Precedence = PRECEDENCE_All);		// NULL if there is none.
	FScriptNode* ReadOperand();
	FScriptNode* ReadMembers(FScriptNode* Tree);
	void ReadField(FScriptNode* Tree);
	void ReadParameters(FScriptNode* Tree);
	const FOperator* FindOperator(const FScriptToken& Token, UBOOL IsPrefix);

	// Code of trees: ExpressionCode.cpp. Begin is what the first operand should be, Hint knows enumerations for it.
	// Generate returns 1, 0 if there is no value, and -1 if the type is wrong. It throws a message about that if Where is set.
	INT Generate(FScriptNode* Tree, const FScriptType& Wanted, const TCHAR* Where, FScriptValue* Result, FScriptCode& Out);
	INT Fit(FScriptValue& Value, const FScriptType& Wanted, const TCHAR* Where);
	void GenerateNode(FScriptNode* Tree, FScriptType& Begin, const FScriptType& Hint, FScriptValue& Value);
	void GenerateWord(FScriptNode* Tree, FScriptType& Begin, const FScriptType& Hint, FScriptValue& Value);
	UBOOL GenerateField(FScriptNode* Tree, UStruct* Scope, FScriptType& Begin, FScriptValue& Value, UBOOL IsSelf, UBOOL IsConcrete);
	void GenerateVariable(FScriptNode* Tree, UProperty* Property, UStruct* Scope, FScriptType& Begin, FScriptValue& Value, UBOOL IsDefault, UBOOL IsConcrete);
	void GenerateDelegate(FScriptNode* Tree, UField* Field, const FScriptType& Begin, FScriptValue& Value);
	void GenerateCall(FScriptNode* Tree, UFunction* Called, FScriptType& Begin, FScriptValue& Value, UBOOL IsStaticCall, UBOOL IsConcrete, UBOOL IsForced, UBOOL IsGlobal);
	UBOOL GenerateClassCast(FScriptNode* Tree, FScriptValue& Value);
	void GenerateConversion(FScriptNode* Tree, FScriptValue& Value);
	void GenerateNew(FScriptNode* Tree, FScriptValue& Value);
	void GenerateMember(FScriptNode* Tree, FScriptType& Begin, FScriptValue& Value);
	void GenerateArrayCall(FScriptNode* Tree, FScriptValue& Value);
	void GenerateElement(FScriptNode* Tree, FScriptValue& Value);
	void GenerateOperator(FScriptNode* Tree, FScriptType& Begin, const FScriptType& Hint, FScriptValue& Value, FScriptNode** Choice = NULL);
	void GenerateChoice(FScriptNode* Tree, FScriptType& Begin, const FScriptType& Hint, FScriptValue& Value);
	void FinishChoice(FScriptNode* Tree, const FScriptType& Hint, FScriptValue& Value);
	void WriteCall(UFunction* Called, UBOOL IsForced, UBOOL IsGlobal, FScriptCode& Out);
	void WriteConversion(FScriptValue& Value, DWORD Conversion);
	void WriteSize(INT Size, const TCHAR* What, FScriptCode& Out);
	void WriteOuter(FScriptValue& Value);		// Puts "Outer." in front.
	void WriteContext(INT Op, const FScriptCode& Object, FScriptValue& Member);
	void SetConstant(FScriptValue& Value, const FScriptConstant& Constant, const FScriptType& Wanted);
	UBOOL IsStatic() const;
	UEnum* FindEnum(const FScriptNode* Tree);
	UField* FindFieldOrOuter(UStruct* Scope, const TCHAR* Name, UClass* Kind, UBOOL& IsOuter);
	UStruct* FindSuperScope(const FScriptNode* Tree, UStruct* Scope);
	void CheckAccess(UFunction* Called);
	void CheckAccess(UProperty* Property);
	void NoteUse(UProperty* Property, FScriptNode* Tree, FScriptType& Begin, const FScriptType& Type);
	void NoteLine(const FScriptNode* Tree)		{ ErrorLine = Tokens[Tree->First].Line; }

	// Statements: StatementCode.cpp.
	void GenerateMembers(UStruct* Owner);
	void GenerateGuarded(UStruct* Struct);
	void GenerateReplication();
	void GenerateBody(UStruct* Struct);
	void GenerateStatement();
	void GenerateBlock();				// One statement, or several in braces.
	void GenerateIf();
	void GenerateSwitch();
	void GenerateWhile();
	void GenerateDo();
	void GenerateFor();
	void GenerateForEach();
	void GenerateReturn();
	void GenerateBreak();
	void GenerateContinue();
	void GenerateGoto();
	void GenerateLabel();
	void GenerateAssert();
	void GenerateStop();
	void ReadEffect(FScriptNode*& Left, FScriptNode*& Right);
	void GenerateEffect(FScriptNode* Left, FScriptNode* Right, EUse RightUse, FScriptCode& Out);
	UBOOL IsStateCode() const;
	FBlock* FindLabelBlock();
	FScriptNode* RequireExpression(const TCHAR* What);
	void GenerateCondition(const TCHAR* What, EUse Use = USE_Look);
	INT WriteJump(INT Op);				// Returns where the place is missing.
	void WriteJump(INT Op, INT Place);
	void SetJumps(const std::vector<INT>& Jumps, INT Place);
	void FinishLabels(FBlock& Body);
	void WriteLine(FScriptCode& Out);
	void WriteMark(BYTE Mark, FScriptCode& Out);
	void NoteStatement(INT Line);
	void WarnAboutLocals();
	void WarnAt(INT Line, const TCHAR* Format, UProperty* Property);
};

/*-----------------------------------------------------------------------------
	All classes together.
-----------------------------------------------------------------------------*/

class FScriptBuild
{
public:
	const FCompileOptions&	Options;
	FFeedbackContext* const	Warn;
	INT						Lines, Errors;

	FScriptBuild(const FCompileOptions& InOptions, FFeedbackContext* InWarn);
	~FScriptBuild();
	UBOOL Run();

	// Declares a class that another one needs, if it is not done or on its way.
	void Need(UClass* Class);
	void Report(UClass* Class, INT Line, const TCHAR* Message);

private:
	enum EProgress { PROGRESS_None, PROGRESS_Waiting, PROGRESS_Busy };
	struct FWork
	{
		FClassCompiler*	Compiler;		// NULL if there is no source.
		EProgress		Declaration, Code, Defaults;
	};
	class FScope;						// Messages and files are those of a class for a while.

	std::vector<UClass*>		Classes;
	std::map<UClass*, FWork>	Work;
	FClassCompiler*				Current;

	void FindClasses();
	void FindChanges();
	void ExportDefaults(UClass* Class);
	void Declare(UClass* Class);
	void Generate(UClass* Class);
	void ImportDefaults(UClass* Class);
	void MarkFullDefaults();
	void AddResult(const FString& Text);
};
