// Collects what has changed since a client was told about an actor the last time. The lists of the actors name their
// members with the macros below, under the conditions that the replication blocks of the scripts give:
//
//	INT* AExample::GetOptimizedRepList(BYTE* Defaults, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel)
//	{
//		FChangeList List(this, Map, Channel, Super::GetOptimizedRepList(Defaults, Retire, Ptr, Map, Channel));
//		if (bNetDirty)
//			VALUE(AExample, Score);
//		return List.End;
//	}
//
// UE2NetActors.cpp of OpenUT2k4 by GloriousEggroll and contributors (https://github.com/GloriousEggroll/OpenUT2k4,
// MIT License) was used as closest reference implementation.
#pragma once

#include <initializer_list>
#include <type_traits>
#include "UnNet.h"

class FChangeList
{
public:
	FChangeList(AActor* InActor, UPackageMap* InMap, UActorChannel* InChannel, INT* InEnd)
	:	End(InEnd), Actor(InActor), Map(InMap), Channel(InChannel)
	{}

	// The member goes to the client in any case.
	void Add(UProperty* Property)
	{
		*End++ = Property->RepIndex;
	}
	template<class T> void Check(UProperty* Property, const T& Value)
	{
		if (Differs(Sent<T>(Property), Value))
			Add(Property);
	}
	template<class T, size_t Count> void CheckArray(UProperty* Property, const T (&Values)[Count])
	{
		const T* const Known = &Sent<T>(Property);
		for (size_t Index = 0; Index < Count; ++Index)
			if (Differs(Known[Index], Values[Index]))
				*End++ = Property->RepIndex + (INT)Index;
	}
	void CheckFlag(UProperty* Property, UBOOL bValue)
	{
		const UBOOL bSent = (Sent<BITFIELD>(Property) & ((UBoolProperty*)Property)->BitMask) != 0;
		if (bSent != (bValue != 0))
			Add(Property);
	}

	// The value that the client got last, or the one that it starts from.
	template<class T> const T& Sent(UProperty* Property) const
	{
		const BYTE* const Value = Channel->GetMapValueAddr(Property->Offset, Actor->bNetTemporary);
		return *(const T*)(Value ? Value : Actor->GetClass()->GetDefaultsSafe(Property->Offset));
	}
	// The client learns the value in another way.
	template<class T> void MarkSent(UProperty* Property, const T& Value)
	{
		if (BYTE* const Known = Channel->GetMapValueAddr(Property->Offset, Actor->bNetTemporary))
			*(T*)Known = Value;
	}

	INT* End;

private:
	template<class T> UBOOL Differs(const T& Known, const T& Value) const
	{
		if constexpr (std::is_base_of<FString, T>::value)
			return Known != Value;
		else	// Bit by bit, because the client has to get the exact number.
			return appMemcmp(&Known, &Value, sizeof(T)) != 0;
	}
	template<class T> UBOOL Differs(T* const& Known, T* const& Value) const
	{
		if (Map->CanSerializeObject(Value))
			return Known != Value;
		// The client does not know this object yet. It gets nothing for now, and the actor stays on the list.
		Channel->bActorMustStayDirty = 1;
		return Known != NULL;
	}

	AActor*			Actor;
	UPackageMap*	Map;
	UActorChannel*	Channel;
};

#define LISTED(cls, member) \
	([]{ static UProperty* const Property = FindObjectChecked<UProperty>(cls::StaticClass(), TEXT(#member)); return Property; }())
#define VALUE(cls, member)	List.Check(LISTED(cls, member), member)
#define VALUES(cls, member)	List.CheckArray(LISTED(cls, member), member)
#define FLAG(cls, member)	List.CheckFlag(LISTED(cls, member), member)

// Prepares the values that a new client starts from: the named members of AActor and all of the classes below it. For
// classes whose list goes without the one of AActor.
ENGINE_API void AddOwnToRecentMap(AActor* Actor, TMap<_WORD, TArray<BYTE>*>& RecentMap, std::initializer_list<UProperty*> OfActor);
