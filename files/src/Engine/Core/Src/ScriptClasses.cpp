// The parts of script as objects: how they are made, loaded and put together.
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "CorePrivate.h"

IMPLEMENT_CLASS(UField);
IMPLEMENT_CLASS(UStruct);
IMPLEMENT_CLASS(UFunction);
IMPLEMENT_CLASS(UState);
IMPLEMENT_CLASS(UEnum);
IMPLEMENT_CLASS(UConst);
IMPLEMENT_CLASS(UClass);

// The first package versions
enum
{
	VER_FriendlyNameInFunctions	= 138,		// where only functions have a second name, and states a list of their functions,
	VER_NoClassGuid				= 139,		// without a number for each class,
	VER_ClassPools				= 141,		// and the only one with the size of a store of unused objects.
};

/*-----------------------------------------------------------------------------
	Fields.
-----------------------------------------------------------------------------*/

UField::UField(ENativeConstructor, UClass* InClass, const TCHAR* InName, const TCHAR* InPackageName, DWORD InFlags, UField* InSuperField)
	: UObject(EC_NativeConstructor, InClass, InName, InPackageName, InFlags), SuperField(InSuperField), Next(NULL)
{
}

UField::UField(UField* InSuperField) : SuperField(InSuperField)
{
}

void UField::Register()
{
	guard(UField::Register);
	Super::Register();
	if (SuperField)
		SuperField->ConditionalRegister();
	unguard;
}

void UField::Serialize(FArchive& Ar)
{
	guard(UField::Serialize);
	Super::Serialize(Ar);
	Ar << SuperField << Next;
	unguardobj;
}

void UField::PostLoad()
{
	guard(UField::PostLoad);
	Super::PostLoad();
	Bind();
	unguardobj;
}

UClass* UField::GetOwnerClass() const
{
	const UObject* Owner = this;
	while (Owner->GetClass() != UClass::StaticClass())
		Owner = Owner->GetOuter();
	return (UClass*)Owner;
}

void UField::AddCppProperty(UProperty* Property)
{
	appErrorf(TEXT("%s can't have the variable %s"), GetFullName(), Property->GetName());
}

UEnum::UEnum(UEnum* InSuperEnum) : UField(InSuperEnum)
{
}

void UEnum::Serialize(FArchive& Ar)
{
	guard(UEnum::Serialize);
	Super::Serialize(Ar);
	Ar << Names;
	unguardobj;
}

UConst::UConst(UConst* InSuperConst, const TCHAR* InValue) : UField(InSuperConst), Value(InValue)
{
}

void UConst::Serialize(FArchive& Ar)
{
	guard(UConst::Serialize);
	Super::Serialize(Ar);
	Ar << Value;
	unguardobj;
}

/*-----------------------------------------------------------------------------
	Structures.
-----------------------------------------------------------------------------*/

UStruct::UStruct(ENativeConstructor, INT InSize, const TCHAR* InName, const TCHAR* InPackageName, DWORD InFlags, UStruct* InSuperStruct)
	: UField(EC_NativeConstructor, UClass::StaticClass(), InName, InPackageName, InFlags, InSuperStruct)
	, Children(NULL), PropertiesSize(InSize)
	, ScriptText(NULL), CppText(NULL), Line(0), TextPos(0)
	, RefLink(NULL), PropertyLink(NULL), ConstructorLink(NULL)
{
}

UStruct::UStruct(UStruct* InSuperStruct)
	: UField(InSuperStruct), PropertiesSize(InSuperStruct ? InSuperStruct->GetPropertiesSize() : 0), RefLink(NULL)
{
}

void UStruct::Destroy()
{
	guard(UStruct::Destroy);
	Script.Empty();
	Super::Destroy();
	unguard;
}

void UStruct::Serialize(FArchive& Ar)
{
	guard(UStruct::Serialize);
	Super::Serialize(Ar);

	Ar << ScriptText << Children;
	if (Ar.Ver() < VER_FriendlyNameInFunctions)
	{
		FName FriendlyName;
		Ar << FriendlyName;
	}
	Ar << CppText << Line << TextPos;

	INT Size = Script.Num();
	Ar.CountBytes(Size, Size);
	Ar << Size;
	if (Ar.IsLoading())
	{
		Script.Empty(Size);
		Script.Add(Size);
	}
	INT iCode = 0;
	while (iCode < Size)
		SerializeExpr(iCode, Ar);
	if (iCode != Size)
		appErrorf(TEXT("The code of %s has %i bytes, not %i"), GetFullName(), iCode, Size);
	Ar.ThisContainsCode();

	if (Ar.IsLoading())
		Link(Ar, 1);
	unguardobj;
}

void UStruct::AddCppProperty(UProperty* Property)
{
	Property->Next = Children;
	Children = Property;
}

// Whether the values can have objects in them. Any array counts.
static UBOOL MayHoldObjects(UProperty* Property)
{
	UClass* const Type = Property->GetClass();
	return Type == UObjectProperty::StaticClass() || Type == UClassProperty::StaticClass() || Type == UStructProperty::StaticClass()
		|| Type == UArrayProperty::StaticClass() || Type == UDelegateProperty::StaticClass();
}

// Finds the variables that are replicated under the same condition. They all get the last one of them as RepOwner,
// so that a connection asks for the condition only once.
static void ShareConditions(const TArray<UProperty*>& Properties)
{
	struct FCondition
	{
		UProperty*	Owner;
		const BYTE*	Code;
		INT			Size;
	};
	TArray<FCondition> Conditions;
	for (INT i = Properties.Num() - 1; i >= 0; --i)
	{
		UProperty* const Property = Properties(i);
		if (!(Property->PropertyFlags & CPF_Net))
			continue;
		UClass* const Class = Property->GetOwnerClass();
		FArchive Nowhere;
		INT End = Property->RepOffset;
		Class->SerializeExpr(End, Nowhere);
		const FCondition Condition = { Property, &Class->Script(Property->RepOffset), End - Property->RepOffset };

		Property->RepOwner = NULL;
		for (INT j = 0; j < Conditions.Num() && !Property->RepOwner; ++j)
			if (Conditions(j).Size == Condition.Size && !appMemcmp(Conditions(j).Code, Condition.Code, Condition.Size))
				Property->RepOwner = Conditions(j).Owner;
		if (!Property->RepOwner)
		{
			Property->RepOwner = Property;
			Conditions.AddItem(Condition);
		}
	}
}

void UStruct::Link(FArchive& Ar, UBOOL Props)
{
	guard(UStruct::Link);

	// The variables of its own.
	if (Props)
	{
		PropertiesSize = 0;
		if (UStruct* Base = GetInheritanceSuper())
		{
			Ar.Preload(Base);
			PropertiesSize = Align(Base->GetPropertiesSize(), PROPERTY_ALIGNMENT);
		}
	}
	UProperty* Previous = NULL;
	for (UField* Field = Children; Field; Field = Field->Next)
	{
		if (Props)
			Ar.Preload(Field);
		if (Field->GetOuter() != this)
			break;
		UProperty* const Property = Cast<UProperty>(Field, CLASS_IsAUProperty);
		if (!Property)
			continue;
		UBoolProperty* const Bool = Cast<UBoolProperty>(Property, CLASS_IsAUBoolProperty);
		const INT CppOffset = Property->Offset;
		const BITFIELD CppMask = Bool ? Bool->BitMask : 0;
		Property->Link(Ar, Previous);
		Previous = Property;
		if (Props)
			PropertiesSize = Property->Offset + Property->GetSize();
		else
		{
			Property->Offset = CppOffset;
			if (Bool)
				Bool->BitMask = CppMask;
		}
	}
	if (Props)
		PropertiesSize = Align(PropertiesSize, PROPERTY_ALIGNMENT);

	// The lists. Variables of the base are in those of several structures, but what comes behind them is always the same.
	TArray<UProperty*> Properties;
	UProperty** NextRef = &RefLink;
	UProperty** NextConstructor = &ConstructorLink;
	UProperty** NextProperty = &PropertyLink;
	for (TFieldIterator<UProperty, CLASS_IsAUProperty> It(this); It; ++It)
	{
		Properties.AddItem(*It);
		*NextProperty = *It;
		NextProperty = &It->PropertyLinkNext;
		if (MayHoldObjects(*It))
		{
			*NextRef = *It;
			NextRef = &It->NextRef;
		}
		if (It->PropertyFlags & CPF_NeedCtorLink)
		{
			*NextConstructor = *It;
			NextConstructor = &It->ConstructorLinkNext;
		}
	}
	*NextRef = *NextConstructor = *NextProperty = NULL;

	if (!GIsEditor)
		ShareConditions(Properties);
	unguardobj;
}

void UStruct::SerializeBin(FArchive& Ar, BYTE* Data, INT MaxReadBytes)
{
	UProperty* Property = NULL;
	guard(UStruct::SerializeBin);

	// Structures in old packages may have been shorter.
	enum { VER_WholeStructs = 118 };
	const UBOOL MayEnd = MaxReadBytes && Ar.IsLoading() && Ar.Ver() < VER_WholeStructs;
	const INT End = MayEnd ? Ar.Tell() + MaxReadBytes : 0;
	for (Property = PropertyLink; Property; Property = Property->PropertyLinkNext)
	{
		if (!Property->ShouldSerializeValue(Ar))
			continue;
		for (INT Element = 0; Element < Property->ArrayDim; ++Element)
			if (!MayEnd || Ar.Tell() < End)
				Property->SerializeItem(Ar, Data + Property->Offset + Element * Property->ElementSize, 0);
			else
				debugf(NAME_Warning, TEXT("A saved %s has no %s"), GetName(), Property->GetName());
	}
	unguardf((TEXT("(%s of %s)"), Property ? Property->GetName() : TEXT("None"), GetFullName()));
}

// The editor changes classes, and then the list of references is not up to date.
UBOOL UStruct::CleanupDestroyed(BYTE* Data, UObject* Destroyed)
{
	guard(UStruct::CleanupDestroyed);
	UBOOL Found = 0;
	if (GIsEditor)
		for (TFieldIterator<UProperty, CLASS_IsAUProperty> It(this); It; ++It)
			Found |= It->CleanupDestroyed(Data + It->Offset, Destroyed);
	else
		for (UProperty* Property = RefLink; Property; Property = Property->NextRef)
			Found |= Property->CleanupDestroyed(Data + Property->Offset, Destroyed);
	return Found;
	unguardobj;
}

void UStruct::CleanupDestroyed(BYTE* Data)
{
	guard(UStruct::CleanupDestroyed);
	if (GIsEditor)
		for (TFieldIterator<UProperty, CLASS_IsAUProperty> It(this); It; ++It)
			It->CleanupDestroyed(Data + It->Offset);
	else
		for (UProperty* Property = RefLink; Property; Property = Property->NextRef)
			Property->CleanupDestroyed(Data + Property->Offset);
	unguardobj;
}

DWORD UStruct::GetScriptTextCRC()
{
	if (!ScriptTextCRC && ScriptText)
		ScriptTextCRC = appStrCrc(*ScriptText->Text);
	return ScriptTextCRC;
}

TCHAR* UStruct::GetNameCPP()
{
	TCHAR* const Name = appStaticString1024();
	appSprintf(Name, TEXT("F%s"), GetName());
	return Name;
}

/*-----------------------------------------------------------------------------
	Functions.
-----------------------------------------------------------------------------*/

UFunction::UFunction(UFunction* InSuperFunction) : UStruct(InSuperFunction)
{
}

void UFunction::Serialize(FArchive& Ar)
{
	guard(UFunction::Serialize);
	Super::Serialize(Ar);
	Ar << iNative << OperPrecedence << FunctionFlags;
	if (FunctionFlags & FUNC_Net)
		Ar << RepOffset;
	if (Ar.IsLoading() && Ar.Ver() < VER_FriendlyNameInFunctions)
		FriendlyName = GetFName();
	else
		Ar << FriendlyName;

	if (Ar.IsLoading())
	{
		// Parameters come before the other variables.
		NumParms = 0;
		ParmsSize = 0;
		ReturnValueOffset = MAXWORD;
		for (UProperty* Parm = Cast<UProperty>(Children); Parm && Parm->PropertyFlags & CPF_Parm; Parm = Cast<UProperty>(Parm->Next))
		{
			++NumParms;
			ParmsSize = Parm->Offset + Parm->GetSize();
			if (Parm->PropertyFlags & CPF_ReturnParm)
				ReturnValueOffset = Parm->Offset;
		}
	}
	unguardobj;
}

void UFunction::Bind()
{
	guard(UFunction::Bind);
	if (!(FunctionFlags & FUNC_Native))
	{
		check(!iNative);
		Func = &UObject::ProcessInternal;
	}
	else if (iNative)
	{
		check(iNative < EX_Max && GNatives[iNative]);
		Func = GNatives[iNative];
	}
	else
	{
		UClass* const Class = GetOwnerClass();
		UPackage* const Package = Class->GetOuterUPackage();
		TCHAR Export[256];
		appSnprintf(Export, ARRAY_COUNT(Export), TEXT("int%sexec%s"), Class->GetNameCPP(), GetName());
		Native* Found = (Native*)Package->GetDllExport(Export, 0);
		if (!Found)
		{
			// A name has the case of its first use anywhere, like the key Delete for the function delete.
			TCHAR LowerExport[256];
			appSnprintf(LowerExport, ARRAY_COUNT(LowerExport), TEXT("int%sexec%s"), Class->GetNameCPP(), *FString(GetName()).Locs());
			Found = (Native*)Package->GetDllExport(LowerExport, 0);
		}
		if (!Found)
			Found = (Native*)Package->GetDllExport(Export, 1);		// Says that it is missing.
		if (Found)
			Func = *Found;
	}
	unguardobj;
}

UProperty* UFunction::GetReturnProperty()
{
	for (TFieldIterator<UProperty, CLASS_IsAUProperty> It(this); It && It->PropertyFlags & CPF_Parm; ++It)
		if (It->PropertyFlags & CPF_ReturnParm)
			return *It;
	return NULL;
}

/*-----------------------------------------------------------------------------
	States.
-----------------------------------------------------------------------------*/

UState::UState(ENativeConstructor, INT InSize, const TCHAR* InName, const TCHAR* InPackageName, DWORD InFlags, UState* InSuperState)
	: UStruct(EC_NativeConstructor, InSize, InName, InPackageName, InFlags, InSuperState)
	, ProbeMask(0), IgnoreMask(0), LabelTableOffset(0), StateFlags(0)
{
}

UState::UState(UState* InSuperState) : UStruct(InSuperState)
{
}

void UState::Serialize(FArchive& Ar)
{
	guard(UState::Serialize);
	Super::Serialize(Ar);
	Ar << ProbeMask << IgnoreMask << LabelTableOffset << StateFlags;
	if (!Ar.IsLoading() || Ar.Ver() >= VER_FriendlyNameInFunctions)
		Ar << FuncMap;
	else
		for (TFieldIterator<UFunction> It(this); It && It->GetOuter() == this; ++It)
		{
			// Nobody looks for a native final function by its name, except for events.
			const DWORD Direct = FUNC_Native | FUNC_Final;
			if ((It->FunctionFlags & Direct) != Direct || It->FunctionFlags & FUNC_Event)
				FuncMap.Set(It->GetFName(), *It);
		}
	unguardobj;
}

/*-----------------------------------------------------------------------------
	Classes.
-----------------------------------------------------------------------------*/

UClass::UClass() : ClassWithin(UObject::StaticClass())
{
}

UClass::UClass(UClass* InSuperClass) : UState(InSuperClass), ClassWithin(UObject::StaticClass())
{
	guard(UClass::UClass);
	if (InSuperClass)
	{
		ClassWithin = InSuperClass->ClassWithin;
		Defaults = InSuperClass->Defaults;
		Bind();
	}
	unguardobj;
}

// Runs before main for all classes of C++, in any order. UObject says that it extends itself.
UClass::UClass(ENativeConstructor, DWORD InSize, DWORD InClassFlags, UClass* InSuperClass, UClass* InWithinClass, FGuid InGuid,
	const TCHAR* InName, const TCHAR* InPackageName, const TCHAR* InConfigName, DWORD InFlags,
	void (*InClassConstructor)(void*), void (UObject::*InClassStaticConstructor)())
	: UState(EC_NativeConstructor, InSize, InName, InPackageName, InFlags, InSuperClass != this ? InSuperClass : NULL)
	, ClassFlags(InClassFlags | CLASS_Parsed | CLASS_Compiled), ClassWithin(InWithinClass), ClassUnique(0)
	, ClassConstructor(InClassConstructor), ClassStaticConstructor(InClassStaticConstructor)
{
	// There are no names yet.
	*(INT*)&ClassConfigName = appPointerIndex((void*)InConfigName);
}

void UClass::Register()
{
	guard(UClass::Register);
	Super::Register();
	ClassConfigName = (const TCHAR*)appPointerFromIndex(*(INT*)&ClassConfigName);

	Defaults.Empty(GetPropertiesSize());
	Defaults.Add(GetPropertiesSize());
	UObject* const Default = GetDefaultObject();
	Default->InitClassDefaultObject(this);
	UClass* const Base = GetSuperClass();
	if (!Base || Base->ClassStaticConstructor != ClassStaticConstructor)
		(Default->*ClassStaticConstructor)();		// Adds the variables that only C++ knows.
	if (Base)
		ClassFlags |= Base->ClassFlags & CLASS_Inherit;
	FArchive Nowhere;
	Link(Nowhere, 0);
	Default->LoadConfig();
	Default->LoadLocalized();
	unguardobj;
}

void UClass::Destroy()
{
	guard(UClass::Destroy);
	// The classes of C++ are never freed, but what they have allocated is.
	NetFields.Empty();
	Dependencies.Empty();
	PackageImports.Empty();
	DefaultPropText.Empty();
	if (Defaults.Num())
		ExitProperties((BYTE*)Defaults.GetData(), this);
	Defaults.Empty();
	Super::Destroy();
	unguard;
}

void UClass::PostLoad()
{
	guard(UClass::PostLoad);
	check(ClassWithin);
	Super::PostLoad();
	if (GetSuperClass())
		GetSuperClass()->ConditionalPostLoad();
	unguardobj;
}

void UClass::LanguageChange()
{
	guard(UClass::LanguageChange);
	Super::LanguageChange();
	GetDefaultObject()->LoadLocalized();
	unguardobj;
}

// Finds how C++ makes an object of the class: like one of the nearest base that C++ knows.
void UClass::Bind()
{
	guard(UClass::Bind);
	UClass* const Base = GetSuperClass();
	check(GIsEditor || Base || this == UObject::StaticClass());
	if (!ClassConstructor && GetFlags() & RF_Native)
	{
		TCHAR Export[256];
		appSnprintf(Export, ARRAY_COUNT(Export), TEXT("autoclass%s"), GetNameCPP());
		if (UClass** Found = (UClass**)GetOuterUPackage()->GetDllExport(Export, 0))
		{
			check(*Found == this);
			ClassConstructor = (*Found)->ClassConstructor;
		}
		else if (!GIsEditor)
			appErrorf(TEXT("No module has the native class %s"), GetPathName());
	}
	if (!ClassConstructor && Base)
	{
		Base->Bind();
		ClassConstructor = Base->ClassConstructor;
	}
	check(GIsEditor || ClassConstructor);
	unguardobj;
}

// Both sides of a connection number the fields in the order of the package.
static INT Compare(UField* A, UField* B)
{
	return A->GetLinker() && B->GetLinker() ? A->GetLinkerIndex() - B->GetLinkerIndex() : 0;
}

void UClass::Link(FArchive& Ar, UBOOL Props)
{
	guard(UClass::Link);
	Super::Link(Ar, Props);
	if (GIsEditor)
		return;

	NetFields.Empty();
	if (GetSuperClass())
		ClassReps = GetSuperClass()->ClassReps;
	else
		ClassReps.Empty();
	for (TFieldIterator<UField> It(this); It && It->GetOwnerClass() == this; ++It)
	{
		UProperty* const Property = Cast<UProperty>(*It);
		UFunction* const Function = Cast<UFunction>(*It);
		if (Property && Property->PropertyFlags & CPF_Net)
		{
			NetFields.AddItem(Property);
			if (Property->GetOuter() == this)
			{
				Property->RepIndex = ClassReps.Num();
				for (INT i = 0; i < Property->ArrayDim; ++i)
					new(ClassReps) FRepRecord(Property, i);
			}
		}
		else if (Function && Function->FunctionFlags & FUNC_Net && !Function->GetSuperFunction())
			NetFields.AddItem(Function);
	}
	NetFields.Shrink();
	Sort((UField**)NetFields.GetData(), NetFields.Num());
	unguardobj;
}

void UClass::Serialize(FArchive& Ar)
{
	guard(UClass::Serialize);
	Super::Serialize(Ar);

	Ar << ClassFlags;
	if (Ar.IsLoading() && Ar.Ver() < VER_NoClassGuid)
	{
		FGuid Guid;
		Ar << Guid;
	}
	Ar << Dependencies << PackageImports << ClassWithin << ClassConfigName << HideCategories;

	UClass* const Base = GetSuperClass();
	if (Ar.IsLoading())
	{
		check(GetPropertiesSize() >= (INT)sizeof(UObject));
		check(!Base || !(Base->GetFlags() & RF_NeedLoad));
		ClassFlags |= CLASS_FullDefaults;		// The compiler asks for it.
		Defaults.Empty(GetPropertiesSize());
		Defaults.Add(GetPropertiesSize());
		UObject* const Default = GetDefaultObject();
		Default->InitClassDefaultObject(this);
		SerializeTaggedProperties(Ar, (BYTE*)Default, Base);
		Default->LoadConfig();
		Default->LoadLocalized();
		ClassUnique = 0;
		if (Ar.Ver() == VER_ClassPools)
		{
			_WORD Unused, MostUnused;
			Ar << Unused << MostUnused;
		}
	}
	else
	{
		check(Defaults.Num() == GetPropertiesSize());
		if (Ar.IsSaving())
			SerializeTaggedProperties(Ar, (BYTE*)Defaults.GetData(), Base);
		else
		{
			Defaults.CountBytes(Ar);
			SerializeBin(Ar, (BYTE*)Defaults.GetData(), 0);
		}
	}
	unguardobj;
}

TCHAR* UClass::GetNameCPP()
{
	const UClass* Class = this;
	while (Class && appStricmp(Class->GetName(), TEXT("Actor")))
		Class = Class->GetSuperClass();
	TCHAR* const Name = appStaticString1024();
	appSprintf(Name, TEXT("%s%s"), Class ? TEXT("A") : TEXT("U"), GetName());
	return Name;
}

UBOOL UClass::HasNativesToExport(UObject* Outer)
{
	if (!(GetFlags() & RF_Native))
		return 0;
	if (GetFlags() & RF_TagExp)
		return 1;
	if (ScriptText && GetOuter() == Outer)
		for (TFieldIterator<UFunction> It(this); It && It.GetStruct() == this; ++It)
			if (It->FunctionFlags & FUNC_Native)
				return 1;
	return 0;
}

/*-----------------------------------------------------------------------------
	What a class was compiled with.
-----------------------------------------------------------------------------*/

FDependency::FDependency(UClass* InClass, UBOOL InDeep)
	: Class(InClass), Deep(InDeep), ScriptTextCRC(InClass ? InClass->GetScriptTextCRC() : 0)
{
}

UBOOL FDependency::IsUpToDate()
{
	check(Class);
	return Class->GetScriptTextCRC() == ScriptTextCRC;
}

FArchive& operator<<(FArchive& Ar, FDependency& Dependency)
{
	return Ar << Dependency.Class << Dependency.Deep << Dependency.ScriptTextCRC;
}

void UClass::AddDependency(UClass* InClass, UBOOL InDeep)
{
	for (INT i = 0; i < Dependencies.Num(); ++i)
		if (Dependencies(i).Class == InClass)
		{
			Dependencies(i).Deep |= InDeep;
			return;
		}
	new(Dependencies) FDependency(InClass, InDeep);
}

/*-----------------------------------------------------------------------------
	Objects that others need.
-----------------------------------------------------------------------------*/

static UBOOL IsPrecached(UClass* Class)
{
	for (; Class; Class = Class->GetSuperClass())
		if (Class->ClassFlags & CLASS_AutoPrecache)
			return 1;
	return 0;
}

static void FindPrecachedObjects(UProperty* Property, UBOOL Wanted, BYTE* Value, TArray<UObject*>& Found)
{
	Wanted |= Property->PropertyFlags & CPF_AutoPrecache;
	UObject* Object = NULL;
	if (UArrayProperty* Array = Cast<UArrayProperty>(Property))
	{
		FArray* const Elements = (FArray*)Value;
		for (INT i = 0; i < Elements->Num(); ++i)
			FindPrecachedObjects(Array->Inner, Wanted, (BYTE*)Elements->GetData() + i * Array->Inner->ElementSize, Found);
	}
	else if (UStructProperty* StructProperty = Cast<UStructProperty>(Property))
		FindPrecachedObjects(StructProperty->Struct, Value, Found);
	else if (UObjectProperty* Reference = Cast<UObjectProperty>(Property, CLASS_IsAUObjectProperty))
	{
		if (Wanted || Reference->IsA(UClassProperty::StaticClass()) || IsPrecached(Reference->PropertyClass) || IsPrecached(Reference->GetOwnerClass()))
			Object = *(UObject**)Value;
	}
	else if (Wanted && Cast<UStrProperty>(Property) && ((FString*)Value)->Len())
	{
		// The name of an object or of a class.
		const TCHAR* const Name = **(FString*)Value;
		const DWORD Flags = LOAD_NoRemap | LOAD_NoWarn | LOAD_Quiet;
		Object = UObject::StaticLoadObject(UObject::StaticClass(), NULL, Name, NULL, Flags, NULL);
		if (!Object)
			Object = UObject::StaticLoadObject(UClass::StaticClass(), NULL, Name, NULL, Flags, NULL);
	}
	if (Object)
		Found.AddUniqueItem(Object);
}

void FindPrecachedObjects(UStruct* Type, BYTE* Data, TArray<UObject*>& Found)
{
	for (TFieldIterator<UProperty, CLASS_IsAUProperty> It(Type); It; ++It)
		for (INT i = 0; i < It->ArrayDim; ++i)
			FindPrecachedObjects(*It, 0, Data + It->Offset + i * It->ElementSize, Found);
}
