// Memory for a moment. Taking some costs next to nothing, and all that was taken after a mark is given back at once.
//
// btStackAlloc.h of Bullet Physics by Erwin Coumans and contributors (https://github.com/bulletphysics/bullet3, zlib
// License) was used as closest reference implementation.
#pragma once

enum EMemZeroed { MEM_Zeroed = 1 };		// Filled with 0.
enum EMemOned { MEM_Oned = 1 };			// Filled with 0xff.

class FMemStack
{
public:
	void Init(INT InUsualSize)
	{
		Block = Spare = NULL;
		Top = End = 0;
		UsualSize = InUsualSize;
	}
	CORE_API void Exit();

	BYTE* PushBytes(SIZE_T Size, SIZE_T Alignment)
	{
		UPTRINT Start = (Top + Alignment - 1) & ~(UPTRINT)(Alignment - 1);
		if (Start > End || Size > End - Start || !Block)
		{
			AddBlock(Size + Alignment);
			Start = (Top + Alignment - 1) & ~(UPTRINT)(Alignment - 1);
		}
		Top = Start + Size;
		return (BYTE*)Start;
	}
	CORE_API INT GetByteCount() const;

private:
	friend class FMemMark;
	struct FBlock
	{
		FBlock* Next;		// The one below it, or the next one that is spare.
		SIZE_T Size;		// Of the bytes that follow.
		UPTRINT Start() const						{ return (UPTRINT)(this + 1); }
	};

	FBlock *Block, *Spare;
	UPTRINT Top, End;		// What is left of the uppermost block.
	SIZE_T UsualSize;

	CORE_API void AddBlock(SIZE_T Size);
	CORE_API void DropBlocks(FBlock* Until);
};

// Remembers how full a stack is.
class FMemMark
{
public:
	FMemMark() {}
	FMemMark(FMemStack& InStack) : Stack(&InStack), Block(InStack.Block), Top(InStack.Top) {}

	// Gives back what was taken since. May be done several times.
	void Pop()
	{
		if (Stack->Block != Block)
			Stack->DropBlocks(Block);
		Stack->Top = Top;
	}

private:
	FMemStack* Stack;
	FMemStack::FBlock* Block;
	UPTRINT Top;
};

inline void* operator new(size_t Size, FMemStack& Stack, INT Count = 1, INT Alignment = DEFAULT_ALIGNMENT)
{
	return Stack.PushBytes(Size * Count, Alignment);
}
inline void* operator new(size_t Size, FMemStack& Stack, EMemZeroed, INT Count = 1, INT Alignment = DEFAULT_ALIGNMENT)
{
	void* const Memory = Stack.PushBytes(Size * Count, Alignment);
	appMemset(Memory, 0, Size * Count);
	return Memory;
}
inline void* operator new(size_t Size, FMemStack& Stack, EMemOned, INT Count = 1, INT Alignment = DEFAULT_ALIGNMENT)
{
	void* const Memory = Stack.PushBytes(Size * Count, Alignment);
	appMemset(Memory, 0xff, Size * Count);
	return Memory;
}

// Room for a number of items. No constructor is called.
template <class T> T* New(FMemStack& Stack, INT Count = 1, INT Alignment = DEFAULT_ALIGNMENT)
{
	return (T*)operator new(sizeof(T), Stack, Count, Alignment);
}
template <class T> T* NewZeroed(FMemStack& Stack, INT Count = 1, INT Alignment = DEFAULT_ALIGNMENT)
{
	return (T*)operator new(sizeof(T), Stack, MEM_Zeroed, Count, Alignment);
}
template <class T> T* NewOned(FMemStack& Stack, INT Count = 1, INT Alignment = DEFAULT_ALIGNMENT)
{
	return (T*)operator new(sizeof(T), Stack, MEM_Oned, Count, Alignment);
}
