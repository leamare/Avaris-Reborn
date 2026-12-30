// btAlignedObjectArray.h of Bullet Physics by Erwin Coumans and contributors
// (https://github.com/bulletphysics/bullet3, zlib License) was used as closest reference implementation.
//
// The part of arrays that does not depend on the type of the items.
#include "CorePrivate.h"

void FArray::SetRoom(INT NewMax, INT ElementSize)
{
	const SQWORD Bytes = (SQWORD)NewMax * ElementSize;
	if (NewMax < 0 || Bytes > MAXINT)
		appErrorf(TEXT("An array of %i items with %i bytes each is too large"), NewMax, ElementSize);
	Data = appRealloc(Data, (DWORD)Bytes);
	ArrayMax = NewMax;
}

void FArray::Grow(INT Count, INT ElementSize)
{
	const SQWORD Needed = (SQWORD)ArrayNum + Count;
	const SQWORD Wanted = Needed + Needed * 3 / 8 + 32;
	SetRoom((INT)(Wanted * ElementSize <= MAXINT ? Wanted : Min<SQWORD>(Needed, MAXINT)), ElementSize);
}

INT FArray::AddZeroed(INT ElementSize, INT Count)
{
	const INT First = Add(Count, ElementSize);
	if (Count)
		appMemzero(Address(First, ElementSize), Count * ElementSize);
	return First;
}

void FArray::Insert(INT Index, INT Count, INT ElementSize)
{
	checkSlow(Index >= 0 && Index <= ArrayNum && Count >= 0);
	const INT Behind = ArrayNum - Index;
	Add(Count, ElementSize);
	if (Behind)
		appMemmove(Address(Index + Count, ElementSize), Address(Index, ElementSize), Behind * ElementSize);
}

void FArray::InsertZeroed(INT Index, INT Count, INT ElementSize)
{
	Insert(Index, Count, ElementSize);
	if (Count)
		appMemzero(Address(Index, ElementSize), Count * ElementSize);
}

void FArray::Remove(INT Index, INT Count, INT ElementSize)
{
	if (!Count)
		return;
	checkSlow(Index >= 0 && Count > 0 && Index + Count <= ArrayNum);
	const INT Behind = ArrayNum - Index - Count;
	if (Behind)
		appMemmove(Address(Index, ElementSize), Address(Index + Count, ElementSize), Behind * ElementSize);
	ArrayNum -= Count;

	// Gives the memory back when it is empty, or when much of it is unused.
	const INT Unused = ArrayMax - ArrayNum;
	const bool bWasteful = Unused > ArrayMax / 3 || (SQWORD)Unused * ElementSize >= 16384;
	if (!ArrayNum || (Unused > 64 && bWasteful))
		SetRoom(ArrayNum, ElementSize);
}

void FArray::Empty(INT ElementSize, INT Slack)
{
	ArrayNum = 0;
	if (Data || Slack)
		SetRoom(Slack, ElementSize);
	else
		ArrayMax = 0;
}

void FArray::Shrink(INT ElementSize)
{
	if (ArrayMax != ArrayNum)
		SetRoom(ArrayNum, ElementSize);
}

void FArray::SwapElements(INT A, INT B, INT ElementSize)
{
	appMemswap(Address(A, ElementSize), Address(B, ElementSize), ElementSize);
}

void FArray::CountBytes(FArchive& Ar, INT ElementSize)
{
	Ar.CountBytes((SIZE_T)ArrayNum * ElementSize, (SIZE_T)ArrayMax * ElementSize);
}

INT FArray::ReadNum(FArchive& Ar)
{
	INT Count = 0;
	Ar << AR_INDEX(Count);

	// No item is smaller than a bit.
	const INT Bytes = Ar.TotalSize();
	if (Count < 0 || (Bytes >= 0 && Count > (SQWORD)Bytes * 8))
	{
		debugf(NAME_Warning, TEXT("An array of %i items does not fit into %i bytes"), Count, Bytes);
		Ar.SetInError();
		return 0;
	}
	return Count;
}
