// Packages/Core/Properties of SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
//
// The variables of scripts. A property describes one variable of a class, structure or function: where its value lies in
// the memory of the object and what can be done with it.
//
// A static array, var int A[4], is one property with an ArrayDim of 4. The functions for a "value" or an "item" treat one
// element, those for a "complete value" the whole array.
#pragma once

// How values are written as text and read back.
enum EPropertyPortFlags
{
	PPF_Localized		= 1,	// For the user: True and False in their language.
	PPF_Delimited		= 2,	// Part of a longer text: names and texts stand in quotes.
	PPF_CheckReferences	= 4,	// Complain about objects that do not exist.
	PPF_LocalizedOnly	= 8,	// For a file with translations. A list in it changes items instead of replacing all.
};

class CORE_API UProperty : public UField
{
	DECLARE_ABSTRACT_CLASS(UProperty, UField, CLASS_IsAUProperty, Core)
	DECLARE_WITHIN(UField)

	// Saved in the package.
	_WORD		ArrayDim;
	_WORD		ElementSize;			// Not saved, it follows from the type.
	DWORD		PropertyFlags;
	FName		Category;				// Heading in the property windows of the editor.
	_WORD		RepOffset;				// Where the script holds the condition of the replication.
	_WORD		RepIndex;

	// Only in memory.
	INT			Offset;					// From the start of the object, structure or parameters.
	UProperty*	PropertyLinkNext;
	UProperty*	ConstructorLinkNext;	// The next one whose values own memory.
	UProperty*	NextRef;				// The next one with references to objects.
	UProperty*	RepOwner;				// The one that stands for all with the same condition of replication.

	UProperty();
	UProperty(ECppProperty, INT InOffset, const TCHAR* InCategory, DWORD InFlags);

	void Serialize(FArchive& Ar);

	// Finds the place of the variable behind those that its owner has so far.
	virtual void Link(FArchive& Ar, UProperty* Prev) {}

	// Comparison. B may be NULL, that stands for a value of zeros.
	virtual UBOOL Identical(const void* A, const void* B) const = 0;
	virtual UBOOL HasValue(const BYTE* Data) const = 0;

	// Files and network.
	virtual void SerializeItem(FArchive& Ar, void* Value, INT MaxReadBytes = 0) const = 0;
	virtual UBOOL NetSerializeItem(FArchive& Ar, UPackageMap* Map, void* Data) const;

	// Text. ImportText gives the end of what it has read, NULL when that was no value.
	virtual void ExportTextItem(TCHAR* ValueStr, BYTE* PropertyValue, BYTE* DefaultValue, INT PortFlags) const = 0;
	virtual const TCHAR* ImportText(const TCHAR* Buffer, BYTE* Data, INT PortFlags) const = 0;

	// Data and Delta are the objects, not the values. Gives 0 when the value is like the one in Delta.
	virtual UBOOL ExportText(INT ArrayElement, TCHAR* ValueStr, BYTE* Data, BYTE* Delta, INT PortFlags) const;

	// Headers for C++.
	virtual void ExportCpp(FOutputDevice& Out, UBOOL IsLocal, UBOOL IsParm, UBOOL IsEvent, UBOOL IsStruct) const;
	virtual void ExportCppItem(FOutputDevice& Out, UBOOL IsEvent = 0) const = 0;

	// SuperObject is the object that is being made. Subobjects are copied for it instead of being shared.
	virtual void CopySingleValue(void* Dest, void* Src, UObject* SuperObject = NULL) const;
	virtual void CopyCompleteValue(void* Dest, void* Src, UObject* SuperObject = NULL) const;
	virtual void ClearValue(BYTE* Data) const = 0;
	virtual void DestroyValue(void* Dest) const {}		// Gives back memory of the complete value.

	// Removes references to Destroyed, or to everything that is about to be deleted. Gives whether there was one.
	virtual UBOOL CleanupDestroyed(BYTE* Data, UObject* Destroyed = NULL) const { return 0; }

	virtual UBOOL Port() const;			// Whether it is written as text at all.
	virtual BYTE GetID() const;			// The type in front of a value in a package.
	virtual UBOOL IsLocalized() const;	// Whether translations contain it or a part of it.

	UBOOL Matches(const void* A, const void* B, INT ArrayIndex) const
	{
		const INT Place = Offset + ArrayIndex * ElementSize;
		return Identical((const BYTE*)A + Place, B ? (const BYTE*)B + Place : NULL);
	}
	INT GetSize() const			{ return ArrayDim * ElementSize; }
	UBOOL ShouldSerializeValue(FArchive& Ar) const
	{
		return !(PropertyFlags & CPF_Native)
			&& !(PropertyFlags & CPF_Transient && Ar.IsPersistent())
			&& !(PropertyFlags & CPF_Deprecated && (Ar.IsSaving() || Ar.IsTrans()))
			&& Ar.ShouldSerializeProperty(this);
	}

protected:
	void Place(INT Size, INT Alignment);
};

// What the variables have in common whose value is a plain C++ value.
template <class T> class TValueProperty : public UProperty
{
public:
	TValueProperty() {}
	TValueProperty(ECppProperty, INT InOffset, const TCHAR* InCategory, DWORD InFlags)
	:	UProperty(EC_CppProperty, InOffset, InCategory, InFlags)
	{}

	static T Nothing()												{ return T(0); }
	UBOOL Identical(const void* A, const void* B) const				{ return *(const T*)A == (B ? *(const T*)B : Nothing()); }
	UBOOL HasValue(const BYTE* Data) const							{ return *(const T*)Data != Nothing(); }
	void ClearValue(BYTE* Data) const								{ *(T*)Data = Nothing(); }
	void SerializeItem(FArchive& Ar, void* Value, INT) const		{ Ar << *(T*)Value; }
	void CopySingleValue(void* Dest, void* Src, UObject*) const		{ *(T*)Dest = *(T*)Src; }
	void CopyCompleteValue(void* Dest, void* Src, UObject*) const
	{
		if (ArrayDim == 1)
			*(T*)Dest = *(T*)Src;
		else
			appMemcpy(Dest, Src, ArrayDim * ElementSize);
	}
};
template <> inline FName TValueProperty<FName>::Nothing()			{ return NAME_None; }

// A number from 0 to 255, or a value of an enumeration.
class CORE_API UByteProperty : public TValueProperty<BYTE>
{
	DECLARE_CLASS(UByteProperty, UProperty, CLASS_IsAUProperty, Core)

	UEnum* Enum;

	UByteProperty() {}
	UByteProperty(ECppProperty, INT InOffset, const TCHAR* InCategory, DWORD InFlags, UEnum* InEnum = NULL)
	:	TValueProperty(EC_CppProperty, InOffset, InCategory, InFlags), Enum(InEnum)
	{}

	void Serialize(FArchive& Ar);
	void Link(FArchive& Ar, UProperty* Prev);
	UBOOL NetSerializeItem(FArchive& Ar, UPackageMap* Map, void* Data) const;
	void ExportCppItem(FOutputDevice& Out, UBOOL IsEvent = 0) const;
	void ExportTextItem(TCHAR* ValueStr, BYTE* PropertyValue, BYTE* DefaultValue, INT PortFlags) const;
	const TCHAR* ImportText(const TCHAR* Buffer, BYTE* Data, INT PortFlags) const;
};

class CORE_API UIntProperty : public TValueProperty<INT>
{
	DECLARE_CLASS(UIntProperty, UProperty, CLASS_IsAUProperty, Core)

	UIntProperty() {}
	UIntProperty(ECppProperty, INT InOffset, const TCHAR* InCategory, DWORD InFlags)
	:	TValueProperty(EC_CppProperty, InOffset, InCategory, InFlags)
	{}

	void Link(FArchive& Ar, UProperty* Prev);
	void ExportCppItem(FOutputDevice& Out, UBOOL IsEvent = 0) const;
	void ExportTextItem(TCHAR* ValueStr, BYTE* PropertyValue, BYTE* DefaultValue, INT PortFlags) const;
	const TCHAR* ImportText(const TCHAR* Buffer, BYTE* Data, INT PortFlags) const;
};

// One bit. Neighbouring ones share a number of 32 bits.
class CORE_API UBoolProperty : public UProperty
{
	DECLARE_CLASS(UBoolProperty, UProperty, CLASS_IsAUProperty | CLASS_IsAUBoolProperty, Core)

	BITFIELD BitMask;

	UBoolProperty() {}
	UBoolProperty(ECppProperty, INT InOffset, const TCHAR* InCategory, DWORD InFlags)
	:	UProperty(EC_CppProperty, InOffset, InCategory, InFlags), BitMask(1)
	{}

	void Serialize(FArchive& Ar);
	void Link(FArchive& Ar, UProperty* Prev);
	UBOOL Identical(const void* A, const void* B) const;
	UBOOL HasValue(const BYTE* Data) const;
	void SerializeItem(FArchive& Ar, void* Value, INT MaxReadBytes) const;
	UBOOL NetSerializeItem(FArchive& Ar, UPackageMap* Map, void* Data) const;
	void ExportCppItem(FOutputDevice& Out, UBOOL IsEvent = 0) const;
	void ExportTextItem(TCHAR* ValueStr, BYTE* PropertyValue, BYTE* DefaultValue, INT PortFlags) const;
	const TCHAR* ImportText(const TCHAR* Buffer, BYTE* Data, INT PortFlags) const;
	void CopySingleValue(void* Dest, void* Src, UObject* SuperObject = NULL) const;
	void ClearValue(BYTE* Data) const;

private:
	void Set(void* Value, UBOOL NewValue) const;
};

class CORE_API UFloatProperty : public TValueProperty<FLOAT>
{
	DECLARE_CLASS(UFloatProperty, UProperty, CLASS_IsAUProperty, Core)

	UFloatProperty() {}
	UFloatProperty(ECppProperty, INT InOffset, const TCHAR* InCategory, DWORD InFlags)
	:	TValueProperty(EC_CppProperty, InOffset, InCategory, InFlags)
	{}

	void Link(FArchive& Ar, UProperty* Prev);
	void ExportCppItem(FOutputDevice& Out, UBOOL IsEvent = 0) const;
	void ExportTextItem(TCHAR* ValueStr, BYTE* PropertyValue, BYTE* DefaultValue, INT PortFlags) const;
	const TCHAR* ImportText(const TCHAR* Buffer, BYTE* Data, INT PortFlags) const;
};

// A reference to an object, or none.
class CORE_API UObjectProperty : public TValueProperty<UObject*>
{
	DECLARE_CLASS(UObjectProperty, UProperty, CLASS_IsAUProperty | CLASS_IsAUObjectProperty, Core)

	class UClass* PropertyClass;		// What it may refer to.

	UObjectProperty() {}
	UObjectProperty(ECppProperty, INT InOffset, const TCHAR* InCategory, DWORD InFlags, UClass* InClass)
	:	TValueProperty(EC_CppProperty, InOffset, InCategory, InFlags), PropertyClass(InClass)
	{}

	void Serialize(FArchive& Ar);
	void Link(FArchive& Ar, UProperty* Prev);
	UBOOL NetSerializeItem(FArchive& Ar, UPackageMap* Map, void* Data) const;
	void ExportCppItem(FOutputDevice& Out, UBOOL IsEvent = 0) const;
	void ExportTextItem(TCHAR* ValueStr, BYTE* PropertyValue, BYTE* DefaultValue, INT PortFlags) const;
	const TCHAR* ImportText(const TCHAR* Buffer, BYTE* Data, INT PortFlags) const;
	void CopyCompleteValue(void* Dest, void* Src, UObject* SuperObject = NULL) const;
	UBOOL CleanupDestroyed(BYTE* Data, UObject* Destroyed = NULL) const;
};

// A reference to a class: class<MetaClass>.
class CORE_API UClassProperty : public UObjectProperty
{
	DECLARE_CLASS(UClassProperty, UObjectProperty, 0, Core)

	class UClass* MetaClass;

	UClassProperty() {}
	UClassProperty(ECppProperty, INT InOffset, const TCHAR* InCategory, DWORD InFlags, UClass* InMetaClass)
	:	UObjectProperty(EC_CppProperty, InOffset, InCategory, InFlags, UClass::StaticClass()), MetaClass(InMetaClass)
	{}

	void Serialize(FArchive& Ar);
	const TCHAR* ImportText(const TCHAR* Buffer, BYTE* Data, INT PortFlags) const;
	BYTE GetID() const		{ return NAME_ObjectProperty; }
};

class CORE_API UNameProperty : public TValueProperty<FName>
{
	DECLARE_CLASS(UNameProperty, UProperty, CLASS_IsAUProperty, Core)

	UNameProperty() {}
	UNameProperty(ECppProperty, INT InOffset, const TCHAR* InCategory, DWORD InFlags)
	:	TValueProperty(EC_CppProperty, InOffset, InCategory, InFlags)
	{}

	void Link(FArchive& Ar, UProperty* Prev);
	void ExportCppItem(FOutputDevice& Out, UBOOL IsEvent = 0) const;
	void ExportTextItem(TCHAR* ValueStr, BYTE* PropertyValue, BYTE* DefaultValue, INT PortFlags) const;
	const TCHAR* ImportText(const TCHAR* Buffer, BYTE* Data, INT PortFlags) const;
};

class CORE_API UStrProperty : public UProperty
{
	DECLARE_CLASS(UStrProperty, UProperty, CLASS_IsAUProperty, Core)

	UStrProperty() {}
	UStrProperty(ECppProperty, INT InOffset, const TCHAR* InCategory, DWORD InFlags)
	:	UProperty(EC_CppProperty, InOffset, InCategory, InFlags)
	{}

	void Link(FArchive& Ar, UProperty* Prev);
	UBOOL Identical(const void* A, const void* B) const;
	UBOOL HasValue(const BYTE* Data) const;
	void SerializeItem(FArchive& Ar, void* Value, INT MaxReadBytes) const;
	UBOOL NetSerializeItem(FArchive& Ar, UPackageMap* Map, void* Data) const;
	void ExportCppItem(FOutputDevice& Out, UBOOL IsEvent = 0) const;
	void ExportTextItem(TCHAR* ValueStr, BYTE* PropertyValue, BYTE* DefaultValue, INT PortFlags) const;
	const TCHAR* ImportText(const TCHAR* Buffer, BYTE* Data, INT PortFlags) const;
	void CopySingleValue(void* Dest, void* Src, UObject* SuperObject = NULL) const;
	void ClearValue(BYTE* Data) const;
	void DestroyValue(void* Dest) const;
};

// A function of an object, to be called later.
class CORE_API UDelegateProperty : public UProperty
{
	DECLARE_CLASS(UDelegateProperty, UProperty, CLASS_IsAUProperty, Core)

	UFunction* Function;

	UDelegateProperty() {}
	UDelegateProperty(ECppProperty, INT InOffset, const TCHAR* InCategory, DWORD InFlags)
	:	UProperty(EC_CppProperty, InOffset, InCategory, InFlags)
	{}

	void Serialize(FArchive& Ar);
	void Link(FArchive& Ar, UProperty* Prev);
	UBOOL Identical(const void* A, const void* B) const;
	UBOOL HasValue(const BYTE* Data) const;
	void SerializeItem(FArchive& Ar, void* Value, INT MaxReadBytes) const;
	void ExportCppItem(FOutputDevice& Out, UBOOL IsEvent = 0) const;
	void ExportTextItem(TCHAR* ValueStr, BYTE* PropertyValue, BYTE* DefaultValue, INT PortFlags) const;
	const TCHAR* ImportText(const TCHAR* Buffer, BYTE* Data, INT PortFlags) const;
	void CopySingleValue(void* Dest, void* Src, UObject* SuperObject = NULL) const;
	void CopyCompleteValue(void* Dest, void* Src, UObject* SuperObject = NULL) const;
	void ClearValue(BYTE* Data) const;
	UBOOL CleanupDestroyed(BYTE* Data, UObject* Destroyed = NULL) const;

private:
	UFunction* FindTarget(UObject* Object, const TCHAR* Name) const;
};

// A dynamic array: array<Inner>. The value is a TArray.
class CORE_API UArrayProperty : public UProperty
{
	DECLARE_CLASS(UArrayProperty, UProperty, CLASS_IsAUProperty, Core)

	UProperty* Inner;

	UArrayProperty() {}
	UArrayProperty(ECppProperty, INT InOffset, const TCHAR* InCategory, DWORD InFlags)
	:	UProperty(EC_CppProperty, InOffset, InCategory, InFlags)
	{}

	void Serialize(FArchive& Ar);
	void AddCppProperty(UProperty* Property);
	void Link(FArchive& Ar, UProperty* Prev);
	UBOOL Identical(const void* A, const void* B) const;
	UBOOL HasValue(const BYTE* Data) const;
	void SerializeItem(FArchive& Ar, void* Value, INT MaxReadBytes) const;
	UBOOL NetSerializeItem(FArchive& Ar, UPackageMap* Map, void* Data) const;
	void ExportCppItem(FOutputDevice& Out, UBOOL IsEvent = 0) const;
	void ExportTextItem(TCHAR* ValueStr, BYTE* PropertyValue, BYTE* DefaultValue, INT PortFlags) const;
	const TCHAR* ImportText(const TCHAR* Buffer, BYTE* Data, INT PortFlags) const;
	void CopyCompleteValue(void* Dest, void* Src, UObject* SuperObject = NULL) const;
	void ClearValue(BYTE* Data) const;
	void DestroyValue(void* Dest) const;
	UBOOL CleanupDestroyed(BYTE* Data, UObject* Destroyed = NULL) const;
	UBOOL IsLocalized() const;

private:
	BYTE* Item(const void* Array, INT Index) const;
	void Trim(FArray& Array, INT Count) const;
};

// A structure that lies in its owner.
class CORE_API UStructProperty : public UProperty
{
	DECLARE_CLASS(UStructProperty, UProperty, CLASS_IsAUProperty, Core)

	class UStruct* Struct;

	UStructProperty() {}
	UStructProperty(ECppProperty, INT InOffset, const TCHAR* InCategory, DWORD InFlags, UStruct* InStruct)
	:	UProperty(EC_CppProperty, InOffset, InCategory, InFlags), Struct(InStruct)
	{}

	void Serialize(FArchive& Ar);
	void Link(FArchive& Ar, UProperty* Prev);
	UBOOL Identical(const void* A, const void* B) const;
	UBOOL HasValue(const BYTE* Data) const;
	void SerializeItem(FArchive& Ar, void* Value, INT MaxReadBytes) const;
	UBOOL NetSerializeItem(FArchive& Ar, UPackageMap* Map, void* Data) const;
	void ExportCppItem(FOutputDevice& Out, UBOOL IsEvent = 0) const;
	void ExportTextItem(TCHAR* ValueStr, BYTE* PropertyValue, BYTE* DefaultValue, INT PortFlags) const;
	const TCHAR* ImportText(const TCHAR* Buffer, BYTE* Data, INT PortFlags) const;
	void CopySingleValue(void* Dest, void* Src, UObject* SuperObject = NULL) const;
	void CopyCompleteValue(void* Dest, void* Src, UObject* SuperObject = NULL) const;
	void ClearValue(BYTE* Data) const;
	void DestroyValue(void* Dest) const;
	UBOOL CleanupDestroyed(BYTE* Data, UObject* Destroyed = NULL) const;
	UBOOL IsLocalized() const;

private:
	const TCHAR* ImportIndex(const TCHAR* Buffer, const TCHAR* Member, INT& Index) const;
};

// The first two arguments of a property for a variable that C++ knows.
#define CPP_PROPERTY(name)	EC_CppProperty, (INT)__builtin_offsetof(ThisClass, name)

/*-----------------------------------------------------------------------------
	What needs to know classes and properties.
-----------------------------------------------------------------------------*/

template <class T> T* FindFieldNamed(UStruct* Owner, const FName& Name)
{
	for (TFieldIterator<T> It(Owner); It; ++It)
		if (It->GetFName() == Name)
			return *It;
	return NULL;
}
template <class T> T* FindField(UStruct* Owner, const TCHAR* FieldName)
{
	const FName Name(FieldName, FNAME_Find);
	return Name != NAME_None ? FindFieldNamed<T>(Owner, Name) : NULL;
}

inline UBOOL UStruct::StructCompare(const void* A, const void* B)
{
	for (TFieldIterator<UProperty, CLASS_IsAUProperty> It(this); It; ++It)
		for (INT i = 0; i < It->ArrayDim; ++i)
			if (!It->Matches(A, B, i))
				return 0;
	return 1;
}

// Everything is an object of no class and lies in no object.
FORCEINLINE UBOOL UObject::IsA(UClass* SomeBase) const
{
	const UClass* Type = Class;
	while (Type && Type != SomeBase)
		Type = (const UClass*)Type->SuperField;
	return Type || !SomeBase;
}
FORCEINLINE UBOOL UObject::IsIn(UObject* SomeOuter) const
{
	const UObject* Object = GetOuter();
	while (Object && Object != SomeOuter)
		Object = Object->GetOuter();
	return Object || !SomeOuter;
}

// Whether the present state wants to hear of an event. Only some names can be switched off.
FORCEINLINE UBOOL UObject::IsProbing(FName ProbeName)
{
	const INT Index = ProbeName.GetIndex();
	return Index < NAME_PROBEMIN || Index >= NAME_PROBEMAX || !StateFrame
		|| StateFrame->ProbeMask & (QWORD)1 << (Index - NAME_PROBEMIN);
}
