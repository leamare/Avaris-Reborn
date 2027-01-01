// Finds the objects and names that nothing uses, and deletes them.
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "CorePrivate.h"

static TArray<UObject*> Roots;		// Always in use.

void UObject::AddToRoot()
{
	SetFlags(RF_TagPersist);
	Roots.AddItem(this);
}
void UObject::RemoveFromRoot()
{
	ClearFlags(RF_TagPersist);
	Roots.RemoveItem(this);
}

void UObject::MarkAllUnused()
{
	for (FObjectIterator It; It; ++It)
		It->SetFlags(RF_Unreachable);
	for (INT i = 0; i < FName::GetMaxNames(); ++i)
		if (FNameEntry* const Name = FName::GetEntry(i))
			Name->Flags |= RF_Unreachable;
}

// Takes the mark away from everything that can be reached from the roots and from objects with one of KeepFlags. What
// Except points to is only in use if something else does so, too. References to RF_EliminateObject become None.
class FUseMarker : public FArchive
{
public:
	FUseMarker(DWORD KeepFlags, UObject* Except = NULL)
	{
		guard(FUseMarker::FUseMarker);
		GIsProcessMarkPass = 1;
		for (INT i = 0; i < Roots.Num(); ++i)
			*this << Roots(i);
		for (FObjectIterator It; It; ++It)
			if (It->GetFlags() & KeepFlags && *It != Except)
			{
				UObject* Object = *It;
				*this << Object;
			}
		for (INT i = 0; i < Reached.Num(); ++i)
		{
			UObject* const Object = Reached(i);
			if (Object == Except)
				continue;
			Object->ClearFlags(RF_DebugSerialize);
			Object->Serialize(*this);
			if (!(Object->GetFlags() & RF_DebugSerialize))
				appErrorf(TEXT("The class of %s forgets Super::Serialize"), Object->GetFullName());
		}
		GIsProcessMarkPass = 0;
		unguard;
	}

private:
	TArray<UObject*> Reached;

	FArchive& operator<<(UObject*& Reference)
	{
		if (!Reference)
			return *this;
		const DWORD Flags = Reference->GetFlags();
		if (Flags & RF_EliminateObject)
			Reference = NULL;
		else if (Flags & RF_Unreachable)
		{
			Reference->ClearFlags(RF_Unreachable);
			Reached.AddItem(Reference);
		}
		return *this;
	}
	FArchive& operator<<(FName& Name)
	{
		Name.ClearFlags(RF_Unreachable);
		return *this;
	}
};

// Deletes the objects with one of the flags, and the names that are not in use. First all objects give back what they
// hold, for that can need the others. At the end of the program native ones do so as well, but they stay in memory.
void UObject::PurgeGarbage(DWORD RemoveFlags, DWORD KeepFlags)
{
	guard(UObject::PurgeGarbage);
	if (GNoGC)
	{
		debugf(NAME_DevGarbage, TEXT("Garbage stays"));
		return;
	}
	FlushObjectPool();		// The classes may go.
	GIsGarbageCollecting = 1;

	// No iterator, for that asks the class of each object, and the class can be deleted before.
	INT Before = 0, Removed = 0;
	for (INT i = 0; i < Objects.Num(); ++i)
	{
		UObject* const Object = Objects(i);
		if (!Object)
			continue;
		++Before;
		if (!(Object->ObjectFlags & RemoveFlags) || (Object->ObjectFlags & KeepFlags && !GExitPurge))
			continue;
		debugf(NAME_DevGarbage, TEXT("Object %i is garbage: %s"), i, Object->GetFullName());
		Object->ConditionalDestroy();
		++Removed;
	}
	for (INT i = 0; i < Objects.Num(); ++i)
		if (UObject* const Object = Objects(i))
			if (Object->ObjectFlags & RemoveFlags && !(Object->ObjectFlags & KeepFlags))
			{
				const FName DeletedName = Object->Name;
				guard(Delete);
				delete Object;
				unguardf((TEXT("(%s)"), *DeletedName));
			}
	GIsGarbageCollecting = 0;
	if (GExitPurge)
		Roots.Empty();
	debugf(NAME_DevGarbage, TEXT("%i of %i objects were garbage"), Removed, Before);

	for (INT i = 0; i < FName::GetMaxNames(); ++i)
	{
		const FNameEntry* const Entry = FName::GetEntry(i);
		if (!Entry || !(Entry->Flags & RF_Unreachable) || Entry->Flags & (KeepFlags | RF_Native))
			continue;
		debugf(NAME_DevGarbage, TEXT("Name %i is garbage: %s"), i, Entry->GetName());
		FName::DeleteEntry(i);
	}
	GConfig->UnloadAll();	// It holds such names.
	unguard;
}

void UObject::CollectGarbage(DWORD KeepFlags, UBOOL bOnlyUnreachables)
{
	guard(UObject::CollectGarbage);
	KeepFlags |= RF_Native;
	if (!bOnlyUnreachables)
		for (FObjectIterator It; It; ++It)
			if (!(It->GetFlags() & KeepFlags))
				It->SetFlags(RF_EliminateObject);
	MarkAllUnused();
	FUseMarker Marker(KeepFlags);
	PurgeGarbage(bOnlyUnreachables ? RF_Unreachable : RF_ALL, KeepFlags);
	if (GDebugger)
		GDebugger->NotifyGC();
	unguard;
}

UBOOL UObject::IsReferenced(UObject*& Object, DWORD KeepFlags, UBOOL IgnoreReference)
{
	guard(UObject::IsReferenced);
	UObject* const Wanted = Object;
	if (IgnoreReference)
		Object = NULL;
	MarkAllUnused();
	FUseMarker Marker(KeepFlags, Wanted);
	Object = Wanted;
	return !(Wanted->ObjectFlags & RF_Unreachable);
	unguard;
}

/*-----------------------------------------------------------------------------
	Who still points to a dead object?
-----------------------------------------------------------------------------*/

// Calls Found(Object, Variable) for each variable that names Wanted.
template <class T> static void ForEachReference(UObject* Wanted, const T& Found)
{
	for (FObjectIterator It; It; ++It)
		for (TFieldIterator<UProperty, CLASS_IsAUProperty> Variable(It->GetClass()); Variable; ++Variable)
		{
			BYTE* Values = (BYTE*)*It + Variable->Offset;
			INT Count = Variable->ArrayDim;
			UProperty* Type = *Variable;
			if (const UArrayProperty* const List = Cast<UArrayProperty>(Type))
			{
				const FArray& Array = *(FArray*)Values;
				Values = (BYTE*)Array.GetData();
				Count = Array.Num();
				Type = List->Inner;
			}
			if (!Cast<UObjectProperty>(Type, CLASS_IsAUObjectProperty))
				continue;
			for (INT i = 0; i < Count; ++i)
				if (*(UObject**)(Values + i * Type->ElementSize) == Wanted)
					Found(*It, *Variable);
		}
}

void UObject::CheckDanglingRefs(UObject* Dead)
{
	guard(UObject::CheckDanglingRefs);
	check(Dead);
	ForEachReference(Dead, [Dead](UObject* Owner, UProperty* Variable)
	{
		debugf(TEXT("%s was destroyed, but %s names it in %s"), Dead->GetFullName(), Owner->GetFullName(), Variable->GetFullName());
		ForEachReference(Owner, [Owner](UObject* Other, UProperty* OtherVariable)
		{
			debugf(TEXT("  %s is named by %s in %s"), Owner->GetFullName(), Other->GetFullName(), OtherVariable->GetFullName());
		});
	});
	unguard;
}

void UObject::CheckDanglingOuter(UObject* Dead)
{
	guard(UObject::CheckDanglingOuter);
	check(Dead);
	for (FObjectIterator It; It; ++It)
		if (It->GetOuter() == Dead)
			debugf(TEXT("%s was destroyed, but %s is in it"), Dead->GetFullName(), It->GetFullName());
	unguard;
}
