// The parts of script as objects: classes with their states, functions, structures, enumerations and constants.
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#pragma once

enum { PROPERTY_ALIGNMENT = 4 };		// Of the variables of script, also where C++ would use more.

/*-----------------------------------------------------------------------------
	Parts of classes.
-----------------------------------------------------------------------------*/

// One element of a replicated variable.
struct FRepRecord
{
	UProperty*	Property;
	INT			Index;

	FRepRecord(UProperty* InProperty, INT InIndex) : Property(InProperty), Index(InIndex) {}
};

// A class that another one was compiled with, and what its text was like.
class CORE_API FDependency
{
public:
	UClass*	Class;
	UBOOL	Deep;
	DWORD	ScriptTextCRC;

	FDependency() {}
	FDependency(UClass* InClass, UBOOL InDeep);
	UBOOL IsUpToDate();
	CORE_API friend FArchive& operator<<(FArchive& Ar, FDependency& Dependency);
};

// Where the code of a state goes on after GotoState with a label. The list stands in the code and ends with NAME_None.
struct CORE_API FLabelEntry
{
	FName	Name;
	INT		iCode;

	FLabelEntry(FName InName, INT InCode) : Name(InName), iCode(InCode) {}
	friend FArchive& operator<<(FArchive& Ar, FLabelEntry& Label)	{ return Ar << Label.Name << Label.iCode; }
};

/*-----------------------------------------------------------------------------
	The objects.
	The constructors leave out what they do not set: the memory of an object was filled before, with zeros if it is new.
-----------------------------------------------------------------------------*/

// Everything that has a name in script. What belongs to one structure, function or class is a list.
class CORE_API UField : public UObject
{
	DECLARE_ABSTRACT_CLASS(UField, UObject, 0, Core)
	NO_DEFAULT_CONSTRUCTOR(UField)

	UField*	SuperField;			// What it extends.
	UField*	Next;

	UField(ENativeConstructor, UClass* InClass, const TCHAR* InName, const TCHAR* InPackageName, DWORD InFlags, UField* InSuperField);
	UField(UField* InSuperField);

	void Serialize(FArchive& Ar);
	void PostLoad();
	void Register();

	virtual void AddCppProperty(UProperty* Property);
	virtual UBOOL MergeBools()			{ return 1; }	// Whether several bools share 4 bytes.
	virtual void Bind() {}								// Finds the C++ side.
	virtual UClass* GetOwnerClass() const;
	virtual INT GetPropertiesSize()		{ return 0; }
};

enum EStructFlags
{
	STRUCT_Native		= 1,
	STRUCT_Export		= 2,
	STRUCT_Transient	= 4,
};

// Something with variables and maybe with code.
class CORE_API UStruct : public UField
{
	DECLARE_CLASS(UStruct, UField, 0, Core)
	NO_DEFAULT_CONSTRUCTOR(UStruct)

	UField*			Children;			// Variables and the rest.
	INT				PropertiesSize;
	TArray<BYTE>	Script;

	// For the compiler.
	UTextBuffer*	ScriptText;
	UTextBuffer*	CppText;
	INT				Line, TextPos;
	DWORD			StructFlags;
	DWORD			ScriptTextCRC;		// 0 until somebody asks.

	// Lists that only exist in memory, also with the variables of what it extends: see UProperty.
	UProperty*		RefLink;
	UProperty*		PropertyLink;
	UProperty*		ConstructorLink;

	UStruct(ENativeConstructor, INT InSize, const TCHAR* InName, const TCHAR* InPackageName, DWORD InFlags, UStruct* InSuperStruct);
	UStruct(UStruct* InSuperStruct);

	void Serialize(FArchive& Ar);
	void Destroy();
	void AddCppProperty(UProperty* Property);

	// What it has the variables of. A function does not have those of the one that it replaces.
	virtual UStruct* GetInheritanceSuper()			{ return GetSuperStruct(); }

	// Makes the lists. It also finds the place of each variable if Props is set, otherwise C++ has said where they are.
	virtual void Link(FArchive& Ar, UBOOL Props);

	// Values in the form of memory: one variable after the other, for structures in packages and for archives that only look.
	virtual void SerializeBin(FArchive& Ar, BYTE* Data, INT MaxReadBytes);

	// Values with their names, and only those that are not like in the default object of DefaultsClass.
	virtual void SerializeTaggedProperties(FArchive& Ar, BYTE* Data, UClass* DefaultsClass);

	// See UProperty::CleanupDestroyed.
	virtual void CleanupDestroyed(BYTE* Data);
	virtual UBOOL CleanupDestroyed(BYTE* Data, UObject* Destroyed);

	// One expression of the code at iCode, with all that belong to it. Moves iCode behind it.
	virtual EExprToken SerializeExpr(INT& iCode, FArchive& Ar);

	INT GetPropertiesSize()							{ return PropertiesSize; }
	void SetPropertiesSize(INT NewSize)				{ PropertiesSize = NewSize; }
	DWORD GetScriptTextCRC();
	virtual TCHAR* GetNameCPP();
	UStruct* GetSuperStruct() const					{ return (UStruct*)SuperField; }
	UBOOL IsChildOf(const UStruct* Base) const
	{
		for (const UStruct* Struct = this; Struct; Struct = Struct->GetSuperStruct())
			if (Struct == Base)
				return 1;
		return 0;
	}
	UBOOL StructCompare(const void* A, const void* B);
};

class CORE_API UFunction : public UStruct
{
	DECLARE_CLASS(UFunction, UStruct, CLASS_IsAUFunction, Core)
	DECLARE_WITHIN(UState)
	NO_DEFAULT_CONSTRUCTOR(UFunction)

	DWORD	FunctionFlags;
	_WORD	iNative;				// Its number, if it is native and has one.
	_WORD	RepOffset;				// Where the class holds the condition of the replication.
	BYTE	OperPrecedence;
	FName	FriendlyName;			// For operators, that have another name inside.

	// Only in memory.
	BYTE	NumParms;
	_WORD	ParmsSize;
	_WORD	ReturnValueOffset;		// MAXWORD without a result.
	void (UObject::*Func)(FFrame& TheStack, RESULT_DECL);

	UFunction(UFunction* InSuperFunction);

	void Serialize(FArchive& Ar);
	void Bind();
	UBOOL MergeBools()								{ return 0; }
	UStruct* GetInheritanceSuper()					{ return NULL; }

	UFunction* GetSuperFunction() const				{ return (UFunction*)SuperField; }
	UProperty* GetReturnProperty();
};

class CORE_API UState : public UStruct
{
	DECLARE_CLASS(UState, UStruct, CLASS_IsAUState, Core)
	NO_DEFAULT_CONSTRUCTOR(UState)

	QWORD					ProbeMask;			// The functions with a number that it has,
	QWORD					IgnoreMask;			// and those that it does not ignore.
	TMap<FName, UFunction*>	FuncMap;
	_WORD					LabelTableOffset;	// In the code. MAXWORD without labels.
	DWORD					StateFlags;

	UState(ENativeConstructor, INT InSize, const TCHAR* InName, const TCHAR* InPackageName, DWORD InFlags, UState* InSuperState);
	UState(UState* InSuperState);

	void Serialize(FArchive& Ar);
	UBOOL MergeBools()								{ return 1; }
	UStruct* GetInheritanceSuper()					{ return GetSuperState(); }

	UState* GetSuperState() const					{ return (UState*)SuperField; }
};

class CORE_API UEnum : public UField
{
	DECLARE_CLASS(UEnum, UField, 0, Core)
	DECLARE_WITHIN(UStruct)
	NO_DEFAULT_CONSTRUCTOR(UEnum)

	TArray<FName> Names;

	UEnum(UEnum* InSuperEnum);
	void Serialize(FArchive& Ar);

	UEnum* GetSuperEnum() const						{ return (UEnum*)SuperField; }
};

class CORE_API UConst : public UField
{
	DECLARE_CLASS(UConst, UField, 0, Core)
	DECLARE_WITHIN(UStruct)
	NO_DEFAULT_CONSTRUCTOR(UConst)

	FString Value;

	UConst(UConst* InSuperConst, const TCHAR* InValue);
	void Serialize(FArchive& Ar);

	UConst* GetSuperConst() const					{ return (UConst*)SuperField; }
};

class CORE_API UClass : public UState
{
	DECLARE_CLASS(UClass, UState, 0, Core)
	DECLARE_WITHIN(UPackage)

	DWORD				ClassFlags;
	UClass*				ClassWithin;				// What its objects are inside of.
	FName				ClassConfigName;			// The settings file. A pointer to its name until the class is registered.
	TArray<BYTE>		Defaults;					// The default object.
	TArray<FRepRecord>	ClassReps;					// Replicated variables, those of the base class first.
	TArray<UField*>		NetFields;					// Variables and functions that go over the network, only its own.
	TArray<FDependency>	Dependencies;
	TArray<FName>		PackageImports;
	TArray<FName>		HideCategories;				// In the property windows of the editor.
	TArray<FName>		DependentOn;
	FString				DefaultPropText;
	_WORD				ClassUnique;				// For names of new objects.

	void (*ClassConstructor)(void*);
	void (UObject::*ClassStaticConstructor)();

	UClass();
	UClass(UClass* InSuperClass);
	UClass(ENativeConstructor, DWORD InSize, DWORD InClassFlags, UClass* InSuperClass, UClass* InWithinClass, FGuid InGuid,
		const TCHAR* InName, const TCHAR* InPackageName, const TCHAR* InConfigName, DWORD InFlags,
		void (*InClassConstructor)(void*), void (UObject::*InClassStaticConstructor)());

	void Serialize(FArchive& Ar);
	void PostLoad();
	void Destroy();
	void Register();
	void LanguageChange();
	void Bind();
	void Link(FArchive& Ar, UBOOL Props);
	UBOOL MergeBools()								{ return 1; }
	UStruct* GetInheritanceSuper()					{ return GetSuperClass(); }
	TCHAR* GetNameCPP();

	void AddDependency(UClass* InClass, UBOOL InDeep);
	UBOOL HasNativesToExport(UObject* Outer);
	UClass* GetSuperClass() const					{ return (UClass*)SuperField; }

	// The default object, or a variable in it.
	BYTE* GetDefaults(INT Offset = 0)
	{
		check(Defaults.Num() == PropertiesSize);
		return (BYTE*)Defaults.GetData() + Offset;
	}
	BYTE* GetDefaultsSafe(INT Offset = 0)			{ return GetDefaults(Offset); }
	template <class T> T* GetDefaultObject()		{ return (T*)Defaults.GetData(); }
	UObject* GetDefaultObject()						{ return GetDefaultObject<UObject>(); }
	class AActor* GetDefaultActor()					{ return GetDefaultObject<AActor>(); }

private:
	// Whoever calls this for a class most likely wants IsChildOf.
	UBOOL IsA(UClass* Parent) const					{ return UObject::IsA(Parent); }
};

/*-----------------------------------------------------------------------------
	Lists.
-----------------------------------------------------------------------------*/

// The members of one kind, also those of what the structure extends. A flag that all classes of this kind have is faster.
template <class T, EClassFlags Flag = CLASS_None> class TFieldIterator
{
public:
	TFieldIterator(UStruct* InStruct) : Struct(InStruct), Field(InStruct ? InStruct->Children : NULL)	{ Find(); }

	operator UBOOL() const		{ return Field != NULL; }
	void operator++()			{ Field = Field->Next; Find(); }
	T* operator*() const		{ return (T*)Field; }
	T* operator->() const		{ return (T*)Field; }
	UStruct* GetStruct() const	{ return Struct; }

private:
	UStruct*	Struct;
	UField*		Field;

	void Find()
	{
		while (Struct)
		{
			for (; Field; Field = Field->Next)
				if (Flag != CLASS_None ? Field->GetClass()->ClassFlags & Flag : Field->IsA(T::StaticClass()))
					return;
			Struct = Struct->GetInheritanceSuper();
			Field = Struct ? Struct->Children : NULL;
		}
	}
};

// Adds the objects that values of the type name and that are always read with them: textures, meshes and the like.
CORE_API void FindPrecachedObjects(UStruct* Type, BYTE* Data, TArray<UObject*>& Found);
