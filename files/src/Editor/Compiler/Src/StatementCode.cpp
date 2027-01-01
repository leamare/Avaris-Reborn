// The second pass over a class: conditions of the replication, and the code of functions and states.
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "CompilerPrivate.h"

/*-----------------------------------------------------------------------------
	The class.
-----------------------------------------------------------------------------*/

static void ClearReplication(UStruct* Struct)
{
	for (UField* Field = Struct->Children; Field; Field = Field->Next)
	{
		if (UFunction* const Function = Cast<UFunction>(Field))
		{
			Function->FunctionFlags &= ~FUNC_NetFuncFlags;
			Function->RepOffset = MAXWORD;
		}
		else if (UState* const State = Cast<UState>(Field))
			ClearReplication(State);
	}
}

static void SetScript(UStruct* Struct, const FScriptCode& Code)
{
	if (Code.Num() > 65534)
		appThrowf(TEXT("Code space for %s overflowed by %i bytes"), Struct->GetName(), Code.Num() - 65534);
	Struct->Script.Empty(Code.Num());
	if (Code.Num())
	{
		Struct->Script.Add(Code.Num());
		appMemcpy(&Struct->Script(0), &Code.Bytes[0], Code.Num());
	}
}

// Returns whether all of it went well. Errors in one function do not keep the others from being looked at.
UBOOL FClassCompiler::GenerateCode()
{
	const INT OldErrors = Build.Errors;
	SkipMarks = 0;
	Operators.clear();
	Class->Script.Empty();
	Class->FuncMap.Empty();
	for (TFieldIterator<UProperty, CLASS_IsAUProperty> It(Class); It && It.GetStruct() == Class; ++It)
	{
		It->PropertyFlags &= ~CPF_Net;
		It->RepOffset = MAXWORD;
	}
	ClearReplication(Class);
	GenerateGuarded(Class);
	GenerateMembers(Class);
	return Build.Errors == OldErrors;
}

void FClassCompiler::GenerateMembers(UStruct* Owner)
{
	for (UField* Field = Owner->Children; Field; Field = Field->Next)
		if (Field->IsA(UState::StaticClass()) || Field->IsA(UFunction::StaticClass()))
		{
			if (Field->IsA(UState::StaticClass()))
				GenerateMembers((UState*)Field);
			GenerateGuarded((UStruct*)Field);
		}
}

void FClassCompiler::GenerateGuarded(UStruct* Struct)
{
	Node = Struct;
	Function = Cast<UFunction>(Struct);
	State = Function ? NULL : Struct == Class ? NULL : Cast<UState>(Struct);
	Code = FScriptCode();
	Block = NULL;
	WantsIterator = HasReturnValue = 0;
	Locals.clear();
	Nodes.clear();
	try
	{
		if (Struct == Class)
			GenerateReplication();
		else
			GenerateBody(Struct);
		SetScript(Struct, Code);
	}
	catch (const TCHAR* Message)
	{
		Build.Report(Class, ErrorLine, Message);
	}
}

void FClassCompiler::GenerateReplication()
{
	const std::map<UStruct*, INT>::iterator Start = BodyStarts.find(Class);
	if (Start == BodyStarts.end())
		return;
	Pos = Start->second;
	while (!Match(TEXT("}")))
	{
		DWORD FunctionFlags = FUNC_Net;
		if (MatchWord(TEXT("reliable")))
			FunctionFlags |= FUNC_NetReliable;
		else if (!MatchWord(TEXT("unreliable")))
		{
			Next();
			appThrowf(TEXT("Missing 'Reliable' or 'Unreliable'"));
		}
		if (MatchWord(TEXT("toall")))
			FunctionFlags |= FUNC_Multicast;
		if (!MatchWord(TEXT("if")))
			appThrowf(TEXT("Missing 'if' in the replication"));

		const INT Condition = Code.Num();
		GenerateCondition(TEXT("a condition of the replication"));
		do
		{
			const FString Text = RequireWord(TEXT("the name of a variable or function"));
			const FName Name(*Text, FNAME_Find);
			UField* Field = Name != NAME_None ? Class->Children : NULL;
			while (Field && (Field->GetFName() != Name || !(Field->IsA(UProperty::StaticClass()) || Field->IsA(UFunction::StaticClass()))))
				Field = Field->Next;
			if (!Field)
				appThrowf(TEXT("Bad variable or function '%s' in replication definition"), *Text);
			if (UProperty* const Property = Cast<UProperty>(Field))
			{
				if (Property->PropertyFlags & CPF_Net)
					appThrowf(TEXT("Variable '%s' already has a replication definition"), *Text);
				Property->PropertyFlags |= CPF_Net;
				Property->RepOffset = Condition;
				continue;
			}
			UFunction* const Replicated = (UFunction*)Field;
			if (Replicated->GetSuperFunction())
				appThrowf(TEXT("Function '%s' is defined in base class '%s'"), *Text, Replicated->GetSuperFunction()->GetOwnerClass()->GetName());
			if (Replicated->FunctionFlags & FUNC_Net)
				appThrowf(TEXT("Function '%s' already has a replication definition"), *Text);
			if (Replicated->FunctionFlags & FUNC_Native && Replicated->FunctionFlags & FUNC_Final)
				appThrowf(TEXT("Native final functions may not be replicated"));
			Replicated->FunctionFlags |= FunctionFlags;
			Replicated->RepOffset = Condition;
		}
		while (Match(TEXT(",")));
		Require(TEXT(";"), TEXT("the replication"));
	}
}

/*-----------------------------------------------------------------------------
	Functions and states.
-----------------------------------------------------------------------------*/

void FClassCompiler::GenerateBody(UStruct* Struct)
{
	const std::map<UStruct*, INT>::iterator Start = BodyStarts.find(Struct);
	ErrorLine = Struct->Line;
	FBlock Body(BLOCK_Body, NULL);
	Block = &Body;
	for (Pos = 0; Pos < (INT)Tokens.size() && Tokens[Pos].End <= Struct->TextPos; )
		++Pos;

	if (Function)
	{
		// Final functions in C++ are never looked for by their name, unless C++ calls them itself.
		const DWORD Flags = Function->FunctionFlags;
		if ((Flags & (FUNC_Native | FUNC_Final)) != (FUNC_Native | FUNC_Final) || Flags & FUNC_Event)
			CastChecked<UState>(Function->GetOuter())->FuncMap.Set(Function->GetFName(), Function);
		if (Function->GetSuperFunction())
			Function->FunctionFlags = (Flags & ~FUNC_NetFuncFlags) | (Function->GetSuperFunction()->FunctionFlags & FUNC_NetFuncFlags);
		if (Flags & FUNC_Native)
		{
			for (TFieldIterator<UProperty, CLASS_IsAUProperty> It(Function); It && (It->PropertyFlags & (CPF_Parm | CPF_ReturnParm)) == CPF_Parm; ++It)
			{
				Code.Op(EX_NativeParm);
				Code.Object(*It);
			}
			Code.Op(EX_Nothing);
			return;
		}
		for (TFieldIterator<UProperty, CLASS_IsAUProperty> It(Function); It; ++It)
			if (!(It->PropertyFlags & CPF_Parm))
			{
				FLocal Local;
				appMemzero(&Local, sizeof(Local));
				Local.Line = LocalLines[*It];
				Locals[*It] = Local;
			}
		WriteMark(DI_NewStack, Code);
	}

	if (Start != BodyStarts.end())
	{
		Pos = Start->second;
		while (!Match(TEXT("}")))
			GenerateStatement();
		NoteStatement(Tokens[Pos - 1].Line);
	}
	if (Function)
	{
		WriteMark(DI_ReturnNothing, Code);
		Code.Op(EX_Return);
		Code.Op(EX_Nothing);
		WriteMark(DI_PrevStack, Code);
		WarnAboutLocals();
		if (Function->FunctionFlags & FUNC_Defined && Function->GetReturnProperty() && !HasReturnValue)
			Warn->Logf(NAME_Warning, TEXT("%s: Missing return value"), Function->GetName());
	}
	else
	{
		WriteMark(DI_PrevStack, Code);
		Code.Op(EX_Stop);
	}
	FinishLabels(Body);
	if (State && !Body.Labels.empty())
	{
		// The numbers in the table have to lie at multiples of four.
		while ((Code.Num() & 3) != 3)
			Code.Op(EX_Nothing);
		Code.Op(EX_LabelTable);
		State->LabelTableOffset = Code.Num();
		for (size_t i = Body.Labels.size(); i-- > 0; )
		{
			Code.Name(Body.Labels[i].Name);
			Code.Int(Body.Labels[i].Place);
		}
		Code.Name(NAME_None);
		Code.Int(MAXWORD);
	}
	Block = NULL;
}

void FClassCompiler::WarnAt(INT Line, const TCHAR* Format, UProperty* Property)
{
	const INT OldLine = ErrorLine;
	ErrorLine = Line;
	Warn->Logf(NAME_Warning, Format, Property->GetName());
	ErrorLine = OldLine;
}

void FClassCompiler::WarnAboutLocals()
{
	for (TFieldIterator<UProperty, CLASS_IsAUProperty> It(Function); It; ++It)
	{
		const std::map<UProperty*, FLocal>::iterator Found = Locals.find(*It);
		if (Found == Locals.end())
			continue;
		const FLocal& Local = Found->second;
		if (!Local.IsUsed)
		{
			WarnAt(Local.Line, TEXT("'%s' : unreferenced local variable"), *It);
			continue;
		}
		if (Local.IsReadUnset)
			WarnAt(Local.FirstRead, TEXT("'%s' : local variable used before assigned a value"), *It);
		else if (!Local.IsWritten)
			WarnAt(Local.FirstRead, TEXT("'%s' : local variable never assigned a value"), *It);
		if (!Local.IsRead)
			WarnAt(Local.FirstWrite, TEXT("'%s' : unused local variable"), *It);
	}
}

/*-----------------------------------------------------------------------------
	Jumps, labels and marks.
-----------------------------------------------------------------------------*/

INT FClassCompiler::WriteJump(INT Op)
{
	Code.Op(Op);
	Code.Word(0);
	return Code.Num() - sizeof(_WORD);
}

void FClassCompiler::WriteJump(INT Op, INT Place)
{
	Code.Op(Op);
	Code.Word(Place);
}

void FClassCompiler::SetJumps(const std::vector<INT>& Jumps, INT Place)
{
	for (size_t i = 0; i < Jumps.size(); ++i)
		Code.SetWord(Jumps[i], Place);
}

void FClassCompiler::FinishLabels(FBlock& Body)
{
	for (size_t i = 0; i < Body.Gotos.size(); ++i)
	{
		size_t Label = 0;
		while (Label < Body.Labels.size() && Body.Labels[Label].Name != Body.Gotos[i].Name)
			++Label;
		if (Label == Body.Labels.size())
		{
			ErrorLine = Body.Gotos[i].Line;
			appThrowf(TEXT("Label '%s' not found in this block of code"), *Body.Gotos[i].Name);
		}
		Code.SetWord(Body.Gotos[i].Place, Body.Labels[Label].Place);
	}
}

// Tells where a statement starts.
void FClassCompiler::NoteStatement(INT Line)
{
	if (Build.Options.Host)
		Build.Options.Host->Statement(Node, Code.Num(), Line);
}

// Numbers of lines for messages of the running script.
void FClassCompiler::WriteLine(FScriptCode& Out)
{
	if (!Build.Options.LineNumbers)
		return;
	Out.Op(EX_LineNumber);
	Out.Word(ErrorLine);
}

void FClassCompiler::WriteMark(BYTE Mark, FScriptCode& Out)
{
	enum { MARK_Version = 100 };
	if (SkipMarks > 0)
	{
		--SkipMarks;
		return;
	}
	if (!Build.Options.DebugInfo)
		return;
	Out.Op(EX_DebugInfo);
	Out.Int(MARK_Version);
	Out.Int(ErrorLine);
	Out.Int(Pos > 0 ? Tokens[Pos - 1].End : 0);
	Out.Op(Mark);
}

// The code of states can wait. That of functions can't, and neither can a foreach.
UBOOL FClassCompiler::IsStateCode() const
{
	const FBlock* Inner = State ? Block : NULL;
	while (Inner && Inner->Kind != BLOCK_ForEach && Inner->Outer)
		Inner = Inner->Outer;
	return Inner && Inner->Kind == BLOCK_Body;
}

FClassCompiler::FBlock* FClassCompiler::FindLabelBlock()
{
	FBlock* Inner = Block;
	while (Inner->Kind != BLOCK_ForEach && Inner->Kind != BLOCK_Body)
		Inner = Inner->Outer;
	return Inner;
}

/*-----------------------------------------------------------------------------
	Statements.
-----------------------------------------------------------------------------*/

void FClassCompiler::GenerateStatement()
{
	typedef void (FClassCompiler::*FStatement)();
	static const struct { const TCHAR* Word; FStatement Generate; UBOOL NeedsEnd; } Statements[] =
	{
		{ TEXT("if"),		&FClassCompiler::GenerateIf,		0 },
		{ TEXT("switch"),	&FClassCompiler::GenerateSwitch,	0 },
		{ TEXT("while"),	&FClassCompiler::GenerateWhile,		0 },
		{ TEXT("do"),		&FClassCompiler::GenerateDo,		0 },
		{ TEXT("for"),		&FClassCompiler::GenerateFor,		0 },
		{ TEXT("foreach"),	&FClassCompiler::GenerateForEach,	0 },
		{ TEXT("return"),	&FClassCompiler::GenerateReturn,	1 },
		{ TEXT("break"),	&FClassCompiler::GenerateBreak,		1 },
		{ TEXT("continue"),	&FClassCompiler::GenerateContinue,	1 },
		{ TEXT("assert"),	&FClassCompiler::GenerateAssert,	1 },
		{ TEXT("goto"),		&FClassCompiler::GenerateGoto,		1 },
		{ TEXT("stop"),		&FClassCompiler::GenerateStop,		1 },
	};
	const FScriptToken& First = Peek();
	if (Match(TEXT(";")))
		return;
	if (First.Kind == TOK_End)
	{
		Next();
		appThrowf(TEXT("Unexpected end of code in %s"), Node->GetName());
	}
	if (First.Kind == TOK_Word && Peek(1).Is(TEXT(":")))
	{
		GenerateLabel();
		return;
	}
	if (State && Block->Kind == BLOCK_Body && Block->Labels.empty())
	{
		Next();
		appThrowf(TEXT("'%s' is not allowed here: the code of a state starts with a label"), *First.Text);
	}
	if (!First.IsWord(TEXT("do")))
		NoteStatement(First.Line);
	for (INT i = 0; i < ARRAY_COUNT(Statements); ++i)
		if (MatchWord(Statements[i].Word))
		{
			(this->*Statements[i].Generate)();
			if (Statements[i].NeedsEnd)
				Require(TEXT(";"), *FString::Printf(TEXT("'%s'"), Statements[i].Word));
			return;
		}

	FScriptNode *Left, *Right;
	ReadEffect(Left, Right);
	GenerateEffect(Left, Right, USE_Read, Code);
	Require(TEXT(";"), TEXT("a statement"));
}

void FClassCompiler::GenerateBlock()
{
	if (!Match(TEXT("{")))
		GenerateStatement();
	else
		while (!Match(TEXT("}")))
			GenerateStatement();
}

FScriptNode* FClassCompiler::RequireExpression(const TCHAR* What)
{
	FScriptNode* const Tree = ReadExpression();
	if (!Tree)
	{
		const FScriptToken& Token = Next();
		appThrowf(TEXT("Bad or missing expression in %s before '%s'"), What, *Token.Text);
	}
	return Tree;
}

void FClassCompiler::GenerateCondition(const TCHAR* What, EUse Use)
{
	Require(TEXT("("), What);
	FScriptNode* const Tree = RequireExpression(What);
	Generate(Tree, FScriptType(TYPE_Bool, Use), What, NULL, Code);
	Require(TEXT(")"), What);
}

// A call or an assignment.
void FClassCompiler::ReadEffect(FScriptNode*& Left, FScriptNode*& Right)
{
	Left = ReadExpression();
	if (!Left)
	{
		const FScriptToken& Token = Next();
		appThrowf(TEXT("'%s': Bad command or expression"), *Token.Text);
	}
	Right = Match(TEXT("=")) ? RequireExpression(TEXT("'='")) : NULL;
}

void FClassCompiler::GenerateEffect(FScriptNode* Left, FScriptNode* Right, EUse RightUse, FScriptCode& Out)
{
	HasEffect = 0;
	EffectResult = NULL;
	FScriptValue Target;
	FScriptCode Ignored;
	Generate(Left, FScriptType(TYPE_None, USE_Write), NULL, &Target, Ignored);
	if (!Right)
	{
		if (!HasEffect)
		{
			NoteLine(Left);
			appThrowf(TEXT("'%s': Expression has no effect"), *Tokens[Left->First].Text);
		}

		// Nobody takes what the function gives, so it has to be cleaned up here.
		if (EffectResult && EffectResult->PropertyFlags & CPF_NeedCtorLink && !Target.Code.IsEmpty())
		{
			Out.Op(EX_DestroyReturnValue);
			Out.Object(EffectResult);
		}
		Out.Add(Target.Code);
		return;
	}

	if (!(Target.Type.Flags & CPF_OutParm))
		appThrowf(TEXT("'=': Left value is not a variable"));
	if (Target.Type.Flags & CPF_Const)
		appThrowf(TEXT("Can't assign Const variables"));
	if (Target.Type.Dim > 1)
		appThrowf(TEXT("Can only assign individual elements, not arrays"));
	FScriptType Wanted = Target.Type;
	Wanted.Flags &= ~CPF_OutParm;
	Wanted.Use = RightUse;
	FScriptCode Source;
	Generate(Right, Wanted, TEXT("'='"), NULL, Source);
	WriteMark(DI_Let, Out);
	Out.Op(Target.Type.Kind == TYPE_Bool ? EX_LetBool : Target.Type.Kind == TYPE_Delegate ? EX_LetDelegate : EX_Let);
	Out.Add(Target.Code);
	Out.Add(Source);
}

void FClassCompiler::GenerateIf()
{
	WriteMark(DI_SimpleIf, Code);
	const INT ToElse = WriteJump(EX_JumpIfNot);
	GenerateCondition(TEXT("'if'"));
	FBlock Inner(BLOCK_If, Block);
	Block = &Inner;
	GenerateBlock();
	if (MatchWord(TEXT("else")))
	{
		WriteLine(Code);
		const INT ToEnd = WriteJump(EX_Jump);
		Code.SetWord(ToElse, Code.Num());
		GenerateBlock();
		Code.SetWord(ToEnd, Code.Num());
	}
	else
		Code.SetWord(ToElse, Code.Num());
	Block = Inner.Outer;
}

void FClassCompiler::GenerateSwitch()
{
	WriteLine(Code);
	WriteMark(DI_Switch, Code);
	Code.Op(EX_Switch);
	FScriptValue Value;
	FScriptCode Selection;
	Generate(RequireExpression(TEXT("'switch'")), FScriptType(TYPE_None, USE_Look), TEXT("'switch'"), &Value, Selection);
	if (Value.Type.Kind == TYPE_None)
		appThrowf(TEXT("'switch': Expression does not return a value"));
	if (Value.Type.Dim != 1)
		appThrowf(TEXT("Can't switch on arrays"));
	WriteSize(Value.Type.GetPackageSize(), TEXT("'switch'"), Code);
	Code.Add(Selection);

	FScriptType CaseType = Value.Type;
	CaseType.Flags &= ~CPF_OutParm;
	CaseType.Use = USE_Look;
	FBlock Inner(BLOCK_Switch, Block);
	Block = &Inner;
	Require(TEXT("{"), TEXT("'switch'"));
	INT ToNext = INDEX_NONE;
	UBOOL HasCase = 0, HasDefault = 0;
	while (!Match(TEXT("}")))
	{
		const UBOOL IsDefault = Peek().IsWord(TEXT("default")) && Peek(1).Is(TEXT(":"));
		if (!IsDefault && !Peek().IsWord(TEXT("case")))
		{
			if (!HasCase)
			{
				Next();
				appThrowf(TEXT("'%s' in front of the first 'case'"), *Tokens[Pos - 1].Text);
			}
			GenerateStatement();
			continue;
		}
		Next();
		if (HasDefault)
			appThrowf(TEXT("'%s' behind 'default' of a 'switch'"), *Tokens[Pos - 1].Text);
		if (ToNext != INDEX_NONE)
			Code.SetWord(ToNext, Code.Num());
		HasCase = 1;
		HasDefault = IsDefault;
		Code.Op(EX_Case);
		ToNext = Code.Num();
		Code.Word(MAXWORD);
		if (!IsDefault)
			Generate(RequireExpression(TEXT("'case'")), CaseType, TEXT("'case'"), NULL, Code);
		Require(TEXT(":"), TEXT("'case'"));
	}
	if (!HasDefault)
	{
		if (ToNext != INDEX_NONE)
			Code.SetWord(ToNext, Code.Num());
		Code.Op(EX_Case);
		Code.Word(MAXWORD);
	}
	SetJumps(Inner.Breaks, Code.Num());
	Block = Inner.Outer;
}

void FClassCompiler::GenerateWhile()
{
	const INT Start = Code.Num();
	WriteMark(DI_While, Code);
	const INT ToEnd = WriteJump(EX_JumpIfNot);
	GenerateCondition(TEXT("'while'"));
	FBlock Inner(BLOCK_Loop, Block);
	Block = &Inner;
	GenerateBlock();
	SetJumps(Inner.Continues, Code.Num());
	WriteLine(Code);
	WriteJump(EX_Jump, Start);
	Code.SetWord(ToEnd, Code.Num());
	SetJumps(Inner.Breaks, Code.Num());
	Block = Inner.Outer;
}

void FClassCompiler::GenerateDo()
{
	const INT Start = Code.Num();
	FBlock Inner(BLOCK_Loop, Block);
	Block = &Inner;
	GenerateBlock();
	SetJumps(Inner.Continues, Code.Num());
	if (Peek().IsWord(TEXT("while")))
	{
		Next();
		appThrowf(TEXT("The loop syntax is do...until, not do...while"));
	}
	const UBOOL HasUntil = MatchWord(TEXT("until"));
	WriteLine(Code);
	NoteStatement(ErrorLine);
	WriteJump(HasUntil ? EX_JumpIfNot : EX_Jump, Start);
	if (HasUntil)
		GenerateCondition(TEXT("'until'"), USE_Read);
	SetJumps(Inner.Breaks, Code.Num());
	Block = Inner.Outer;
}

void FClassCompiler::GenerateFor()
{
	FScriptNode *Left, *Right;
	Require(TEXT("("), TEXT("'for'"));
	WriteMark(DI_ForInit, Code);
	++SkipMarks;
	ReadEffect(Left, Right);
	GenerateEffect(Left, Right, USE_Read, Code);
	Require(TEXT(";"), TEXT("'for'"));

	const INT Start = Code.Num();
	NoteStatement(ErrorLine);
	WriteMark(DI_ForEval, Code);
	const INT ToEnd = WriteJump(EX_JumpIfNot);
	Generate(RequireExpression(TEXT("'for'")), FScriptType(TYPE_Bool, USE_Look), TEXT("'for'"), NULL, Code);
	Require(TEXT(";"), TEXT("'for'"));

	// The step runs behind the body, but its variables count as used in front of it.
	ReadEffect(Left, Right);
	const INT StepLine = ErrorLine, OldSkipMarks = SkipMarks;
	FScriptCode Ignored;
	GenerateEffect(Left, Right, USE_Change, Ignored);
	SkipMarks = OldSkipMarks;
	Require(TEXT(")"), TEXT("'for'"));

	FBlock Inner(BLOCK_For, Block);
	Block = &Inner;
	GenerateBlock();
	SetJumps(Inner.Continues, Code.Num());
	const INT EndLine = ErrorLine;
	ErrorLine = StepLine;
	NoteStatement(ErrorLine);
	WriteMark(DI_ForInc, Code);
	GenerateEffect(Left, Right, USE_Read, Code);
	ErrorLine = EndLine;
	WriteJump(EX_Jump, Start);
	Code.SetWord(ToEnd, Code.Num());
	SetJumps(Inner.Breaks, Code.Num());
	Block = Inner.Outer;
}

void FClassCompiler::GenerateForEach()
{
	Code.Op(EX_Iterator);
	++SkipMarks;
	WantsIterator = 1;
	Generate(RequireExpression(TEXT("'foreach'")), FScriptType(), TEXT("'foreach'"), NULL, Code);
	if (WantsIterator)
		appThrowf(TEXT("'ForEach': An iterator expression is required"));
	const INT ToEnd = Code.Num();
	Code.Word(0);
	WriteMark(DI_EFPIter, Code);

	FBlock Inner(BLOCK_ForEach, Block);
	Block = &Inner;
	GenerateBlock();
	Code.Op(EX_IteratorNext);
	Code.SetWord(ToEnd, Code.Num());
	SetJumps(Inner.Breaks, Code.Num());
	SetJumps(Inner.Continues, Code.Num());
	Code.Op(EX_IteratorPop);
	FinishLabels(Inner);
	Block = Inner.Outer;
}

void FClassCompiler::GenerateReturn()
{
	if (!Function)
		appThrowf(TEXT("'Return' is not allowed here"));
	for (const FBlock* Inner = Block; Inner; Inner = Inner->Outer)
		if (Inner->Kind == BLOCK_ForEach)
			Code.Op(EX_IteratorPop);
	UProperty* const Result = Function->GetReturnProperty();
	WriteMark(Result ? DI_Return : DI_ReturnNothing, Code);
	Code.Op(EX_Return);
	if (Result)
	{
		FScriptType Type(Result, USE_Look);
		Type.Flags &= ~CPF_OutParm;
		Generate(RequireExpression(TEXT("'return'")), Type, TEXT("'return'"), NULL, Code);
		HasReturnValue = 1;
	}
	else
		Code.Op(EX_Nothing);
	WriteMark(DI_PrevStack, Code);
}

void FClassCompiler::GenerateBreak()
{
	static const BYTE Marks[] = { 0, 0, DI_BreakLoop, DI_BreakFor, DI_BreakSwitch, DI_BreakForEach };
	FBlock* Inner = Block;
	while (Inner && (Inner->Kind == BLOCK_If || Inner->Kind == BLOCK_Body))
		Inner = Inner->Outer;
	if (!Inner)
		appThrowf(TEXT("'Break' is not allowed here"));
	WriteMark(Marks[Inner->Kind], Code);
	WriteLine(Code);
	Inner->Breaks.push_back(WriteJump(EX_Jump));
}

void FClassCompiler::GenerateContinue()
{
	FBlock* Inner = Block;
	while (Inner && Inner->Kind != BLOCK_Loop && Inner->Kind != BLOCK_For && Inner->Kind != BLOCK_ForEach)
		Inner = Inner->Outer;
	if (!Inner)
		appThrowf(TEXT("'Continue' is not allowed here"));
	WriteMark(Inner->Kind == BLOCK_ForEach ? DI_ContinueForeach : Inner->Kind == BLOCK_For ? DI_ContinueFor : DI_ContinueLoop, Code);
	if (Inner->Kind == BLOCK_ForEach)
		Code.Op(EX_IteratorNext);
	Inner->Continues.push_back(WriteJump(EX_Jump));
}

void FClassCompiler::GenerateAssert()
{
	WriteMark(DI_Assert, Code);
	Code.Op(EX_Assert);
	Code.Word(ErrorLine);
	Generate(RequireExpression(TEXT("'assert'")), FScriptType(TYPE_Bool, USE_Look), TEXT("'assert'"), NULL, Code);
}

void FClassCompiler::GenerateGoto()
{
	if (IsStateCode())
	{
		// The label can be one of another state, even one that is only known when it runs.
		Code.Op(EX_GotoLabel);
		Generate(RequireExpression(TEXT("'goto'")), FScriptType(TYPE_Name, USE_Read), TEXT("'goto'"), NULL, Code);
		return;
	}
	const FScriptToken& Label = Next();
	const FName Name(*Label.Text);
	if ((Label.Kind != TOK_Word && Label.Kind != TOK_Name) || Name == NAME_None)
		appThrowf(TEXT("Invalid label '%s'"), *Label.Text);
	WriteLine(Code);
	FBlock::FGoto Goto;
	Goto.Name = Name;
	Goto.Line = ErrorLine;
	Goto.Place = WriteJump(EX_Jump);
	FindLabelBlock()->Gotos.push_back(Goto);
}

void FClassCompiler::GenerateLabel()
{
	const FString Text = Next().Text;
	Next();
	FBlock::FLabel Label;
	Label.Name = FName(*Text);
	if (Label.Name == NAME_None)
		appThrowf(TEXT("Invalid label name '%s'"), *Text);
	FBlock* const Owner = FindLabelBlock();
	if (State && !(Block->Kind == BLOCK_Body && Block->Labels.empty()))
		WriteMark(DI_PrevStackLabel, Code);
	for (size_t i = 0; i < Owner->Labels.size(); ++i)
		if (Owner->Labels[i].Name == Label.Name)
			appThrowf(TEXT("Duplicate label '%s'"), *Text);
	Label.Place = Code.Num();
	Owner->Labels.push_back(Label);

	// A debugger should not see this if the state only starts, and is not running yet.
	if (Build.Options.DebugInfo)
	{
		Code.Op(EX_Nothing);
		WriteMark(DI_NewStackLabel, Code);
	}
}

void FClassCompiler::GenerateStop()
{
	if (!IsStateCode())
		appThrowf(TEXT("'Stop' is not allowed here"));
	WriteMark(DI_PrevStack, Code);
	Code.Op(EX_Stop);
}
