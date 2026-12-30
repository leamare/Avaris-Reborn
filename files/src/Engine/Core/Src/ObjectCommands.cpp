// Commands of the console about objects: GET, SET, OBJ and others.
#include "CorePrivate.h"

// Between the two, the names of all objects that are loaded go to the list.
UBOOL GTrackObjectLoads = 0;
static TArray<FString> LoadedObjects;
TArray<FString>* GLoadedObjects = &LoadedObjects;

struct FObjectCommand
{
	const TCHAR* Name;
	void (*Run)(const TCHAR* Text, FOutputDevice& Ar);
};

// Text of any length is cut to this.
enum { MaxValue = 65536 };

/*-----------------------------------------------------------------------------
	Values: GET Class Variable, SET Class Variable Value, GETALL Class Variable, GETALLSTATE Class
-----------------------------------------------------------------------------*/

static UClass* ReadClass(const TCHAR*& Text, FOutputDevice& Ar)
{
	FString Name;
	UClass* const Class = ParseToken(Text, Name, 1) ? FindObject<UClass>(ANY_PACKAGE, *Name) : NULL;
	if (!Class)
		Ar.Logf(NAME_ExecWarning, TEXT("Unrecognized class %s"), *Name);
	return Class;
}

static UProperty* ReadVariable(const TCHAR*& Text, UClass* Class, FOutputDevice& Ar)
{
	FString Name;
	UProperty* const Variable = Class && ParseToken(Text, Name, 1) ? FindField<UProperty>(Class, *Name) : NULL;
	if (Class && !Variable)
		Ar.Logf(NAME_ExecWarning, TEXT("Unrecognized property %s"), *Name);
	return Variable;
}

static FString ValueOf(const UProperty* Variable, UObject* Object, INT Index = 0)
{
	TArray<TCHAR> Text(MaxValue);
	Text(0) = 0;
	Variable->ExportText(Index, &Text(0), (BYTE*)Object, (BYTE*)Object, PPF_Localized);
	return FString(&Text(0));
}

// Arrays look like (1,2,3).
static FString AllValuesOf(const UProperty* Variable, UObject* Object)
{
	if (Variable->ArrayDim == 1)
		return ValueOf(Variable, Object);
	FString Values;
	for (INT i = 0; i < Variable->ArrayDim; ++i)
		Values += (i ? FString(TEXT(",")) : FString(TEXT("("))) + ValueOf(Variable, Object, i);
	return Values + TEXT(")");
}

static void Get(const TCHAR* Text, FOutputDevice& Ar)
{
	UClass* const Class = ReadClass(Text, Ar);
	if (const UProperty* const Variable = ReadVariable(Text, Class, Ar))
		Ar.Log(Class->Defaults.Num() ? ValueOf(Variable, Class->GetDefaultObject()) : FString());
}

static void Set(const TCHAR* Text, FOutputDevice& Ar)
{
	UClass* const Class = ReadClass(Text, Ar);
	if (UProperty* const Variable = ReadVariable(Text, Class, Ar))
	{
		while (*Text == ' ')
			++Text;
		UObject::GlobalSetProperty(Text, Class, Variable, Variable->Offset, 1);
	}
}

static void GetAll(const TCHAR* Text, FOutputDevice& Ar)
{
	UClass* const Class = ReadClass(Text, Ar);
	const UProperty* const Variable = ReadVariable(Text, Class, Ar);
	if (!Variable)
		return;
	const UBOOL WithClasses = ParseCommand(&Text, TEXT("SHOWCLASSES"));
	const UBOOL WithDead = ParseCommand(&Text, TEXT("SHOWPENDINGKILLS"));
	INT Count = 0;
	for (FObjectIterator It; It; ++It)
	{
		UClass* const Type = Cast<UClass>(*It);
		UObject* Object = NULL;
		if (WithClasses && Type && Type->IsChildOf(Class))
			Object = Type->Defaults.Num() ? Type->GetDefaultObject() : NULL;
		else if (It->IsA(Class) && (WithDead || !It->IsPendingKill()))
			Object = *It;
		if (Object)
			Ar.Log(FString::Printf(TEXT("%i) %s.%s = "), Count++, It->GetFullName(), Variable->GetName()) + AllValuesOf(Variable, Object));
	}
}

static void GetAllState(const TCHAR* Text, FOutputDevice& Ar)
{
	UClass* const Class = ReadClass(Text, Ar);
	if (!Class)
		return;
	const UBOOL WithDead = ParseCommand(&Text, TEXT("SHOWPENDINGKILLS"));
	INT Count = 0;
	for (FObjectIterator It; It; ++It)
		if (It->IsA(Class) && (WithDead || !It->IsPendingKill()))
		{
			const FStateFrame* const State = It->GetStateFrame();
			Ar.Logf(TEXT("%i) %s is in state %s"), Count++, It->GetFullName(),
				State && State->StateNode ? State->StateNode->GetName() : TEXT("None"));
		}
}

/*-----------------------------------------------------------------------------
	OBJ REFS Class= Name=
-----------------------------------------------------------------------------*/

// How often an object names another one.
class FReferenceCounter : public FArchive
{
public:
	INT Count;

	FReferenceCounter(UObject* InWanted, UObject* Object) : Count(0), Wanted(InWanted)	{ Object->Serialize(*this); }

private:
	UObject* Wanted;

	FArchive& operator<<(UObject*& Object)
	{
		Count += Object == Wanted;
		return *this;
	}
};

// Goes from the native objects and the roots to all that they use, the nearest first, and remembers who named each.
class FReferencePaths : public FArchive
{
public:
	FReferencePaths() : Current(NULL)
	{
		for (INT Native = 1; Native >= 0; --Native)
			for (FObjectIterator It; It; ++It)
				if (It->GetFlags() & (Native ? RF_Native : RF_TagPersist))
				{
					UObject* Object = *It;
					*this << Object;
				}
		for (INT i = 0; i < Reached.Num(); ++i)
		{
			Current = Reached(i);
			Current->Serialize(*this);
		}
	}

	// From the root to the object. Empty if nothing uses it.
	TArray<UObject*> PathTo(UObject* Object) const
	{
		TArray<UObject*> Path;
		while (UObject* const* User = Object ? Users.Find(Object) : NULL)
		{
			Path.Insert(0);
			Path(0) = Object;
			Object = *User;
		}
		return Path;
	}

private:
	TMap<UObject*, UObject*>	Users;
	TArray<UObject*>			Reached;
	UObject*					Current;

	FArchive& operator<<(UObject*& Object)
	{
		if (Object && !Users.Find(Object))
		{
			Users.Set(Object, Current);
			Reached.AddItem(Object);
		}
		return *this;
	}
};

static void ObjRefs(const TCHAR* Text, FOutputDevice& Ar)
{
	UClass* Class;
	UObject* Object;
	if (!ParseObject<UClass>(Text, TEXT("CLASS="), Class, ANY_PACKAGE) || !ParseObject(Text, TEXT("NAME="), Class, Object, ANY_PACKAGE))
		return;
	Ar.Logf(TEXT("%s is used by:"), Object->GetFullName());
	for (FObjectIterator It; It; ++It)
	{
		// What is in it names it anyway.
		if (*It == Object || It->IsIn(Object))
			continue;
		const FReferenceCounter Counter(Object, *It);
		if (Counter.Count)
			Ar.Logf(TEXT("   %s (%i times)"), It->GetFullName(), Counter.Count);
	}
	const TArray<UObject*> Path = FReferencePaths().PathTo(Object);
	Ar.Log(Path.Num() ? TEXT("It stays because of:") : TEXT("Nothing keeps it."));
	for (INT i = 0; i < Path.Num(); ++i)
		Ar.Logf(TEXT("   %s%s"), Path(i)->GetFullName(), i ? TEXT("") : Path(i)->GetFlags() & RF_Native ? TEXT(" (native)") : TEXT(" (root)"));
}

/*-----------------------------------------------------------------------------
	OBJ DEPENDENCIES Package= [Recurse=1] [Exclude0= ...], OBJ DEPENDSON Package= or Class=
-----------------------------------------------------------------------------*/

// Writes what an object of a package uses from other ones.
class FForeignReferences : public FArchive
{
public:
	FForeignReferences(FOutputDevice& InAr, UObject* InPackage, UObject* InObject, const TArray<UObject*>& InExclude)
	:	Ar(InAr), Package(InPackage), Object(InObject), Exclude(InExclude), IsFirst(1)
	{
		// The classes are no news.
		Known.AddItem(Object->GetLinker());
		for (UClass* Class = Object->GetClass(); Class; Class = Class->GetSuperClass())
			Known.AddItem(Class);
		if (const UClass* const Class = Cast<UClass>(Object))
			for (UClass* Base = Class->GetSuperClass(); Base; Base = Base->GetSuperClass())
				Known.AddItem(Base);
		Object->Serialize(*this);
	}

private:
	FOutputDevice&			Ar;
	UObject*				Package;
	UObject*				Object;
	const TArray<UObject*>&	Exclude;
	TArray<UObject*>		Known;
	UBOOL					IsFirst;

	FArchive& operator<<(UObject*& Other)
	{
		if (!Other || Other == Package || Other->IsIn(Package) || Known.FindItemIndex(Other) != INDEX_NONE)
			return *this;
		Known.AddItem(Other);
		if (Exclude.FindItemIndex(Other->GetOuter()) != INDEX_NONE)
			return *this;
		if (IsFirst)
			Ar.Logf(TEXT("   %s uses:"), Object->GetFullName());
		IsFirst = 0;
		Ar.Logf(TEXT("      %s"), Other->GetFullName());
		return *this;
	}
};

static void ObjDependencies(const TCHAR* Text, FOutputDevice& Ar)
{
	UPackage* Package;
	if (!ParseObject<UPackage>(Text, TEXT("PACKAGE="), Package, NULL))
	{
		Ar.Log(TEXT("There is no such package"));
		return;
	}
	TArray<UObject*> Exclude;
	for (INT i = 0; i < 16; ++i)
	{
		FName Name;
		if (Parse(Text, *FString::Printf(TEXT("EXCLUDE%i="), i), Name))
			Exclude.AddItem(UObject::CreatePackage(NULL, *Name));
	}
	UBOOL WithGroups = 0;
	ParseUBOOL(Text, TEXT("RECURSE="), WithGroups);

	// Only what is in the package itself or in a group, not the parts of such objects.
	Ar.Logf(TEXT("Dependencies of %s:"), Package->GetPathName());
	for (FObjectIterator It; It; ++It)
	{
		UObject* const Outer = It->GetOuter();
		if (Outer == Package || (WithGroups && Outer && Outer->GetClass() == UPackage::StaticClass() && Outer->IsIn(Package)))
			FForeignReferences(Ar, Outer, *It, Exclude);
	}
}

static void ObjDependsOn(const TCHAR* Text, FOutputDevice& Ar)
{
	UPackage* Package = NULL;
	UClass* Class = NULL;
	if (!ParseObject<UPackage>(Text, TEXT("PACKAGE="), Package, NULL) && !ParseObject<UClass>(Text, TEXT("CLASS="), Class, ANY_PACKAGE))
		return;
	for (INT i = 0; i < GLoading.Linkers.Num(); ++i)
	{
		const ULinkerLoad* const Linker = GLoading.Linkers(i);
		for (INT j = 0; Linker->LinkerRoot && j < Linker->ImportMap.Num(); ++j)
		{
			const FObjectImport& Import = Linker->ImportMap(j);
			if (Package ? Import.ClassPackage == Package->GetFName() : Import.ClassName == Class->GetFName())
				Ar.Logf(TEXT("%s uses %s %s"), Linker->LinkerRoot->GetName(), *Import.ClassName, *Import.ObjectName);
		}
	}
}

/*-----------------------------------------------------------------------------
	OBJ, the rest
-----------------------------------------------------------------------------*/

static void ObjGarbage(const TCHAR*, FOutputDevice&)
{
	const UBOOL OldNoGC = GNoGC;
	GNoGC = 0;
	UObject::CollectGarbage(RF_Native | (GIsEditor ? RF_Standalone : 0));
	GNoGC = OldNoGC;
}

// MARK now and MARKCHECK later show what has been made in between.
static void ObjMark(const TCHAR*, FOutputDevice& Ar)
{
	for (FObjectIterator It; It; ++It)
		It->SetFlags(RF_Marked);
	Ar.Log(TEXT("All objects are marked"));
}
static void ObjMarkCheck(const TCHAR*, FOutputDevice& Ar)
{
	Ar.Log(TEXT("Objects without a mark:"));
	for (FObjectIterator It; It; ++It)
		if (!(It->GetFlags() & RF_Marked))
			Ar.Log(It->GetFullName());
}

static void ObjHash(const TCHAR*, FOutputDevice& Ar)
{
	FName::DisplayHash(Ar);
}

static void ShowClasses(UClass* Class, FOutputDevice& Ar, INT Indent)
{
	Ar.Logf(TEXT("%s%s"), appSpc(Indent), Class->GetName());
	for (TObjectIterator<UClass> It; It; ++It)
		if (It->GetSuperClass() == Class)
			ShowClasses(*It, Ar, Indent + 2);
}
static void ObjClasses(const TCHAR*, FOutputDevice& Ar)
{
	ShowClasses(UObject::StaticClass(), Ar, 0);
}

static void ObjLinkers(const TCHAR*, FOutputDevice& Ar)
{
	Ar.Log(TEXT("Open packages:"));
	for (INT i = 0; i < GLoading.Linkers.Num(); ++i)
	{
		const ULinkerLoad* const Linker = GLoading.Linkers(i);
		Ar.Logf(TEXT("%s (%s): Names=%i Imports=%i Exports=%i Gen=%i Lazy=%i"), *Linker->Filename, Linker->LinkerRoot->GetFullName(),
			Linker->NameMap.Num(), Linker->ImportMap.Num(), Linker->ExportMap.Num(), Linker->Summary.Generations.Num(),
			Linker->LazyLoaders.Num());
	}
}

// OBJ DUMP Name= [Class=]: all variables, or only those that this class adds.
static void ObjDump(const TCHAR* Text, FOutputDevice& Ar)
{
	UObject* Object = NULL;
	if (!ParseObject<UObject>(Text, TEXT("NAME="), Object, ANY_PACKAGE))
	{
		Ar.Log(TEXT("There is no such object (OBJ DUMP NAME=...)"));
		return;
	}
	UClass* Only = NULL;
	ParseObject<UClass>(Text, TEXT("CLASS="), Only, ANY_PACKAGE);
	Ar.Logf(TEXT("%s:"), Object->GetFullName());
	for (TFieldIterator<UProperty, CLASS_IsAUProperty> It(Object->GetClass()); It; ++It)
		if (!Only || It->GetOuter() == Only)
			Ar.Log(FString(TEXT("- ")) + It->GetName() + TEXT(": ") + ValueOf(*It, Object));
}

// OBJ FIND Name= [Class=]
static void ObjFind(const TCHAR* Text, FOutputDevice& Ar)
{
	UClass* Class = NULL;
	ParseObject<UClass>(Text, TEXT("CLASS="), Class, ANY_PACKAGE);
	FName Name = NAME_None;
	if (!Parse(Text, TEXT("NAME="), Name))
	{
		Ar.Log(TEXT("What should it find? OBJ FIND NAME=..."));
		return;
	}
	for (FObjectIterator It; It; ++It)
		if (It->GetFName() == Name && It->IsA(Class))
			Ar.Log(It->GetFullName());
}

static const FObjectCommand ObjCommands[] =
{
	{ TEXT("GARBAGE"),		ObjGarbage },
	{ TEXT("MARK"),			ObjMark },
	{ TEXT("MARKCHECK"),	ObjMarkCheck },
	{ TEXT("REFS"),			ObjRefs },
	{ TEXT("HASH"),			ObjHash },
	{ TEXT("CLASSES"),		ObjClasses },
	{ TEXT("DEPENDENCIES"),	ObjDependencies },
	{ TEXT("DEPENDSON"),	ObjDependsOn },
	{ TEXT("LINKERS"),		ObjLinkers },
	{ TEXT("DUMP"),			ObjDump },
	{ TEXT("FIND"),			ObjFind },
};

/*-----------------------------------------------------------------------------
	Others.
-----------------------------------------------------------------------------*/

static void DumpNatives(const TCHAR*, FOutputDevice& Ar)
{
	for (INT i = 0; i < EX_Max; ++i)
		if (GNatives[i] == &UObject::execUndefined)
			Ar.Logf(TEXT("%i is free for a native function"), i);
}

static void TrackLoads(const TCHAR*, FOutputDevice&)
{
	GTrackObjectLoads = !GTrackObjectLoads;
}
static void DumpLoads(const TCHAR*, FOutputDevice& Ar)
{
	Ar.Log(TEXT("Objects that were loaded:"));
	for (INT i = 0; i < LoadedObjects.Num(); ++i)
		Ar.Log(LoadedObjects(i));
}
static void EmptyLoads(const TCHAR*, FOutputDevice&)
{
	LoadedObjects.Empty();
}

static void SetLang(const TCHAR* Text, FOutputDevice& Ar)
{
	ParseNext(&Text);
	if (appStrlen(Text) == 3)
		UObject::SetLanguage(Text);
	else
		Ar.Log(TEXT("A language has three letters"));
}

// SUPPRESS Event=DevNet: the log leaves out lines of this kind.
static void SetSuppressed(const TCHAR* Text, FOutputDevice& Ar, UBOOL IsSuppressed)
{
	FString Event;
	if (!Parse(Text, TEXT("EVENT="), Event))
	{
		Ar.Log(TEXT("Which kind of lines? EVENT=DevNet"));
		return;
	}
	FName Name(*Event);
	if (IsSuppressed)
		Name.SetFlags(RF_Suppress);
	else
		Name.ClearFlags(RF_Suppress);
}
static void Suppress(const TCHAR* Text, FOutputDevice& Ar)		{ SetSuppressed(Text, Ar, 1); }
static void Unsuppress(const TCHAR* Text, FOutputDevice& Ar)	{ SetSuppressed(Text, Ar, 0); }

static const FObjectCommand Commands[] =
{
	{ TEXT("GET"),			Get },
	{ TEXT("GETALL"),		GetAll },
	{ TEXT("GETALLSTATE"),	GetAllState },
	{ TEXT("SET"),			Set },
	{ TEXT("DUMPNATIVES"),	DumpNatives },
	{ TEXT("TRACKLOADS"),	TrackLoads },
	{ TEXT("DUMPLOADS"),	DumpLoads },
	{ TEXT("EMPTYLOADS"),	EmptyLoads },
	{ TEXT("SETLANG"),		SetLang },
	{ TEXT("SUPPRESS"),		Suppress },
	{ TEXT("UNSUPPRESS"),	Unsuppress },
};

template <INT Count> static UBOOL RunCommand(const FObjectCommand (&List)[Count], const TCHAR* Text, FOutputDevice& Ar)
{
	for (INT i = 0; i < Count; ++i)
		if (ParseCommand(&Text, List[i].Name))
		{
			List[i].Run(Text, Ar);
			return 1;
		}
	return 0;
}

UBOOL UObject::StaticExec(const TCHAR* Cmd, FOutputDevice& Ar)
{
	guard(UObject::StaticExec);
	if (appModExec(Cmd, Ar))
		return 1;
	if (ParseCommand(&Cmd, TEXT("OBJ")))
		return RunCommand(ObjCommands, Cmd, Ar);
	return RunCommand(Commands, Cmd, Ar);
	unguard;
}
