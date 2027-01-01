// Package/IniFile of SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
//
// The files with settings and texts.
#include "CorePrivate.h"
#include "FConfigCacheIni.h"

#ifdef _WIN32
#define LINE_END TEXT("\r\n")
#else
#define LINE_END TEXT("\n")
#endif

/*-----------------------------------------------------------------------------
	Values as they stand in the file.
-----------------------------------------------------------------------------*/

static UBOOL IsLineEnd(TCHAR Char)
{
	return Char == '\r' || Char == '\n';
}

static INT HexValue(TCHAR Char)
{
	if (Char >= '0' && Char <= '9')
		return Char - '0';
	const TCHAR Upper = appToUpper(Char);
	return Upper >= 'A' && Upper <= 'F' ? Upper - 'A' + 10 : 0;
}

// Text is what follows the first quote. The value goes to the next quote or, without one, to the end of the line. A
// backslash stands before a quote, before another backslash or before the two hexadecimal digits of a character.
static FString FromQuoted(const TCHAR* Text)
{
	FString Value;
	while (*Text && *Text != '\"')
	{
		if (*Text != '\\')
		{
			Value += *Text++;
			continue;
		}
		++Text;
		if (*Text == '\\' || *Text == '\"')
			Value += *Text++;
		else if (Text[0] && Text[1])
		{
			Value += (TCHAR)(HexValue(Text[0]) * 16 + HexValue(Text[1]));
			Text += 2;
		}
		else
			break;
	}
	return Value;
}

static FString ToQuoted(const FString& Value)
{
	FString Text = TEXT("\"");
	for (const TCHAR* Char = *Value; *Char; ++Char)
	{
		if (IsLineEnd(*Char))
			Text += *Char == '\r' ? TEXT("\\0d") : TEXT("\\0a");
		else
		{
			if (*Char == '\\' || *Char == '\"')
				Text += TCHAR('\\');
			Text += *Char;
		}
	}
	Text += TCHAR('\"');
	return Text;
}

static UBOOL HasQuotes(const FString& Value)
{
	const INT Length = Value.Len();
	return Length >= 2 && Value[0] == '\"' && Value[Length - 1] == '\"';
}

// What stands after the "=". Some tools of the editor put values here that have their quotes already.
static FString ToLine(const FString& Value, UBOOL bWantsQuotes)
{
	UBOOL bLineEnds = 0;
	for (const TCHAR* Char = *Value; *Char; ++Char)
		bLineEnds |= IsLineEnd(*Char);
	if (!bLineEnds && HasQuotes(Value))
		return Value;
	return bWantsQuotes || bLineEnds || **Value == ' ' || **Value == '\"' ? ToQuoted(Value) : Value;
}

static UBOOL SameValue(const FString& A, const FString& B)
{
	return appStrcmp(*A, *B) == 0
		|| (HasQuotes(A) && appStrcmp(*A.Mid(1, A.Len() - 2), *B) == 0)
		|| (HasQuotes(B) && appStrcmp(*B.Mid(1, B.Len() - 2), *A) == 0);
}

/*-----------------------------------------------------------------------------
	One file.
-----------------------------------------------------------------------------*/

// Goes through the pairs of a file. Other lines, and those before the first section, are left out.
class FConfigReader
{
public:
	FString	Section, Key, Value;
	UBOOL	bNewSection;		// Next stopped at the name of a section.

	FConfigReader(const TCHAR* Filename) : bNewSection(0), Position(0), bInSection(0)
	{
		if (!appLoadFileToString(Text, Filename))
			Text.Empty();
	}
	UBOOL Next()
	{
		FString Line;
		while (NextLine(Line))
		{
			const INT Length = Line.Len();
			bNewSection = Line[0] == '[' && Line[Length - 1] == ']';
			if (bNewSection)
			{
				Section = Line.Mid(1, Length - 2);
				bInSection = 1;
				return 1;
			}
			const INT Equals = Line.InStr(TEXT("="));
			if (bInSection && Equals != INDEX_NONE)
			{
				const TCHAR* const After = *Line + Equals + 1;
				Key = Line.Left(Equals);
				Value = *After == '\"' ? FromQuoted(After + 1) : FString(After);
				return 1;
			}
		}
		return 0;
	}

private:
	FString	Text;
	INT		Position;
	UBOOL	bInSection;

	UBOOL NextLine(FString& Line)
	{
		const TCHAR* const All = *Text;
		while (IsLineEnd(All[Position]))
			++Position;
		const INT Start = Position;
		while (All[Position] && !IsLineEnd(All[Position]))
			++Position;
		Line = Text.Mid(Start, Position - Start);
		return Position != Start;
	}
};

UBOOL FConfigSection::operator==(const FConfigSection& Other) const
{
	if (Num() != Other.Num())
		return 0;
	for (INT Index = 0; Index < Num(); ++Index)
		if (Pairs(Index).Key != Other.Pairs(Index).Key || !SameValue(Pairs(Index).Value, Other.Pairs(Index).Value))
			return 0;
	return 1;
}

UBOOL FConfigFile::operator==(const FConfigFile& Other) const
{
	if (Num() != Other.Num())
		return 0;
	for (INT Index = 0; Index < Num(); ++Index)
		if (Pairs(Index).Key != Other.Pairs(Index).Key || Pairs(Index).Value != Other.Pairs(Index).Value)
			return 0;
	return 1;
}

FConfigSection& FConfigFile::FindOrAdd(const TCHAR* Section)
{
	FConfigSection* const Found = Find(Section);
	return Found ? *Found : Set(Section, FConfigSection());
}

void FConfigFile::Read(const TCHAR* Filename)
{
	guard(FConfigFile::Read);
	Empty();
	FConfigSection* Section = NULL;
	for (FConfigReader Reader(Filename); Reader.Next();)
	{
		if (Reader.bNewSection)
			Section = &FindOrAdd(*Reader.Section);
		else
			Section->Add(FName(*Reader.Key), Reader.Value);
	}
	unguard;
}

void FConfigFile::Combine(const TCHAR* Filename)
{
	guard(FConfigFile::Combine);
	FConfigFile Replaced;		// The keys whose old values are gone already.
	FConfigSection* Section = NULL;
	for (FConfigReader Reader(Filename); Reader.Next();)
	{
		if (Reader.bNewSection)
		{
			Section = &FindOrAdd(*Reader.Section);
			continue;
		}
		const TCHAR Sign = **Reader.Key;
		const FName Key(*Reader.Key + (Sign == '+' || Sign == '-'));
		if (Sign == '-')
			Section->RemovePair(Key, Reader.Value);
		else if (Sign == '+')
			Section->AddUnique(Key, Reader.Value);
		else
		{
			FConfigSection& Done = Replaced.FindOrAdd(*Reader.Section);
			if (!Done.Find(Key))
			{
				Done.Add(Key, FString());
				Section->Remove(Key);
			}
			Section->Add(Key, Reader.Value);
		}
	}
	unguard;
}

UBOOL FConfigFile::Write(const TCHAR* Filename)
{
	guard(FConfigFile::Write);
	if (!Dirty || NoSave)
		return 1;

	FString Text;
	for (TIterator Section(*this); Section; ++Section)
	{
		Text += TCHAR('[');
		Text += Section.Key();
		Text += TEXT("]") LINE_END;
		for (FConfigSection::TIterator Pair(Section.Value()); Pair; ++Pair)
		{
			Text += *Pair.Key();
			Text += TCHAR('=');
			Text += ToLine(Pair.Value(), Quotes);
			Text += LINE_END;
		}
		Text += LINE_END;
	}
	Dirty = !appSaveStringToFile(Text, Filename);
	return !Dirty;
	unguard;
}

void FConfigFile::Dump(FOutputDevice& Ar)
{
	TMap<FString, FConfigSection>::Dump(Ar);
	for (TIterator Section(*this); Section; ++Section)
	{
		Ar.Logf(TEXT("[%s]"), *Section.Key());
		Section.Value().Dump(Ar);
	}
}

/*-----------------------------------------------------------------------------
	All files.
-----------------------------------------------------------------------------*/

FConfigCacheIni::FConfigCacheIni()
{
}

FConfigCacheIni::~FConfigCacheIni()
{
	guard(FConfigCacheIni::~FConfigCacheIni);
	Flush(1);
	unguard;
}

FConfigCache* FConfigCacheIni::Factory()
{
	return NEW FConfigCacheIni;
}

void FConfigCacheIni::Init(const TCHAR* InSystem, const TCHAR* InUser, UBOOL RequireConfig)
{
	SystemName = InSystem;
	UserName = InUser;
}

void FConfigCacheIni::Exit()
{
	Flush(1);
}

FString FConfigCacheIni::FullName(const TCHAR* Filename) const
{
	FString Name = Filename ? FString(Filename) : SystemName;
	const INT Length = Name.Len();
	if (Length < 5 || (Name[Length - 4] != '.' && Name[Length - 5] != '.'))
		Name += TEXT(".ini");
	if (Name == TEXT("User.ini"))
		return UserName;
	if (Name == TEXT("System.ini"))
		return SystemName;
	return Name;
}

FConfigFile* FConfigCacheIni::Find(const TCHAR* Filename, UBOOL CreateIfNotFound)
{
	guard(FConfigCacheIni::Find);
	const FString Name = FullName(Filename);
	if (FConfigFile* const Known = TMap<FString, FConfigFile>::Find(Name))
		return Known;

	const FString ModName = appModFile(*Name);
	const UBOOL bMod = ModName.Len() && GFileManager->FileSize(*ModName) >= 0;
	if (!bMod && !CreateIfNotFound && GFileManager->FileSize(*Name) < 0)
		return NULL;

	FConfigFile& File = Set(Name, FConfigFile());
	File.Read(*Name);
	if (bMod)
	{
		File.Combine(*ModName);
		File.NoSave = 1;		// What belongs to the mod must not get into the file of the game.
	}
	return &File;
	unguard;
}

FConfigSection* FConfigCacheIni::FindSection(const TCHAR* Section, const TCHAR* Filename)
{
	FConfigFile* const File = Find(Filename, 0);
	return File ? File->Find(Section) : NULL;
}

const FString* FConfigCacheIni::FindValue(const TCHAR* Section, const TCHAR* Key, const TCHAR* Filename)
{
	FConfigSection* const Found = FindSection(Section, Filename);
	return Found ? Found->Find(FName(Key)) : NULL;
}

UBOOL FConfigCacheIni::GetString(const TCHAR* Section, const TCHAR* Key, TCHAR* Value, INT Size, const TCHAR* Filename)
{
	guard(FConfigCacheIni::GetString);
	const FString* const Found = FindValue(Section, Key, Filename);
	if (Found)
		appStrncpy(Value, **Found, Size);
	else
		*Value = 0;
	return Found != NULL;
	unguard;
}

UBOOL FConfigCacheIni::GetString(const TCHAR* Section, const TCHAR* Key, FString& Value, const TCHAR* Filename)
{
	guard(FConfigCacheIni::GetString);
	const FString* const Found = FindValue(Section, Key, Filename);
	Value = Found ? *Found : FString();
	return Found != NULL;
	unguard;
}

const TCHAR* FConfigCacheIni::GetStr(const TCHAR* Section, const TCHAR* Key, const TCHAR* Filename)
{
	TCHAR* const Result = appStaticString1024();
	GetString(Section, Key, Result, 1024, Filename);
	return Result;
}

UBOOL FConfigCacheIni::GetInt(const TCHAR* Section, const TCHAR* Key, INT& Value, const TCHAR* Filename)
{
	guard(FConfigCacheIni::GetInt);
	const FString* const Found = FindValue(Section, Key, Filename);
	if (Found)
		Value = appAtoi(**Found);
	return Found != NULL;
	unguard;
}

UBOOL FConfigCacheIni::GetFloat(const TCHAR* Section, const TCHAR* Key, FLOAT& Value, const TCHAR* Filename)
{
	guard(FConfigCacheIni::GetFloat);
	const FString* const Found = FindValue(Section, Key, Filename);
	if (Found)
		Value = appAtof(**Found);
	return Found != NULL;
	unguard;
}

UBOOL FConfigCacheIni::GetBool(const TCHAR* Section, const TCHAR* Key, UBOOL& Value, const TCHAR* Filename)
{
	guard(FConfigCacheIni::GetBool);
	const FString* const Found = FindValue(Section, Key, Filename);
	if (!Found)
		return 0;
	const TCHAR* const Yes[] = { TEXT("True"), TEXT("Yes"), TEXT("On"), TEXT("1"), GTrue, GYes };
	Value = 0;
	for (const TCHAR* Word : Yes)
		if (*Found == Word)
			Value = 1;
	return 1;
	unguard;
}

INT FConfigCacheIni::GetArray(const TCHAR* Section, const TCHAR* Key, TArray<FString>& Values, const TCHAR* Filename)
{
	guard(FConfigCacheIni::GetArray);
	TArray<FString> NewestFirst;
	if (FConfigSection* const Found = FindSection(Section, Filename))
		Found->MultiFind(FName(Key), NewestFirst);
	Values.Empty(NewestFirst.Num());
	for (INT Index = NewestFirst.Num() - 1; Index >= 0; --Index)
		Values.AddItem(NewestFirst(Index));
	return Values.Num();
	unguard;
}

UBOOL FConfigCacheIni::GetSection(const TCHAR* Section, TCHAR* Result, INT Size, const TCHAR* Filename)
{
	guard(FConfigCacheIni::GetSection);
	*Result = 0;
	FConfigSection* const Found = FindSection(Section, Filename);
	if (!Found)
		return 0;
	INT Used = 0;
	for (FConfigSection::TIterator Pair(*Found); Pair; ++Pair)
	{
		FString Line = *Pair.Key();
		Line += TCHAR('=');
		Line += Pair.Value();
		if (Used + Line.Len() + 2 > Size)
			break;
		appMemcpy(Result + Used, *Line, (Line.Len() + 1) * sizeof(TCHAR));
		Used += Line.Len() + 1;
	}
	Result[Used] = 0;
	return 1;
	unguard;
}

TMultiMap<FName, FString>* FConfigCacheIni::GetSectionPrivate(const TCHAR* Section, UBOOL Force, UBOOL Const, const TCHAR* Filename)
{
	guard(FConfigCacheIni::GetSectionPrivate);
	FConfigFile* const File = Find(Filename, Force);
	if (!File)
		return NULL;
	FConfigSection* const Found = Force ? &File->FindOrAdd(Section) : File->Find(Section);
	if (Found && (Force || !Const))
		File->Dirty = 1;
	return Found;
	unguard;
}

void FConfigCacheIni::SetString(const TCHAR* Section, const TCHAR* Key, const TCHAR* Value, const TCHAR* Filename)
{
	guard(FConfigCacheIni::SetString);
	const FString NewValue(Value);
	FConfigFile& File = *Find(Filename, 1);
	FConfigSection& Pairs = File.FindOrAdd(Section);
	const FString* const Old = Pairs.Find(FName(Key));
	if (!Old || appStrcmp(**Old, *NewValue) != 0)
	{
		Pairs.Set(FName(Key), NewValue);
		File.Dirty = 1;
	}
	unguard;
}

void FConfigCacheIni::SetInt(const TCHAR* Section, const TCHAR* Key, INT Value, const TCHAR* Filename)
{
	SetString(Section, Key, *FString::Printf(TEXT("%i"), Value), Filename);
}

void FConfigCacheIni::SetFloat(const TCHAR* Section, const TCHAR* Key, FLOAT Value, const TCHAR* Filename)
{
	SetString(Section, Key, *FString::Printf(TEXT("%f"), Value), Filename);
}

// Not in the language of the player, it can change before this is read again.
void FConfigCacheIni::SetBool(const TCHAR* Section, const TCHAR* Key, UBOOL Value, const TCHAR* Filename)
{
	SetString(Section, Key, Value ? TEXT("True") : TEXT("False"), Filename);
}

void FConfigCacheIni::SetArray(const TCHAR* Section, const TCHAR* Key, const TArray<FString>& Values, const TCHAR* Filename)
{
	guard(FConfigCacheIni::SetArray);
	FConfigFile& File = *Find(Filename, 1);
	FConfigSection& Pairs = File.FindOrAdd(Section);
	const FName Name(Key);
	if (Pairs.Remove(Name) || Values.Num())
		File.Dirty = 1;
	for (INT Index = 0; Index < Values.Num(); ++Index)
		Pairs.Add(Name, Values(Index));
	unguard;
}

void FConfigCacheIni::EmptySection(const TCHAR* Section, const TCHAR* Filename)
{
	guard(FConfigCacheIni::EmptySection);
	FConfigFile* const File = Find(Filename, 0);
	if (!File || !File->Remove(Section))
		return;
	const FString Name = FullName(Filename);
	File->Dirty = 1;
	if (File->Num() || File->NoSave)
		File->Write(*Name);
	else
	{
		GFileManager->Delete(*Name);
		File->Dirty = 0;
	}
	unguard;
}

void FConfigCacheIni::Flush(UBOOL Read, const TCHAR* InFilename, const TCHAR* OutFilename)
{
	guard(FConfigCacheIni::Flush);
	if (InFilename)
	{
		const FString Name = FullName(InFilename);
		if (FConfigFile* const File = TMap<FString, FConfigFile>::Find(Name))
			File->Write(OutFilename ? OutFilename : *Name);
		if (Read)
			Remove(Name);
		return;
	}
	for (TIterator File(*this); File; ++File)
		File.Value().Write(OutFilename ? OutFilename : *File.Key());
	if (Read)
		Empty();
	unguard;
}

void FConfigCacheIni::UnloadFile(const TCHAR* Filename)
{
	Remove(FullName(Filename));
}

void FConfigCacheIni::UnloadAll()
{
	Empty();
}

void FConfigCacheIni::Detach(const TCHAR* Filename)
{
	Find(Filename, 1)->NoSave = 1;
}

void FConfigCacheIni::Dump(FOutputDevice& Ar)
{
	guard(FConfigCacheIni::Dump);
	TMap<FString, FConfigFile>::Dump(Ar);
	for (TIterator File(*this); File; ++File)
	{
		Ar.Logf(TEXT("%s:"), *File.Key());
		File.Value().Dump(Ar);
	}
	unguard;
}
