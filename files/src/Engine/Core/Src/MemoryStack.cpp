// Memory for a moment: the blocks behind it.
#include "CorePrivate.h"

void FMemStack::AddBlock(SIZE_T Size)
{
	FBlock** Link = &Spare;
	while (*Link && (*Link)->Size < Size)
		Link = &(*Link)->Next;
	FBlock* New = *Link;
	if (New)
		*Link = New->Next;
	else
	{
		Size = Max(Size, UsualSize - sizeof(FBlock));
		check(Size < MAXINT);
		New = (FBlock*)appMalloc(Size + sizeof(FBlock));
		New->Size = Size;
	}
	New->Next = Block;
	Block = New;
	Top = Block->Start();
	End = Top + Block->Size;
}

// They stay at hand: the next frame needs as many.
void FMemStack::DropBlocks(FBlock* Until)
{
	while (Block != Until)
	{
		check(Block);
		FBlock* const Old = Block;
		Block = Old->Next;
		Old->Next = Spare;
		Spare = Old;
	}
	Top = Block ? Block->Start() : 0;
	End = Block ? Top + Block->Size : 0;
}

void FMemStack::Exit()
{
	DropBlocks(NULL);
	while (Spare)
	{
		FBlock* const Old = Spare;
		Spare = Old->Next;
		appFree(Old);
	}
}

INT FMemStack::GetByteCount() const
{
	SIZE_T Count = Block ? Top - Block->Start() : 0;
	for (const FBlock* Lower = Block ? Block->Next : NULL; Lower; Lower = Lower->Next)
		Count += Lower->Size;
	return Count;
}
