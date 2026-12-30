// Results that take a while to work out.
#include "CorePrivate.h"

QWORD MakeCacheID(ECacheIDBase Kind)
{
	static QWORD Number = 0;
	return Kind | Number++ << 8;
}

void FMemCache::Init(INT Bytes)
{
	appMemzero(this, sizeof(*this));
	Limit = Bytes;
}
void FMemCache::Exit()
{
	while (Oldest)
	{
		Oldest->Locks = 0;
		Forget(Oldest);
	}
}

FCacheItem* FMemCache::Find(QWORD Id)
{
	FCacheItem* Item = Bucket(Id);
	while (Item && Item->Id != Id)
		Item = Item->SameBucket;
	return Item;
}
void FMemCache::Link(FCacheItem* Item)
{
	Item->Newer = NULL;
	Item->Older = Newest;
	(Newest ? Newest->Newer : Oldest) = Item;
	Newest = Item;
}
void FMemCache::Unlink(FCacheItem* Item)
{
	(Item->Newer ? Item->Newer->Older : Newest) = Item->Older;
	(Item->Older ? Item->Older->Newer : Oldest) = Item->Newer;
}
void FMemCache::Forget(FCacheItem* Item)
{
	if (Item->Locks)
		appErrorf(TEXT("Cached data %08X.%08X are forgotten while in use"), (DWORD)(Item->Id >> 32), (DWORD)Item->Id);
	Unlink(Item);
	FCacheItem** Same = &Bucket(Item->Id);
	while (*Same != Item)
		Same = &(*Same)->SameBucket;
	*Same = Item->SameBucket;
	Used -= Item->Size;
	--Count;
	appFree(Item);
}

BYTE* FMemCache::Get(QWORD Id, FCacheItem*& Item)
{
	FCacheItem* const Found = Find(Id);
	++(Found ? Hits : Misses);
	if (!Found)
		return NULL;
	if (Found != Newest)
	{
		Unlink(Found);
		Link(Found);
	}
	++Found->Locks;
	Item = Found;
	return Found->Data;
}

BYTE* FMemCache::Create(QWORD Id, FCacheItem*& Item, INT Size)
{
	check(Id && Size > 0 && !Find(Id));
	// Locked ones stay. If they alone are too much, the cache is larger than it should be for a while.
	for (FCacheItem* Old = Oldest; Old && Used + Size > Limit;)
	{
		FCacheItem* const Next = Old->Newer;
		if (!Old->Locks)
			Forget(Old);
		Old = Next;
	}

	const SIZE_T Alignment = 16;
	Item = (FCacheItem*)appMalloc(sizeof(FCacheItem) + Alignment + Size);
	Item->Id = Id;
	Item->Data = (BYTE*)(((UPTRINT)(Item + 1) + Alignment - 1) & ~(UPTRINT)(Alignment - 1));
	Item->Size = Size;
	Item->Locks = 1;
	Item->SameBucket = Bucket(Id);
	Bucket(Id) = Item;
	Link(Item);
	Used += Size;
	++Count;
	return Item->Data;
}

void FMemCache::Flush(QWORD Id)
{
	if (FCacheItem* const Item = Find(Id))
		Forget(Item);
}
void FMemCache::Flush()
{
	while (Oldest)
		Forget(Oldest);
}

void FMemCache::FlushUnused()
{
	for (FCacheItem* Item = Oldest; Item;)
	{
		FCacheItem* const Next = Item->Newer;
		if (!Item->Locks)
			Forget(Item);
		Item = Next;
	}
}

UBOOL FMemCache::Exec(const TCHAR* Cmd, FOutputDevice& Ar)
{
	if (!ParseCommand(&Cmd, TEXT("CACHESTATUS")))
		return 0;
	Ar.Logf(TEXT("Cache: %i items, %i of %i KB, found %i times of %i"), Count, Used / 1024, Limit / 1024, Hits, Hits + Misses);
	return 1;
}
