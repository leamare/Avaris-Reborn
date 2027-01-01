// UObject and Package of SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
//
// All objects of the program: how they are made, registered and found by name.
#include "CorePrivate.h"

TArray<UObject*> UObject::Objects;
FPackageLoading GLoading;

static TArray<INT>	FreeIndices;			// Places in the table that can be used again, the newest last.
static UBOOL		IsInitialized = 0;
static UPackage*	TransientPackage = NULL;

/*-----------------------------------------------------------------------------
	Names.
	Two lists of lists: by name for those that look everywhere, by name and outer for the others. New objects come first.
-----------------------------------------------------------------------------*/

enum { HashBins = 16384 };
static UObject*	ByName[HashBins];
static UObject*	ByNameAndOuter[HashBins];

static UObject*& NameBin(const FName& Name)
{
	return ByName[Name.GetIndex() & (HashBins - 1)];
}
static UObject*& OuterBin(const FName& Name, const UObject* Outer)
{
	const UPTRINT Address = (UPTRINT)Outer;
	return ByNameAndOuter[(Name.GetIndex() ^ Address >> 4 ^ Address >> 18) & (HashBins - 1)];
}

void UObject::HashObject()
{
	UObject*& First = NameBin(Name);
	HashNext = First;
	First = this;

	UObject*& FirstOfOuter = OuterBin(Name, Outer);
	HashOuterNext = FirstOfOuter;
	FirstOfOuter = this;
}

void UObject::UnhashObject()
{
	guard(UObject::UnhashObject);
	const auto Remove = [this](UObject** Link, UObject* UObject::*Next)
	{
		while (*Link && *Link != this)
			Link = &((*Link)->*Next);
		check(*Link);
		*Link = this->*Next;
	};
	Remove(&NameBin(Name), &UObject::HashNext);
	Remove(&OuterBin(Name, Outer), &UObject::HashOuterNext);
	unguard;
}

UObject* UObject::StaticFindObjectFast(UClass* InClass, UObject* InOuter, FName InName, UBOOL ExactClass, UBOOL AnyPackage)
{
	guard(UObject::StaticFindObjectFast);
	const auto Fits = [&](const UObject* Object)
	{
		return Object->Name == InName && (!InClass || (ExactClass ? Object->Class == InClass : Object->IsA(InClass)));
	};
	if (InOuter || !AnyPackage)
		for (UObject* Object = OuterBin(InName, InOuter); Object; Object = Object->HashOuterNext)
			if (Object->Outer == InOuter && Fits(Object))
				return Object;
	// Package.Name also finds Package.Group.Name.
	if (AnyPackage)
		for (UObject* Object = NameBin(InName); Object; Object = Object->HashNext)
			if (Fits(Object) && Object->IsIn(InOuter))
				return Object;
	return NULL;
	unguard;
}

UObject* UObject::StaticFindObject(UClass* InClass, UObject* InOuter, const TCHAR* InName, UBOOL ExactClass)
{
	guard(UObject::StaticFindObject);
	const UBOOL AnyPackage = InOuter == ANY_PACKAGE;
	UObject* Outer = AnyPackage ? NULL : InOuter;
	TCHAR Text[1024];
	if (!ResolveName(Outer, InName, Text, 0, 0))
		return NULL;
	const FName Name(Text, FNAME_Find);
	return Name != NAME_None ? StaticFindObjectFast(InClass, Outer, Name, ExactClass, AnyPackage) : NULL;
	unguard;
}

UObject* UObject::StaticFindObjectChecked(UClass* InClass, UObject* InOuter, const TCHAR* InName, UBOOL ExactClass)
{
	guard(UObject::StaticFindObjectChecked);
	UObject* const Found = StaticFindObject(InClass, InOuter, InName, ExactClass);
	if (!Found)
		appErrorf(LocalizeError(TEXT("ObjectNotFound"), TEXT("Core")), InClass->GetName(),
			InOuter == ANY_PACKAGE ? TEXT("Any") : InOuter ? InOuter->GetName() : TEXT("None"), InName);
	return Found;
	unguard;
}

// The name of the class with a number that is not in use. Each class counts on from the last one.
FName UObject::MakeUniqueObjectName(UObject* InOuter, UClass* InClass)
{
	guard(UObject::MakeUniqueObjectName);
	TCHAR Text[NAME_SIZE], Digits[16];
	const TCHAR* const ClassName = InClass->GetName();
	INT Length = appStrlen(ClassName);
	while (Length > 0 && appIsDigit(ClassName[Length - 1]))
		--Length;
	for (DWORD Try = 0; ; ++Try)
	{
		appSprintf(Digits, TEXT("%i"), Try <= MAXWORD ? (DWORD)InClass->ClassUnique++ : Try);
		const INT Kept = Min<INT>(Length, NAME_SIZE - 1 - appStrlen(Digits));
		appMemcpy(Text, ClassName, Kept * sizeof(TCHAR));
		appStrcpy(Text + Kept, Digits);
		const FName Name(Text, FNAME_Find);
		if (Name == NAME_None || !StaticFindObjectFast(NULL, InOuter, Name))
			return FName(Text);
	}
	unguard;
}

/*-----------------------------------------------------------------------------
	The table.
-----------------------------------------------------------------------------*/

void UObject::AddObject(INT InIndex)
{
	guard(UObject::AddObject);
	if (InIndex == INDEX_NONE)
		InIndex = FreeIndices.Num() ? FreeIndices.Pop() : Objects.AddZeroed();
	check(!Objects(InIndex) || !IsInitialized);
	Objects(InIndex) = this;
	Index = InIndex;
	HashObject();
	unguard;
}

UObject::~UObject()
{
	guard(UObject::~UObject);
	if (Index != INDEX_NONE && IsInitialized && !GIsCriticalError)
	{
		check(IsValid());
		ConditionalDestroy();
		UnhashObject();
		Objects(Index) = NULL;
		FreeIndices.AddItem(Index);
	}
	delete StateFrame;
	unguard;
}

// The table tells whether an object is still there.
UBOOL UObject::IsValid()
{
	guard(UObject::IsValid);
	if (!this)
	{
		debugf(NAME_Warning, TEXT("An object is NULL"));
		return 0;
	}
	if (Objects.IsValidIndex(Index) && Objects(Index) == this)
		return 1;
	UObject* const Other = Objects.IsValidIndex(Index) ? Objects(Index) : NULL;
	debugf(NAME_Warning, TEXT("%s has number %i, but there is %s"), GetName(), (INT)Index, Other ? Other->GetFullName() : TEXT("nothing"));
	return 0;
	unguard;
}

UBOOL UObject::GetInitialized()
{
	return IsInitialized;
}
UPackage* UObject::GetTransientPackage()
{
	return TransientPackage;
}

/*-----------------------------------------------------------------------------
	Classes of C++. They exist before the program starts, and wait in a list until there are names and settings.
-----------------------------------------------------------------------------*/

static UObject*			FirstWaiting = NULL;	// The newest. Set before main, so nothing may construct this later.
static UBOOL			MayRegister = 1;		// Only while a module is being opened.
static INT				Registering = 0;
static TArray<UObject*>	Registrants;

UObject::UObject(ENativeConstructor, UClass* InClass, const TCHAR* InName, const TCHAR* InPackageName, DWORD InFlags)
:	Index(INDEX_NONE)
,	HashNext(FirstWaiting)
,	HashOuterNext((UObject*)InName)
,	StateFrame(NULL)
,	_Linker(NULL)
,	_LinkerIndex(INDEX_NONE)
,	Outer((UObject*)InPackageName)
,	ObjectFlags(InFlags | RF_Native)
,	Name(NAME_None)
,	Class(InClass)
{
	check(MayRegister);
	FirstWaiting = this;
}

void UObject::ProcessRegistrants()
{
	guard(UObject::ProcessRegistrants);
	if (++Registering == 1)
	{
		for (INT i = 0; ; ++i)
		{
			for (; FirstWaiting; FirstWaiting = FirstWaiting->HashNext)
				Registrants.AddItem(FirstWaiting);
			if (i == Registrants.Num())
				break;
			Registrants(i)->ConditionalRegister();
		}
		Registrants.Empty();
	}
	--Registering;
	unguard;
}

// What a class extends has to be there before it, so classes call this for each other.
void UObject::ConditionalRegister()
{
	guard(UObject::ConditionalRegister);
	if (Index != INDEX_NONE)
		return;
	check(Registrants.FindItemIndex(this) != INDEX_NONE);
	Register();
	unguard;
}

void UObject::Register()
{
	guard(UObject::Register);
	check(IsInitialized);
	const TCHAR* const OwnName = (const TCHAR*)HashOuterNext;
	Outer = (UObject*)CreatePackage(NULL, (const TCHAR*)Outer);
	Name = OwnName;
	AddObject(INDEX_NONE);
	unguard;
}

void UObject::BindPackage(UPackage* Package)
{
	guard(UObject::BindPackage);
	if (Package->DllHandle || Package->AttemptedBind || Package->GetOuter())
		return;
	Package->AttemptedBind = 1;
	// The classes of a package with the name of the program are in the program, even if there is a library as well.
	if (!appStricmp(Package->GetName(), appPackage()))
		return;
	MayRegister = 1;
	Package->DllHandle = appGetDllHandle(*(FString(appBaseDir()) + Package->GetName()));
	MayRegister = 0;
	if (Package->DllHandle)
	{
		debugf(NAME_Log, TEXT("Bound to %s%s"), Package->GetName(), DLLEXT);
		ProcessRegistrants();
	}
	unguard;
}

/*-----------------------------------------------------------------------------
	Memory. That of a few deleted objects is kept for classes that are made and deleted all the time.
-----------------------------------------------------------------------------*/

enum { MaxPooled = 4 };		// For each size.
static TMap<INT, TArray<void*>> Pool;

static UBOOL IsPoolable(const UClass* Class)
{
	return Class->ClassFlags & CLASS_Poolable && !GIsEditor;
}

static void* AllocateObject(UClass* Class)
{
	const INT Size = Class->GetPropertiesSize();
	TArray<void*>* const Pooled = IsPoolable(Class) ? Pool.Find(Size) : NULL;
	return Pooled && Pooled->Num() ? Pooled->Pop() : appMalloc(Size);
}

// The destructors have run, but UObject's own variables are still as they were.
void UObject::operator delete(void* Memory, size_t)
{
	guard(UObject::operator delete);
	const UObject* const Object = (UObject*)Memory;
	// Garbage collection may have deleted the class before.
	if (!GIsGarbageCollecting && IsPoolable(Object->Class))
	{
		const INT Size = Object->Class->GetPropertiesSize();
		TArray<void*>* Pooled = Pool.Find(Size);
		if (!Pooled)
			Pooled = &Pool.Set(Size, TArray<void*>());
		if (Pooled->Num() < MaxPooled)
		{
			Pooled->AddItem(Memory);
			return;
		}
	}
	appFree(Memory);
	unguard;
}

void UObject::FlushObjectPool()
{
	guard(UObject::FlushObjectPool);
	for (TMap<INT, TArray<void*>>::TIterator It(Pool); It; ++It)
		for (INT i = 0; i < It.Value().Num(); ++i)
			appFree(It.Value()(i));
	Pool.Empty();
	unguard;
}

/*-----------------------------------------------------------------------------
	New objects.
-----------------------------------------------------------------------------*/

UObject::UObject(EInPlaceConstructor, UClass* InClass, UObject* InOuter, FName InName, DWORD InFlags)
{
	StaticAllocateObject(InClass, InOuter, InName, InFlags, NULL, GError, this);
}

// Such objects need no name of their own, for nobody looks for them. They have that of their class.
static UBOOL IsTemporary(UClass* Class, UObject* Outer, DWORD Flags, UObject* SuperObject)
{
	const UObject* const Transient = TransientPackage;
	return Flags & RF_Transient || Class->ClassFlags & (CLASS_Transient | CLASS_Poolable)
		|| Outer == Transient || (Outer && Outer->IsIn((UObject*)Transient))
		|| (Outer && Outer->GetClass()->ClassFlags & CLASS_Transient)
		|| (SuperObject && SuperObject->GetFlags() & RF_Transient);
}

UObject* UObject::StaticAllocateObject(UClass* InClass, UObject* InOuter, FName InName, DWORD InFlags, UObject* InTemplate,
	FOutputDevice* Error, UObject* Memory, UObject* SuperObject)
{
	guard(UObject::StaticAllocateObject);
	check(Error);
	if (!InClass)
	{
		Error->Logf(TEXT("%s has no class"), *InName);
		return NULL;
	}
	check(InClass->ClassWithin);
	check(InClass->ClassConstructor);
	if (InClass->Index == INDEX_NONE && !Registering)
	{
		Error->Logf(TEXT("The class of %s is not registered"), *InName);
		return NULL;
	}
	if (InClass->ClassFlags & CLASS_Abstract)
	{
		Error->Logf(LocalizeError(TEXT("Abstract"), TEXT("Core")), *InName, InClass->GetName());
		return NULL;
	}
	if (!InOuter && InClass != UPackage::StaticClass())
	{
		Error->Logf(LocalizeError(TEXT("NotPackaged"), TEXT("Core")), InClass->GetName(), *InName);
		return NULL;
	}
	if (InOuter && !InOuter->IsA(InClass->ClassWithin))
	{
		Error->Logf(LocalizeError(TEXT("NotWithin"), TEXT("Core")), InClass->GetName(), *InName, InOuter->GetClass()->GetName(),
			InClass->ClassWithin->GetName());
		return NULL;
	}

	const UBOOL IsUnnamed = InName == NAME_Transient
		|| (InName == NAME_None && !GIsEditor && IsTemporary(InClass, InOuter, InFlags, SuperObject));
	if (IsUnnamed)
		InName = InClass->GetFName();
	else if (InName == NAME_None)
		InName = MakeUniqueObjectName(InOuter, InClass);
	if (GCheckConflicts && !IsUnnamed)
		for (UObject* Other = OuterBin(InName, InOuter); Other; Other = Other->HashOuterNext)
			if (Other->Name == InName && Other->Outer == InOuter && Other->Class != InClass)
				debugf(NAME_Log, TEXT("CONFLICT: %s - %s"), Other->GetFullName(), InClass->GetName());

	UObject* Object = NULL;
	if (!IsUnnamed && !IsPoolable(InClass))
		Object = StaticFindObjectFast(InClass, InOuter, InName);

	// The editor loads every map over the one before it. The maps of the disc give their materials short names
	// that belong to another class in the next map; the old object is not the one to replace, it is cleaned up later.
	if (Object && Object->Class != InClass && !Memory && GIsEditor && !GIsUCC && !Object->IsA(UField::StaticClass()))
	{
		Object->Rename();
		Object = NULL;
	}

	// The new object has the address and the number of the old one, so whoever points to that has the new one now.
	INT OldIndex = INDEX_NONE;
	UClass* const OldClass = Cast<UClass>(Object);
	UClass* OldWithin = NULL;
	DWORD OldClassFlags = 0;
	void (*OldConstructor)(void*) = NULL;
	if (Object)
	{
		check(!Memory || Memory == Object);
		debugf(NAME_DevReplace, TEXT("Replacing %s"), Object->GetName());
		if (Object->Class != InClass)
			appErrorf(LocalizeError(TEXT("NoReplace"), TEXT("Engine")), Object->GetFullName(), InClass->GetName());
		InFlags |= Object->ObjectFlags & RF_Keep;
		OldIndex = Object->Index;
		if (OldClass)
		{
			OldWithin = OldClass->ClassWithin;
			OldClassFlags = OldClass->ClassFlags & CLASS_Abstract;
			OldConstructor = OldClass->ClassConstructor;
		}
		Object->~UObject();
		check(FreeIndices.Num() && FreeIndices.Last() == OldIndex);
		FreeIndices.Pop();
	}
	else
		Object = Memory ? Memory : (UObject*)AllocateObject(InClass);

	if (InClass->ClassFlags & CLASS_Transient)
		InFlags |= RF_Transient;
	Object->Index = INDEX_NONE;
	Object->StateFrame = NULL;
	Object->_Linker = NULL;
	Object->_LinkerIndex = INDEX_NONE;
	Object->Outer = InOuter;
	Object->ObjectFlags = InFlags;
	Object->Name = InName;
	Object->Class = InClass;
	InitProperties((BYTE*)Object, InClass->GetPropertiesSize(), InClass, (BYTE*)InTemplate,
		InTemplate ? InTemplate->Class->GetPropertiesSize() : 0, InFlags & RF_NeedLoad ? NULL : Object, SuperObject);
	Object->AddObject(OldIndex);

	if (OldClass)
	{
		OldClass->ClassWithin = OldWithin;
		OldClass->ClassFlags |= OldClassFlags;
		OldClass->ClassConstructor = OldConstructor;
	}
	return Object;
	unguardf((TEXT("(%s %s)"), InClass ? InClass->GetName() : TEXT("NULL"), *InName));
}

UObject* UObject::StaticConstructObject(UClass* InClass, UObject* InOuter, FName InName, DWORD InFlags, UObject* InTemplate,
	FOutputDevice* Error, UObject* SuperObject)
{
	guard(UObject::StaticConstructObject);
	UObject* const Object = StaticAllocateObject(InClass, InOuter, InName, InFlags, InTemplate, Error, NULL, SuperObject);
	if (!Object)
		return NULL;
	InClass->ClassConstructor(Object);
	if (InClass->ClassFlags & CLASS_PerObjectConfig)
	{
		Object->LoadConfig();
		Object->LoadLocalized();
	}
	return Object;
	unguard;
}

/*-----------------------------------------------------------------------------
	Values of new objects.
-----------------------------------------------------------------------------*/

// Copies Defaults, then what the class has beyond that, and zeros are the rest. Without Defaults it is all from the class.
void UObject::InitProperties(BYTE* Data, INT DataCount, UClass* DefaultsClass, BYTE* Defaults, INT DefaultsCount, UObject* DestObject, UObject* SuperObject)
{
	guard(UObject::InitProperties);
	check(DataCount >= (INT)sizeof(UObject));

	// Classes of C++ have no default object yet at the start.
	const INT ClassCount = DefaultsClass ? DefaultsClass->Defaults.Num() : 0;
	BYTE* const ClassDefaults = ClassCount ? &DefaultsClass->Defaults(0) : NULL;
	if (!Defaults)
		DefaultsCount = 0;
	INT Filled = sizeof(UObject);
	const auto Fill = [&](const BYTE* Source, INT Count)
	{
		Count = Min(Count, DataCount);
		if (Count <= Filled)
			return;
		appMemcpy(Data + Filled, Source + Filled, Count - Filled);
		Filled = Count;
	};
	Fill(Defaults, DefaultsCount);
	Fill(ClassDefaults, ClassCount);
	if (Filled < DataCount)
		appMemzero(Data + Filled, DataCount - Filled);

	// A copy that belongs to another object does not take over what is only for the moment. Bools share their bytes.
	if (SuperObject && DestObject && ClassDefaults)
		for (UProperty* Property = DestObject->Class->PropertyLink; Property; Property = Property->PropertyLinkNext)
		{
			if (!(Property->PropertyFlags & CPF_Transient))
				continue;
			BYTE *const To = Data + Property->Offset, *const From = ClassDefaults + Property->Offset;
			if (Cast<UBoolProperty>(Property, CLASS_IsAUBoolProperty))
				Property->CopyCompleteValue(To, From, NULL);
			else
				appMemcpy(To, From, Property->GetSize());
		}

	// Strings and arrays need memory of their own, and objects that belong to this one are made anew.
	for (UProperty* Property = DefaultsClass ? DefaultsClass->ConstructorLink : NULL; Property; Property = Property->ConstructorLinkNext)
	{
		// A class that is being read again has variables without a place.
		if (Property->GetFlags() & RF_NeedLoad)
			continue;
		const INT Offset = Property->Offset;
		BYTE* const Source = Offset < DefaultsCount ? Defaults : Offset < ClassCount ? ClassDefaults : NULL;
		if (!Source)
			continue;

		// Delegates of a part have to point to the new one, so parts belong to this object and not to its owner.
		UObject* Owner = SuperObject ? SuperObject : DestObject;
		if (DestObject)
		{
			UProperty* Item = Property;
			if (UArrayProperty* const List = Cast<UArrayProperty>(Property))
				Item = List->Inner;
			if (Cast<UObjectProperty>(Item, CLASS_IsAUObjectProperty))
				Owner = DestObject;
		}
		appMemzero(Data + Offset, Property->GetSize());
		Property->CopyCompleteValue(Data + Offset, Source + Offset, Owner);
	}
	unguard;
}

void UObject::ExitProperties(BYTE* Data, UClass* Class)
{
	const UProperty* Property = NULL;
	guard(UObject::ExitProperties);
	for (Property = Class->ConstructorLink; Property; Property = Property->ConstructorLinkNext)
		if (!(Property->GetFlags() & RF_NeedLoad))
			Property->DestroyValue(Data + Property->Offset);
	unguardf((TEXT("(%s)"), Property ? Property->GetFullName() : TEXT("None")));
}

// The default object of a class. It is in no table, and has the methods of the class, not those of its objects.
void UObject::InitClassDefaultObject(UClass* InClass, UBOOL SetOuter, UBOOL SkipInit)
{
	guard(UObject::InitClassDefaultObject);
	appMemzero(this, sizeof(UObject));
	*(void**)this = *(void**)InClass;
	Class = InClass;
	Index = INDEX_NONE;
	if (SetOuter)
		Outer = InClass->Outer;
	if (!SkipInit)
		InitProperties((BYTE*)this, InClass->GetPropertiesSize(), InClass->GetSuperClass(), NULL, 0, SetOuter ? this : NULL);
	unguard;
}

/*-----------------------------------------------------------------------------
	Start and end.
-----------------------------------------------------------------------------*/

void UObject::StaticInit()
{
	guard(UObject::StaticInit);
	static_assert(ENGINE_MIN_NET_VERSION <= ENGINE_VERSION, "This version could not play with itself");
	static_assert(sizeof(UNICHAR) == 2 && sizeof(PTRINT) == sizeof(void*) && sizeof(UBOOL) == 4, "Packages have values of this size");
	GCheckConflicts = ParseParam(appCmdLine(), TEXT("CONFLICTS"));
	GNoGC = ParseParam(appCmdLine(), TEXT("NOGC"));

	MayRegister = 0;
	IsInitialized = 1;
	ProcessRegistrants();
	TransientPackage = new(NULL, TEXT("Transient")) UPackage;
	TransientPackage->AddToRoot();
	debugf(NAME_Init, TEXT("Object subsystem initialized"));
	unguard;
}

// Once in each frame, when no package is being loaded.
void UObject::StaticTick()
{
	guard(UObject::StaticTick);
	check(!GLoading.Depth);
	if (GNativeDuplicate)
		appErrorf(TEXT("Two native functions have the number %i"), GNativeDuplicate);
	if (GCastDuplicate)
		appErrorf(TEXT("Two conversions have the number %i"), GCastDuplicate);
	unguard;
}

void UObject::StaticShutdownAfterError()
{
	guard(UObject::StaticShutdownAfterError);
	static UBOOL IsDone = 0;
	if (!IsInitialized || IsDone)
		return;
	IsDone = 1;
	debugf(NAME_Exit, TEXT("Objects give back what they hold after an error"));
	for (INT i = 0; i < Objects.Num(); ++i)
		if (Objects(i))
			Objects(i)->ConditionalShutdownAfterError();
	unguard;
}

void UObject::StaticExit()
{
	guard(UObject::StaticExit);
	check(!GLoading.Unfinished.Num() && !Registrants.Num() && !FirstWaiting);
	TransientPackage->RemoveFromRoot();
	MarkAllUnused();
	GExitPurge = 1;
	PurgeGarbage(RF_Unreachable, RF_Native);
	FlushObjectPool();
	appForgetRegistry();

	IsInitialized = 0;
	Objects.Empty();
	FreeIndices.Empty();
	GLoading.Linkers.Empty();
	debugf(NAME_Exit, TEXT("Object subsystem closed"));
	unguard;
}
