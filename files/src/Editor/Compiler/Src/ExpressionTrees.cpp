// Reads expressions into trees. What the names in them mean is only looked up when the code is made.
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "CompilerPrivate.h"

FScriptNode* FClassCompiler::NewNode(EScriptNode Kind, INT First)
{
	Nodes.push_back(FScriptNode());
	FScriptNode* const Node = &Nodes.back();
	Node->Kind = Kind;
	Node->First = First;
	Node->Next = Pos;
	return Node;
}

// Operators are functions of the class, or of one that it extends. All of the same sign have the same precedence.
const FClassCompiler::FOperator* FClassCompiler::FindOperator(const FScriptToken& Token, UBOOL IsPrefix)
{
	if (Token.Kind != TOK_Symbol && Token.Kind != TOK_Word)
		return NULL;
	const FName Sign(*Token.Text, FNAME_Find);
	if (Sign == NAME_None)
		return NULL;

	const std::pair<INT, UBOOL> Key(Sign.GetIndex(), IsPrefix);
	const std::map<std::pair<INT, UBOOL>, FOperator>::iterator Known = Operators.find(Key);
	FOperator& Found = Known != Operators.end() ? Known->second : Operators[Key];
	if (Known == Operators.end())
		for (TFieldIterator<UFunction, CLASS_IsAUFunction> It(Class); It; ++It)
		{
			UFunction* const Candidate = *It;
			if (Candidate->FriendlyName != Sign || !(Candidate->FunctionFlags & FUNC_Operator)
				|| !(Candidate->FunctionFlags & FUNC_PreOperator) == IsPrefix)
				continue;
			const INT Operands = Candidate->NumParms - 1;
			Found.Operands = Found.Functions.empty() ? Operands : ::Min(Found.Operands, Operands);
			Found.Precedence = Candidate->OperPrecedence;
			Found.ChangesLeft |= Operands > 0 && CastChecked<UProperty>(Candidate->Children)->PropertyFlags & CPF_OutParm;
			Found.Functions.push_back(Candidate);
		}
	return Found.Functions.empty() ? NULL : &Found;
}

FScriptNode* FClassCompiler::ReadExpression(INT Precedence)
{
	FScriptNode* Tree = ReadOperand();
	if (!Tree)
		return NULL;
	for (;;)
	{
		const INT Sign = Pos;
		const FScriptToken& Token = Peek();
		if (Precedence == PRECEDENCE_All && Token.Is(TEXT("?")))
		{
			Next();
			FScriptNode* const Choice = NewNode(NODE_Choice, Sign);
			Choice->A = Tree;
			Choice->B = ReadExpression();
			Require(TEXT(":"), TEXT("the choice of '?'"));
			Choice->C = ReadExpression();
			if (!Choice->B || !Choice->C)
				appThrowf(TEXT("Bad or missing expression in the choice of '?'"));
			Tree = Choice;
			continue;
		}
		const FOperator* const Operator = FindOperator(Token, 0);
		if (!Operator || Operator->Precedence >= Precedence)
			return Tree;
		Next();
		FScriptNode* const Operation = NewNode(Operator->Operands == 1 ? NODE_Postfix : NODE_Binary, Sign);
		Operation->Name = Token.Text;
		Operation->A = Tree;
		if (Operation->Kind == NODE_Binary)
		{
			Operation->B = ReadExpression(Operator->Precedence);
			if (!Operation->B)
				appThrowf(TEXT("Bad or missing expression after '%s'"), *Token.Text);
		}
		Tree = Operation;
	}
}

static UBOOL IsConversion(const FScriptToken& Token)
{
	static const TCHAR* const Types[] =
	{
		TEXT("byte"), TEXT("int"), TEXT("bool"), TEXT("float"), TEXT("name"), TEXT("string"), TEXT("button"),
		TEXT("vector"), TEXT("rotator"),
	};
	for (INT i = 0; i < ARRAY_COUNT(Types); ++i)
		if (Token.IsWord(Types[i]))
			return 1;
	return 0;
}

// Everything between two operators.
FScriptNode* FClassCompiler::ReadOperand()
{
	const INT First = Pos;
	const FScriptToken& Token = Peek();
	const UBOOL HasParameters = Peek(1).Is(TEXT("("));
	FScriptNode* Tree;
	FScriptConstant Constant;

	if (ReadConstant(Constant))
	{
		Tree = NewNode(NODE_Constant, First);
		Tree->Value = Constant;
	}
	else if (Match(TEXT("(")))
	{
		Tree = NewNode(NODE_Brackets, First);
		Tree->A = ReadExpression();
		if (!Tree->A)
			appThrowf(TEXT("Bad or missing expression in brackets"));
		Require(TEXT(")"), TEXT("an expression"));
	}
	else if ((HasParameters && (IsConversion(Token) || Token.IsWord(TEXT("arraycount"))))
		|| (Token.IsWord(TEXT("class")) && Peek(1).Is(TEXT("<"))))
	{
		Tree = NewNode(Token.IsWord(TEXT("class")) ? NODE_ClassCast : IsConversion(Token) ? NODE_Convert : NODE_ArrayCount, First);
		Tree->Name = Next().Text;
		if (Match(TEXT("<")))
		{
			Tree->SuperName = RequireWord(TEXT("the name of a class"));
			Require(TEXT(">"), TEXT("the type"));
		}
		Require(TEXT("("), TEXT("a conversion"));
		Tree->A = ReadExpression();
		if (!Tree->A)
			appThrowf(TEXT("Bad or missing expression in '%s'"), *Tree->Name);
		Require(TEXT(")"), TEXT("a conversion"));
	}
	else if (MatchWord(TEXT("Self")))
		Tree = NewNode(NODE_Self, First);
	else if (MatchWord(TEXT("new")))
	{
		Tree = NewNode(NODE_New, First);
		if (Peek().Is(TEXT("(")))
			ReadParameters(Tree);
		if (Tree->Parms.size() > 3)
			appThrowf(TEXT("'new' only takes an object, a name and flags"));
		Tree->A = ReadExpression();
		if (!Tree->A)
			appThrowf(TEXT("Bad or missing expression in 'new'"));
		if (Match(TEXT("(")))
			Require(TEXT(")"), TEXT("'new'"));
	}
	else if (Token.Kind == TOK_Word)
	{
		Tree = NewNode(NODE_Field, First);
		ReadField(Tree);
	}
	else if (FindOperator(Token, 1))
	{
		Next();
		Tree = NewNode(NODE_Prefix, First);
		Tree->Name = Token.Text;
		Tree->A = ReadExpression(FindOperator(Token, 1)->Precedence);
		if (!Tree->A)
			appThrowf(TEXT("Bad or missing expression after '%s'"), *Token.Text);
		Tree->Next = Pos;
		return Tree;
	}
	else
		return NULL;
	Tree->Next = Pos;
	return ReadMembers(Tree);
}

FScriptNode* FClassCompiler::ReadMembers(FScriptNode* Tree)
{
	for (;;)
	{
		FScriptNode* const Object = Tree;
		if (Match(TEXT(".")))
		{
			Tree = NewNode(NODE_Member, Pos);
			ReadField(Tree);
		}
		else if (Match(TEXT("[")))
		{
			Tree = NewNode(NODE_Element, Pos);
			Tree->B = ReadExpression();
			if (!Tree->B)
				appThrowf(TEXT("Bad or missing expression in the index of an array"));
			Require(TEXT("]"), TEXT("the index of an array"));
		}
		else
			return Tree;
		Tree->A = Object;
		Tree->Next = Pos;
	}
}

// A name with what stands in front of it and its parameters.
void FClassCompiler::ReadField(FScriptNode* Tree)
{
	static const struct { const TCHAR* Word; EQualifier Qualifier; } Qualifiers[] =
	{
		{ TEXT("default"),	QUAL_Default },
		{ TEXT("static"),	QUAL_Static },
		{ TEXT("const"),	QUAL_Const },
		{ TEXT("global"),	QUAL_Global },
		{ TEXT("super"),	QUAL_Super },
	};
	for (INT i = 0; i < ARRAY_COUNT(Qualifiers) && Tree->Qualifier == QUAL_None; ++i)
		if (MatchWord(Qualifiers[i].Word))
		{
			Tree->Qualifier = Qualifiers[i].Qualifier;
			if (Tree->Qualifier == QUAL_Super && Match(TEXT("(")))
			{
				Tree->SuperName = RequireWord(TEXT("the name of a class or state"));
				Require(TEXT(")"), TEXT("'super'"));
			}
			Require(TEXT("."), Qualifiers[i].Word);
		}
	const INT NameToken = Pos;
	Tree->Name = RequireWord(TEXT("the name of a variable or function"));
	Tree->First = NameToken;
	Tree->IsCall = Peek().Is(TEXT("("));
	if (Tree->IsCall)
		ReadParameters(Tree);
	Tree->Next = Pos;
}

void FClassCompiler::ReadParameters(FScriptNode* Tree)
{
	Require(TEXT("("), TEXT("a call"));
	if (Match(TEXT(")")))
		return;
	do
		Tree->Parms.push_back(ReadExpression());
	while (Match(TEXT(",")));
	if (!Match(TEXT(")")))
	{
		const FScriptToken& Token = Next();
		appThrowf(TEXT("Call to '%s': Bad '%s' or missing ')'"), *Tree->Name, *Token.Text);
	}
}
