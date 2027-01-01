// Packages/Core/Properties of SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
//
// The variables of scripts: what all have in common, and those with a single value.
#include "CorePrivate.h"

IMPLEMENT_CLASS(UProperty);
IMPLEMENT_CLASS(UByteProperty);
IMPLEMENT_CLASS(UIntProperty);
IMPLEMENT_CLASS(UBoolProperty);
IMPLEMENT_CLASS(UFloatProperty);
IMPLEMENT_CLASS(UObjectProperty);
IMPLEMENT_CLASS(UClassProperty);
IMPLEMENT_CLASS(UNameProperty);
IMPLEMENT_CLASS(UStrProperty);
IMPLEMENT_CLASS(UDelegateProperty);

/*-----------------------------------------------------------------------------
	Words in texts.
-----------------------------------------------------------------------------*/

static INT HexValue(TCHAR Char)
{
	if (appIsDigit(Char))
		return Char - '0';
	Char |= 32;
	return Char >= 'a' && Char <= 'f' ? Char - 'a' + 10 : 0;
}

// Reads text in quotes, a word, or else a single character without going past it. NULL when it is broken or too long.
template <INT Size> static const TCHAR* ReadWord(const TCHAR* Text, TCHAR (&Word)[Size], bool bDots = false)
{
	INT Length = 0;
	if (*Text == '"')
	{
		for (++Text; *Text != '"'; )
		{
			if (!*Text || *Text == '\r' || *Text == '\n')
			{
				warnf(NAME_Warning, TEXT("A text without a closing quote"));
				return NULL;
			}
			TCHAR Char = *Text++;
			if (Char == '\\')
			{
				// A backslash, or the number of a character.
				if (*Text == '\\')
					++Text;
				else
				{
					Char = HexValue(Text[0]) * 16;
					if (*Text)
						Char += HexValue(*++Text);
					if (*Text)
						++Text;
				}
			}
			if (Length < Size - 1)
				Word[Length++] = Char;
		}
		++Text;
	}
	else if (appIsAlnum(*Text))
	{
		while (Length < Size - 1 && (appIsAlnum(*Text) || *Text == '_' || *Text == '-' || *Text == '[' || *Text == ']' || bDots && *Text == '.'))
			Word[Length++] = *Text++;
	}
	else
		Word[Length++] = *Text;

	if (Length >= Size - 1)
	{
		debugf(NAME_Warning, TEXT("A word is too long"));
		return NULL;
	}
	Word[Length] = 0;
	return Text;
}

/*-----------------------------------------------------------------------------
	UProperty.
-----------------------------------------------------------------------------*/

UProperty::UProperty()
:	UField(NULL), ArrayDim(1), NextRef(NULL)
{}

UProperty::UProperty(ECppProperty, INT InOffset, const TCHAR* InCategory, DWORD InFlags)
:	UField(NULL), ArrayDim(1), PropertyFlags(InFlags), Category(InCategory), Offset(InOffset), NextRef(NULL)
{
	GetOuterUField()->AddCppProperty(this);
}

void UProperty::Serialize(FArchive& Ar)
{
	guard(UProperty::Serialize);
	Super::Serialize(Ar);
	Ar << ArrayDim << PropertyFlags << Category;
	if (PropertyFlags & CPF_Net)
		Ar << RepOffset;
	if (Ar.IsLoading())
	{
		Offset = 0;
		ConstructorLinkNext = NULL;
	}
	unguardobj;
}

void UProperty::Place(INT Size, INT Alignment)
{
	ElementSize = Size;
	Offset = Align(GetOuterUField()->GetPropertiesSize(), Alignment);
}

UBOOL UProperty::NetSerializeItem(FArchive& Ar, UPackageMap* Map, void* Data) const
{
	SerializeItem(Ar, Data, 0);
	return 1;
}

UBOOL UProperty::ExportText(INT ArrayElement, TCHAR* ValueStr, BYTE* Data, BYTE* Delta, INT PortFlags) const
{
	guard(UProperty::ExportText);
	*ValueStr = 0;
	if (PortFlags & PPF_LocalizedOnly && !IsLocalized())
		return 0;
	if (Data != Delta && Matches(Data, Delta, ArrayElement))
		return 0;
	const INT Place = Offset + ArrayElement * ElementSize;
	ExportTextItem(ValueStr, Data + Place, Delta ? Delta + Place : NULL, PortFlags);
	return 1;
	unguardobj;
}

// The script compiler of the editor writes the headers for native classes with this. An FString in a class is an
// FStringNoInit there.
void UProperty::ExportCpp(FOutputDevice& Out, UBOOL IsLocal, UBOOL IsParm, UBOOL IsEvent, UBOOL IsStruct) const
{
	guard(UProperty::ExportCpp);
	const bool bText = IsA(UStrProperty::StaticClass()) != 0;
	const bool bBool = IsA(UBoolProperty::StaticClass()) != 0;
	const bool bOut = (PropertyFlags & CPF_OutParm) != 0;

	const TCHAR* Before = TEXT(" ");
	const TCHAR* Behind = TEXT("");
	bool bSize = ArrayDim != 1;
	if (IsParm)
	{
		if (ArrayDim > 1 && !bBool)
		{
			Before = TEXT("* ");
			bSize = false;
		}
		else if (bOut || bText)
			Before = TEXT("& ");
	}
	else if (bText)
	{
		if (IsLocal)
			bSize = false;
		else if (!IsStruct)
			Before = TEXT("NoInit ");
	}
	else if (bBool && !IsLocal && ArrayDim == 1)
		Behind = TEXT(":1");

	if (IsParm && bText && !bOut)
		Out.Log(TEXT("const "));
	ExportCppItem(Out, IsEvent || IsStruct);
	Out.Logf(TEXT("%s%s"), Before, GetName());
	if (bSize)
		Out.Logf(TEXT("[%i]"), ArrayDim);
	Out.Log(Behind);
	unguardobj;
}

void UProperty::CopySingleValue(void* Dest, void* Src, UObject* SuperObject) const
{
	appMemcpy(Dest, Src, ElementSize);
}

void UProperty::CopyCompleteValue(void* Dest, void* Src, UObject* SuperObject) const
{
	for (INT i = 0; i < GetSize(); i += ElementSize)
		CopySingleValue((BYTE*)Dest + i, (BYTE*)Src + i, SuperObject);
}

UBOOL UProperty::Port() const
{
	return GetSize() && GetFName() != NAME_Class
		&& (Category != NAME_None || !(PropertyFlags & (CPF_Transient | CPF_Native)));
}

BYTE UProperty::GetID() const
{
	return GetClass()->GetFName().GetIndex();
}

UBOOL UProperty::IsLocalized() const
{
	return (PropertyFlags & CPF_Localized) != 0;
}

/*-----------------------------------------------------------------------------
	Numbers.
-----------------------------------------------------------------------------*/

void UByteProperty::Serialize(FArchive& Ar)
{
	guard(UByteProperty::Serialize);
	Super::Serialize(Ar);
	Ar << Enum;
	unguardobj;
}

void UByteProperty::Link(FArchive& Ar, UProperty* Prev)		{ Place(sizeof(BYTE), sizeof(BYTE)); }

UBOOL UByteProperty::NetSerializeItem(FArchive& Ar, UPackageMap* Map, void* Data) const
{
	Ar.SerializeBits(Data, Enum ? appCeilLogTwo(Enum->Names.Num()) : 8);
	return 1;
}

void UByteProperty::ExportCppItem(FOutputDevice& Out, UBOOL IsEvent) const		{ Out.Log(TEXT("BYTE")); }

void UByteProperty::ExportTextItem(TCHAR* ValueStr, BYTE* PropertyValue, BYTE* DefaultValue, INT PortFlags) const
{
	if (!Enum)
		appSprintf(ValueStr, TEXT("%i"), *PropertyValue);
	else
		appStrcpy(ValueStr, *PropertyValue < Enum->Names.Num() ? *Enum->Names(*PropertyValue) : TEXT("(INVALID)"));
}

const TCHAR* UByteProperty::ImportText(const TCHAR* Buffer, BYTE* Data, INT PortFlags) const
{
	guard(UByteProperty::ImportText);
	if (Enum)
	{
		TCHAR Word[1024];
		Buffer = ReadWord(Buffer, Word);
		if (!Buffer)
			return NULL;
		const FName Name(Word, FNAME_Find);
		INT Index;
		if (Name != NAME_None && Enum->Names.FindItem(Name, Index))
		{
			*Data = Index;
			return Buffer;
		}
	}
	if (!appIsDigit(*Buffer))
		return NULL;
	*Data = appAtoi(Buffer);
	while (appIsDigit(*Buffer))
		++Buffer;
	return Buffer;
	unguardobj;
}

void UIntProperty::Link(FArchive& Ar, UProperty* Prev)
{
	guard(UIntProperty::Link);
	INT Size = sizeof(INT);
#if SERIAL_POINTER_INDEX
	// Some native variables are declared as int in the scripts and hold a pointer.
	if (GetOuterUField() == UObject::StaticClass() && !appStricmp(GetName(), TEXT("ObjectInternal")))
		Size = sizeof(PTRINT);
	else if (!appStricmp(GetName(), TEXT("ConstraintsVtbl")))
		Size = sizeof(PTRINT);
	else if (PropertyFlags & CPF_Native)
		for (const TCHAR* Pointer : { TEXT("ExecVtbl"), TEXT("vfOut"), TEXT("vfExec") })
			if (!appStricmp(GetName(), Pointer))
				Size = sizeof(PTRINT);
#endif
	Place(Size, sizeof(INT));
	unguardobj;
}

void UIntProperty::ExportCppItem(FOutputDevice& Out, UBOOL IsEvent) const		{ Out.Log(TEXT("INT")); }

void UIntProperty::ExportTextItem(TCHAR* ValueStr, BYTE* PropertyValue, BYTE* DefaultValue, INT PortFlags) const
{
	appSprintf(ValueStr, TEXT("%i"), *(INT*)PropertyValue);
}

// What is no number leaves the value as it is.
const TCHAR* UIntProperty::ImportText(const TCHAR* Buffer, BYTE* Data, INT PortFlags) const
{
	if (*Buffer == '-' || appIsDigit(*Buffer))
		*(INT*)Data = appAtoi(Buffer);
	while (*Buffer == '-' || appIsDigit(*Buffer))
		++Buffer;
	return Buffer;
}

void UFloatProperty::Link(FArchive& Ar, UProperty* Prev)	{ Place(sizeof(FLOAT), sizeof(FLOAT)); }

void UFloatProperty::ExportCppItem(FOutputDevice& Out, UBOOL IsEvent) const		{ Out.Log(TEXT("FLOAT")); }

void UFloatProperty::ExportTextItem(TCHAR* ValueStr, BYTE* PropertyValue, BYTE* DefaultValue, INT PortFlags) const
{
	appSprintf(ValueStr, TEXT("%f"), *(FLOAT*)PropertyValue);
}

const TCHAR* UFloatProperty::ImportText(const TCHAR* Buffer, BYTE* Data, INT PortFlags) const
{
	const auto IsPart = [](TCHAR Char) { return Char == '+' || Char == '-' || Char == '.' || appIsDigit(Char); };
	if (!IsPart(*Buffer))
		return Buffer;
	*(FLOAT*)Data = appAtof(Buffer);
	while (IsPart(*Buffer))
		++Buffer;
	return *Buffer == 'f' || *Buffer == 'F' ? Buffer + 1 : Buffer;
}

/*-----------------------------------------------------------------------------
	Bits.
-----------------------------------------------------------------------------*/

void UBoolProperty::Serialize(FArchive& Ar)
{
	guard(UBoolProperty::Serialize);
	Super::Serialize(Ar);
	if (!Ar.IsLoading() && !Ar.IsSaving())
		Ar << BitMask;
	unguardobj;
}

void UBoolProperty::Link(FArchive& Ar, UProperty* Prev)
{
	guard(UBoolProperty::Link);
	Place(sizeof(BITFIELD), sizeof(BITFIELD));
	BitMask = 1;

	// The next bit behind the variable before this one, if that is a bool with bits left.
	const UBoolProperty* const Neighbour = Cast<UBoolProperty>(Prev);
	if (Neighbour && GetOuterUField()->MergeBools() && Neighbour->BitMask << 1)
	{
		Offset = Neighbour->Offset;
		BitMask = Neighbour->BitMask << 1;
	}
	unguardobj;
}

void UBoolProperty::Set(void* Value, UBOOL NewValue) const
{
	BITFIELD& Bits = *(BITFIELD*)Value;
	Bits = NewValue ? Bits | BitMask : Bits & ~BitMask;
}

UBOOL UBoolProperty::Identical(const void* A, const void* B) const
{
	return !((*(const BITFIELD*)A ^ (B ? *(const BITFIELD*)B : 0)) & BitMask);
}

UBOOL UBoolProperty::HasValue(const BYTE* Data) const		{ return (*(const BITFIELD*)Data & BitMask) != 0; }
void UBoolProperty::ClearValue(BYTE* Data) const			{ Set(Data, 0); }

void UBoolProperty::CopySingleValue(void* Dest, void* Src, UObject* SuperObject) const
{
	Set(Dest, HasValue((BYTE*)Src));
}

void UBoolProperty::SerializeItem(FArchive& Ar, void* Value, INT MaxReadBytes) const
{
	BYTE Bit = HasValue((BYTE*)Value);
	Ar << Bit;
	Set(Value, Bit);
}

UBOOL UBoolProperty::NetSerializeItem(FArchive& Ar, UPackageMap* Map, void* Data) const
{
	BYTE Bit = HasValue((BYTE*)Data);
	Ar.SerializeBits(&Bit, 1);
	Set(Data, Bit);
	return 1;
}

void UBoolProperty::ExportCppItem(FOutputDevice& Out, UBOOL IsEvent) const		{ Out.Log(TEXT("BITFIELD")); }

void UBoolProperty::ExportTextItem(TCHAR* ValueStr, BYTE* PropertyValue, BYTE* DefaultValue, INT PortFlags) const
{
	if (PortFlags & PPF_Localized)
		appStrcpy(ValueStr, HasValue(PropertyValue) ? GTrue : GFalse);
	else
		appStrcpy(ValueStr, HasValue(PropertyValue) ? TEXT("True") : TEXT("False"));
}

const TCHAR* UBoolProperty::ImportText(const TCHAR* Buffer, BYTE* Data, INT PortFlags) const
{
	guard(UBoolProperty::ImportText);
	TCHAR Word[1024];
	Buffer = ReadWord(Buffer, Word);
	if (!Buffer)
		return NULL;
	if (!appStricmp(Word, TEXT("1")) || !appStricmp(Word, TEXT("True")) || !appStricmp(Word, GTrue))
		Set(Data, 1);
	else if (!appStricmp(Word, TEXT("0")) || !appStricmp(Word, TEXT("False")) || !appStricmp(Word, GFalse))
		Set(Data, 0);
	else
		return NULL;
	return Buffer;
	unguardobj;
}

/*-----------------------------------------------------------------------------
	Objects.
-----------------------------------------------------------------------------*/

// Whether a reference has to go. The object is told, so that the change can be undone.
static bool IsLost(UObject* Object, UObject* Destroyed)
{
	if (!Object)
		return false;
	check(Destroyed || Object->IsValid());
	if (Destroyed ? Object != Destroyed : !Object->IsPendingKill())
		return false;
	Object->Modify();
	return true;
}

void UObjectProperty::Serialize(FArchive& Ar)
{
	guard(UObjectProperty::Serialize);
	// Only now is it certain that the compiler has finished the class.
	if (Ar.IsSaving() && PropertyClass->ClassFlags & CLASS_AutoInstancedProps)
		PropertyFlags |= CPF_EditInline | CPF_ExportObject;
	Super::Serialize(Ar);
	Ar << PropertyClass;
	unguardobj;
}

void UObjectProperty::Link(FArchive& Ar, UProperty* Prev)
{
	guard(UObjectProperty::Link);
	Place(sizeof(UObject*), PROPERTY_ALIGNMENT);

	// Every object gets subobjects of its own.
	const DWORD Inline = CPF_EditInline | CPF_ExportObject;
	if ((PropertyFlags & Inline) == Inline || PropertyFlags & CPF_Automated)
		PropertyFlags |= CPF_NeedCtorLink;
	unguardobj;
}

void UObjectProperty::CopyCompleteValue(void* Dest, void* Src, UObject* SuperObject) const
{
	// Not while the scripts are compiled.
	const bool bOwn = SuperObject && PropertyFlags & CPF_NeedCtorLink && !(GIsEditor && GIsUCC);
	for (INT i = 0; i < ArrayDim; ++i)
	{
		UObject* Object = ((UObject**)Src)[i];
		if (Object && bOwn)
			Object = StaticConstructObject(Object->GetClass(), SuperObject->GetOuter(), NAME_None, 0, Object, GError, SuperObject);
		((UObject**)Dest)[i] = Object;
	}
}

UBOOL UObjectProperty::NetSerializeItem(FArchive& Ar, UPackageMap* Map, void* Data) const
{
	return Map->SerializeObject(Ar, PropertyClass, *(UObject**)Data);
}

UBOOL UObjectProperty::CleanupDestroyed(BYTE* Data, UObject* Destroyed) const
{
	guard(UObjectProperty::CleanupDestroyed);
	UBOOL bFound = 0;
	for (INT i = 0; i < ArrayDim; ++i)
	{
		UObject*& Object = ((UObject**)Data)[i];
		if (IsLost(Object, Destroyed))
		{
			Object = NULL;
			bFound = 1;
		}
	}
	return bFound;
	unguardobj;
}

void UObjectProperty::ExportCppItem(FOutputDevice& Out, UBOOL IsEvent) const
{
	Out.Logf(TEXT("class %s*"), PropertyClass->GetNameCPP());
}

void UObjectProperty::ExportTextItem(TCHAR* ValueStr, BYTE* PropertyValue, BYTE* DefaultValue, INT PortFlags) const
{
	if (const UObject* const Object = *(UObject**)PropertyValue)
		appSprintf(ValueStr, TEXT("%s'%s'"), Object->GetClass()->GetName(), Object->GetPathName());
	else
		appStrcpy(ValueStr, TEXT("None"));
}

// None, the name of an object, or Class'Package.Name'. Only the last form loads the object when it is missing.
const TCHAR* UObjectProperty::ImportText(const TCHAR* Buffer, BYTE* Data, INT PortFlags) const
{
	guard(UObjectProperty::ImportText);
	UObject*& Object = *(UObject**)Data;
	const auto Complain = [&](const TCHAR* What) -> const TCHAR*
	{
		if (PortFlags & PPF_CheckReferences)
			warnf(NAME_Error, TEXT("%s: %s '%s'"), GetFullName(), What, Buffer);
		return NULL;
	};

	TCHAR Word[1024], Name[1024];
	const TCHAR* End = ReadWord(Buffer, Word, true);
	if (!End)
		return NULL;
	if (!appStricmp(Word, TEXT("None")))
	{
		Object = NULL;
		return End;
	}

	while (*End == ' ')
		++End;
	if (*End != '\'')
	{
		Object = StaticFindObject(PropertyClass, ANY_PACKAGE, Word);
		return Object ? End : Complain(TEXT("unresolved reference to"));
	}

	End = ReadWord(End + 1, Name, true);
	if (!End || *End++ != '\'')
		return NULL;
	UClass* const Class = FindObject<UClass>(ANY_PACKAGE, Word);
	if (!Class)
		return Complain(TEXT("unresolved cast in"));
	Object = StaticFindObject(Class, ANY_PACKAGE, Name);
	if (!Object)
		Object = StaticLoadObject(Class, NULL, Name, NULL, LOAD_NoWarn, NULL);
	if (!Object)
		return Complain(TEXT("unresolved reference to"));
	if (!Object->GetClass()->IsChildOf(PropertyClass))
		Complain(TEXT("bad cast in"));
	return End;
	unguardobj;
}

void UClassProperty::Serialize(FArchive& Ar)
{
	guard(UClassProperty::Serialize);
	Super::Serialize(Ar);
	Ar << MetaClass;
	check(MetaClass);
	unguardobj;
}

const TCHAR* UClassProperty::ImportText(const TCHAR* Buffer, BYTE* Data, INT PortFlags) const
{
	guard(UClassProperty::ImportText);
	Buffer = UObjectProperty::ImportText(Buffer, Data, PortFlags);
	UClass*& Class = *(UClass**)Data;
	if (Buffer && Class && (Class->GetClass() != UClass::StaticClass() || !Class->IsChildOf(MetaClass)))
		Class = NULL;
	return Buffer;
	unguardobj;
}

/*-----------------------------------------------------------------------------
	Names and texts.
-----------------------------------------------------------------------------*/

void UNameProperty::Link(FArchive& Ar, UProperty* Prev)		{ Place(sizeof(FName), sizeof(FName)); }

void UNameProperty::ExportCppItem(FOutputDevice& Out, UBOOL IsEvent) const		{ Out.Log(TEXT("FName")); }

// An empty name or text in a longer text is left out, so that reading it leaves the inherited value alone.
void UNameProperty::ExportTextItem(TCHAR* ValueStr, BYTE* PropertyValue, BYTE* DefaultValue, INT PortFlags) const
{
	const TCHAR* const Name = **(FName*)PropertyValue;
	if (!(PortFlags & PPF_Delimited))
		appStrcpy(ValueStr, Name);
	else if (HasValue(PropertyValue))
		appSprintf(ValueStr, TEXT("\"%s\""), Name);
	else
		*ValueStr = 0;
}

const TCHAR* UNameProperty::ImportText(const TCHAR* Buffer, BYTE* Data, INT PortFlags) const
{
	guard(UNameProperty::ImportText);
	TCHAR Word[1024];
	Buffer = ReadWord(Buffer, Word, true);
	if (Buffer)
		*(FName*)Data = FName(Word);
	return Buffer;
	unguardobj;
}

void UStrProperty::Link(FArchive& Ar, UProperty* Prev)
{
	guard(UStrProperty::Link);
	Place(sizeof(FString), PROPERTY_ALIGNMENT);
	if (!(PropertyFlags & CPF_Native))
		PropertyFlags |= CPF_NeedCtorLink;
	unguardobj;
}

UBOOL UStrProperty::Identical(const void* A, const void* B) const
{
	return !appStricmp(**(const FString*)A, B ? **(const FString*)B : TEXT(""));
}

UBOOL UStrProperty::HasValue(const BYTE* Data) const							{ return ((const FString*)Data)->Len() > 0; }
void UStrProperty::SerializeItem(FArchive& Ar, void* Value, INT) const			{ Ar << *(FString*)Value; }

UBOOL UStrProperty::NetSerializeItem(FArchive& Ar, UPackageMap* Map, void* Data) const
{
	// The other side may have another language.
	FString& Text = *(FString*)Data;
	if (Ar.IsLoading())
	{
		Ar << Text;
		Text = appUnmarkLetters(*Text);
	}
	else
	{
		const INT Longest = 2048;		// That the other side accepts.
		FString Marked = appMarkLetters(*Text);
		Ar << (Marked.Len() < Longest ? Marked : Text);
	}
	return 1;
}

void UStrProperty::CopySingleValue(void* Dest, void* Src, UObject*) const		{ *(FString*)Dest = *(FString*)Src; }
void UStrProperty::ClearValue(BYTE* Data) const									{ ((FString*)Data)->Empty(); }

void UStrProperty::DestroyValue(void* Dest) const
{
	for (INT i = 0; i < ArrayDim; ++i)
		((FString*)Dest)[i].~FString();
}

void UStrProperty::ExportCppItem(FOutputDevice& Out, UBOOL IsEvent) const		{ Out.Log(TEXT("FString")); }

void UStrProperty::ExportTextItem(TCHAR* ValueStr, BYTE* PropertyValue, BYTE* DefaultValue, INT PortFlags) const
{
	// Not with appSprintf, that ends after 1024 characters.
	const bool bQuotes = PortFlags & PPF_Delimited && HasValue(PropertyValue);
	appStrcpy(ValueStr, bQuotes ? TEXT("\"") : TEXT(""));
	appStrcat(ValueStr, **(FString*)PropertyValue);
	if (bQuotes)
		appStrcat(ValueStr, TEXT("\""));
}

const TCHAR* UStrProperty::ImportText(const TCHAR* Buffer, BYTE* Data, INT PortFlags) const
{
	guard(UStrProperty::ImportText);
	FString& Value = *(FString*)Data;
	if (PortFlags & PPF_Delimited)
	{
		TCHAR Word[4096];
		ParseToken(Buffer, Word, ARRAY_COUNT(Word), 1);
		Value = Word;
	}
	else
		Value = Buffer;
	return Buffer;
	unguardobj;
}

/*-----------------------------------------------------------------------------
	Delegates.
-----------------------------------------------------------------------------*/

void UDelegateProperty::Serialize(FArchive& Ar)
{
	guard(UDelegateProperty::Serialize);
	Super::Serialize(Ar);
	Ar << Function;
	unguardobj;
}

void UDelegateProperty::Link(FArchive& Ar, UProperty* Prev)
{
	guard(UDelegateProperty::Link);
	Place(sizeof(FScriptDelegate), sizeof(INT));
	PropertyFlags |= CPF_NeedCtorLink;
	unguardobj;
}

UBOOL UDelegateProperty::Identical(const void* A, const void* B) const
{
	const FScriptDelegate& First = *(const FScriptDelegate*)A;
	const FScriptDelegate* const Second = (const FScriptDelegate*)B;
	return Second ? First.Object == Second->Object && First.FunctionName == Second->FunctionName : !First.Object;
}

UBOOL UDelegateProperty::HasValue(const BYTE* Data) const
{
	const FScriptDelegate& Value = *(const FScriptDelegate*)Data;
	return Value.Object && Value.FunctionName != NAME_None;
}

void UDelegateProperty::SerializeItem(FArchive& Ar, void* Value, INT) const		{ Ar << *(FScriptDelegate*)Value; }

void UDelegateProperty::ClearValue(BYTE* Data) const
{
	((FScriptDelegate*)Data)->Object = NULL;
	((FScriptDelegate*)Data)->FunctionName = NAME_None;
}

void UDelegateProperty::CopySingleValue(void* Dest, void* Src, UObject* SuperObject) const
{
	*(FScriptDelegate*)Dest = *(FScriptDelegate*)Src;
}

// The default value of a delegate names the class that has the function, not an object. The copy for a new object needs
// one: the object that is being made, when it is of that class, or the subobject in it that has the delegate.
//
//	OnChange=InternalOnChange							// A function of the class with these defaults.
//	Begin Object Class=moCheckBox Name=SomeCheckBox
//		OnChange=InternalOnChange						// Here too, the new object is what they are for.
//	End Object
//
// A delegate that a script has set may still refer to the default object. It gets the owner of the delegate as well.
void UDelegateProperty::CopyCompleteValue(void* Dest, void* Src, UObject* SuperObject) const
{
	const bool bNew = SuperObject && SuperObject->GetFName() != NAME_None;
	UObject* const Owner = GetOuter()->IsA(UClass::StaticClass()) ? (UObject*)((BYTE*)Dest - Offset) : NULL;
	for (INT i = 0; i < ArrayDim; ++i)
	{
		const FScriptDelegate& From = ((FScriptDelegate*)Src)[i];
		FScriptDelegate& To = ((FScriptDelegate*)Dest)[i];
		To = From;
		if (!bNew || From.FunctionName == NAME_None)
			continue;
		UClass* const Class = Cast<UClass>(From.Object);
		if (Class && SuperObject->IsA(Class))
			To.Object = SuperObject;
		else if (Owner && (!Class || Owner->IsA(Class)))
			To.Object = Owner;
	}
}

UBOOL UDelegateProperty::CleanupDestroyed(BYTE* Data, UObject* Destroyed) const
{
	guard(UDelegateProperty::CleanupDestroyed);
	UBOOL bFound = 0;
	for (INT i = 0; i < ArrayDim; ++i)
		if (IsLost(((FScriptDelegate*)Data)[i].Object, Destroyed))
		{
			ClearValue(Data + i * ElementSize);
			bFound = 1;
		}
	return bFound;
	unguardobj;
}

void UDelegateProperty::ExportCppItem(FOutputDevice& Out, UBOOL IsEvent) const		{ Out.Log(TEXT("FScriptDelegate")); }

void UDelegateProperty::ExportTextItem(TCHAR* ValueStr, BYTE* PropertyValue, BYTE* DefaultValue, INT PortFlags) const
{
	const FScriptDelegate& Value = *(FScriptDelegate*)PropertyValue;
	if (Value.Object)
		appSprintf(ValueStr, TEXT("%s.%s"), Value.Object->GetName(), *Value.FunctionName);
	else
		appStrcpy(ValueStr, TEXT("None.None"));
}

// The function of an object, if a call through this delegate fits it.
UFunction* UDelegateProperty::FindTarget(UObject* Object, const TCHAR* Name) const
{
	UClass* const Class = Cast<UClass>(Object) ? (UClass*)Object : Object->GetClass();
	UFunction* const Target = FindField<UFunction>(Class, Name);

	// The variable for the delegate Change is called __Change__Delegate.
	const FString Variable(GetName());
	UFunction* const Declared = FindField<UFunction>(CastChecked<UClass>(GetOuter()), *Variable.Mid(2, Variable.Len() - 12));
	if (!Target || !Declared || Target->NumParms != Declared->NumParms)
		return NULL;

	TFieldIterator<UProperty, CLASS_IsAUProperty> A(Target), B(Declared);
	for (INT i = 0; i < Declared->NumParms; ++i, ++A, ++B)
		if (A->GetClass() != B->GetClass() || (A->PropertyFlags ^ B->PropertyFlags) & CPF_OutParm)
			return NULL;
	return Target;
}

// Object.Function. A function that does not fit gives an empty delegate.
const TCHAR* UDelegateProperty::ImportText(const TCHAR* Buffer, BYTE* Data, INT PortFlags) const
{
	guard(UDelegateProperty::ImportText);
	const TCHAR* const Dot = appStrchr(Buffer, '.');
	const TCHAR* const End = Dot ? Dot + 1 : Buffer;
	INT Length = 0;
	while (Dot && (appIsAlnum(End[Length]) || End[Length] == '_'))
		++Length;

	ClearValue(Data);
	if (!Dot)
		return Buffer + appStrlen(Buffer);
	UObject* const Object = StaticFindObject(UObject::StaticClass(), ANY_PACKAGE, *FString(Buffer).Left(Dot - Buffer));
	if (UFunction* const Target = Object ? FindTarget(Object, *FString(End).Left(Length)) : NULL)
	{
		((FScriptDelegate*)Data)->Object = Object;
		((FScriptDelegate*)Data)->FunctionName = Target->GetFName();
	}
	return End + Length;
	unguardobj;
}
