// Linked lists.
#pragma once

template <class ElementType> class TList
{
public:
	ElementType	Element;
	TList*		Next;

	TList(ElementType InElement, TList* InNext = NULL) : Element(InElement), Next(InNext) {}
};

// A thing that can take itself out of the list it is in.
template <class T> class TDoubleLinkedList : public T
{
public:
	TDoubleLinkedList*	Next;
	TDoubleLinkedList**	PrevLink;		// What points here: the head of the list or the Next of another one.

	void Link(TDoubleLinkedList*& Head)
	{
		Next = Head;
		PrevLink = &Head;
		if (Next)
			Next->PrevLink = &Next;
		Head = this;
	}
	void Unlink()
	{
		*PrevLink = Next;
		if (Next)
			Next->PrevLink = PrevLink;
	}
};

// A list whose nodes come from a pool and go back there. New nodes are zero, used ones have what was in them.
// The module that owns the pool of a type defines it with IMPLEMENT_POOL(Type).
template <class TYPE, DWORD BlockSize = 256> class TPooledList
{
public:
	TYPE			Element;
	TPooledList*	Next;

	static TPooledList* GetInstance(TPooledList* NextNode)
	{
		if (!Pool.Free)
			AddBlock();
		TPooledList* const Node = Pool.Free;
		Pool.Free = Node->Next;
		Node->Next = NextNode;
		return Node;
	}
	static TPooledList* GetInstance(TYPE& InElement, TPooledList* NextNode)
	{
		TPooledList* const Node = GetInstance(NextNode);
		Node->Element = InElement;
		return Node;
	}
	static void ReturnInstance(TPooledList* Node)
	{
		check(Node);
		Node->Next = Pool.Free;
		Pool.Free = Node;
	}
	static void FreePool()		// No node may be in use any more.
	{
		while (FBlock* const Block = Pool.Blocks)
		{
			Pool.Blocks = Block->Next;
			appFree(Block);
		}
		Pool.Free = NULL;
	}

	struct FBlock
	{
		FBlock*	Next;
	};
	struct FPool
	{
		TPooledList*	Free;
		FBlock*			Blocks;
	};

private:
	static FPool Pool;

	TPooledList() = delete;

	static void AddBlock()
	{
		const DWORD Header = Align(sizeof(FBlock), 16), Bytes = Header + sizeof(TPooledList) * BlockSize;
		FBlock* const Block = (FBlock*)appMalloc(Bytes);
		appMemzero(Block, Bytes);
		Block->Next = Pool.Blocks;
		Pool.Blocks = Block;

		TPooledList* const Nodes = (TPooledList*)((BYTE*)Block + Header);
		for (DWORD Index = 0; Index + 1 < BlockSize; ++Index)
			Nodes[Index].Next = &Nodes[Index + 1];
		Pool.Free = Nodes;
	}
};

#define IMPLEMENT_POOL(Type)	template <> TPooledList<Type>::FPool TPooledList<Type>::Pool = {};
