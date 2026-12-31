// Commands that list objects and the memory that they take.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"
#include "PackageFiles.h"
#include "GameParts.h"

// Which objects a command is about: CLASS= PACKAGE= OUTER= INSIDE=, and TYPE= for classes that extend another one.
struct FObjectFilter
{
	UClass*		Class;
	UClass*		Type;
	UObject*	Outer;
	UPackage*	Inside;
	UBOOL		bValid;				// All that was given exists.

	explicit FObjectFilter(const TCHAR* Text) : Class(NULL), Type(NULL), Outer(NULL), Inside(NULL)
	{
		ParseObject<UClass>(Text, TEXT("CLASS="), Class, ANY_PACKAGE);
		if (!ParseObject<UObject>(Text, TEXT("PACKAGE="), Outer, NULL))
			ParseObject<UObject>(Text, TEXT("OUTER="), Outer, ANY_PACKAGE);
		ParseObject<UPackage>(Text, TEXT("INSIDE="), Inside, NULL);
		if (Class == UClass::StaticClass())
			ParseObject<UClass>(Text, TEXT("TYPE="), Type, ANY_PACKAGE);
		bValid = (Class || !appStrfind(Text, TEXT("CLASS="))) && (Type || !appStrfind(Text, TEXT("TYPE=")))
			&& (Outer || (!appStrfind(Text, TEXT("PACKAGE=")) && !appStrfind(Text, TEXT("OUTER=")))) && (Inside || !appStrfind(Text, TEXT("INSIDE=")));
	}
	UBOOL IsAll() const				{ return !Class && !Outer && !Inside; }
	UBOOL Matches(UObject* Object) const
	{
		const UClass* const AsClass = Type ? Cast<UClass>(Object) : NULL;
		return bValid && (!Class || Object->IsA(Class)) && (!Outer || Object->GetOuter() == Outer) && (!Inside || Object->IsIn(Inside))
			&& (!AsClass || AsClass->IsChildOf(Type));
	}
};

// All of them at one moment.
struct FObjectCount
{
	TArray<FItem>		Classes;
	TArray<FSubItem>	Objects;
	FItem				Total;

	void Count(const FObjectFilter& Filter)
	{
		TMap<UClass*, INT> Places;
		for (FObjectIterator It; It; ++It)
		{
			if (!Filter.Matches(*It))
				continue;
			const FArchiveCountMem Memory(*It);
			UClass* const Class = It->GetClass();
			const INT* const Known = Places.Find(Class);
			const INT Place = Known ? *Known : Classes.AddItem(FItem(Class));
			if (!Known)
				Places.Set(Class, Place);
			Classes(Place).Add(Memory);
			Total.Add(Memory);
			new(Objects) FSubItem(*It, Memory.GetNum(), Memory.GetMax(), Memory.GetContiguous());
		}
	}
};

static FLOAT Megabytes(DOUBLE Bytes)
{
	return Bytes / (1024.0 * 1024.0);
}

static void ListObjects(const TCHAR* Cmd, FOutputDevice& Ar)
{
	guard(ListObjects);
	const FObjectFilter Filter(Cmd);
	FObjectCount Found;
	Found.Count(Filter);
	UBOOL bByName = 0;
	ParseUBOOL(Cmd, TEXT("AlphaSort="), bByName);

	Ar.Log(TEXT("Objects:"));
	Ar.Log(TEXT(""));
	if (Found.Objects.Num() && !Filter.IsAll())
	{
		Sort(&Found.Objects(0), Found.Objects.Num(), [=](const FSubItem& A, const FSubItem& B)
		{
			return bByName ? appStricmp(*FString(A.Object->GetPathName()), B.Object->GetPathName()) > 0 : A.Max < B.Max;
		});
		Ar.Logf(TEXT("%60s % 10s % 10s % 10s"), TEXT("Object"), TEXT("NumBytes"), TEXT("MaxBytes"), TEXT("ContBytes"));
		for (INT Index = 0; Index < Found.Objects.Num(); ++Index)
		{
			const FSubItem& Item = Found.Objects(Index);
			Ar.Logf(TEXT("%60s % 9i % 9i %9i"), Item.Object->GetFullName(), (INT)Item.Num, (INT)Item.Max, (INT)Item.Contiguous);
		}
		Ar.Log(TEXT(""));
	}
	if (Found.Classes.Num())
	{
		Sort(&Found.Classes(0), Found.Classes.Num(), [=](const FItem& A, const FItem& B)
		{
			return bByName ? appStricmp(A.Class->GetName(), B.Class->GetName()) > 0 : A.Max < B.Max;
		});
		Ar.Logf(TEXT(" %30s % 6s % 10s  % 10s % 10s"), TEXT("Class"), TEXT("Count"), TEXT("NumBytes"), TEXT("MaxBytes"), TEXT("ContBytes"));
		for (INT Index = 0; Index < Found.Classes.Num(); ++Index)
		{
			const FItem& Item = Found.Classes(Index);
			Ar.Logf(TEXT(" %30s % 6i % 9iK % 9iK %9iK"), Item.Class->GetName(), Item.Count, (INT)(Item.Num / 1024), (INT)(Item.Max / 1024), (INT)(Item.Contiguous / 1024));
		}
		Ar.Log(TEXT(""));
	}
	Ar.Logf(TEXT("%i Objects (%.3fM / %.3fM) (%.3fM Contigous Bytes)"), Found.Total.Count, Megabytes(Found.Total.Num), Megabytes(Found.Total.Max), Megabytes(Found.Total.Contiguous));
	unguard;
}

// LEAKCHECK START, then LEAKCHECK END after a while: what has become more.
static void CheckLeaks(const TCHAR* Cmd, FOutputDevice& Ar)
{
	guard(CheckLeaks);
	static FObjectCount Before;
	const UBOOL bStart = ParseCommand(&Cmd, TEXT("START"));
	if (!bStart && !ParseCommand(&Cmd, TEXT("END")))
		return;
	FObjectCount Now;
	Now.Count(FObjectFilter(Cmd));
	if (bStart)
	{
		Before = Now;
		return;
	}

	if (Before.Total.Count < Now.Total.Count || Before.Total.Num < Now.Total.Num || Before.Total.Max < Now.Total.Max)
	{
		Ar.Logf(TEXT("Object count or size difference!"));
		Ar.Logf(TEXT("\tDifference is %d Objects (%.3fM / %.3fM)"), Now.Total.Count - Before.Total.Count,
			Megabytes((DOUBLE)Now.Total.Num - Before.Total.Num), Megabytes((DOUBLE)Now.Total.Max - Before.Total.Max));
	}

	TMap<UClass*, INT> OldClasses, Grown;
	for (INT Index = 0; Index < Before.Classes.Num(); ++Index)
		OldClasses.Set(Before.Classes(Index).Class, Index);
	Ar.Logf(TEXT(""));
	Ar.Logf(TEXT("Potential leaks (by class):"));
	Ar.Logf(TEXT(" %30s % 6s % 10s  % 10s "), TEXT("Class"), TEXT("Count"), TEXT("NumBytes"), TEXT("MaxBytes"));
	for (INT Index = 0; Index < Now.Classes.Num(); ++Index)
	{
		const FItem& New = Now.Classes(Index);
		const INT* const Place = OldClasses.Find(New.Class);
		const FItem Old = Place ? Before.Classes(*Place) : FItem(New.Class);
		// Code is loaded when it is needed and stays.
		if ((Old.Num >= New.Num && Old.Max >= New.Max) || New.Class->IsChildOf(UField::StaticClass()) || New.Class->IsChildOf(ULinker::StaticClass())
			|| New.Class->IsChildOf(UPackage::StaticClass()))
			continue;
		Ar.Logf(TEXT(" %30s % 6d % 10dK % 10dK"), New.Class->GetName(), New.Count - Old.Count,
			(INT)(((SQWORD)New.Num - (SQWORD)Old.Num) / 1024), (INT)(((SQWORD)New.Max - (SQWORD)Old.Max) / 1024));
		Grown.Set(New.Class, Index);
	}

	TMap<UObject*, INT> OldObjects;
	for (INT Index = 0; Index < Before.Objects.Num(); ++Index)
		OldObjects.Set(Before.Objects(Index).Object, Index);
	Ar.Logf(TEXT(""));
	Ar.Logf(TEXT("Potential leaks (by object):"));
	for (INT Index = 0; Index < Now.Objects.Num(); ++Index)
	{
		UObject* const Object = Now.Objects(Index).Object;
		if (Grown.Find(Object->GetClass()) && !OldObjects.Find(Object))
			Ar.Log(Object->GetFullName());
	}
	unguard;
}

static void ListTextures(const TCHAR* Cmd, FOutputDevice& Ar)
{
	guard(ListTextures);
	UPackage* Package = NULL;
	if (!ParseObject<UPackage>(Cmd, TEXT("PACKAGE="), Package, NULL) || !Package)
		return;
	TArray<UObject*> Used;
	for (FObjectIterator It; It; ++It)
		if (It->IsIn(Package))
			FindPrecachedObjects(It->GetClass(), (BYTE*)*It, Used);

	Ar.Logf(TEXT("Textures referenced by %s:"), Package->GetName());
	Ar.Logf(TEXT("%30s %10s"), TEXT("Texture"), TEXT("Size"));
	INT Total = 0;
	for (INT Index = 0; Index < Used.Num(); ++Index)
		if (Used(Index)->IsA(UBitmapMaterial::StaticClass()))
		{
			const INT Size = FArchiveCountMem(Used(Index)).GetMax();
			Ar.Logf(TEXT("%30s %10d"), Used(Index)->GetName(), Size);
			Total += Size;
		}
	Ar.Logf(TEXT("%30s %10d"), TEXT("Total"), Total);
	unguard;
}

// How much all variables of one kind take.
static UBOOL CountProperties(const TCHAR* Cmd, FOutputDevice& Ar)
{
	guard(CountProperties);
	UClass* Kind = NULL;
	if (!ParseObject<UClass>(Cmd, TEXT("CLASS="), Kind, ANY_PACKAGE) || !Kind)
		return 0;
	SIZE_T Size = 0;
	for (FObjectIterator It; It; ++It)
		for (TFieldIterator<UProperty, CLASS_IsAUProperty> Property(It->GetClass()); Property; ++Property)
		{
			if (!Property->IsA(Kind))
				continue;
			Size += Property->GetSize();
			if (Property->IsA(UStrProperty::StaticClass()))
				for (INT Index = 0; Index < Property->ArrayDim; ++Index)
					Size += ((FString*)((BYTE*)*It + Property->Offset))[Index].Len() * sizeof(TCHAR);
		}
	Ar.Logf(TEXT("Memory used for property type %s is %d"), Kind->GetName(), (INT)Size);
	return 1;
	unguard;
}

UBOOL ExecObjectCommand(const TCHAR* Cmd, FOutputDevice& Ar, ULevel* Level)
{
	guard(ExecObjectCommand);
	const auto CleanUp = [=]() { if (Level) Level->CleanupDestroyed(1); };
	const TCHAR* Rest = Cmd;
	if (ParseCommand(&Rest, TEXT("OBJ")))
	{
		if (!ParseCommand(&Rest, TEXT("LIST")))
			return 0;								// Others are for the core.
		CleanUp();
		ListObjects(Rest, Ar);
	}
	else if (ParseCommand(&Rest, TEXT("CLEANUPDESTROYED")))
		CleanUp();
	else if (ParseCommand(&Rest, TEXT("LEAKCHECK")))
	{
		CleanUp();
		CheckLeaks(Rest, Ar);
	}
	else if (ParseCommand(&Rest, TEXT("TEXUSAGE")))
		ListTextures(Rest, Ar);
	else if (ParseCommand(&Rest, TEXT("PROPERTYMEMUSAGE")))
		return CountProperties(Rest, Ar);
	else
		return 0;
	return 1;
	unguard;
}
