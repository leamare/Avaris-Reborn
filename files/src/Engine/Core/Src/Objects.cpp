// UObject of SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
//
// What one object can do. See ObjectTable.cpp for how it is made and found.
#include "CorePrivate.h"

IMPLEMENT_CLASS(UObject);

/*-----------------------------------------------------------------------------
	Names.
-----------------------------------------------------------------------------*/

// This and the next one also have to work for None, for default objects and in the middle of an error.
const TCHAR* UObject::GetPathName(UObject* StopOuter, TCHAR* Text, INT MaxLen) const
{
	TCHAR* const Result = Text ? Text : appStaticString1024();
	enum { MaxDepth = 64 };
	const UObject* Chain[MaxDepth];
	INT Depth = 0;
	for (const UObject* Object = this; Object && Object != StopOuter && Depth < MaxDepth; Object = Object->Outer)
		Chain[Depth++] = Object;
	if (!Depth)
	{
		appStrcpy(Result, TEXT("None"));
		return Result;
	}

	INT Length = 0;
	while (Depth--)
	{
		const TCHAR* const Name = Chain[Depth]->GetName();
		const INT NameLength = appStrlen(Name);
		if (Length + NameLength + 2 > MaxLen)
			break;
		appMemcpy(Result + Length, Name, NameLength * sizeof(TCHAR));
		Length += NameLength;
		if (Depth)
			Result[Length++] = '.';
	}
	Result[Length] = 0;
	return Result;
}

const TCHAR* UObject::GetFullName(TCHAR* Text) const
{
	TCHAR* const Result = Text ? Text : appStaticString1024();
	appStrcpy(Result, TEXT("None"));
	if (this)
	{
		appSprintf(Result, TEXT("%s "), Class->GetName());
		const INT Length = appStrlen(Result);
		GetPathName(NULL, Result + Length, 1024 - Length);
	}
	return Result;
}

void UObject::Rename(const TCHAR* InName, UObject* NewOuter)
{
	guard(UObject::Rename);
	const FName NewName = InName ? FName(InName) : MakeUniqueObjectName(NewOuter ? NewOuter : Outer, Class);
	debugf(TEXT("Renaming %s to %s"), *Name, *NewName);
	UnhashObject();
	Name = NewName;
	if (NewOuter)
		Outer = NewOuter;
	HashObject();
	unguardobj;
}

/*-----------------------------------------------------------------------------
	From loading to the end.
-----------------------------------------------------------------------------*/

void UObject::ConditionalPostLoad()
{
	guard(UObject::ConditionalPostLoad);
	if (!(ObjectFlags & RF_NeedPostLoad))
		return;
	ClearFlags(RF_NeedPostLoad | RF_DebugPostLoad);
	PostLoad();
	if (!(ObjectFlags & RF_DebugPostLoad))
		appErrorf(TEXT("The class of %s forgets Super::PostLoad"), GetFullName());
	unguardobj;
}

void UObject::PostLoad()
{
	guard(UObject::PostLoad);
	SetFlags(RF_DebugPostLoad);
	if (ObjectFlags & RF_PerObjectLocalized)
		LoadLocalized();
	unguardobj;
}

void UObject::LanguageChange()
{
	LoadLocalized();
}

void UObject::Modify()
{
	guard(UObject::Modify);
	if (GUndo && ObjectFlags & RF_Transactional)
	{
		GUndo->SaveObject(this);
		UObject* Package = this;
		while (Package->Outer)
			Package = Package->Outer;
		if (Package->IsA(UPackage::StaticClass()))
			static_cast<UPackage*>(Package)->bDirty = 1;
	}
	unguardobj;
}

void UObject::PostEditChange()
{
	Modify();
}

// Returns whether it had not been destroyed before.
UBOOL UObject::ConditionalDestroy()
{
	guard(UObject::ConditionalDestroy);
	if (Index == INDEX_NONE || ObjectFlags & RF_Destroyed)
		return 0;
	SetFlags(RF_Destroyed);

	// RF_DebugDestroy is the same bit as RF_TagPersist, and that has to come out as it was.
	const DWORD OldFlags = ObjectFlags;
	const INT OldIndex = Index;
	ClearFlags(RF_DebugDestroy);
	Destroy();
	// A channel passes this on to its connection, which deletes the channel.
	if (Objects(OldIndex) != this)
		return 1;
	if (!(ObjectFlags & RF_DebugDestroy))
		appErrorf(TEXT("The class of %s forgets Super::Destroy"), GetFullName());
	ClearFlags(RF_DebugDestroy);
	SetFlags(OldFlags);
	return 1;
	unguardobj;
}

void UObject::Destroy()
{
	guard(UObject::Destroy);
	SetFlags(RF_DebugDestroy);
	ExitProperties((BYTE*)this, Class);
	if (GetInitialized() && !GIsCriticalError)
		debugf(NAME_DevKill, TEXT("Destroying %s"), GetFullName());
	SetLinker(NULL, INDEX_NONE);
	unguardobj;
}

void UObject::ConditionalShutdownAfterError()
{
	if (ObjectFlags & RF_ErrorShutdown)
		return;
	SetFlags(RF_ErrorShutdown);
	try
	{
		ShutdownAfterError();
	}
	catch (...)
	{
		debugf(NAME_Exit, TEXT("Another error while an object gave back what it held"));
	}
}

/*-----------------------------------------------------------------------------
	Data.
-----------------------------------------------------------------------------*/

// Where the script is, for objects that run one. The place in the code is saved as a number.
static void SerializeState(FArchive& Ar, UObject* Object, FStateFrame& State)
{
	guard(SerializeState);
	Ar << State.Node << State.StateNode << State.ProbeMask;
	if (Ar.IsLoading() && Ar.Ver() < 143)
	{
		INT LatentAction = 0;
		Ar << LatentAction;
		State.LatentAction = (_WORD)LatentAction;
	}
	else
		Ar << State.LatentAction;

	if (!State.Node)
	{
		State.Code = NULL;
		return;
	}
	Ar.Preload(State.Node);
	TArray<BYTE>& Script = State.Node->Script;
	BYTE* const Start = (BYTE*)Script.GetData();
	INT Place = State.Code ? State.Code - Start : INDEX_NONE;
	Ar << AR_INDEX(Place);
	if (Place != INDEX_NONE && !Script.IsValidIndex(Place))
		appErrorf(TEXT("%s is at %i in a script of %i bytes"), Object->GetFullName(), Place, Script.Num());
	State.Code = Place != INDEX_NONE ? Start + Place : NULL;
	unguard;
}

void UObject::Serialize(FArchive& Ar)
{
	guard(UObject::Serialize);
	SetFlags(RF_DebugSerialize);
	const UBOOL IsClass = Class == UClass::StaticClass(), IsPackage = Ar.IsLoading() || Ar.IsSaving();
	if (!IsClass)
		Ar.Preload(Class);

	// Packages have this in their tables.
	if (!IsPackage)
		Ar << Name << Outer << Class << _Linker;

	if (!Ar.IsTrans())
	{
		if (ObjectFlags & RF_HasStack)
		{
			if (!StateFrame)
				StateFrame = NEW FStateFrame(this);
			SerializeState(Ar, this, *StateFrame);
		}
		else
		{
			delete StateFrame;
			StateFrame = NULL;
		}
	}

	if (!IsClass)
	{
		if (IsPackage && !Ar.IsTrans() && !Ar.IsRawUData())
			Class->SerializeTaggedProperties(Ar, (BYTE*)this, Class);
		else
			Class->SerializeBin(Ar, (BYTE*)this, 0);
	}
	Ar.CountBytes(Class->GetPropertiesSize(), Class->GetPropertiesSize());
	unguardobj;
}

void UObject::InitExecution()
{
	guard(UObject::InitExecution);
	check(Class);
	delete StateFrame;
	StateFrame = NEW FStateFrame(this);
	SetFlags(RF_HasStack);
	unguardobj;
}

/*-----------------------------------------------------------------------------
	Members by name. Most of this is also for default objects.
-----------------------------------------------------------------------------*/

UField* UObject::FindObjectField(FName InName, UBOOL Global)
{
	guardSlow(UObject::FindObjectField);
	UField* Found = NULL;
	if (StateFrame && StateFrame->StateNode && !Global)
		Found = FindFieldNamed<UField>(StateFrame->StateNode, InName);
	return Found ? Found : FindFieldNamed<UField>(Class, InName);
	unguardfSlow((TEXT("%s (%s)"), GetFullName(), *InName));
}

UFunction* UObject::FindFunction(FName InName, UBOOL Global)
{
	guardSlow(UObject::FindFunction);
	const auto Search = [&InName](UState* State) -> UFunction*
	{
		for (; State; State = State->GetSuperState())
			if (UFunction* const Function = State->FuncMap.FindRef(InName))
				return Function;
		return NULL;
	};
	UFunction* Found = NULL;
	if (StateFrame && !Global)
		Found = Search(StateFrame->StateNode);
	return Found ? Found : Search(Class);
	unguardfSlow((TEXT("%s (%s)"), GetFullName(), *InName));
}

// NULL where no script runs, as in the editor.
UFunction* UObject::FindFunctionChecked(FName InName, UBOOL Global)
{
	guardSlow(UObject::FindFunctionChecked);
	if (!GIsScriptable)
		return NULL;
	UFunction* const Found = FindFunction(InName, Global);
	if (!Found)
		appErrorf(TEXT("%s has no function %s"), GetFullName(), *InName);
	return Found;
	unguardfSlow((TEXT("%s (%s)"), GetFullName(), *InName));
}

UState* UObject::FindState(FName InName)
{
	guardSlow(UObject::FindState);
	for (TFieldIterator<UState, CLASS_IsAUState> It(Class); It; ++It)
		if (It->GetFName() == InName)
			return *It;
	return NULL;
	unguardfSlow((TEXT("%s (%s)"), GetFullName(), *InName));
}

template <class T> static T* FindVariable(UObject* Object, const FString& Name)
{
	return FindField<T>(Object->GetClass(), *Name);
}

UBOOL UObject::FindArrayProperty(FString InName, FArray** Array, INT* ElementSize)
{
	const UArrayProperty* const Property = FindVariable<UArrayProperty>(this, InName);
	if (!Property)
		return 0;
	*Array = (FArray*)((BYTE*)this + Property->Offset);
	*ElementSize = Property->Inner->ElementSize;
	return 1;
}
UBOOL UObject::FindFloatProperty(FString InName, FLOAT* Value)
{
	const UFloatProperty* const Property = FindVariable<UFloatProperty>(this, InName);
	if (Property)
		*Value = *(FLOAT*)((BYTE*)this + Property->Offset);
	return Property != NULL;
}
UBOOL UObject::FindFNameProperty(FString InName, FName* Value)
{
	const UNameProperty* const Property = FindVariable<UNameProperty>(this, InName);
	if (Property)
		*Value = *(FName*)((BYTE*)this + Property->Offset);
	return Property != NULL;
}

/*-----------------------------------------------------------------------------
	Values as text.
-----------------------------------------------------------------------------*/

void UObject::ParseParms(const TCHAR* Parms)
{
	guard(UObject::ParseParms);
	if (!Parms)
		return;
	for (TFieldIterator<UProperty, CLASS_IsAUProperty> It(Class); It; ++It)
	{
		FString Value;
		if (It->GetOuter() != UObject::StaticClass() && Parse(Parms, *(FString(It->GetName()) + TEXT("=")), Value))
			It->ImportText(*Value, (BYTE*)this + It->Offset, PPF_Localized);
	}
	unguard;
}

// Gives a variable another value in the default object, and with Immediate also in all objects.
void UObject::GlobalSetProperty(const TCHAR* Value, UClass* Class, UProperty* Property, INT Offset, UBOOL Immediate)
{
	guard(UObject::GlobalSetProperty);
	if (Immediate)
		for (FObjectIterator It; It; ++It)
			if (It->IsA(Class))
			{
				Property->ImportText(Value, (BYTE*)*It + Offset, PPF_Localized);
				It->PostEditChange();
			}
	Property->ImportText(Value, Class->GetDefaults(Offset), PPF_Localized);
	if (GIsEditor)
		Class->GetDefaultObject()->SaveConfig();
	unguard;
}

// Writes the variables that are not like in Diff as lines "Name=Value". Objects that belong to this one come before the
// variable that names them, once each: RF_TagImp is on those that were written.
void UObject::ExportProperties(FOutputDevice& Out, UClass* ObjectClass, BYTE* Object, INT Indent, UClass* DiffClass, BYTE* Diff)
{
	const TCHAR* Variable = TEXT("none");
	guard(UObject::ExportProperties);
	check(ObjectClass);
	TArray<TCHAR> Text(65536);
	TCHAR* const Value = &Text(0);
	const auto ExportPart = [&](UObject* Part)
	{
		if (!Part || Part->GetFlags() & RF_TagImp)
			return;
		UExporter::ExportToOutputDevice(Part, NULL, Out, TEXT("T3D"), Indent + 1);
		Part->SetFlags(RF_TagImp);
	};
	const auto Write = [&](INT Index)
	{
		FString Line = FString(appSpc(Indent)) + TEXT(" ") + Variable;
		if (Index != INDEX_NONE)
			Line += FString::Printf(TEXT("(%i)"), Index);
		Out.Log(Line + TEXT("=") + FString(Value) + TEXT("\r\n"));
	};

	for (TFieldIterator<UProperty, CLASS_IsAUProperty> It(ObjectClass); It; ++It)
	{
		if (!It->Port())
			continue;
		Variable = It->GetName();
		const UBOOL HasParts = It->PropertyFlags & CPF_ExportObject;
		const UArrayProperty* const List = Cast<UArrayProperty>(*It);
		for (INT i = 0; i < It->ArrayDim; ++i)
		{
			BYTE* const Place = Object + It->Offset + i * It->ElementSize;
			if (!List)
			{
				if (!It->ExportText(i, Value, Object, DiffClass && DiffClass->IsChildOf(It.GetStruct()) ? Diff : NULL, PPF_Delimited))
					continue;
				if (HasParts && It->IsA(UObjectProperty::StaticClass()))
					ExportPart(*(UObject**)Place);
				Write(It->ArrayDim > 1 ? i : INDEX_NONE);
				continue;
			}
			FArray& Items = *(FArray*)Place;
			for (INT j = 0; j < Items.Num(); ++j)
			{
				if (!List->Inner->ExportText(j, Value, (BYTE*)Items.GetData(), NULL, PPF_Delimited))
					continue;
				if (HasParts && List->Inner->IsA(UObjectProperty::StaticClass()))
					ExportPart(((UObject**)Items.GetData())[j]);
				Write(j);
			}
		}
	}
	unguardf((TEXT("(%s)"), Variable));
}

/*-----------------------------------------------------------------------------
	Functions of script as commands.
-----------------------------------------------------------------------------*/

static UBOOL IsParameter(const TFieldIterator<UProperty, CLASS_IsAUProperty>& It)
{
	return It && (It->PropertyFlags & (CPF_Parm | CPF_ReturnParm)) == CPF_Parm;
}

// Calls an exec function with the values that follow its name. If the first parameter is of the class of Executor, it
// gets that and not a value.
UBOOL UObject::ScriptConsoleExec(const TCHAR* Cmd, FOutputDevice& Ar, UObject* Executor)
{
	guard(UObject::ScriptConsoleExec);
	if (!GIsScriptable)
		return 0;
	TCHAR Word[NAME_SIZE];
	if (!ParseToken(Cmd, Word, ARRAY_COUNT(Word), 1))
		return 0;
	const FName Command(Word, FNAME_Find);
	UFunction* const Function = Command != NAME_None ? FindFunction(Command) : NULL;
	if (!Function || !(Function->FunctionFlags & FUNC_Exec))
		return 0;

	typedef TFieldIterator<UProperty, CLASS_IsAUProperty> FParameters;
	BYTE* const Parms = (BYTE*)appAlloca(Function->ParmsSize);
	appMemzero(Parms, Function->ParmsSize);
	UBOOL Good = 1;
	for (FParameters It(Function); IsParameter(It); ++It)
	{
		BYTE* const Value = Parms + It->Offset;
		if (Executor && *It == Function->Children)
		{
			const UObjectProperty* const First = Cast<UObjectProperty>(*It);
			if (First && Executor->IsA(First->PropertyClass))
			{
				*(UObject**)Value = Executor;
				continue;
			}
		}

		// A string at the end takes everything that is left unless all of it is quoted, so that Say needs no quotes.
		while (*Cmd == ' ')
			++Cmd;
		FParameters Next(It);
		++Next;
		const TCHAR* const Quote = *Cmd == '"' ? appStrchr(Cmd + 1, '"') : NULL;
		const UBOOL IsQuoted = Quote && !Quote[1];
		if (*Cmd && !IsQuoted && !IsParameter(Next) && Cast<UStrProperty>(*It))
		{
			FString& Rest = *(FString*)Value;
			Rest = Cmd;
			while (Rest.Right(1) == TEXT(" "))
				Rest = Rest.LeftChop(1);
			break;
		}

		ParseNext(&Cmd);
		Cmd = It->ImportText(Cmd, Value, PPF_Localized | PPF_Delimited);
		if (!Cmd)
		{
			Good = (It->PropertyFlags & CPF_OptionalParm) != 0;
			if (!Good)
				Ar.Logf(LocalizeError(TEXT("BadProperty"), TEXT("Core")), *Command, It->GetName());
			break;
		}
	}
	if (Good)
		ProcessEvent(Function, Parms);
	for (FParameters It(Function); IsParameter(It); ++It)
		It->DestroyValue(Parms + It->Offset);
	return 1;
	unguardobj;
}

/*-----------------------------------------------------------------------------
	Checks of variables, see ClassMacros.h.
-----------------------------------------------------------------------------*/

UBOOL appVerifyClassOffset(UClass* Class, const TCHAR* Variable, INT Offset)
{
	const UProperty* const Property = FindField<UProperty>(Class, Variable);
	if (!Property || Property->Offset == Offset)
		return 1;
	debugf(NAME_Warning, TEXT("%s.%s is at %i in script and at %i in C++"), Class->GetName(), Variable, Property->Offset, Offset);
	return 0;
}

UBOOL appVerifyClassSize(UClass* Class, INT Size)
{
	if (Class->GetPropertiesSize() == Size)
		return 1;
	debugf(NAME_Warning, TEXT("%s has %i bytes in script and %i in C++"), Class->GetName(), Class->GetPropertiesSize(), Size);
	return 0;
}
