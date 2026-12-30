// Results that take a while to work out: light maps, lists of properties. When they grow too large together, those that
// nobody has asked for the longest are forgotten.
#pragma once

class FMemCache
{
public:
	class FCacheItem
	{
	public:
		// Whoever gets an item has it locked, and unlocks it when done with the data.
		void Unlock()								{ check(Locks > 0); --Locks; }

	private:
		friend class FMemCache;
		QWORD Id;
		BYTE* Data;
		INT Size, Locks;
		FCacheItem *Newer, *Older, *SameBucket;
	};

	CORE_API void Init(INT Bytes);
	// Frees everything, locked or not.
	CORE_API void Exit();

	// The data with this name, locked; NULL if there are none.
	CORE_API BYTE* Get(QWORD Id, FCacheItem*& Item);
	// Room for them, locked. There must be none with this name yet. 0 is not a name.
	CORE_API BYTE* Create(QWORD Id, FCacheItem*& Item, INT Size);
	// Forgets one, or all. None of them may be locked.
	CORE_API void Flush(QWORD Id);
	CORE_API void Flush();
	// Forgets all that are not locked.
	CORE_API void FlushUnused();

	CORE_API UBOOL Exec(const TCHAR* Cmd, FOutputDevice& Ar = *GLog);

private:
	enum { BucketCount = 4096 };

	FCacheItem* Buckets[BucketCount];
	FCacheItem *Newest, *Oldest;
	INT Used, Limit, Count, Hits, Misses;

	FCacheItem*& Bucket(QWORD Id)					{ return Buckets[((DWORD)(Id ^ Id >> 32) * 2654435769u) >> 20]; }
	FCacheItem* Find(QWORD Id);
	void Link(FCacheItem* Item);
	void Unlink(FCacheItem* Item);
	void Forget(FCacheItem* Item);
};
typedef FMemCache::FCacheItem FCacheItem;
