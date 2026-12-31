// Takes the text of a class apart: words, signs, numbers and texts.
#include "CompilerPrivate.h"

/*-----------------------------------------------------------------------------
	Text to tokens.
-----------------------------------------------------------------------------*/

inline UBOOL IsLetter(TCHAR Char)		{ return (Char >= 'A' && Char <= 'Z') || (Char >= 'a' && Char <= 'z') || Char == '_'; }
inline UBOOL IsNumeral(TCHAR Char)		{ return Char >= '0' && Char <= '9'; }

static INT GetSymbolLength(const TCHAR* Text)
{
	static const TCHAR* const Long[] =
	{
		TEXT(">>>"), TEXT("<<"), TEXT(">>"), TEXT("!="), TEXT("<="), TEXT(">="), TEXT("++"), TEXT("--"), TEXT("+="), TEXT("-="),
		TEXT("*="), TEXT("/="), TEXT("&&"), TEXT("||"), TEXT("^^"), TEXT("=="), TEXT("**"), TEXT("~="), TEXT("@="), TEXT("$="),
	};
	for (INT i = 0; i < ARRAY_COUNT(Long); ++i)
		if (!appStrncmp(Text, Long[i], appStrlen(Long[i])))
			return appStrlen(Long[i]);
	return 1;
}

void TokenizeScript(const TCHAR* Text, FTokenList& Tokens, INT& Line, UBOOL OnlyHeader)
{
	UBOOL FoundClass = 0;
	Tokens.clear();
	Line = 1;
	INT Pos = 0;
	for (;;)
	{
		// Blanks and comments, which can stand in each other.
		const TCHAR Char = Text[Pos];
		if (Char == '\n')
			++Line;
		if (Char == ' ' || Char == '\t' || Char == '\r' || Char == '\n')
		{
			++Pos;
			continue;
		}
		if (Char == '/' && Text[Pos + 1] == '/')
		{
			while (Text[Pos] && Text[Pos] != '\r' && Text[Pos] != '\n')
				++Pos;
			continue;
		}
		if (Char == '/' && Text[Pos + 1] == '*')
		{
			INT Depth = 0;
			do
			{
				if (!Text[Pos])
					appThrowf(TEXT("The script ends in a comment"));
				const UBOOL Opens = Text[Pos] == '/' && Text[Pos + 1] == '*';
				const UBOOL Closes = Text[Pos] == '*' && Text[Pos + 1] == '/';
				Depth += Opens - Closes;
				Line += Text[Pos] == '\n';
				Pos += Opens || Closes ? 2 : 1;
			}
			while (Depth > 0);
			continue;
		}
		if (Char == '*' && Text[Pos + 1] == '/')
			appThrowf(TEXT("Unexpected '*/' outside of a comment"));

		FScriptToken Token;
		Token.Line = Line;
		Token.Start = Pos;
		INT End = Pos + 1;
		if (!Char)
		{
			Token.Kind = TOK_End;
			End = Pos;
		}
		else if (IsLetter(Char))
		{
			Token.Kind = TOK_Word;
			while (IsLetter(Text[End]) || IsNumeral(Text[End]))
				++End;
			if (End - Pos >= NAME_SIZE)
				appThrowf(TEXT("A name can't have more than %i letters"), NAME_SIZE - 1);
		}
		else if (IsNumeral(Char))
		{
			Token.Kind = TOK_Number;
			for (;; ++End)
			{
				const TCHAR Digit = appToUpper(Text[End]);
				if (!IsNumeral(Digit) && Digit != '.' && Digit != 'X' && !(Digit >= 'A' && Digit <= 'F'))
					break;
			}
			if (End - Pos >= NAME_SIZE)
				appThrowf(TEXT("A number can't have more than %i digits"), NAME_SIZE - 1);
		}
		else if (Char == '\'')
		{
			Token.Kind = TOK_Name;
			while (Text[End] != '\'')
			{
				if (!IsLetter(Text[End]) && !IsNumeral(Text[End]) && Text[End] != ' ' && Text[End] != '.')
					appThrowf(TEXT("Illegal character in a name"));
				++End;
			}
			if (End - Pos > NAME_SIZE)
				appThrowf(TEXT("A name can't have more than %i letters"), NAME_SIZE - 1);
			Token.Text = FString(Text).Mid(Pos + 1, End - Pos - 1);
			++End;
		}
		else if (Char == '"')
		{
			Token.Kind = TOK_Text;
			TCHAR Value[MAX_STRING_CONST_SIZE];
			INT Length = 0;
			for (; Text[End] != '"'; ++End)
			{
				TCHAR Letter = Text[End];
				if (Letter == '\\')
				{
					Letter = Text[++End];
					Letter = Letter == 'n' ? '\n' : Letter == 't' ? '\t' : Letter == 'r' ? '\r' : Letter;
				}
				if (!Text[End] || Text[End] == '\r' || Text[End] == '\n')
					appThrowf(TEXT("A text has no closing quote"));
				if (Length + 1 >= ARRAY_COUNT(Value))
					appThrowf(TEXT("A text can't have more than %i characters"), ARRAY_COUNT(Value) - 1);
				Value[Length++] = Letter;
			}
			Value[Length] = 0;
			Token.Text = Value;
			++End;
		}
		else if (Char == '#')
		{
			Token.Kind = TOK_Directive;
			while (Text[End] && Text[End] != '\r' && Text[End] != '\n' && !(Text[End] == '/' && (Text[End + 1] == '/' || Text[End + 1] == '*')))
				++End;
			INT Last = End;
			while (Last > Pos + 1 && (Text[Last - 1] == ' ' || Text[Last - 1] == '\t'))
				--Last;
			Token.Text = FString(Text).Mid(Pos + 1, Last - Pos - 1);

			// From the preprocessor: the number of this line, so that the next one is right.
			const TCHAR* Rest = *Token.Text;
			if (ParseCommand(&Rest, TEXT("linenumber")))
			{
				Line = appAtoi(Rest);
				Pos = End;
				continue;
			}
		}
		else
		{
			Token.Kind = TOK_Symbol;
			End = Pos + GetSymbolLength(Text + Pos);
		}
		if (Token.Kind == TOK_Word || Token.Kind == TOK_Number || Token.Kind == TOK_Symbol)
		{
			TCHAR Word[NAME_SIZE];
			appStrncpy(Word, Text + Pos, End - Pos + 1);
			Token.Text = Word;
		}
		Token.End = Pos = End;
		Tokens.push_back(Token);
		FoundClass |= Token.IsWord(TEXT("class"));
		if (Token.Kind == TOK_End || (OnlyHeader && FoundClass && Token.Is(TEXT(";"))))
			return;
	}
}

/*-----------------------------------------------------------------------------
	Reading them.
-----------------------------------------------------------------------------*/

const FScriptToken& FClassCompiler::Peek(INT Ahead) const
{
	const INT Last = (INT)Tokens.size() - 1;
	return Tokens[::Min(Pos + Ahead, Last)];
}

const FScriptToken& FClassCompiler::Next()
{
	const FScriptToken& Token = Peek();
	ErrorLine = Token.Line;
	if (Token.Kind != TOK_End)
		++Pos;
	return Token;
}

UBOOL FClassCompiler::Match(const TCHAR* Symbol)
{
	if (!Peek().Is(Symbol))
		return 0;
	Next();
	return 1;
}

UBOOL FClassCompiler::MatchWord(const TCHAR* Word)
{
	if (!Peek().IsWord(Word))
		return 0;
	Next();
	return 1;
}

void FClassCompiler::Require(const TCHAR* Symbol, const TCHAR* Where)
{
	if (Match(Symbol))
		return;
	const FScriptToken& Token = Next();
	if (Token.Kind == TOK_End)
		appThrowf(TEXT("Missing '%s' in %s at the end of the script"), Symbol, Where);
	appThrowf(TEXT("Missing '%s' in %s before '%s'"), Symbol, Where, *Token.Text);
}

FString FClassCompiler::RequireWord(const TCHAR* What)
{
	const FScriptToken& Token = Next();
	if (Token.Kind != TOK_Word)
		appThrowf(TEXT("Missing %s before '%s'"), What, *Token.Text);
	return Token.Text;
}

void FClassCompiler::SkipBlock(const TCHAR* What)
{
	for (INT Depth = 1; Depth > 0; )
	{
		const FScriptToken& Token = Next();
		if (Token.Kind == TOK_End)
			appThrowf(TEXT("The script ends in %s"), What);
		Depth += Token.Is(TEXT("{")) - Token.Is(TEXT("}"));
	}
}

// Lines that start with a sharp sign, among the members of a class.
void FClassCompiler::SkipDirective()
{
	const FString Text = Next().Text;
	const TCHAR* Line = *Text;
	if (ParseCommand(&Line, TEXT("error")))
		appThrowf(TEXT("#error: %s"), Line);
	const UBOOL Always = ParseCommand(&Line, TEXT("forceexec"));
	if (!Always && !ParseCommand(&Line, TEXT("exec")) && !ParseCommand(&Line, TEXT("alwaysexec")))
		appThrowf(TEXT("Unknown directive #%s"), *Text);
	if (Build.Options.RunExec || Always)
		RunScriptExec(Line, Class->GetOuterUPackage(), Warn, Build.Options.Host);
}

/*-----------------------------------------------------------------------------
	Numbers.
-----------------------------------------------------------------------------*/

// The sign has to stand directly in front of the number, otherwise it is an operator.
UBOOL FClassCompiler::ReadNumber(FScriptConstant& Value)
{
	const FScriptToken& First = Peek();
	const UBOOL HasSign = (First.Is(TEXT("-")) || First.Is(TEXT("+"))) && Peek(1).Kind == TOK_Number && Peek(1).Start == First.End;
	if (!HasSign && First.Kind != TOK_Number)
		return 0;
	const UBOOL IsNegative = HasSign && First.Is(TEXT("-"));
	if (HasSign)
		Next();
	const FString Text = Next().Text.Caps();
	if (Text.InStr(TEXT(".")) != -1)
	{
		const FLOAT Number = appAtof(*Text);
		Value.SetFloat(IsNegative ? -Number : Number);
	}
	else
	{
		TCHAR* End = NULL;
		const INT Number = Text.InStr(TEXT("X")) != -1 ? (INT)appStrtoi(*Text, &End, 0) : appAtoi(*Text);
		Value.SetInt(IsNegative ? -Number : Number);
	}
	return 1;
}

INT FClassCompiler::RequireInt(const TCHAR* What)
{
	FScriptConstant Value;
	INT Number;
	if (!ReadNumber(Value) || !Value.GetInt(Number))
		appThrowf(TEXT("Missing %s"), What);
	return Number;
}

FLOAT FClassCompiler::RequireFloat(const TCHAR* What)
{
	FScriptConstant Value;
	FLOAT Number;
	if (!ReadNumber(Value) || !Value.GetFloat(Number))
		appThrowf(TEXT("Missing %s"), What);
	return Number;
}

/*-----------------------------------------------------------------------------
	Other constants.
-----------------------------------------------------------------------------*/

UBOOL FClassCompiler::ReadConstant(FScriptConstant& Value)
{
	const FScriptToken& First = Peek();
	const FScriptToken& Second = Peek(1);
	if (ReadNumber(Value))
		return 1;
	if (First.Kind == TOK_Text)
	{
		Value.Type = FScriptType(TYPE_Text);
		Value.Text = Next().Text;
		return 1;
	}
	if (First.Kind == TOK_Name)
	{
		Value.Type = FScriptType(TYPE_Name);
		Value.Name = FName(*Next().Text);
		return 1;
	}
	if (First.Kind != TOK_Word)
		return 0;
	if (First.IsWord(TEXT("True")) || First.IsWord(TEXT("False")))
	{
		Value.SetBool(Next().IsWord(TEXT("True")));
		return 1;
	}
	if (First.IsWord(TEXT("None")))
	{
		Next();
		Value.SetObject(NULL);
		return 1;
	}
	if (Second.Is(TEXT("(")))
	{
		const UBOOL IsVector = First.IsWord(TEXT("vect")), IsRotator = First.IsWord(TEXT("rot"));
		if (!IsVector && !IsRotator && !First.IsWord(TEXT("rng")))
			return 0;
		const TCHAR* const What = IsVector ? TEXT("a vector") : IsRotator ? TEXT("a rotator") : TEXT("a range");
		const TCHAR* const Part = IsRotator ? TEXT("whole number in a rotator") : IsVector ? TEXT("number in a vector") : TEXT("number in a range");
		Next();
		FLOAT Numbers[3];
		INT Angles[3];
		for (INT i = 0; i < (IsVector || IsRotator ? 3 : 2); ++i)
		{
			Require(i ? TEXT(",") : TEXT("("), What);
			if (IsRotator)
				Angles[i] = RequireInt(Part);
			else
				Numbers[i] = RequireFloat(Part);
		}
		Require(TEXT(")"), What);
		Value.Type = FScriptType::Structure(FindObjectChecked<UStruct>(ANY_PACKAGE,
			IsVector ? TEXT("Vector") : IsRotator ? TEXT("Rotator") : TEXT("Range")));
		if (IsVector)
			Value.Vector = FVector(Numbers[0], Numbers[1], Numbers[2]);
		else if (IsRotator)
			Value.Rotator = FRotator(Angles[0], Angles[1], Angles[2]);
		else
			Value.Range = FRange(Numbers[0], Numbers[1]);
		return 1;
	}
	if (Second.Kind == TOK_Name)
	{
		// Class'Package.Name'
		UClass* const Type = FindObject<UClass>(ANY_PACKAGE, *First.Text);
		if (!Type || Type->IsChildOf(AActor::StaticClass()))
			return 0;
		Next();
		const FString Name = Next().Text;
		UObject* const Object = UObject::StaticFindObject(Type, ANY_PACKAGE, *Name);
		if (!Object)
			appThrowf(TEXT("Can't find %s '%s'"), Type->GetName(), *Name);
		Value.SetObject(Object);
		return 1;
	}
	return 0;
}

// The value of a const, which is kept as text.
UBOOL FClassCompiler::ReadConstantText(const FString& Text, const FScriptType& Wanted, FScriptConstant& Value)
{
	const INT OldLine = ErrorLine, OldPos = Pos;
	FTokenList Other;
	INT Line;
	TokenizeScript(*Text, Other, Line);
	Tokens.swap(Other);
	Pos = 0;
	UBOOL Found = ReadConstant(Value);
	if (!Found && Wanted.Kind == TYPE_Byte && Wanted.Enum && Peek().Kind == TOK_Word)
	{
		const FName Tag(*Peek().Text, FNAME_Find);
		const INT Index = Tag != NAME_None ? Wanted.Enum->Names.FindItemIndex(Tag) : INDEX_NONE;
		if (Index != INDEX_NONE)
			Value.SetByte(Wanted.Enum, Index);
		Found = Index != INDEX_NONE;
	}
	Tokens.swap(Other);
	Pos = OldPos;
	ErrorLine = OldLine;
	if (Found)
		Value.ConvertTo(Wanted);
	return Found;
}
