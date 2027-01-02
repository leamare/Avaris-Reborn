// What materials are put together from: finding the parts, changing them, and making new ones in their place.
#pragma once

#include <vector>

#include "EditorTools.h"

// A variable of a material that names another material. It can be in a list, and there inside of a structure.
struct FMaterialSlot
{
	UMaterial*			Owner = NULL;
	UProperty*			Variable = NULL;
	INT					Index = INDEX_NONE;		// In a list or among several of the same name.
	UObjectProperty*	Member = NULL;			// Of a structure in a list.
	FString				Name;
	UMaterial*			Material = NULL;		// What it has now.

	UBOOL operator==(const FMaterialSlot& Other) const
	{
		return Owner == Other.Owner && Variable == Other.Variable && Index == Other.Index && Member == Other.Member;
	}
};

// Those that are empty as well, and the one behind the last of each list, but not the ones that hardly anything uses.
UNREALED_API std::vector<FMaterialSlot> FindMaterialSlots(UMaterial* Material);
// Whether Part is Material or anywhere inside of it.
UNREALED_API UBOOL HasMaterialPart(UMaterial* Material, UMaterial* Part);
// What is not a texture and can be made without more questions.
UNREALED_API std::vector<UClass*> FindMaterialClasses();
// Empty if it can be drawn. Where is the part that it is about.
UNREALED_API FString FindMaterialProblem(UMaterial* Material, UMaterial*& Where);

// Steps for Undo. They give 0 if the part cannot be there.
UNREALED_API UBOOL SetMaterialPart(const FMaterialSlot& Slot, UMaterial* Part);
// Another material in this place. With bWrap it takes the one that was there as its own part.
UNREALED_API UMaterial* MakeMaterialPart(const FMaterialSlot& Slot, UClass* Class, UBOOL bWrap);
// Its own first part comes in its place.
UNREALED_API UBOOL UnwrapMaterialPart(const FMaterialSlot& Slot);
UNREALED_API UMaterial* GetMainMaterialPart(UMaterial* Material);
