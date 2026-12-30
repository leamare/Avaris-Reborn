// The memory of the engine, taken from the C library of the system. Today's are quick with small blocks, and tools that
// look for mistakes with memory know them.
#pragma once

#include <stdlib.h>
#ifdef _MSC_VER
#include <malloc.h>
#endif

#ifdef FINAL_RELEASE
#define MEMORY_CALLER
#else
#define MEMORY_CALLER , const ANSICHAR* = NULL, INT = 0
#endif

class FSystemMalloc : public FMalloc
{
public:
	void* Malloc(DWORD Size MEMORY_CALLER)					{ return Resize(NULL, Size); }
	void* Realloc(void* Block, DWORD Size MEMORY_CALLER)
	{
		if (Size)
			return Resize(Block, Size);
		free(Block);
		return NULL;
	}
	void Free(void* Block)									{ free(Block); }
	void DumpAllocs()										{}
	void HeapCheck()
	{
#ifdef _MSC_VER
		const INT State = _heapchk();
		check(State == _HEAPOK || State == _HEAPEMPTY);
#endif
	}
	void Init()												{}
	void Exit()												{}

private:
	static void* Resize(void* Block, DWORD Size)
	{
		void* const Result = realloc(Block, Size ? Size : 1);
		if (!Result)
			appErrorf(TEXT("Out of memory: %u more bytes are needed"), Size);
		return Result;
	}
};

#undef MEMORY_CALLER
