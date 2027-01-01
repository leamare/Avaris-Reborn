// Values, commands and words out of command lines, URLs and exported texts.
#include "CorePrivate.h"
#include "ScriptTrust.h"

// ---- Values that follow their names: NAME=value ----

// Where the value of a name starts, NULL without the name.
static const TCHAR* FindValue(const TCHAR* Stream, const TCHAR* Match)
{
	const TCHAR* const Found = appStrfind(Stream, Match);
	return Found ? Found + appStrlen(Match) : NULL;
}

UBOOL Parse(const TCHAR* Stream, const TCHAR* Match, TCHAR* Value, INT MaxLen)
{
	guard(Parse);
	const TCHAR* From = FindValue(Stream, Match);
	if (!From)
		return 0;
	INT Length = 0;
	if (*From == '"')
	{
		// A backslash marks a quote or another backslash. One before anything else is that of a path, and so are all after it.
		UBOOL Marks = 1;
		for (++From; *From && *From != '"' && Length < MaxLen - 1; ++From)
		{
			if (*From == '\\' && Marks)
			{
				if (From[1] == '\\' || From[1] == '"')
					++From;
				else
					Marks = 0;
			}
			Value[Length++] = *From;
		}
	}
	else
		for (; *From && !appStrchr(TEXT(" \t\r\n,"), *From) && Length < MaxLen - 1; ++From)
			Value[Length++] = *From;
	Value[Length] = 0;
	return 1;
	unguard;
}

UBOOL Parse(const TCHAR* Stream, const TCHAR* Match, FString& Value)
{
	TCHAR Text[4096];
	if (!Parse(Stream, Match, Text, ARRAY_COUNT(Text)))
		return 0;
	Value = Text;
	return 1;
}

UBOOL Parse(const TCHAR* Stream, const TCHAR* Match, FName& Name)
{
	TCHAR Text[NAME_SIZE];
	if (!Parse(Stream, Match, Text, ARRAY_COUNT(Text)))
		return 0;
	Name = FName(Text);
	return 1;
}

UBOOL Parse(const TCHAR* Stream, const TCHAR* Match, QWORD& Value)
{
	TCHAR Text[64];
	if (!Parse(Stream, Match, Text, ARRAY_COUNT(Text)))
		return 0;
	const UBOOL Negative = *Text == '-';
	Value = 0;
	for (const TCHAR* Digit = Text + Negative; appIsDigit(*Digit); ++Digit)
		Value = Value * 10 + (*Digit - '0');
	if (Negative)
		Value = 0 - Value;
	return 1;
}
UBOOL Parse(const TCHAR* Stream, const TCHAR* Match, SQWORD& Value)
{
	return Parse(Stream, Match, (QWORD&)Value);
}

UBOOL Parse(const TCHAR* Stream, const TCHAR* Match, INT& Value)
{
	const TCHAR* const Text = FindValue(Stream, Match);
	if (Text)
		Value = appAtoi(Text);
	return Text != NULL;
}
UBOOL Parse(const TCHAR* Stream, const TCHAR* Match, DWORD& Value)
{
	const TCHAR* const Text = FindValue(Stream, Match);
	TCHAR* End;
	if (Text)
		Value = appStrtoi(Text, &End, 10);
	return Text != NULL;
}
UBOOL Parse(const TCHAR* Stream, const TCHAR* Match, FLOAT& Value)
{
	const TCHAR* const Text = FindValue(Stream, Match);
	if (Text)
		Value = appAtof(Text);
	return Text != NULL;
}

// The small ones are only there if there is a number.
template <class T> static UBOOL ParseSmall(const TCHAR* Stream, const TCHAR* Match, T& Value)
{
	const TCHAR* const Text = FindValue(Stream, Match);
	if (!Text)
		return 0;
	Value = (T)appAtoi(Text);
	return Value != 0 || appIsDigit(*Text);
}
UBOOL Parse(const TCHAR* Stream, const TCHAR* Match, BYTE& Value)	{ return ParseSmall(Stream, Match, Value); }
UBOOL Parse(const TCHAR* Stream, const TCHAR* Match, SBYTE& Value)	{ return ParseSmall(Stream, Match, Value); }
UBOOL Parse(const TCHAR* Stream, const TCHAR* Match, _WORD& Value)	{ return ParseSmall(Stream, Match, Value); }
UBOOL Parse(const TCHAR* Stream, const TCHAR* Match, SWORD& Value)	{ return ParseSmall(Stream, Match, Value); }

UBOOL ParseUBOOL(const TCHAR* Stream, const TCHAR* Match, UBOOL& OnOff)
{
	TCHAR Text[16];
	if (!Parse(Stream, Match, Text, ARRAY_COUNT(Text)))
		return 0;
	OnOff = 0;
	for (const TCHAR* Yes : {TEXT("On"), TEXT("True"), TEXT("1"), (const TCHAR*)GTrue})
		OnOff = OnOff || !appStricmp(Text, Yes);
	return 1;
}

UBOOL Parse(const TCHAR* Stream, const TCHAR* Match, FGuid& Guid)
{
	TCHAR Text[256];
	if (!Parse(Stream, Match, Text, ARRAY_COUNT(Text)))
		return 0;
	DWORD Parts[4] = {0, 0, 0, 0};
	if (appStrlen(Text) == 32)
		for (INT i = 0; i < 4; ++i)
		{
			TCHAR Part[9], *End;
			appStrncpy(Part, Text + i * 8, ARRAY_COUNT(Part));
			Parts[i] = appStrtoi(Part, &End, 16);
		}
	Guid = FGuid(Parts[0], Parts[1], Parts[2], Parts[3]);
	return 1;
}

// The object must exist. "None" is one.
UBOOL ParseObject(const TCHAR* Stream, const TCHAR* Match, UClass* Class, UObject*& Result, UObject* Parent)
{
	guard(ParseObject);
	TCHAR Text[NAME_SIZE];
	if (!Parse(Stream, Match, Text, ARRAY_COUNT(Text)))
		return 0;
	UObject* Found = NULL;
	if (appStricmp(Text, TEXT("None")))
	{
		Found = UObject::StaticFindObject(Class, Parent, Text);
		if (!Found)
			return 0;
	}
	Result = Found;
	return 1;
	unguard;
}

// ---- Switches and commands ----

// Whether there is -PARAM or /PARAM. The rest of the word does not matter.
UBOOL ParseParam(const TCHAR* Stream, const TCHAR* Param)
{
	for (const TCHAR* Found = Stream; *Found && (Found = appStrfind(Found + 1, Param)) != NULL; )
		if (Found[-1] == '-' || Found[-1] == '/')
			return 1;
	return 0;
}

static const TCHAR* SkipBlanks(const TCHAR* Text)
{
	while (*Text == ' ' || *Text == '\t')
		++Text;
	return Text;
}

// Goes on behind the command if the text starts with it.
UBOOL ParseCommand(const TCHAR** Stream, const TCHAR* Match)
{
	*Stream = SkipBlanks(*Stream);
	const INT Length = appStrlen(Match);
	if (appStrnicmp(*Stream, Match, Length) || appIsAlnum((*Stream)[Length]) || IsCommandRefused(Match))
		return 0;
	*Stream = SkipBlanks(*Stream + Length);
	return 1;
}

// Goes on to the next text that is no comment. Comments start with a semicolon.
void ParseNext(const TCHAR** Stream)
{
	const TCHAR*& Text = *Stream;
	for (UBOOL Comment = 0; *Text; ++Text)
	{
		if (*Text == '\r' || *Text == '\n')
			Comment = 0;
		else if (*Text == ';')
			Comment = 1;
		else if (!Comment && *Text != ' ' && *Text != '\t')
			break;
	}
}

// ---- Words and lines ----

// The next word, or all that is in quotes. What does not fit of a word is left out; what does not fit of quotes comes next.
UBOOL ParseToken(const TCHAR*& Stream, TCHAR* Result, INT MaxLen, UBOOL UseEscape)
{
	INT Length = 0;
	Stream = SkipBlanks(Stream);
	if (*Stream == '"')
	{
		for (++Stream; *Stream && *Stream != '"' && Length < MaxLen - 1; ++Stream)
		{
			if (*Stream == '\\' && UseEscape && !*++Stream)
				break;
			Result[Length++] = *Stream;
		}
		if (*Stream == '"')
			++Stream;
	}
	else
		for (; *Stream && *Stream != ' ' && *Stream != '\t'; ++Stream)
			if (Length < MaxLen - 1)
				Result[Length++] = *Stream;
	Result[Length] = 0;
	return Length != 0;
}
UBOOL ParseToken(const TCHAR*& Stream, FString& Word, UBOOL UseEscape)
{
	TCHAR Text[1024];
	if (!ParseToken(Stream, Text, ARRAY_COUNT(Text), UseEscape))
		return 0;
	Word = Text;
	return 1;
}
FString ParseToken(const TCHAR*& Stream, UBOOL UseEscape)
{
	FString Word;
	ParseToken(Stream, Word, UseEscape);
	return Word;
}

// The next line. Unless it is to be exact, notes behind // are left out, a | outside of quotes separates commands as the
// end of a line does, and empty lines are skipped. Returns 0 at the end of the text.
UBOOL ParseLine(const TCHAR** Stream, TCHAR* Result, INT MaxLen, UBOOL Exact)
{
	const TCHAR*& Text = *Stream;
	const TCHAR* const Start = Text;
	const TCHAR* const Limit = Text + Max(MaxLen - 1, 0);
	UBOOL Quoted = 0, Note = 0;
	for (; Text != Limit && *Text && *Text != '\n' && *Text != '\r'; ++Text)
	{
		if (!Exact && !Quoted)
		{
			if (*Text == '|')
				break;
			Note = Note || (Text[0] == '/' && Text[1] == '/');
		}
		if (*Text == '"')
			Quoted = !Quoted;
		if (!Note)
			*Result++ = *Text;
	}
	*Result = 0;
	const UBOOL Found = Text != Start;

	if (Exact)
	{
		if (*Text == '\r')
			++Text;
		if (*Text == '\n')
			++Text;
	}
	else
		while (*Text == '\r' || *Text == '\n' || *Text == '|')
			++Text;
	return *Text || Found;
}
UBOOL ParseLine(const TCHAR** Stream, FString& Result, UBOOL Exact)
{
	TCHAR Text[4096];
	const UBOOL Success = ParseLine(Stream, Text, ARRAY_COUNT(Text), Exact);
	Result = Text;
	return Success;
}
