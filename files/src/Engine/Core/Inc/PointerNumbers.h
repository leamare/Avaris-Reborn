// Numbers that stand for pointers. Script code and the variables of script have 4 bytes for a pointer, also where it is longer.
#pragma once

#ifdef __x86_64__
#define SERIAL_POINTER_INDEX 1
#endif

#if SERIAL_POINTER_INDEX
enum { MAX_SERIALIZED_POINTERS = 1 << 18 };
extern "C"
{
	extern void* GSerializedPointers[MAX_SERIALIZED_POINTERS];		// The first is NULL, and so are those without a pointer now.
	extern INT GTotalSerializedPointers;
	INT SerialPointerIndex(void* Pointer);							// The same pointer has the same number until it is cleared.
	void SerialPointerClear(INT Index);
}
FORCEINLINE INT appPointerIndex(void* Pointer)		{ return SerialPointerIndex(Pointer); }
FORCEINLINE void* appPointerFromIndex(INT Index)	{ return Index > 0 && Index < GTotalSerializedPointers ? GSerializedPointers[Index] : NULL; }
FORCEINLINE void appPointerClear(INT Index)			{ SerialPointerClear(Index); }
#else
FORCEINLINE INT appPointerIndex(void* Pointer)		{ return (INT)(UPTRINT)Pointer; }
FORCEINLINE void* appPointerFromIndex(INT Index)	{ return (void*)(UPTRINT)Index; }
FORCEINLINE void appPointerClear(INT Index)			{}
#endif

// A pointer in a variable of script. New ones hold anything.
template <class T> struct TPointerHandle
{
	INT Value;

	TPointerHandle() = default;
	TPointerHandle(T* Pointer) : Value(appPointerIndex(Pointer)) {}
	TPointerHandle& operator=(T* Pointer)	{ Value = appPointerIndex(Pointer); return *this; }

	T* Get() const							{ return (T*)appPointerFromIndex(Value); }
	operator T*() const						{ return Get(); }
	T* operator->() const					{ return Get(); }
};
