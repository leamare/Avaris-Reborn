// Reads and changes the variables of objects for the property windows. How they are shown is the matter of the window.
#pragma once

#include <functional>

#include "EditorTools.h"

// A variable, or a part of one, as it is reached from an object: through structures and arrays.
struct UNREALED_API FPropertyPlace
{
	const FPropertyPlace*	Owner = NULL;			// The structure or the list that this is a part of.
	UProperty*				Property = NULL;
	INT						Index = 0;				// Of the item. INDEX_NONE for a whole array of fixed size.

	FPropertyPlace() {}
	FPropertyPlace(UProperty* InProperty, const FPropertyPlace* InOwner = NULL, INT InIndex = 0)
	:	Owner(InOwner), Property(InProperty), Index(InIndex)
	{}

	UBOOL IsItem() const		{ return Cast<UArrayProperty>(Property->GetOuter()) != NULL; }
	UBOOL IsFixedArray() const	{ return Property->ArrayDim > 1 && Index == INDEX_NONE; }
	const FPropertyPlace& Root() const	{ return Owner ? Owner->Root() : *this; }

	// NULL if the object has no such item.
	BYTE* ValueIn(UObject* Object) const;
	FString Text(UObject* Object) const;
};

// The objects of a property window. They are changed together, as steps that can be undone.
class UNREALED_API FEditedObjects
{
public:
	TArray<UObject*>		Objects;
	UClass*					Class = NULL;			// What they have in common.
	UClass*					DefaultsOf = NULL;		// The object is the one with the defaults of this class.
	UBOOL					bSettings = 0;			// The same, and the settings are written into the ini file.
	UBOOL					bImmediate = 0;			// Settings that the objects which are there already take over as well.
	const FEditedObjects*	Owner = NULL;			// The object is in a variable of these, and they want to know of changes.

	void Empty();
	void Add(UObject* Object);
	void SetDefaults(UClass* InClass, UBOOL bInSettings);

	// The value in the first object. bDiffers is set when others have another one.
	BYTE* Value(const FPropertyPlace& Place, UBOOL& bDiffers) const;

	void SetText(const FPropertyPlace& Place, const TCHAR* Text) const;
	// A number or a calculation: 128*3, (1+2)/4, $ff. With "+=", "-=", "*=" or "/=" each object keeps its own base.
	// Gives 0 when it makes no sense.
	UBOOL SetNumber(const FPropertyPlace& Place, const TCHAR* Text) const;
	void SetBool(const FPropertyPlace& Place, UBOOL bValue) const;
	void SetByte(const FPropertyPlace& Place, BYTE Value) const;
	void SetObject(const FPropertyPlace& Place, UObject* Object) const;
	void AddToNumber(const FPropertyPlace& Place, DOUBLE Delta) const;
	void NewObject(const FPropertyPlace& Place, UClass* NewClass) const;

	// Lists.
	void Insert(const FPropertyPlace& List, INT Index) const;
	void Remove(const FPropertyPlace& List, INT Index) const;
	void Clear(const FPropertyPlace& List) const;
	void Swap(const FPropertyPlace& List, INT Index, INT Other) const;

	// Whether an object has something else than the defaults of its class.
	UBOOL IsChanged(const FPropertyPlace& Place) const;
	void Reset(const FPropertyPlace& Place) const;

	// Calls Change for each value. All changes until the next EndStep() are one step for Undo.
	void Edit(const FPropertyPlace& Place, const std::function<void(BYTE* Value, UObject* Object)>& Change) const;
	static void BeginStep();
	static void EndStep();

private:
	void TellOwner() const;
	void TakeOver(UProperty* Setting) const;
};

// Calculates. Gives 0 if the text is not a formula.
UNREALED_API UBOOL Calculate(const TCHAR* Text, DOUBLE& Result);
