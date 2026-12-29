// Starting point: UScriptGUI.cpp of OpenUT2k4 by GloriousEggroll (https://github.com/GloriousEggroll/OpenUT2k4, MIT License).
// The systems of Unreal Championship 2 were written anew for Avaris Reborn, no code was copied.

// Which objects the components of the menus refer to. The scripts keep closed menus and use them again, and have to
// know what belongs to one when they delete it.
#include "GUI.h"

IMPLEMENT_CLASS(UGUI);

static UBOOL IsAlive(UObject* Object)
{
	return Object && Object->GetIndex() != INDEX_NONE && UObject::GetIndexedObject(Object->GetIndex()) == Object;
}

static void AddReference(TArray<UObject*>& Objects, UObject* Object)
{
	if (IsAlive(Object) && Object->GetOuter())
		Objects.AddUniqueItem(Object);
}

static void AddReferences(TArray<UObject*>& Objects, BYTE* Data, UStruct* Type)
{
	for (UProperty* Property = Type->RefLink; Property; Property = Property->NextRef)
	{
		const UArrayProperty* List = Cast<UArrayProperty>(Property);
		const UStructProperty* Struct = Cast<UStructProperty>(Property);
		const UBOOL bIsObject = Cast<UObjectProperty>(Property, CLASS_IsAUObjectProperty) != NULL;
		const UBOOL bIsDelegate = Cast<UDelegateProperty>(Property) != NULL;
		const UBOOL bListsObjects = List && Cast<UObjectProperty>(List->Inner, CLASS_IsAUObjectProperty);

		for (INT Element = 0; Element < Property->ArrayDim; ++Element)
		{
			BYTE* Value = Data + Property->Offset + Element * Property->ElementSize;
			if (bIsObject)
				AddReference(Objects, *(UObject**)Value);
			else if (bIsDelegate)
				AddReference(Objects, ((FScriptDelegate*)Value)->Object);
			else if (Struct)
				AddReferences(Objects, Value, Struct->Struct);
			else if (bListsObjects)
			{
				const TArray<UObject*>& Members = *(TArray<UObject*>*)Value;
				for (INT Index = 0; Index < Members.Num(); ++Index)
					AddReference(Objects, Members(Index));
			}
		}
	}
}

void UGUIComponent::GetReferencedObjects(TArray<UObject*>& Objects)
{
	guard(UGUIComponent::GetReferencedObjects);
	Objects.Empty();
	AddReferences(Objects, (BYTE*)this, GetClass());
	unguardobj;
}
SCRIPT_BODY(UGUIComponent, GetReferencedObjects)

void UGUIComponent::SafeDelete(UObject* Object)
{
	guard(UGUIComponent::SafeDelete);
	if (!Object)
		return;
	GetClass()->CleanupDestroyed((BYTE*)this, Object);
	Object->ConditionalDestroy();
	delete Object;
	unguardobj;
}
SCRIPT_BODY(UGUIComponent, SafeDelete)

/*-----------------------------------------------------------------------------
	Iterators.
-----------------------------------------------------------------------------*/

// The macros need the end of the loop in the bytecode, which follows the parameters.
#define END_ITERATOR \
	{ \
		Stack.Code = &Stack.Node->Script(wEndOffset + 1); \
		break; \
	}

// All members of a class, or only those of one kind.
void UGUI::execAllObjectProperties(FFrame& Stack, RESULT_DECL)
{
	guardSlow(UGUI::execAllObjectProperties);
	P_GET_OBJECT(UClass, Kind);
	P_GET_OBJECT_REF(UProperty, Found);
	P_GET_OBJECT(UClass, Owner);
	P_GET_UBOOL_OPTX(bIgnoreInherited, 0);
	P_FINISH;

	if (!Owner)
		Owner = UGUIComponent::StaticClass();
	TFieldIterator<UProperty, CLASS_IsAUProperty> Next(Owner);
	PRE_ITERATOR;
		*Found = NULL;
		for (; Next && !*Found; ++Next)
			if ((!Kind || Next->IsA(Kind)) && (!bIgnoreInherited || Next->GetOwnerClass()->IsChildOf(Owner)))
				*Found = *Next;
		if (!*Found)
			END_ITERATOR
	POST_ITERATOR;
	unguardexecSlow;
}

// All components that belong to this one.
void UGUIComponent::execAllInnerObjects(FFrame& Stack, RESULT_DECL)
{
	guardSlow(UGUIComponent::execAllInnerObjects);
	P_GET_OBJECT_REF(UGUIComponent, Found);
	P_FINISH;

	TObjectIterator<UObject> Next;
	PRE_ITERATOR;
		*Found = NULL;
		for (; Next && !*Found; ++Next)
		{
			UGUIComponent* Component = Cast<UGUIComponent>(*Next);
			if (Component && (Component->GetOuter() == this || Component->MenuOwner == this))
				*Found = Component;
		}
		if (!*Found)
			END_ITERATOR
	POST_ITERATOR;
	unguardexecSlow;
}
