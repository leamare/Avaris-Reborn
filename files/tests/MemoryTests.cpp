// The stack of memory for a moment, the cache and the allocator.
#ifndef _WIN32
#include <errno.h>
#endif
#include "CorePrivate.h"
#include "SystemMalloc.h"
#include "FFeedbackContextAnsi.h"

#include <stdio.h>
#include <vector>

static INT Failures = 0;

static void Expect(bool Condition, const ANSICHAR* What)
{
	if (!Condition)
	{
		fprintf(stderr, "FAIL: %s\n", What);
		++Failures;
	}
}

static DWORD RandomState = 1;
static INT Random(INT Limit)
{
	RandomState = RandomState * 1664525u + 1013904223u;
	return (RandomState >> 8) % Limit;
}

// Counts what is taken from the system.
class FCountingMalloc : public FSystemMalloc
{
public:
	INT Taken, Calls;
	FCountingMalloc() : Taken(0), Calls(0) {}
	void* Malloc(DWORD Size, const ANSICHAR*, INT)				{ ++Taken; ++Calls; return FSystemMalloc::Malloc(Size); }
	void* Realloc(void* Block, DWORD Size, const ANSICHAR*, INT)
	{
		Taken += (Size != 0) - (Block != NULL);
		++Calls;
		return FSystemMalloc::Realloc(Block, Size);
	}
	void Free(void* Block)										{ Taken -= Block != NULL; FSystemMalloc::Free(Block); }
};

// A mistake ends the game. Here it only leaves the function.
struct FMistake {};
class FThrowingError : public FOutputDeviceError
{
public:
	void Serialize(const TCHAR*, EName)							{ throw FMistake(); }
	void HandleError()											{}
};
template <class T> static bool IsMistake(T Function)
{
	try
	{
		Function();
	}
	catch (FMistake)
	{
		return true;
	}
	return false;
}

static FCountingMalloc Malloc;
static FThrowingError Error;
static FFeedbackContextAnsi Warn;

static void TestAllocator()
{
	BYTE* Block = (BYTE*)appMalloc(0);
	Expect(Block != NULL, "nothing at all is a block as well");
	Block = (BYTE*)appRealloc(Block, 100);
	for (INT i = 0; i < 100; i++)
		Block[i] = (BYTE)i;
	Block = (BYTE*)appRealloc(Block, 100000);
	bool Same = true;
	for (INT i = 0; i < 100; i++)
		Same &= Block[i] == i;
	Expect(Same, "a block keeps what is in it when it grows");
	Expect(appRealloc(Block, 0) == NULL && appRealloc(NULL, 0) == NULL, "a block of size 0 is given back");
	appFree(NULL);
	GMalloc->HeapCheck();
}

static void TestStack()
{
	const INT Before = Malloc.Taken;
	FMemStack Stack;
	Stack.Init(1024);
	Expect(Stack.GetByteCount() == 0 && Malloc.Taken == Before, "an empty stack takes nothing");
	{
		FMemMark Empty(Stack);
		INT* const Numbers = New<INT>(Stack, 10);
		for (INT i = 0; i < 10; i++)
			Numbers[i] = i;
		FMemMark Mark(Stack);
		const INT Count = Stack.GetByteCount();
		bool Aligned = true, Filled = true;
		for (INT i = 0; i < 2000; i++)
		{
			const INT Alignment = 1 << Random(8), Size = Random(200);
			BYTE* const Zeros = NewZeroed<BYTE>(Stack, Size, Alignment);
			BYTE* const Ones = NewOned<BYTE>(Stack, Size, Alignment);
			Aligned &= !((UPTRINT)Zeros & (Alignment - 1)) && !((UPTRINT)Ones & (Alignment - 1));
			for (INT b = 0; b < Size; b++)
				Filled &= Zeros[b] == 0 && Ones[b] == 255;
			appMemset(Zeros, 0xaa, Size);
			appMemset(Ones, 0x55, Size);
		}
		Expect(Aligned, "blocks are aligned as asked");
		Expect(Filled, "blocks are filled with 0 or ones and do not overlap");
		BYTE* const Large = New<BYTE>(Stack, 1000000);
		appMemset(Large, 0xaa, 1000000);
		Expect(Stack.GetByteCount() >= 1000000, "a block may be larger than usual");

		Mark.Pop();
		Expect(Stack.GetByteCount() == Count, "a mark gives back all that was taken since");
		const INT* const Again = New<INT>(Stack);
		Expect(Again == Numbers + 10 || (const BYTE*)Again - (const BYTE*)(Numbers + 10) < DEFAULT_ALIGNMENT, "the same place is used again");
		Mark.Pop();
		bool Kept = true;
		for (INT i = 0; i < 10; i++)
			Kept &= Numbers[i] == i;
		Expect(Kept, "what is below a mark stays");

		const INT Calls = Malloc.Calls;
		for (INT Frame = 0; Frame < 10; Frame++)
		{
			for (INT i = 0; i < 100; i++)
				New<BYTE>(Stack, 500);
			New<BYTE>(Stack, 900000);
			Mark.Pop();
		}
		Expect(Malloc.Calls == Calls, "blocks that were given back are used again");
		Empty.Pop();
		Expect(Stack.GetByteCount() == 0, "a mark of an empty stack empties it");
	}
	struct FItem { INT A; FItem() : A(7) {} };
	FItem* const Items = new(Stack, 3) FItem;
	FItem* const Zeroed = new(Stack, MEM_Zeroed) FItem;
	Expect(Items->A == 7 && Zeroed->A == 7, "items are constructed in it");
	Stack.Exit();
	Expect(Malloc.Taken == Before, "in the end everything is given back");
}

static void TestCache()
{
	const INT Before = Malloc.Taken;
	static FMemCache Cache;
	Cache.Flush();
	Cache.Init(1000);
	FCacheItem *A = NULL, *B = NULL, *Item = NULL;
	Expect(!Cache.Get(1, Item) && !Item, "an empty cache has nothing");
	BYTE* const Data = Cache.Create(1, A, 400);
	appMemset(Data, 0x11, 400);
	Expect(!((UPTRINT)Data & 15), "cached data are aligned");
	A->Unlock();
	Expect(Cache.Get(1, Item) == Data && Item == A && Data[399] == 0x11, "cached data are found again");
	Item->Unlock();
	Cache.Create((QWORD)1 << 32 | 1, B, 400);
	B->Unlock();
	Expect(Cache.Get(1, Item) == Data, "names with the same lower half are different");
	Item->Unlock();
	Cache.Create(3, Item, 400);
	Expect(!Cache.Get((QWORD)1 << 32 | 1, B), "what was not used for the longest time is forgotten first");
	Expect(Cache.Get(1, A) == Data, "what was used stays");
	Cache.Create(4, B, 5000);
	Expect(Cache.Get(1, A) == Data && Data[0] == 0x11, "locked data stay even if there is no room");
	A->Unlock();
	Expect(IsMistake([&] { Cache.Flush(1); }), "data in use must not be forgotten");
	A->Unlock();
	Cache.Flush(1);
	Cache.Flush(1);
	Expect(!Cache.Get(1, A), "data can be forgotten by name");
	Cache.Create(5, A, 10);
	A->Unlock();
	Cache.FlushUnused();
	Expect(!Cache.Get(5, A) && Cache.Get(4, A) && A == B, "only what is not in use is forgotten");
	A->Unlock();
	B->Unlock();
	Item->Unlock();
	Cache.Flush();
	Expect(!Cache.Get(3, A) && !Cache.Get(4, A) && Malloc.Taken == Before, "all can be forgotten");

	// Against a plain list, the most recent last.
	struct FEntry { QWORD Id; INT Size; };
	std::vector<FEntry> List;
	INT Used = 0;
	bool Same = true;
	Cache.Init(20000);
	for (INT Step = 0; Step < 30000; Step++)
	{
		const QWORD Id = (QWORD)Random(200) << (Random(2) ? 32 : 0) | (1 + Random(3));
		size_t i = 0;
		while (i < List.size() && List[i].Id != Id)
			i++;
		BYTE* Found = Cache.Get(Id, Item);
		Same &= (Found != NULL) == (i < List.size());
		if (Found && i < List.size())
		{
			const FEntry Entry = List[i];
			List.erase(List.begin() + i);
			List.push_back(Entry);
			Same &= Found[0] == (BYTE)Entry.Size && Found[Entry.Size - 1] == (BYTE)Entry.Size;
			Item->Unlock();
			if (!Random(20))
			{
				Cache.Flush(Id);
				Used -= Entry.Size;
				List.pop_back();
			}
		}
		else if (!Found)
		{
			const INT Size = 1 + Random(700);
			while (!List.empty() && Used + Size > 20000)
			{
				Used -= List[0].Size;
				List.erase(List.begin());
			}
			Found = Cache.Create(Id, Item, Size);
			appMemset(Found, (BYTE)Size, Size);
			Item->Unlock();
			List.push_back(FEntry{Id, Size});
			Used += Size;
		}
	}
	Expect(Same, "a long run agrees with a plain list");
	Cache.Get(List.back().Id, Item);
	std::vector<FEntry>().swap(List);		// Its memory is counted as well.
	Cache.Exit();
	Expect(Malloc.Taken == Before, "in the end everything is freed, locked or not");
}

int main()
{
	GMalloc = &Malloc;
	GError = &Error;
	GWarn = &Warn;
	TestAllocator();
	TestStack();
	TestCache();
	return Failures != 0;
}
