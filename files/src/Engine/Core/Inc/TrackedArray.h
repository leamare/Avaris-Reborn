// Arrays with something else to look after: the undo buffer of the editor, or a file that they are read from when needed.
#pragma once

// An array of an object that tells the undo buffer about its changes.
template <class T> class TTransArray : public TArray<T>
{
public:
	TTransArray(UObject* InOwner, INT Count = 0) : TArray<T>(Count), Owner(InOwner)					{ checkSlow(Owner); }
	TTransArray(UObject* InOwner, const TArray<T>& Other) : TArray<T>(Other), Owner(InOwner)		{ checkSlow(Owner); }
	TTransArray(const TTransArray&) = delete;

	TTransArray& operator=(const TTransArray& Other)	{ return *this = (const TArray<T>&)Other; }
	TTransArray& operator=(const TArray<T>& Other)
	{
		if (this != &Other)
		{
			Empty(Other.Num());
			for (const T& Item : Other)
				AddItem(Item);
		}
		return *this;
	}

	INT Add(INT Count = 1)
	{
		const INT First = TArray<T>::Add(Count);
		Record(First, Count, Added);
		return First;
	}
	INT AddZeroed(INT Count = 1)
	{
		const INT First = Add(Count);
		appMemzero(&(*this)(First), Count * sizeof(T));
		return First;
	}
	void Insert(INT Index, INT Count = 1)
	{
		TArray<T>::Insert(Index, Count);
		Record(Index, Count, Added);
	}
	INT AddItem(const T& Item)
	{
		const INT Index = TArray<T>::AddItem(Item);
		Record(Index, 1, Added);
		return Index;
	}
	INT AddUniqueItem(const T& Item)
	{
		const INT Found = this->FindItemIndex(Item);
		return Found != INDEX_NONE ? Found : AddItem(Item);
	}
	void Remove(INT Index, INT Count = 1)
	{
		Record(Index, Count, Removed);
		TArray<T>::Remove(Index, Count);
	}
	INT RemoveItem(const T& Item)
	{
		const T Copy(Item);
		const INT OldNum = this->Num();
		for (INT Index = OldNum - 1; Index >= 0; --Index)
			if ((*this)(Index) == Copy)
				Remove(Index);
		return OldNum - this->Num();
	}
	void Empty(INT Slack = 0)
	{
		Record(0, this->Num(), Removed);
		TArray<T>::Empty(Slack);
	}

	// These have to be called before items are changed in place.
	void ModifyItem(INT Index)		{ Record(Index, 1, Changed); }
	void ModifyAllItems()			{ Record(0, this->Num(), Changed); }

	UObject* GetOwner()				{ return Owner; }

	// The undo buffer has the items already.
	friend FArchive& operator<<(FArchive& Ar, TTransArray& Array)
	{
		return Ar.IsTrans() ? Ar : Ar << (TArray<T>&)Array;
	}

protected:
	UObject*	Owner;

private:
	enum EChange { Removed = -1, Changed = 0, Added = 1 };

	void Record(INT Index, INT Count, EChange Change)
	{
		if (GUndo)
			GUndo->SaveArray(Owner, this, Index, Count, Change, sizeof(T), SerializeItem, DestroyItem);
	}
	static void SerializeItem(FArchive& Ar, void* Item)		{ Ar << *(T*)Item; }
	static void DestroyItem(void* Item)						{ ((T*)Item)->~T(); }
};

template <class T> void* operator new(size_t, TTransArray<T>& Array)
{
	const INT Index = Array.Add();
	return &Array(Index);
}
template <class T> void* operator new(size_t, TTransArray<T>& Array, INT Index)
{
	Array.Insert(Index);
	return &Array(Index);
}

// Something that a package reads later. The position is negative once it is loaded, and 0 when it does not come from a file.
class FLazyLoader
{
public:
	FLazyLoader() : SavedAr(NULL), SavedPos(0) {}
	virtual void Load() = 0;
	virtual void Unload() = 0;

protected:
	friend class ULinkerLoad;
	FArchive*	SavedAr;
	INT			SavedPos;
};

template <class T> class TLazyArray : public TArray<T>, public FLazyLoader
{
public:
	TLazyArray(INT Count = 0) : TArray<T>(Count) {}
	~TLazyArray()
	{
		if (SavedAr)
			SavedAr->DetachLazyLoader(this);
	}

	void Load()
	{
		if (SavedPos <= 0)
			return;
		const INT OldPos = SavedAr->Tell();
		SavedAr->Seek(SavedPos);
		*SavedAr << (TArray<T>&)*this;
		SavedAr->Seek(OldPos);
		SavedPos = -SavedPos;
	}
	void Unload()
	{
		if (SavedPos >= 0)
			return;
		this->Empty();
		SavedPos = -SavedPos;
	}

	// In a package the position behind the items comes first, so a reader can leave them out.
	friend FArchive& operator<<(FArchive& Ar, TLazyArray& Array)
	{
		TArray<T>& Items = Array;
		if (Ar.IsLoading())
		{
			INT End = 0;
			Ar << End;
			if (GUglyHackFlags & 8)		// The reader wants all of it now.
				Ar << Items;
			else
				Ar.AttachLazyLoader(&Array);
			if (!GLazyLoad)
				Array.Load();
			Ar.Seek(End);
		}
		else if (Ar.IsSaving())
		{
			INT Start = Ar.Tell();
			Ar << Start << Items;
			INT End = Ar.Tell();
			Ar.Seek(Start);
			Ar << End;
			Ar.Seek(End);
		}
		else
			Ar << Items;
		return Ar;
	}
};
