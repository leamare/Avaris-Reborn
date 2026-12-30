// UObject of SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
//
// Objects: everything that has a class, a name and an owner, that packages contain and that script works with.
#pragma once

#include "ObjectFlags.h"
#include "ClassMacros.h"

/*-----------------------------------------------------------------------------
	Values.
-----------------------------------------------------------------------------*/

// A number that no two files have. Packages are recognized by it.
class CORE_API FGuid
{
public:
	DWORD A, B, C, D;

	FGuid() {}
	FGuid(DWORD InA, DWORD InB, DWORD InC, DWORD InD) : A(InA), B(InB), C(InC), D(InD) {}

	TCHAR* String() const
	{
		TCHAR* const Text = appStaticString1024();
		appSprintf(Text, TEXT("%08X%08X%08X%08X"), A, B, C, D);
		return Text;
	}
	friend UBOOL operator==(const FGuid& X, const FGuid& Y)		{ return X.A == Y.A && X.B == Y.B && X.C == Y.C && X.D == Y.D; }
	friend UBOOL operator!=(const FGuid& X, const FGuid& Y)		{ return !(X == Y); }
	friend FArchive& operator<<(FArchive& Ar, FGuid& Guid)		{ return Ar << Guid.A << Guid.B << Guid.C << Guid.D; }
};

// A line "Object=" of the translations: something that menus can offer without loading its package.
class CORE_API FRegistryObjectInfo
{
public:
	FString Object;
	FString Class;
	FString MetaClass;			// If it is a class itself: what it extends.
	FString Description;
	FString Autodetect;
};

// A line "Preferences=" of the translations: a page of the window with the settings.
class CORE_API FPreferencesInfo
{
public:
	FString	Caption;
	FString	ParentCaption;
	FString	Class;
	FName	Category;
	UBOOL	Immediate;			// Changes are for the objects that are there already, too.

	FPreferencesInfo() : Category(NAME_None), Immediate(0) {}
};

// Script has a structure like this.
struct CORE_API FLiveUser
{
	FString	GamerTag;
	BYTE	XUID[12];
};

// A function of an object that script can call without knowing which one it is.
struct CORE_API FScriptDelegate
{
	TPointerHandle<UObject>	Object;
	FName					FunctionName;

	friend FArchive& operator<<(FArchive& Ar, FScriptDelegate& Delegate)
	{
		UObject* Owner = Delegate.Object;
		Ar << Owner;
		if (Ar.IsLoading())
			Delegate.Object = Owner;
		return Ar << Delegate.FunctionName;
	}
};

/*-----------------------------------------------------------------------------
	UObject.
-----------------------------------------------------------------------------*/

class CORE_API UObject
{
	DECLARE_BASE_CLASS(UObject, UObject, CLASS_Abstract, Core)
	typedef UObject WithinClass;

	static const TCHAR* StaticConfigName()			{ return TEXT("System"); }
	static void InternalConstructor(void* Memory)	{ new((EInternal*)Memory) UObject; }
	void StaticConstructor() {}						// Of a class: adds the variables that only C++ knows.

private:
	// Script has these ten variables as well, the first six as numbers of the size of a pointer. Until a class of C++ is
	// registered, HashNext is the next one that waits, HashOuterNext is its name and Outer the name of its package.
	PTRINT			Index;				// In the table of all objects.
	UObject*		HashNext;			// The next one with a name of the same kind,
	UObject*		HashOuterNext;		// the same for name and outer.
	FStateFrame*	StateFrame;			// Of objects that run script.
	ULinkerLoad*	_Linker;			// Where it was loaded from,
	PTRINT			_LinkerIndex;		// and its number in there.
	UObject*		Outer;				// What it is inside of.
	DWORD			ObjectFlags;
	FName			Name;
	UClass*			Class;

	static TArray<UObject*> Objects;	// All of them. Places of deleted ones are NULL until they are used again.

	friend class FObjectIterator;
	friend class ULinkerLoad;
	friend class ULinkerSave;
	friend class UPackageMap;

	void AddObject(INT InIndex);
	void HashObject();
	void UnhashObject();
	void SetLinker(ULinkerLoad* InLinker, INT InLinkerIndex);

	static void MarkAllUnused();
	static void PurgeGarbage(DWORD RemoveFlags, DWORD KeepFlags);
	static FName MakeUniqueObjectName(UObject* InOuter, UClass* InClass);
	static UBOOL ResolveName(UObject*& InPackage, const TCHAR* InName, TCHAR* OutName, UBOOL Create, UBOOL Throw);
	static void SafeLoadError(DWORD LoadFlags, const TCHAR* Error, const TCHAR* Format, ...);

public:
	UObject() {}
	UObject(ENativeConstructor, UClass* InClass, const TCHAR* InName, const TCHAR* InPackageName, DWORD InFlags);
	UObject(EInPlaceConstructor, UClass* InClass, UObject* InOuter, FName InName, DWORD InFlags);
	UObject(const UObject&) = delete;
	UObject& operator=(const UObject&) = delete;
	virtual ~UObject();
	void operator delete(void* Object, size_t Size);

	/*
	 * What classes can do in their own way.
	 */
	// Script.
	virtual void ProcessEvent(UFunction* Function, void* Parms, void* Result = NULL);
	virtual void ProcessDelegate(FName DelegateName, FScriptDelegate* Delegate, void* Parms, void* Result = NULL);
	virtual void ProcessState(FLOAT DeltaSeconds);
	virtual UBOOL ProcessRemoteFunction(UFunction* Function, void* Parms, FFrame* Stack);

	virtual void Modify();						// Something will change. The editor remembers how it was.
	virtual void PostLoad();					// All data is there.
	virtual void Destroy();						// Gives back what the object holds. Its memory can stay.
	virtual void Serialize(FArchive& Ar);
	virtual UBOOL IsPendingKill()				{ return 0; }

	virtual EGotoState GotoState(FName State, UBOOL bReset, UBOOL bSkipNotifications);
	virtual INT GotoLabel(FName Label);
	virtual void InitExecution();
	virtual void ShutdownAfterError() {}		// After a crash: gives back the screen and the like.
	virtual void PostEditChange();
	virtual void PreEditUndo() {}
	virtual void PostEditUndo() {}
	virtual void CallFunction(FFrame& TheStack, RESULT_DECL, UFunction* Function);
	virtual UBOOL ScriptConsoleExec(const TCHAR* Cmd, FOutputDevice& Ar, UObject* Executor);
	virtual void Register();
	virtual void LanguageChange();
	virtual void Rename(const TCHAR* NewName = NULL, UObject* NewOuter = NULL);		// Without a name it gets a new one.
	virtual void LoadConfig(UBOOL Propagate = 0, UClass* Class = NULL, const TCHAR* Filename = NULL);
	virtual void NetDirty(UProperty* Property) {}		// A replicated variable was changed by script.
	virtual void Precache(UObject* Source = NULL, TMap<UObject*, BYTE>* List = NULL) {}

	/*
	 * All objects.
	 */
	static void StaticInit();
	static void StaticExit();
	static UBOOL StaticExec(const TCHAR* Cmd, FOutputDevice& Ar = *GLog);
	static void StaticTick();
	static void StaticShutdownAfterError();
	static UBOOL GetInitialized();
	static UPackage* GetTransientPackage();		// Of the objects that are in no real one.
	static UObject* GetIndexedObject(INT Index)	{ return Objects.IsValidIndex(Index) ? Objects(Index) : NULL; }
	static void ProcessRegistrants();
	static void BindPackage(UPackage* Package);	// Opens the module of that name.
	static void FlushObjectPool();

	// By name. The name can begin with packages: Package.Group.Name. StaticFindObjectFast takes one name only.
	// InOuter can be ANY_PACKAGE. ExactClass: no object of a class that extends the wanted one.
	static UObject* StaticFindObjectFast(UClass* Class, UObject* InOuter, FName InName, UBOOL ExactClass = 0, UBOOL AnyPackage = 0);
	static UObject* StaticFindObject(UClass* Class, UObject* InOuter, const TCHAR* Name, UBOOL ExactClass = 0);
	static UObject* StaticFindObjectChecked(UClass* Class, UObject* InOuter, const TCHAR* Name, UBOOL ExactClass = 0);

	// New objects. The first one gives only the memory with the values of Template or of the class. If there is an
	// object of that name already, the new one takes its place. SuperObject: what the new one is a part of.
	static UObject* StaticAllocateObject(UClass* Class, UObject* InOuter = (UObject*)GetTransientPackage(), FName Name = NAME_None,
		DWORD SetFlags = 0, UObject* Template = NULL, FOutputDevice* Error = GError, UObject* Memory = NULL, UObject* SuperObject = NULL);
	static UObject* StaticConstructObject(UClass* Class, UObject* InOuter = (UObject*)GetTransientPackage(), FName Name = NAME_None,
		DWORD SetFlags = 0, UObject* Template = NULL, FOutputDevice* Error = GError, UObject* SuperObject = NULL);

	// The variables behind those of UObject. Defaults is another object to copy.
	static void InitProperties(BYTE* Data, INT DataCount, UClass* DefaultsClass, BYTE* Defaults, INT DefaultsCount,
		UObject* DestObject = NULL, UObject* SuperObject = NULL);
	static void ExitProperties(BYTE* Data, UClass* Class);
	void InitClassDefaultObject(UClass* InClass, UBOOL SetOuter = 0, UBOOL SkipInit = 0);

	// Deletes what nothing uses. Objects with one of KeepFlags stay, and so does what they use. If bOnlyUnreachables is
	// 0, everything else goes, and references to it become None.
	static void CollectGarbage(DWORD KeepFlags, UBOOL bOnlyUnreachables = 1);
	static UBOOL IsReferenced(UObject*& Object, DWORD KeepFlags, UBOOL IgnoreReference);	// IgnoreReference: not counting Object itself.
	void AddToRoot();
	void RemoveFromRoot();

	// To find out who still points to an object that is about to be deleted. They only write to the log, and take long.
	static void CheckDanglingRefs(UObject* Dead);
	static void CheckDanglingOuter(UObject* Dead);

	/*
	 * Packages.
	 */
	static UObject* StaticLoadObject(UClass* Class, UObject* InOuter, const TCHAR* Name, const TCHAR* Filename, DWORD LoadFlags, UPackageMap* Sandbox);
	static UClass* StaticLoadClass(UClass* BaseClass, UObject* InOuter, const TCHAR* Name, const TCHAR* Filename, DWORD LoadFlags, UPackageMap* Sandbox);
	static UPackage* CreatePackage(UObject* InOuter, const TCHAR* PkgName);
	static UObject* LoadPackage(UObject* InOuter, const TCHAR* Filename, DWORD LoadFlags);
	static UBOOL SavePackage(UObject* InOuter, UObject* Base, DWORD TopLevelFlags, const TCHAR* Filename, FOutputDevice* Error = GError, ULinkerLoad* Conform = NULL);
	static ULinkerLoad* GetPackageLinker(UObject* InOuter, const TCHAR* Filename, DWORD LoadFlags, UPackageMap* Sandbox, FGuid* CompatibleGuid);
	static void VerifyLinker(ULinkerLoad* Linker);
	static void ResetLoaders(UObject* InOuter, UBOOL DynamicOnly, UBOOL ForceLazyLoad);
	static void BeginLoad();
	static void EndLoad();

	/*
	 * Settings and translations.
	 */
	void SaveConfig(DWORD Flags = CPF_Config, const TCHAR* Filename = NULL);
	void LoadLocalized();
	static void ResetConfig(UClass* Class);
	static void GetRegistryObjects(TArray<FRegistryObjectInfo>& Results, UClass* Class, UClass* MetaClass, UBOOL ForceRefresh);
	static void GetPreferences(TArray<FPreferencesInfo>& Results, const TCHAR* ParentCaption, UBOOL ForceRefresh);
	static const TCHAR* GetLanguage();								// Three letters, "int" for English.
	static void SetLanguage(const TCHAR* Language);
	static const TCHAR* GetLocalizationFolder();
	static const TCHAR* GetDefaultLocalizationFolder();				// That of "int".

	/*
	 * Values as text.
	 */
	static void GlobalSetProperty(const TCHAR* Value, UClass* Class, UProperty* Property, INT Offset, UBOOL Immediate);
	static void ExportProperties(FOutputDevice& Out, UClass* ObjectClass, BYTE* Object, INT Indent, UClass* DiffClass, BYTE* Diff);
	void ParseParms(const TCHAR* Parms);							// "Name=Value Name=Value"

	/*
	 * One object.
	 */
	const TCHAR* GetFullName(TCHAR* Text = NULL) const;				// "Class Package.Group.Name"
	const TCHAR* GetPathName(UObject* StopOuter = NULL, TCHAR* Text = NULL, INT MaxLen = 1024) const;	// StopOuter and before is left out.
	UBOOL IsValid();
	void ConditionalRegister();
	UBOOL ConditionalDestroy();
	void ConditionalPostLoad();
	void ConditionalShutdownAfterError();
	UBOOL IsA(UClass* SomeBaseClass) const;
	UBOOL IsIn(UObject* SomeOuter) const;
	UBOOL IsProbing(FName ProbeName);

	// Members by name: first those of the present state, unless Global is set.
	UField* FindObjectField(FName InName, UBOOL Global = 0);
	UFunction* FindFunction(FName InName, UBOOL Global = 0);
	UFunction* FindFunctionChecked(FName InName, UBOOL Global = 0);
	UState* FindState(FName InName);
	UBOOL FindArrayProperty(FString Name, FArray** Array, INT* ElementSize);
	UBOOL FindFloatProperty(FString Name, FLOAT* Value);
	UBOOL FindFNameProperty(FString Name, FName* Value);

	UClass* GetClass() const						{ return Class; }
	void SetClass(UClass* NewClass)					{ Class = NewClass; }
	DWORD GetFlags() const							{ return ObjectFlags; }
	void SetFlags(DWORD NewFlags)					{ ObjectFlags |= NewFlags; }
	void ClearFlags(DWORD OldFlags)					{ ObjectFlags &= ~OldFlags; }
	const TCHAR* GetName() const					{ return *Name; }
	const FName GetFName() const					{ return Name; }
	UObject* GetOuter() const						{ return Outer; }
	DWORD GetIndex() const							{ return Index; }
	ULinkerLoad* GetLinker() const					{ return _Linker; }
	INT GetLinkerIndex() const						{ return _LinkerIndex; }
	FStateFrame* GetStateFrame() const				{ return StateFrame; }

	/*
	 * Script.
	 */
	void ProcessInternal(FFrame& TheStack, void* const Result);

	#define NATIVE(Name)			DECLARE_FUNCTION(exec##Name)
	#define NATIVE_VIRTUAL(Name)	virtual DECLARE_FUNCTION(exec##Name)
	#include "NativeFunctionList.h"
	#undef NATIVE_VIRTUAL
	#undef NATIVE

	void eventBeginState()							{ ProcessEvent(FindFunctionChecked(NAME_BeginState), NULL); }
	void eventEndState()							{ ProcessEvent(FindFunctionChecked(NAME_EndState), NULL); }
};

inline DWORD GetTypeHash(const UObject* Object)
{
	return Object ? Object->GetIndex() : 0;
}

/*-----------------------------------------------------------------------------
	Translated texts.
-----------------------------------------------------------------------------*/

CORE_API const TCHAR* Localize(const TCHAR* Section, const TCHAR* Key, const TCHAR* Package = GPackage,
	const TCHAR* Language = UObject::GetLanguage(), UBOOL Optional = 0);
CORE_API const TCHAR* LocalizeError(const TCHAR* Key, const TCHAR* Package, const TCHAR* Language = UObject::GetLanguage());
CORE_API const TCHAR* LocalizeProgress(const TCHAR* Key, const TCHAR* Package, const TCHAR* Language = UObject::GetLanguage());
CORE_API const TCHAR* LocalizeQuery(const TCHAR* Key, const TCHAR* Package, const TCHAR* Language = UObject::GetLanguage());
CORE_API const TCHAR* LocalizeGeneral(const TCHAR* Key, const TCHAR* Package, const TCHAR* Language = UObject::GetLanguage());
CORE_API UBOOL LocalizePropertyValue(const TCHAR* Section, const TCHAR* Key, const TCHAR* Package, TCHAR* Result, INT Size,
	const TCHAR* Language = UObject::GetLanguage(), UBOOL Optional = 0);

/*-----------------------------------------------------------------------------
	The functions above for a class of C++.
-----------------------------------------------------------------------------*/

template <class T> T* Cast(UObject* Object)
{
	return Object && Object->IsA(T::StaticClass()) ? (T*)Object : NULL;
}
// Faster, for the classes that have a flag.
template <class T> T* Cast(UObject* Object, EClassFlags Flag)
{
	return Object && Object->GetClass()->ClassFlags & Flag ? (T*)Object : NULL;
}
template <class T, class U> T* CastChecked(U* Object)
{
	if (!Object || !Object->IsA(T::StaticClass()))
		appErrorf(TEXT("%s is no %s"), Object ? Object->GetFullName() : TEXT("NULL"), T::StaticClass()->GetName());
	return (T*)Object;
}

template <class T> T* FindObject(UObject* Outer, const TCHAR* Name, UBOOL ExactClass = 0)
{
	return (T*)UObject::StaticFindObject(T::StaticClass(), Outer, Name, ExactClass);
}
template <class T> T* FindObjectChecked(UObject* Outer, const TCHAR* Name, UBOOL ExactClass = 0)
{
	return (T*)UObject::StaticFindObjectChecked(T::StaticClass(), Outer, Name, ExactClass);
}
template <class T> UBOOL ParseObject(const TCHAR* Text, const TCHAR* Match, T*& Object, UObject* Outer)
{
	return ParseObject(Text, Match, T::StaticClass(), *(UObject**)&Object, Outer);
}

template <class T> T* LoadObject(UObject* Outer, const TCHAR* Name, const TCHAR* Filename, DWORD LoadFlags, UPackageMap* Sandbox)
{
	return (T*)UObject::StaticLoadObject(T::StaticClass(), Outer, Name, Filename, LoadFlags, Sandbox);
}
template <class T> UClass* LoadClass(UObject* Outer, const TCHAR* Name, const TCHAR* Filename, DWORD LoadFlags, UPackageMap* Sandbox)
{
	return UObject::StaticLoadClass(T::StaticClass(), Outer, Name, Filename, LoadFlags, Sandbox);
}

template <class T> T* ConstructObject(UClass* Class, UObject* Outer = (UObject*)ANY_PACKAGE, FName Name = NAME_None, DWORD SetFlags = 0)
{
	check(Class->IsChildOf(T::StaticClass()));
	if (Outer == (UObject*)ANY_PACKAGE)
		Outer = (UObject*)UObject::GetTransientPackage();
	return (T*)UObject::StaticConstructObject(Class, Outer, Name, SetFlags);
}
template <class T> T* GetDefault()
{
	return T::StaticClass()->template GetDefaultObject<T>();
}

/*-----------------------------------------------------------------------------
	Lists of objects.
-----------------------------------------------------------------------------*/

// All objects of a class and of those that extend it. New ones may appear and others go on the way.
class FObjectIterator
{
public:
	FObjectIterator(UClass* InClass = UObject::StaticClass()) : Class(InClass), Index(-1)	{ ++*this; }

	void operator++()
	{
		while (++Index < UObject::Objects.Num())
			if (UObject* const Object = UObject::Objects(Index))
				if (Object->IsA(Class))
					return;
	}
	operator UBOOL() const			{ return Index < UObject::Objects.Num(); }
	UObject* operator*() const		{ return UObject::Objects(Index); }
	UObject* operator->() const		{ return UObject::Objects(Index); }

private:
	UClass*	Class;
	INT		Index;
};

template <class T> class TObjectIterator : public FObjectIterator
{
public:
	TObjectIterator() : FObjectIterator(T::StaticClass()) {}
	T* operator*() const			{ return (T*)FObjectIterator::operator*(); }
	T* operator->() const			{ return (T*)FObjectIterator::operator->(); }
};

// Puts another object, or None, wherever an object names the one to find.
class FArchiveReplaceObjectRef : public FArchive
{
public:
	FArchiveReplaceObjectRef(UObject* Where, UObject* InFind, UObject* InReplacement = NULL)
	:	Find(InFind), Replacement(InReplacement), Count(0)
	{
		Where->Serialize(*this);
	}
	INT GetCount() const			{ return Count; }

	FArchive& operator<<(UObject*& Object)
	{
		if (Object == Find)
		{
			Object = Replacement;
			++Count;
		}
		return *this;
	}

private:
	UObject	*Find, *Replacement;
	INT		Count;
};
