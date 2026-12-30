// Variables with their names: only those with other values than the defaults are in a package, in any order.
// Package/ObjectStream and NObject of SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "CorePrivate.h"

// The first package version whose lists of variables end with a reference to nothing instead of the name None.
enum { VER_EndWithReference = 148 };

// Counts what a value will need in the package that Target writes.
class FValueSize : public FArchive
{
public:
	INT Size;

	FValueSize(FArchive& InTarget) : Size(0), Target(InTarget)
	{
		ArIsSaving		= Target.IsSaving();
		ArIsPersistent	= Target.IsPersistent();
	}
	UBOOL ShouldSerializeProperty(const UProperty* Property)	{ return Target.ShouldSerializeProperty(Property); }
	void Serialize(void* Data, INT Bytes)						{ Size += Bytes; }
	FArchive& operator<<(UObject*& Object)						{ return Number(Target.MapObject(Object)); }
	FArchive& operator<<(FName& Name)							{ return Number(Target.MapName(&Name)); }

private:
	FArchive& Target;

	FArchive& Number(INT Index)									{ return *this << AR_INDEX(Index); }
};

// What stands before the value.
//
// The kind and how long the value is share a byte:
//	bits 0-3	the kind, a number of NAME_ByteProperty and those behind it,
//	bits 4-6	the length: 1, 2, 4, 12 or 16 bytes, or it follows in 1, 2 or 4 bytes,
//	bit 7		whether the number of an element follows. For a bool it is the value, which has no bytes of its own.
struct FVariableTag
{
	FName		Name;
	UProperty*	Reference;		// Instead of a name.
	BYTE		Type;
	FName		StructName;
	INT			Size;
	INT			Element;
	UBOOL		High;

	FVariableTag() : Name(NAME_None), Reference(NULL), Type(0), StructName(NAME_None), Size(0), Element(0), High(0) {}

	// False at the end of the list.
	UBOOL Load(FArchive& Ar)
	{
		BYTE ByReference = 0;
		if (Ar.Ver() >= VER_EndWithReference)
			Ar << ByReference;
		if (ByReference)
		{
			UObject* Object = NULL;
			Ar << Object;
			if (!Object)
				return 0;
			Reference = Cast<UProperty>(Object);
			Name = Object->GetFName();
		}
		else
		{
			Ar << Name;
			if (Name == NAME_None)
				return 0;
		}

		BYTE Info;
		Ar << Info;
		Type = Info & 15;
		High = Info >> 7;
		if (Type == NAME_StructProperty && !ByReference)
			Ar << StructName;
		BYTE ShortSize;
		_WORD WordSize;
		switch (Info >> 4 & 7)
		{
		case 0:	Size = 1;							break;
		case 1:	Size = 2;							break;
		case 2:	Size = 4;							break;
		case 3:	Size = 12;							break;
		case 4:	Size = 16;							break;
		case 5:	Ar << ShortSize; Size = ShortSize;	break;
		case 6:	Ar << WordSize; Size = WordSize;	break;
		case 7:	Ar << Size;							break;
		}
		if (High && Type != NAME_BoolProperty)
			LoadElement(Ar);
		return 1;
	}

	void Save(FArchive& Ar)
	{
		BYTE ByReference = 0;
		if (Ar.Ver() >= VER_EndWithReference)
			Ar << ByReference;
		Ar << Name;

		BYTE Length;
		switch (Size)
		{
		case 1:		Length = 0;	break;
		case 2:		Length = 1;	break;
		case 4:		Length = 2;	break;
		case 12:	Length = 3;	break;
		case 16:	Length = 4;	break;
		default:	Length = Size <= MAXBYTE ? 5 : Size <= MAXWORD ? 6 : 7;
		}
		BYTE Info = Type | Length << 4 | (High ? 128 : 0);
		Ar << Info;
		if (Type == NAME_StructProperty)
			Ar << StructName;
		BYTE ShortSize = Size;
		_WORD WordSize = Size;
		if (Length == 5)
			Ar << ShortSize;
		else if (Length == 6)
			Ar << WordSize;
		else if (Length == 7)
			Ar << Size;
		if (High && Type != NAME_BoolProperty)
			SaveElement(Ar);
	}

	static void SaveEnd(FArchive& Ar)
	{
		if (Ar.Ver() >= VER_EndWithReference)
		{
			BYTE ByReference = 1;
			UObject* Nothing = NULL;
			Ar << ByReference << Nothing;
		}
		else
		{
			FName Nothing(NAME_None);
			Ar << Nothing;
		}
	}

private:
	// One byte below 128, two below 16384, otherwise four. The highest bits of the first tell which. High bytes come first.
	void LoadElement(FArchive& Ar)
	{
		BYTE Byte;
		Ar << Byte;
		INT More = 0;
		if (Byte < 0x80)
			Element = Byte;
		else if (Byte < 0xC0)
		{
			Element = Byte & 0x3F;
			More = 1;
		}
		else
		{
			Element = Byte & 0x3F;
			More = 3;
		}
		while (More--)
		{
			Ar << Byte;
			Element = Element << 8 | Byte;
		}
	}

	void SaveElement(FArchive& Ar)
	{
		const INT Bytes = Element < 0x80 ? 1 : Element < 0x4000 ? 2 : 4;
		const DWORD Coded = Element | (Bytes == 2 ? 0x8000u : Bytes == 4 ? 0xC0000000u : 0);
		for (INT Shift = Bytes * 8 - 8; Shift >= 0; Shift -= 8)
		{
			BYTE Byte = Coded >> Shift;
			Ar << Byte;
		}
	}
};

// The variable of a tag. Mostly it is behind the last one, because they were saved in the same order.
static UProperty* FindVariable(UStruct* Struct, const FVariableTag& Tag, UProperty* Last)
{
	auto Fits = [&](UProperty* Property)
	{
		return Tag.Reference ? Property == Tag.Reference : Property->GetFName() == Tag.Name;
	};
	if (Last && Tag.Element && Fits(Last))
		return Last;
	UProperty* const Start = Last ? Last->PropertyLinkNext : Struct->PropertyLink;
	for (UProperty* Property = Start; Property; Property = Property->PropertyLinkNext)
		if (Fits(Property))
			return Property;
	for (UProperty* Property = Struct->PropertyLink; Property && Property != Start; Property = Property->PropertyLinkNext)
		if (Fits(Property))
			return Property;
	return NULL;
}

static void LoadValue(FArchive& Ar, UProperty* Property, BYTE* Value, const FVariableTag& Tag, INT MaxReadBytes)
{
	if (UBoolProperty* Bool = Cast<UBoolProperty>(Property, CLASS_IsAUBoolProperty))
	{
		check(Bool->BitMask);
		if (Tag.High)
			*(BITFIELD*)Value |= Bool->BitMask;
		else
			*(BITFIELD*)Value &= ~Bool->BitMask;
	}
	else
		Property->SerializeItem(Ar, Value, MaxReadBytes);
}

// False if the variable is not there any more or is another kind now. Nothing was read then.
static UBOOL LoadVariable(UStruct* Struct, FArchive& Ar, BYTE* Data, UProperty* Property, const FVariableTag& Tag)
{
	if (!Property)
	{
		debugf(NAME_Warning, TEXT("%s has no variable %s"), Struct->GetFullName(), *Tag.Name);
		return 0;
	}
	BYTE* const Value = Data + Property->Offset + Tag.Element * Property->ElementSize;
	UArrayProperty* const Array = Cast<UArrayProperty>(Property);
	if (Array && Tag.Type != NAME_ArrayProperty && Tag.Type == Array->Inner->GetID())
	{
		// It had a fixed number of elements once.
		FArray* const Elements = (FArray*)(Data + Property->Offset);
		const INT ElementSize = Array->Inner->ElementSize;
		if (Elements->Num() <= Tag.Element)
			Elements->AddZeroed(ElementSize, Tag.Element + 1 - Elements->Num());
		LoadValue(Ar, Array->Inner, (BYTE*)Elements->GetData() + Tag.Element * ElementSize, Tag, 0);
		return 1;
	}
	if (Tag.Element >= Property->ArrayDim)
	{
		debugf(NAME_Warning, TEXT("%s of %s has %i elements, not %i"), *Tag.Name, Struct->GetName(), Property->ArrayDim, Tag.Element + 1);
		return 0;
	}
	if (Tag.Type == NAME_ByteProperty && Property->GetID() == NAME_FloatProperty)
	{
		BYTE Byte;
		Ar << Byte;
		*(FLOAT*)Value = Byte;
		return 1;
	}
	if (Tag.Type != Property->GetID())
	{
		debugf(NAME_Warning, TEXT("%s of %s is of type %i, not %i"), *Tag.Name, Struct->GetName(), Property->GetID(), Tag.Type);
		return 0;
	}
	if (Tag.Type == NAME_StructProperty && !Tag.Reference)
	{
		UStruct* const Type = CastChecked<UStructProperty>(Property)->Struct;
		if (Type->GetFName() != Tag.StructName)
		{
			debugf(NAME_Warning, TEXT("%s of %s is a %s, not a %s"), *Tag.Name, Struct->GetName(), Type->GetName(), *Tag.StructName);
			return 0;
		}
	}
	if (!Property->ShouldSerializeValue(Ar))
		return 0;
	LoadValue(Ar, Property, Value, Tag, Tag.Size);
	return 1;
}

void UStruct::SerializeTaggedProperties(FArchive& Ar, BYTE* Data, UClass* DefaultsClass)
{
	FName Current(NAME_None);
	guard(UStruct::SerializeTaggedProperties);
	check(Ar.IsLoading() || Ar.IsSaving());

	if (Ar.IsLoading())
	{
		UProperty* Last = NULL;
		for (FVariableTag Tag; Tag.Load(Ar); Tag = FVariableTag())
		{
			Current = Tag.Name;
			UProperty* const Property = FindVariable(this, Tag, Last);
			if (Property)
				Last = Property;
			if (!LoadVariable(this, Ar, Data, Property, Tag))
			{
				BYTE Skipped;
				for (INT i = 0; i < Tag.Size; ++i)
					Ar << Skipped;
			}
		}
		return;
	}

	BYTE* const Defaults = DefaultsClass ? (BYTE*)DefaultsClass->Defaults.GetData() : NULL;
	const INT DefaultsSize = DefaultsClass ? DefaultsClass->Defaults.Num() : 0;
	// A structure without defaults has everything written, a class what is not zero.
	const UBOOL bAll = !Defaults && !IsA(UClass::StaticClass());
	for (UProperty* Property = PropertyLink; Property; Property = Property->PropertyLinkNext)
	{
		if (!Property->ShouldSerializeValue(Ar))
			continue;
		Current = Property->GetFName();
		for (INT Element = 0; Element < Property->ArrayDim; ++Element)
		{
			const INT Offset = Property->Offset + Element * Property->ElementSize;
			if (!bAll && Property->Matches(Data, Offset + Property->ElementSize <= DefaultsSize ? Defaults : NULL, Element))
				continue;

			UBoolProperty* const Bool = Cast<UBoolProperty>(Property, CLASS_IsAUBoolProperty);
			FVariableTag Tag;
			Tag.Name	= Current;
			Tag.Type	= Property->GetID();
			Tag.Element	= Element;
			Tag.High	= Element || Bool && *(BITFIELD*)(Data + Offset) & Bool->BitMask;
			if (UStructProperty* StructProperty = Cast<UStructProperty>(Property))
				Tag.StructName = StructProperty->Struct->GetFName();
			if (!Bool)
			{
				FValueSize Count(Ar);
				Property->SerializeItem(Count, Data + Offset, 0);
				Tag.Size = Count.Size;
			}
			Tag.Save(Ar);
			if (!Bool)
				Property->SerializeItem(Ar, Data + Offset, 0);
		}
	}
	FVariableTag::SaveEnd(Ar);
	unguardf((TEXT("(%s of %s)"), *Current, GetFullName()));
}
