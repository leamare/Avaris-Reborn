// Reads the properties of objects from text: those at the end of scripts, and those of actors in the clipboard.
#include "CompilerPrivate.h"

class FPropertyReader
{
public:
	FPropertyReader(UClass* InClass, BYTE* InData, ULevel* InLevel, UObject* InOuter, FFeedbackContext* InWarn, INT InDepth, FCompilerHost* InHost, UBOOL InClassDefaults)
		: Class(InClass), Data(InData), Level(InLevel), Outer(InOuter), Warn(InWarn), Depth(InDepth), Host(InHost), ClassDefaults(InClassDefaults) {}

	const TCHAR* Read(const TCHAR* InText);

private:
	UClass* const			Class;
	BYTE* const				Data;
	ULevel* const			Level;
	UObject* const			Outer;
	FFeedbackContext* const	Warn;
	const INT				Depth;
	FCompilerHost* const	Host;
	const UBOOL				ClassDefaults;
	const TCHAR*			Text;
	FString					Line;		// For messages.
	std::vector<std::pair<UProperty*, INT> > Known;

	void ReadObject(const TCHAR* Header);
	void ReadProperty(const TCHAR* Start);
	UBOOL ReadIndex(const TCHAR*& Start, INT& Index);
	FString ReadLongValue(const TCHAR* Start);
	UProperty* FindProperty(const TCHAR* Name);
	UConst* FindConst(const TCHAR* Name);
	void SetValue(UProperty* Property, INT Index, const FString& Value);
	void SetDelegate(UProperty* Property, BYTE* Place, const FString& Value);
	void Report(EName Kind, const TCHAR* Message);
};

static UBOOL ReadPair(const TCHAR** Text, const TCHAR* First, const TCHAR* Second)
{
	const TCHAR* Rest = *Text;
	if (!ParseCommand(&Rest, First) || !ParseCommand(&Rest, Second))
		return 0;
	*Text = Rest;
	return 1;
}

UBOOL ReadBegin(const TCHAR** Text, const TCHAR* What)	{ return ReadPair(Text, TEXT("BEGIN"), What); }
UBOOL ReadEnd(const TCHAR** Text, const TCHAR* What)	{ return ReadPair(Text, TEXT("END"), What); }

static void SkipBlanks(const TCHAR*& Text)
{
	while (*Text == ' ' || *Text == '\t')
		++Text;
}

static FString CutBlanks(const FString& Text)
{
	INT Length = Text.Len();
	while (Length && ((*Text)[Length - 1] == ' ' || (*Text)[Length - 1] == '\t'))
		--Length;
	return Text.Left(Length);
}

static UBOOL IsQuoted(const FString& Text)
{
	return Text.Len() > 1 && (*Text)[0] == '"' && (*Text)[Text.Len() - 1] == '"';
}

void FPropertyReader::Report(EName Kind, const TCHAR* Message)
{
	Warn->Logf(Kind, TEXT("%s: %s: %s"), Class->GetPathName(), Message, *Line);
}

const TCHAR* FPropertyReader::Read(const TCHAR* InText)
{
	Text = InText;
	UBOOL HasBrush = 0;
	const UBOOL IsBrush = Class->IsChildOf(ABrush::StaticClass());
	while (ParseLine(&Text, Line))
	{
		const TCHAR* Start = *Line;
		if ((IsBrush && ReadBegin(&Start, TEXT("Brush"))) || ReadBegin(&Start, TEXT("StaticMesh")))
			HasBrush |= Host && Host->ImportPart(*Line, Level, Outer, Text) && IsBrush;
		else if (ReadBegin(&Start, TEXT("Object")))
			ReadObject(Start);
		else if (ReadEnd(&Start, TEXT("Actor")) || ReadEnd(&Start, TEXT("DefaultProperties")) || (Depth && ReadEnd(&Start, TEXT("Object"))))
			break;
		else
			ReadProperty(Start);
	}
	if (HasBrush)
		Host->FinishBrush((ABrush*)Data);
	return Text;
}

// "Begin Object Class=Class Name=Name", and its properties up to the end of it.
void FPropertyReader::ReadObject(const TCHAR* Header)
{
	UObject* ObjectOuter = NULL;
	ParseObject<UObject>(Header, TEXT("Outer="), ObjectOuter, ANY_PACKAGE);
	if (!ObjectOuter)
		ObjectOuter = ClassDefaults ? Class : Outer;

	UClass* ObjectClass = NULL;
	if (!ParseObject<UClass>(Header, TEXT("Class="), ObjectClass, ANY_PACKAGE))
	{
		Report(NAME_Error, TEXT("There is no such class for an object"));
		for (INT Inner = 1; Inner > 0 && ParseLine(&Text, Line); )
		{
			const TCHAR* Start = *Line;
			Inner += ReadBegin(&Start, TEXT("Object")) - ReadEnd(&Start, TEXT("Object"));
		}
		return;
	}
	if (!(ObjectClass->ClassFlags & CLASS_Compiled))
		Warn->Logf(NAME_Error, TEXT("BEGIN OBJECT: Can't create subobject as Class %s hasn't been compiled yet."), ObjectClass->GetName());

	TCHAR Name[NAME_SIZE];
	DWORD Flags = ObjectClass->ClassFlags & CLASS_Localized ? RF_PerObjectLocalized : 0;
	FName ObjectName = NAME_None;
	if (Parse(Header, TEXT("Name="), Name, NAME_SIZE))
	{
		if (UObject* const Old = FindObject<UObject>(ObjectOuter, Name))
		{
			if (ClassDefaults && !appStrfind(Header, TEXT("Rename")))
				Warn->Logf(NAME_Error, TEXT("BEGIN OBJECT: name %s redefined."), Name);
			else
				Old->Rename();
		}
		ObjectName = FName(Name);
		Flags |= RF_Public;
	}
	UObject* const Object = UObject::StaticConstructObject(ObjectClass, ObjectOuter, ObjectName, Flags);
	Text = ImportPropertyText(ObjectClass, (BYTE*)Object, Level, Text, ObjectOuter, Warn, Depth + 1, Host, ClassDefaults);
}

UConst* FPropertyReader::FindConst(const TCHAR* Name)
{
	UClass* const Scope = Cast<UClass>(Outer);
	return FindField<UConst>(Scope ? Scope : Class, Name);
}

// The number behind a name, which can be a constant.
UBOOL FPropertyReader::ReadIndex(const TCHAR*& Start, INT& Index)
{
	Index = INDEX_NONE;
	if (*Start != '(' && *Start != '[')
		return 1;
	FString Number;
	for (++Start; *Start && *Start != ')' && *Start != ']'; ++Start)
		Number += *Start;
	if (!*Start)
	{
		Report(NAME_ExecWarning, TEXT("Missing ')' in default properties subscript"));
		return 0;
	}
	++Start;
	if (!appIsDigit(**Number))
	{
		UConst* const Const = FindConst(*Number);
		if (!Const)
		{
			Report(NAME_ExecWarning, TEXT("Invalid subscript in defaultproperties (must specify digit or const)"));
			return 0;
		}
		Number = Const->Value;
	}
	Index = appAtoi(*Number);
	return 1;
}

// Values in braces go over several lines. Blanks in them only count inside of quotes.
FString FPropertyReader::ReadLongValue(const TCHAR* Start)
{
	FString Value, Next;
	INT Depth = 0;
	UBOOL InQuotes = 0;
	do
	{
		if (!*Start)
		{
			if (!ParseLine(&Text, Next))
				break;
			Start = *Next;
			continue;
		}
		const TCHAR Letter = *Start++;
		if (Letter == '{' || Letter == '}')
			Depth += Letter == '{' ? 1 : -1;
		else if (Letter != '\t' && Letter != '\r' && Letter != '\n' && (InQuotes || Letter != ' '))
			Value += Letter;
		InQuotes ^= Letter == '"';
	}
	while (Depth);
	return Value;
}

UProperty* FPropertyReader::FindProperty(const TCHAR* Name)
{
	UProperty* const Property = FindField<UProperty>(Class, Name);
	return Property ? Property : FindField<UDelegateProperty>(Class, *GetDelegateVariable(Name));
}

void FPropertyReader::ReadProperty(const TCHAR* Start)
{
	SkipBlanks(Start);
	FString Name;
	while (*Start && *Start != '=' && *Start != '(' && *Start != '[')
		Name += *Start++;
	if (!*Start)
		return;
	Name = CutBlanks(Name);
	INT Index;
	if (!ReadIndex(Start, Index))
		return;
	SkipBlanks(Start);
	if (*Start != '=')
	{
		Report(NAME_ExecWarning, TEXT("Missing '=' in default properties assignment"));
		return;
	}
	++Start;
	SkipBlanks(Start);

	UProperty* const Property = FindProperty(*Name);
	if (!Property)
	{
		Report(NAME_Error, TEXT("Unknown property in defaults"));
		return;
	}
	if (Index >= Property->ArrayDim && !Property->IsA(UArrayProperty::StaticClass()))
	{
		Warn->Logf(NAME_Error, TEXT("%s: Out of bound array default property (%i/%i)"), Class->GetPathName(), Index, Property->ArrayDim);
		return;
	}
	if (Property->PropertyFlags & CPF_Transient)
		Report(NAME_Error, TEXT("Attempting to assign default value to transient property"));
	for (size_t i = 0; i < Known.size(); ++i)
		if (Known[i].first == Property && Known[i].second == Index)
		{
			Report(NAME_Error, TEXT("redundant data"));
			return;
		}
	Known.push_back(std::make_pair(Property, Index));

	FString Value = *Start == '{' ? ReadLongValue(Start) : FString(Start);
	if (!appStricmp(Property->GetName(), TEXT("Name")))
		return;
	Value = CutBlanks(Value);
	while (Value.Len() && (*Value)[Value.Len() - 1] == ';')
		Value = CutBlanks(Value.LeftChop(1));
	SetValue(Property, Index, Value);
}

void FPropertyReader::SetValue(UProperty* Property, INT Index, const FString& Value)
{
	const DWORD Flags = PPF_Delimited | PPF_CheckReferences;
	BYTE* Place = Data + Property->Offset;
	UArrayProperty* const ArrayProperty = Cast<UArrayProperty>(Property);
	if (ArrayProperty && Index != INDEX_NONE)
	{
		FArray* const Array = (FArray*)Place;
		Property = ArrayProperty->Inner;
		if (Index >= Array->Num())
			Array->AddZeroed(Property->ElementSize, Index - Array->Num() + 1);
		Place = (BYTE*)Array->GetData();
	}
	Place += Max(Index, 0) * Property->ElementSize;

	if (Property->IsA(UStrProperty::StaticClass()) && !IsQuoted(Value))
		Report(NAME_Error, TEXT("Missing '\"' in string default properties"));
	if (Property->IsA(UDelegateProperty::StaticClass()))
	{
		SetDelegate(Property, Place, Value);
		return;
	}
	const TCHAR* End = Property->ImportText(*Value, Place, Flags);
	if (End && End != *Value)
		return;
	if (UConst* const Const = FindConst(*Value))
	{
		End = Property->ImportText(*Const->Value, Place, Flags);
		if (End && End != *Const->Value)
			return;
	}
	Report(NAME_Warning, TEXT("Invalid property value in defaults"));
}

// "Object.Function", or only the function if it is one of the object itself.
void FPropertyReader::SetDelegate(UProperty* Property, BYTE* Place, const FString& Value)
{
	FString Path = Value;
	if (Value.InStr(TEXT(".")) == -1)
		Path = FString(Depth ? Outer->GetName() : Class->GetName()) + TEXT(".") + Value;
	FScriptDelegate* const Delegate = (FScriptDelegate*)Place;
	Delegate->Object = NULL;
	Delegate->FunctionName = NAME_None;
	Property->ImportText(*Path, Place, PPF_Delimited | PPF_CheckReferences);
	if (!Delegate->Object || Delegate->FunctionName == NAME_None)
		Report(NAME_Error, TEXT("Delegate assignment failed"));
}

const TCHAR* ImportPropertyText(UClass* Class, BYTE* Data, ULevel* Level, const TCHAR* Text, UObject* Outer,
	FFeedbackContext* Warn, INT Depth, FCompilerHost* Host, UBOOL ClassDefaults)
{
	guard(ImportPropertyText);
	return FPropertyReader(Class, Data, Level, Outer, Warn, Depth, Host, ClassDefaults).Read(Text);
	unguardf((TEXT("(%s)"), Class->GetPathName()));
}
