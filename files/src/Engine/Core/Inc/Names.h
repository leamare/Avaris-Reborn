// Names. Every text is stored once, whatever its case, and a name is the number of its text.
#ifndef AVARIS_NAMES_H
#define AVARIS_NAMES_H

enum { NAME_SIZE = 64 };	// Room for a name with its end.

enum EFindName
{
	FNAME_Find,			// Gives "None" if there is no such name.
	FNAME_Add,			// Adds what is missing.
	FNAME_Intrinsic,	// The same, and the name stays when unused names are deleted.
};

// A name in the table, or on its way from or to a file.
class CORE_API FNameEntry
{
public:
	FNameEntry() : Index(0), Flags(0), Next(NULL) { Text[0] = 0; }

	const TCHAR* GetName() const { return Text; }
	friend CORE_API FArchive& operator<<(FArchive& Ar, FNameEntry& Entry);

	INT			Index;
	DWORD		Flags;		// Of EObjectFlags.

private:
	friend class FName;

	FNameEntry*	Next;		// With the same place in the table.
	TCHAR		Text[NAME_SIZE];
};

class CORE_API FName
{
public:
	FName() {}				// Not set. Memory of the script is zero already, and that is "None".
	FName(EName Number) : Index(Number) {}
	FName(const TCHAR* Text, EFindName Find = FNAME_Add);

	const TCHAR* operator*() const { return Entry()->GetName(); }
	INT GetIndex() const { return Index; }
	UBOOL IsValid() const { return Entries.IsValidIndex(Index) && Entries(Index); }

	DWORD GetFlags() const { return Entry()->Flags; }
	void SetFlags(DWORD Flags) const { Entry()->Flags |= Flags; }
	void ClearFlags(DWORD Flags) const { Entry()->Flags &= ~Flags; }

	UBOOL operator==(const FName& Other) const { return Index == Other.Index; }
	UBOOL operator!=(const FName& Other) const { return Index != Other.Index; }

	static void StaticInit();
	static void StaticExit();
	static UBOOL GetInitialized() { return Initialized; }

	// All names. Numbers of deleted ones are free (NULL).
	static INT GetMaxNames() { return Entries.Num(); }
	static FNameEntry* GetEntry(INT Number) { return Entries(Number); }
	static void DeleteEntry(INT Number);
	static void DisplayHash(FOutputDevice& Ar);

	// For the log, which may be needed before the names are there and after they are gone.
	static const TCHAR* SafeString(EName Number);
	static UBOOL SafeSuppressed(EName Number);

private:
	FNameEntry* Entry() const
	{
		checkSlow(IsValid());
		return Entries(Index);
	}
	static void Insert(const TCHAR* Text, INT Number, DWORD Flags);
	static FNameEntry*& Place(const TCHAR* Text);

	INT Index;

	static TArray<FNameEntry*>	Entries;
	static TArray<INT>			Free;
	static TArray<FNameEntry*>	Places;		// Lists of names with the same checksum. A power of two.
	static UBOOL				Initialized;
};

inline DWORD GetTypeHash(const FName& Name)
{
	return Name.GetIndex();
}

#endif
