// Maps from keys to values.
//
// The pairs lie in one array in the order in which they were added. A table of buckets has the index of the last pair of
// each bucket, and every pair the index of the one before it in the same bucket.
#pragma once

template <class TK, class TI, INT MinHashSize = 8> class TMapBase
{
protected:
	struct TPair
	{
		INT	HashNext;
		TK	Key;
		TI	Value;

		TPair() {}
		TPair(const TK& InKey, const TI& InValue) : HashNext(INDEX_NONE), Key(InKey), Value(InValue) {}

		friend FArchive& operator<<(FArchive& Ar, TPair& Pair)		{ return Ar << Pair.Key << Pair.Value; }
	};

	TArray<TPair>	Pairs;
	INT*			Hash;
	INT				HashCount;		// A power of two.

	INT& Bucket(const TK& Key) const		{ return Hash[GetTypeHash(Key) & (HashCount - 1)]; }

	// Sets the size of the table for that many pairs and fills it again.
	void Rehash(INT Count)
	{
		INT NewCount = MinHashSize;
		while (NewCount < Count)
			NewCount *= 2;
		if (!Hash || NewCount != HashCount)
		{
			delete[] Hash;
			Hash = new INT[NewCount];
			HashCount = NewCount;
		}
		for (INT Index = 0; Index < HashCount; ++Index)
			Hash[Index] = INDEX_NONE;
		for (INT Index = 0; Index < Pairs.Num(); ++Index)
			Link(Index);
	}
	void Link(INT Index)
	{
		INT& Newest = Bucket(Pairs(Index).Key);
		Pairs(Index).HashNext = Newest;
		Newest = Index;
	}
	INT FindIndex(const TK& Key) const
	{
		if (Hash)
			for (INT Index = Bucket(Key); Index != INDEX_NONE; Index = Pairs(Index).HashNext)
				if (Pairs(Index).Key == Key)
					return Index;
		return INDEX_NONE;
	}
	TI& Add(const TK& Key, const TI& Value)
	{
		const INT Index = Pairs.AddItem(TPair(Key, Value));
		if (!Hash || Pairs.Num() > HashCount)
			Rehash(Pairs.Num() * 2);
		else
			Link(Index);
		return Pairs(Index).Value;
	}

public:
	TMapBase() : Hash(NULL), HashCount(MinHashSize) {}
	TMapBase(const TMapBase& Other) : Pairs(Other.Pairs), Hash(NULL), HashCount(MinHashSize)
	{
		Rehash(Pairs.Num());
	}
	~TMapBase()
	{
		delete[] Hash;
		Hash = NULL;
		HashCount = 0;
	}
	TMapBase& operator=(const TMapBase& Other)
	{
		if (this != &Other)
		{
			Pairs = Other.Pairs;
			Rehash(Pairs.Num());
		}
		return *this;
	}

	INT Num() const		{ return Pairs.Num(); }
	void Empty()
	{
		Pairs.Empty();
		delete[] Hash;
		Hash = NULL;
		HashCount = MinHashSize;
	}

	TI& Set(const TK& Key, const TI& Value)		// Changes the value of a key, or adds it.
	{
		const INT Index = FindIndex(Key);
		if (Index == INDEX_NONE)
			return Add(Key, Value);
		Pairs(Index).Value = Value;
		return Pairs(Index).Value;
	}
	INT Remove(const TK& InKey)					// Gives how many pairs there were.
	{
		if (FindIndex(InKey) == INDEX_NONE)
			return 0;
		const TK Key(InKey);
		const INT OldNum = Pairs.Num();
		for (INT Index = OldNum - 1; Index >= 0; --Index)
			if (Pairs(Index).Key == Key)
				Pairs.Remove(Index);
		Rehash(Pairs.Num());
		return OldNum - Pairs.Num();
	}

	// The newest value of a key. NULL and nothing when there is none.
	TI* Find(const TK& Key)
	{
		const INT Index = FindIndex(Key);
		return Index != INDEX_NONE ? &Pairs(Index).Value : NULL;
	}
	const TI* Find(const TK& Key) const			{ return ((TMapBase*)this)->Find(Key); }
	TI FindRef(const TK& Key) const
	{
		const TI* const Value = Find(Key);
		return Value ? *Value : (TI)NULL;
	}

	friend FArchive& operator<<(FArchive& Ar, TMapBase& Map)
	{
		Ar << Map.Pairs;
		if (Ar.IsLoading())
			Map.Rehash(Map.Pairs.Num());
		return Ar;
	}

	void Dump(FOutputDevice& Ar)
	{
		INT Used = 0, Longest = 0;
		for (INT Index = 0; Hash && Index < HashCount; ++Index)
		{
			INT Length = 0;
			for (INT Pair = Hash[Index]; Pair != INDEX_NONE; Pair = Pairs(Pair).HashNext)
				++Length;
			Used += Length > 0;
			Longest = ::Max(Longest, Length);
		}
		Ar.Logf(TEXT("Map: %i pairs in %i of %i buckets, at most %i in one"), Pairs.Num(), Used, HashCount, Longest);
	}

	// Goes through all pairs in their order. Nothing can be found between the first removal and the end of the iterator.
	class TIterator
	{
	public:
		TIterator(TMapBase& InMap) : Map(InMap), Index(0), bRemoved(false) {}
		~TIterator()
		{
			if (bRemoved)
				Map.Rehash(Map.Pairs.Num());
		}
		void operator++()			{ ++Index; }
		operator UBOOL() const		{ return Index < Map.Pairs.Num(); }
		TK& Key() const				{ return Map.Pairs(Index).Key; }
		TI& Value() const			{ return Map.Pairs(Index).Value; }
		void RemoveCurrent()
		{
			Map.Pairs.Remove(Index--);
			bRemoved = true;
		}

	private:
		TMapBase&	Map;
		INT			Index;
		bool		bRemoved;
	};
};

template <class TK, class TI, INT MinHashSize> class TMap : public TMapBase<TK, TI, MinHashSize>
{
public:
	// Does not look whether the key is there already: that is what Set does.
	TI& Add(const TK& Key, const TI& Value)		{ return TMapBase<TK, TI, MinHashSize>::Add(Key, Value); }
};

// A key can have many values.
template <class TK, class TI, INT MinHashSize> class TMultiMap : public TMapBase<TK, TI, MinHashSize>
{
public:
	TI& Add(const TK& Key, const TI& Value)		{ return TMapBase<TK, TI, MinHashSize>::Add(Key, Value); }
	TI& AddUnique(const TK& Key, const TI& Value)
	{
		TI* const Found = FindPair(Key, Value);
		return Found ? *Found : Add(Key, Value);
	}
	TI* FindPair(const TK& Key, const TI& Value)
	{
		if (this->Hash)
			for (INT Index = this->Bucket(Key); Index != INDEX_NONE; Index = this->Pairs(Index).HashNext)
				if (this->Pairs(Index).Key == Key && this->Pairs(Index).Value == Value)
					return &this->Pairs(Index).Value;
		return NULL;
	}
	INT RemovePair(const TK& Key, const TI& Value)
	{
		const INT OldNum = this->Pairs.Num();
		for (INT Index = OldNum - 1; Index >= 0; --Index)
			if (this->Pairs(Index).Key == Key && this->Pairs(Index).Value == Value)
				this->Pairs.Remove(Index);
		if (OldNum != this->Pairs.Num())
			this->Rehash(this->Pairs.Num());
		return OldNum - this->Pairs.Num();
	}
	void MultiFind(const TK& Key, TArray<TI>& Values)		// Adds all values of a key, the newest first.
	{
		if (this->Hash)
			for (INT Index = this->Bucket(Key); Index != INDEX_NONE; Index = this->Pairs(Index).HashNext)
				if (this->Pairs(Index).Key == Key)
					Values.AddItem(this->Pairs(Index).Value);
	}
};
