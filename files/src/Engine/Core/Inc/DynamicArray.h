// Arrays that grow.
//
// Items are moved as plain bytes when an array grows, so nothing may point into an item from within itself.
// Reading the address of the item behind the last one, &Array(0) of an empty array too, is allowed everywhere.
#pragma once

// An array without the type of its items. The scripts see every dynamic array this way: the address of the items, their
// number and the number there is room for.
class CORE_API FArray
{
public:
	FArray() : Data(NULL), ArrayNum(0), ArrayMax(0) {}
	FArray(ENoInit) {}
	FArray(const FArray&) = delete;
	FArray& operator=(const FArray&) = delete;
	~FArray()
	{
		if (Data)
			appFree(Data);
		// The properties of an object destroy their values before the object itself does it once
		// more. What is left must be empty, and the compiler may not take these writes for useless.
		*(void* volatile*)&Data = NULL;
		*(volatile INT*)&ArrayNum = 0;
		*(volatile INT*)&ArrayMax = 0;
	}

	void* GetData()							{ return Data; }
	const void* GetData() const				{ return Data; }
	INT Num() const							{ return ArrayNum; }
	UBOOL IsValidIndex(INT Index) const		{ return Index >= 0 && Index < ArrayNum; }

	// The new items are whatever the memory holds. Gives the index of the first one.
	INT Add(INT Count, INT ElementSize)
	{
		const INT First = ArrayNum;
		if (Count > ArrayMax - First)
			Grow(Count, ElementSize);
		ArrayNum = First + Count;
		return First;
	}
	INT AddZeroed(INT ElementSize, INT Count = 1);
	void Insert(INT Index, INT Count, INT ElementSize);
	void InsertZeroed(INT Index, INT Count, INT ElementSize);
	void Remove(INT Index, INT Count, INT ElementSize);
	void Empty(INT ElementSize, INT Slack = 0);
	void Reset()							{ ArrayNum = 0; }	// Keeps the memory.
	void Shrink(INT ElementSize);
	void SwapElements(INT A, INT B, INT ElementSize);
	void CountBytes(FArchive& Ar, INT ElementSize);

protected:
	void*	Data;
	INT		ArrayNum;
	INT		ArrayMax;

	BYTE* Address(INT Index, INT ElementSize) const		{ return (BYTE*)Data + (SQWORD)Index * ElementSize; }
	void Grow(INT Count, INT ElementSize);
	void SetRoom(INT NewMax, INT ElementSize);
	void Steal(FArray& Other)
	{
		Data = Other.Data;
		ArrayNum = Other.ArrayNum;
		ArrayMax = Other.ArrayMax;
		Other.Data = NULL;
		Other.ArrayNum = Other.ArrayMax = 0;
	}

	// The number of items a file or a packet announces. An impossible one marks the archive as broken and gives 0.
	static INT ReadNum(FArchive& Ar);
};

template <class T> class TArray : public FArray
{
public:
	typedef T ElementType;

	TArray() {}
	TArray(ENoInit) : FArray(E_NoInit) {}
	explicit TArray(INT Count) : TArray()	{ Empty(Count); ArrayNum = Count; }	// The items are not constructed.
	TArray(const TArray& Other)				{ Append(Other); }
	TArray(TArray&& Other) noexcept			{ Steal(Other); }
	~TArray()								{ Destroy(0, ArrayNum); }

	TArray& operator=(const TArray& Other)
	{
		if (this != &Other)
		{
			Empty(Other.ArrayNum);
			Append(Other);
		}
		return *this;
	}
	TArray& operator=(TArray&& Other) noexcept
	{
		if (this != &Other)
		{
			Empty();
			Steal(Other);
		}
		return *this;
	}
	TArray& operator+=(const TArray& Other)
	{
		if (this != &Other)
			Append(Other);
		return *this;
	}

	T& operator()(INT Index)				{ checkSlow(Index >= 0 && Index <= ArrayMax); return ((T*)Data)[Index]; }
	const T& operator()(INT Index) const	{ checkSlow(Index >= 0 && Index <= ArrayMax); return ((const T*)Data)[Index]; }
	T& Last(INT FromEnd = 0)				{ check(FromEnd < ArrayNum); return (*this)(ArrayNum - 1 - FromEnd); }
	const T& Last(INT FromEnd = 0) const	{ check(FromEnd < ArrayNum); return (*this)(ArrayNum - 1 - FromEnd); }
	T& Top()								{ return Last(); }
	const T& Top() const					{ return Last(); }
	T* GetData()							{ return (T*)Data; }
	const T* GetData() const				{ return (const T*)Data; }
	T* begin()								{ return (T*)Data; }
	T* end()								{ return (T*)Data + ArrayNum; }
	const T* begin() const					{ return (const T*)Data; }
	const T* end() const					{ return (const T*)Data + ArrayNum; }

	// The items that these add are not constructed.
	INT Add(INT Count = 1)							{ return FArray::Add(Count, sizeof(T)); }
	INT AddZeroed(INT Count = 1)					{ return FArray::AddZeroed(sizeof(T), Count); }
	void Insert(INT Index, INT Count = 1)			{ FArray::Insert(Index, Count, sizeof(T)); }
	void InsertZeroed(INT Index, INT Count = 1)		{ FArray::InsertZeroed(Index, Count, sizeof(T)); }

	INT AddItem(const T& Item)
	{
		if (ArrayNum == ArrayMax && Holds(Item))
		{
			const T Copy(Item);		// The memory it lies in is about to move.
			return Construct(Copy);
		}
		return Construct(Item);
	}
	INT AddUniqueItem(const T& Item)
	{
		const INT Found = FindItemIndex(Item);
		return Found != INDEX_NONE ? Found : AddItem(Item);
	}
	void Push(const T& Item)				{ AddItem(Item); }
	T Pop()
	{
		check(ArrayNum > 0);
		T Item(std::move(Last()));
		Remove(ArrayNum - 1);
		return Item;
	}

	void Remove(INT Index, INT Count = 1)
	{
		check(Index >= 0 && Count >= 0 && Index + Count <= ArrayNum);
		Destroy(Index, Count);
		FArray::Remove(Index, Count, sizeof(T));
	}
	INT RemoveItem(const T& Item)			// All that are equal to it. Gives how many there were.
	{
		if (Holds(Item))
		{
			const T Copy(Item);
			return RemoveItem(Copy);
		}
		const INT OldNum = ArrayNum;
		for (INT Index = ArrayNum - 1; Index >= 0; --Index)
			if ((*this)(Index) == Item)
				Remove(Index);
		return OldNum - ArrayNum;
	}
	void Empty(INT Slack = 0)
	{
		Destroy(0, ArrayNum);
		FArray::Empty(sizeof(T), Slack);
	}
	void Shrink()							{ FArray::Shrink(sizeof(T)); }

	UBOOL FindItem(const T& Item, INT& Index) const		// The index is the number of items when it is not there.
	{
		for (Index = 0; Index < ArrayNum; ++Index)
			if ((*this)(Index) == Item)
				return 1;
		return 0;
	}
	INT FindItemIndex(const T& Item) const
	{
		INT Index;
		return FindItem(Item, Index) ? Index : INDEX_NONE;
	}
	void SwapElements(INT A, INT B)
	{
		check(IsValidIndex(A) && IsValidIndex(B));
		FArray::SwapElements(A, B, sizeof(T));
	}

	// Points the array at other memory of that many bytes. It may not grow or shrink then, and has to be set to nothing
	// again before it goes away, if the memory is not its own.
	void SetData(void* Memory, DWORD Bytes)
	{
		Data = Memory;
		ArrayNum = ArrayMax = Bytes / sizeof(T);
	}
	T* Release()							// The caller has to free the memory.
	{
		T* const Items = (T*)Data;
		Data = NULL;
		ArrayNum = ArrayMax = 0;
		return Items;
	}

	void CountBytes(FArchive& Ar)			{ FArray::CountBytes(Ar, sizeof(T)); }

	friend FArchive& operator<<(FArchive& Ar, TArray& Array)
	{
		Array.CountBytes(Ar);
		if (Ar.IsLoading())
		{
			const INT Count = Array.ReadNum(Ar);
			Array.Empty(Count);
			if constexpr (sizeof(T) == 1)
				Ar.Serialize(Array.Data, Array.ArrayNum = Count);
			else
				for (INT Index = 0; Index < Count; ++Index)
					Ar << *new(Array) T;
			return Ar;
		}
		INT Count = Array.ArrayNum;
		Ar << AR_INDEX(Count);
		if constexpr (sizeof(T) == 1)
			Ar.Serialize(Array.Data, Array.ArrayNum);
		else
			for (INT Index = 0; Index < Array.ArrayNum; ++Index)
				Ar << Array(Index);
		return Ar;
	}

	class TIterator
	{
	public:
		TIterator(TArray& InArray) : Array(InArray), Index(0) {}
		void operator++()					{ ++Index; }
		operator UBOOL() const				{ return Index < Array.Num(); }
		T& operator*() const				{ return Array(Index); }
		T* operator->() const				{ return &Array(Index); }
		INT GetIndex() const				{ return Index; }
		void RemoveCurrent()				{ Array.Remove(Index--); }	// The next step goes to the one behind it.

	private:
		TArray&	Array;
		INT		Index;
	};

private:
	bool Holds(const T& Item) const			{ return (const T*)Data <= &Item && &Item < (const T*)Data + ArrayMax; }
	INT Construct(const T& Item)
	{
		const INT Index = FArray::Add(1, sizeof(T));
		::new((void*)(begin() + Index)) T(Item);
		return Index;
	}
	void Append(const TArray& Other)
	{
		if (!Data && Other.ArrayNum)
			SetRoom(Other.ArrayNum, sizeof(T));
		const INT First = FArray::Add(Other.ArrayNum, sizeof(T));
		if constexpr (std::is_trivially_copyable_v<T>)
		{
			if (Other.ArrayNum)
				appMemcpy(begin() + First, Other.Data, (SIZE_T)Other.ArrayNum * sizeof(T));
		}
		else
			for (INT Index = 0; Index < Other.ArrayNum; ++Index)
				::new((void*)(begin() + First + Index)) T(Other(Index));
	}
	void Destroy(INT Index, INT Count)
	{
		if constexpr (!std::is_trivially_destructible_v<T>)
			for (T *Item = begin() + Index, *End = Item + Count; Item != End; ++Item)
				Item->~T();
	}
};

// For the members of classes whose objects are filled before their constructor runs: leaves what is there.
template <class T> class TArrayNoInit : public TArray<T>
{
public:
	TArrayNoInit() : TArray<T>(E_NoInit) {}
	TArrayNoInit& operator=(const TArrayNoInit& Other)
	{
		TArray<T>::operator=(Other);
		return *this;
	}
};

// new(Array) FThing(...) constructs a thing at the end of an array, new(Array, Index) in the middle.
template <class T> void* operator new(size_t, TArray<T>& Array)
{
	const INT Index = Array.FArray::Add(1, sizeof(T));
	return &Array(Index);
}
template <class T> void* operator new(size_t, TArray<T>& Array, INT Index)
{
	Array.FArray::Insert(Index, 1, sizeof(T));
	return &Array(Index);
}

template <class T> inline void ExchangeArray(TArray<T>& A, TArray<T>& B)
{
	appMemswap(&A, &B, sizeof(FArray));
}
