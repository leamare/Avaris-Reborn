// The table of the pointers that have a number.
#include "CorePrivate.h"

#if SERIAL_POINTER_INDEX

// Classes register before the constructors of this file could run: everything here has its value from the start.
void* GSerializedPointers[MAX_SERIALIZED_POINTERS];
INT GTotalSerializedPointers = 1;

// The number of a pointer stands at the place that Home says or in the next free one behind it.
enum { NumPlaces = MAX_SERIALIZED_POINTERS * 2 };
static INT Places[NumPlaces];

// Numbers to use again. The oldest is first, so that a variable that still has one shows nothing for as long as possible.
static INT Free[MAX_SERIALIZED_POINTERS];
static INT FirstFree = 0, NumFree = 0;

static INT Home(const void* Pointer)
{
	return (INT)(((QWORD)(UPTRINT)Pointer >> 3) * 0x9E3779B97F4A7C15ull >> 32) & (NumPlaces - 1);
}

static INT NextPlace(INT Place)
{
	return (Place + 1) & (NumPlaces - 1);
}

INT SerialPointerIndex(void* Pointer)
{
	if (!Pointer)
		return 0;
	INT Place = Home(Pointer);
	for (; Places[Place]; Place = NextPlace(Place))
		if (GSerializedPointers[Places[Place]] == Pointer)
			return Places[Place];
	INT Index;
	if (NumFree)
	{
		Index = Free[FirstFree];
		FirstFree = (FirstFree + 1) % MAX_SERIALIZED_POINTERS;
		--NumFree;
	}
	else
	{
		check(GTotalSerializedPointers < MAX_SERIALIZED_POINTERS);
		Index = GTotalSerializedPointers++;
	}
	GSerializedPointers[Index] = Pointer;
	Places[Place] = Index;
	return Index;
}

void SerialPointerClear(INT Index)
{
	if (Index <= 0 || Index >= GTotalSerializedPointers || !GSerializedPointers[Index])
		return;
	INT Gap = Home(GSerializedPointers[Index]);
	while (Places[Gap] != Index)
		Gap = NextPlace(Gap);
	// Those behind it that would not be found any more move into the gap.
	for (INT Place = NextPlace(Gap); Places[Place]; Place = NextPlace(Place))
	{
		const INT Wanted = Home(GSerializedPointers[Places[Place]]);
		if (((Place - Wanted) & (NumPlaces - 1)) >= ((Place - Gap) & (NumPlaces - 1)))
		{
			Places[Gap] = Places[Place];
			Gap = Place;
		}
	}
	Places[Gap] = 0;
	GSerializedPointers[Index] = NULL;
	Free[(FirstFree + NumFree++) % MAX_SERIALIZED_POINTERS] = Index;
}

#endif
