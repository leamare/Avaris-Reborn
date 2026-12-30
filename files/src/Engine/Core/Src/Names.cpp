// The table of all names.
#include "CorePrivate.h"

TArray<FNameEntry*>	FName::Entries;
TArray<INT>			FName::Free;
TArray<FNameEntry*>	FName::Places;
UBOOL				FName::Initialized = 0;

/*-----------------------------------------------------------------------------
	Start and end.
-----------------------------------------------------------------------------*/

void FName::StaticInit()
{
	guard(FName::StaticInit);
	check(!Initialized);
	Initialized = 1;
	Places.AddZeroed(4096);

	#define NAME(Number, Text) Insert(#Text, Number, RF_Native);
	#define WORD(Number, Text) Insert(#Text, Number, RF_Native | RF_HighlightedName);
	#include "NameList.h"
	#undef NAME
	#undef WORD

	debugf(NAME_Init, TEXT("Name subsystem initialized"));
	unguard;
}

void FName::StaticExit()
{
	guard(FName::StaticExit);
	check(Initialized);
	Initialized = 0;
	for (INT Number = 0; Number < Entries.Num(); ++Number)
		appFree(Entries(Number));
	Entries.Empty();
	Free.Empty();
	Places.Empty();
	debugf(NAME_Exit, TEXT("Name subsystem shut down"));
	unguard;
}

/*-----------------------------------------------------------------------------
	The table.
-----------------------------------------------------------------------------*/

FNameEntry*& FName::Place(const TCHAR* Text)
{
	return Places(appStrihash(Text) & (Places.Num() - 1));
}

void FName::Insert(const TCHAR* Text, INT Number, DWORD Flags)
{
	if (Number >= Entries.Num())
		Entries.AddZeroed(Number + 1 - Entries.Num());
	check(!Entries(Number));

	// Short lists are fast ones.
	if (Entries.Num() > Places.Num())
	{
		const INT Size = Places.Num() * 2;
		Places.Empty(Size);
		Places.AddZeroed(Size);
		for (INT Other = 0; Other < Entries.Num(); ++Other)
		{
			if (FNameEntry* Entry = Entries(Other))
			{
				FNameEntry*& First = Place(Entry->Text);
				Entry->Next = First;
				First = Entry;
			}
		}
	}

	// Only as much memory as the text needs.
	const INT Length = appStrlen(Text) + 1;
	FNameEntry* Entry = (FNameEntry*)appMalloc(STRUCT_OFFSET(FNameEntry, Text) + Length);
	FNameEntry*& First = Place(Text);
	Entry->Index = Number;
	Entry->Flags = Flags;
	Entry->Next = First;
	appMemcpy(Entry->Text, Text, Length);
	First = Entries(Number) = Entry;
}

FName::FName(const TCHAR* Text, EFindName Find)
{
	guard(FName::FName);
	check(Text);
	if (!Initialized)
		appErrorf(TEXT("The name '%s' is used before there are names"), Text);

	Index = NAME_None;
	if (!*Text)
		return;
	const FNameEntry* Entry = Place(Text);
	while (Entry && appStricmp(Entry->Text, Text))
		Entry = Entry->Next;
	if (Entry)
		Index = Entry->Index;
	else if (Find == FNAME_Find)
		return;
	else
	{
		Index = Free.Num() ? Free.Pop() : Entries.Num();
		Insert(Text, Index, 0);
	}
	if (Find == FNAME_Intrinsic)
		SetFlags(RF_Native);
	unguard;
}

void FName::DeleteEntry(INT Number)
{
	guard(FName::DeleteEntry);
	FNameEntry* Entry = Entries(Number);
	check(Entry && !(Entry->Flags & RF_Native));
	FNameEntry** Link = &Place(Entry->Text);
	while (*Link != Entry)
		Link = &(*Link)->Next;
	*Link = Entry->Next;
	appFree(Entry);
	Entries(Number) = NULL;
	Free.AddItem(Number);
	unguard;
}

/*-----------------------------------------------------------------------------
	Others.
-----------------------------------------------------------------------------*/

const TCHAR* FName::SafeString(EName Number)
{
	return Initialized && FName(Number).IsValid() ? *FName(Number) : TEXT("Uninitialized");
}

UBOOL FName::SafeSuppressed(EName Number)
{
	return Initialized && FName(Number).IsValid() && (FName(Number).GetFlags() & RF_Suppress);
}

void FName::DisplayHash(FOutputDevice& Ar)
{
	guard(FName::DisplayHash);
	INT Used = 0, Names = 0;
	SIZE_T Bytes = 0;
	for (INT Index = 0; Index < Places.Num(); ++Index)
	{
		Used += Places(Index) != NULL;
		for (const FNameEntry* Entry = Places(Index); Entry; Entry = Entry->Next)
		{
			++Names;
			Bytes += STRUCT_OFFSET(FNameEntry, Text) + appStrlen(Entry->Text) + 1;
		}
	}
	Ar.Logf(TEXT("Hash: %i names, %i/%i hash bins, memory=%5.1f KB"), Names, Used, Places.Num(), Bytes / 1024.0);
	unguard;
}

// Files come from others too, so a text that is too long is cut.
CORE_API FArchive& operator<<(FArchive& Ar, FNameEntry& Entry)
{
	guard(FNameEntry<<);
	FString Text;
	if (Ar.IsSaving())
		Text = Entry.Text;
	Ar << Text;
	if (Ar.IsLoading())
		appStrncpy(Entry.Text, *Text, ARRAY_COUNT(Entry.Text));
	return Ar << Entry.Flags;
	unguard;
}
