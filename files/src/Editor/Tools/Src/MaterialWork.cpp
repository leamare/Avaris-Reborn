// What materials are put together from: finding the parts, changing them, and making new ones in their place.
#include "MaterialWork.h"

#include <algorithm>

#include "AssetTools.h"
#include "PropertyEdit.h"

namespace
{

UBOOL IsMaterialVariable(const UProperty* Property)
{
	const UObjectProperty* const Variable = Cast<UObjectProperty>((UObject*)Property);
	return Variable && !Property->IsA(UClassProperty::StaticClass()) && Variable->PropertyClass && Variable->PropertyClass->IsChildOf(UMaterial::StaticClass());
}

// Calls Use with the place of the variable.
void WithPlace(const FMaterialSlot& Slot, const std::function<void(const FEditedObjects& Edited, const FPropertyPlace& Place)>& Use)
{
	FEditedObjects Edited;
	Slot.Owner->SetFlags(RF_Transactional);
	Edited.Add(Slot.Owner);
	UArrayProperty* const List = Cast<UArrayProperty>(Slot.Variable);
	if (!List)
	{
		Use(Edited, FPropertyPlace(Slot.Variable, NULL, Max(Slot.Index, 0)));
		return;
	}
	const FPropertyPlace Whole(List);
	const FPropertyPlace Item(List->Inner, &Whole, Slot.Index);
	if (Slot.Member)
		Use(Edited, FPropertyPlace(Slot.Member, &Item));
	else
		Use(Edited, Item);
}

UMaterial* ReadSlot(const FMaterialSlot& Slot)
{
	UMaterial* Result = NULL;
	WithPlace(Slot, [&](const FEditedObjects&, const FPropertyPlace& Place)
	{
		if (BYTE* const Value = Place.ValueIn(Slot.Owner))
			Result = Cast<UMaterial>(*(UObject**)Value);
	});
	return Result;
}

// Makes the item first if it is the place behind the last one of a list.
void Write(const FMaterialSlot& Slot, UMaterial* Part)
{
	WithPlace(Slot, [&](const FEditedObjects& Edited, const FPropertyPlace& Place)
	{
		if (!Place.ValueIn(Slot.Owner))
		{
			Edited.Insert(FPropertyPlace(Slot.Variable), Slot.Index);
			// In a sequence each one is shown for a time.
			if (Slot.Member)
				for (TFieldIterator<UProperty> Member(CastChecked<UStruct>(Slot.Member->GetOuter())); Member; ++Member)
					if (Member->IsA(UFloatProperty::StaticClass()) && !appStricmp(Member->GetName(), TEXT("Time")))
						Edited.SetNumber(FPropertyPlace(*Member, Place.Owner), TEXT("1"));
		}
		Edited.SetObject(Place, Part);
	});
}

void SetSlot(const FMaterialSlot& Slot, UMaterial* Part)
{
	LoadRest(GetAssetPackage(Slot.Owner));
	GUnrealEd->Trans->Begin(TEXT("Change Material"));
	Write(Slot, Part);
	GUnrealEd->Trans->End();
	MarkChanged(Slot.Owner);
}

// The slot that a material around another one has for it.
const FMaterialSlot* FindMainSlot(const std::vector<FMaterialSlot>& Slots)
{
	for (const FMaterialSlot& Slot : Slots)
		if (!appStricmp(Slot.Variable->GetName(), TEXT("Material")))
			return &Slot;
	return Slots.empty() ? NULL : &Slots[0];
}

UBOOL HasPart(UMaterial* Material, UMaterial* Part, std::vector<UMaterial*>& Seen)
{
	if (Material == Part)
		return 1;
	if (!Material || std::find(Seen.begin(), Seen.end(), Material) != Seen.end())
		return 0;
	Seen.push_back(Material);
	for (const FMaterialSlot& Slot : FindMaterialSlots(Material))
		if (Slot.Material && HasPart(Slot.Material, Part, Seen))
			return 1;
	return 0;
}

UBOOL HasPicture(UMaterial* Material, INT Depth = 0)
{
	if (!Material || Depth > 16)
		return 0;
	if (Material->IsA(UBitmapMaterial::StaticClass()) || Material->IsA(UConstantMaterial::StaticClass()))
		return 1;
	const std::vector<FMaterialSlot> Slots = FindMaterialSlots(Material);
	// A kind that is not made from others knows itself what to show.
	return Slots.empty() || std::any_of(Slots.begin(), Slots.end(), [Depth](const FMaterialSlot& Slot) { return HasPicture(Slot.Material, Depth + 1); });
}

FString FindProblem(UMaterial* Material, UMaterial*& Where, std::vector<UMaterial*>& Way)
{
	Where = Material;
	if (std::find(Way.begin(), Way.end(), Material) != Way.end())
		return TEXT("It is a part of itself");
	if (UCombiner* const Combiner = Cast<UCombiner>(Material))
	{
		if (!Combiner->Material1 && !Combiner->Material2)
			return TEXT("Nothing to combine");
		const INT Color = Combiner->CombineOperation, Alpha = Combiner->AlphaOperation;
		if (!Combiner->Mask && (Color == CO_AlphaBlend_With_Mask || Color == CO_Add_With_Mask_Modulation || Color == CO_Use_Color_From_Mask || Alpha == AO_Use_Mask) && Color != CO_Use_Color_From_Material1 && Color != CO_Use_Color_From_Material2)
			return TEXT("The operation needs a mask");
	}
	else if (Material->IsA(UModifier::StaticClass()))
	{
		const std::vector<FMaterialSlot> Slots = FindMaterialSlots(Material);
		if (std::none_of(Slots.begin(), Slots.end(), [](const FMaterialSlot& Slot) { return Slot.Material != NULL; }))
			return TEXT("There is no material in it");
	}
	else if (!HasPicture(Material))
		return TEXT("There is no texture in it");

	Way.push_back(Material);
	for (const FMaterialSlot& Slot : FindMaterialSlots(Material))
		if (Slot.Material)
		{
			const FString Problem = FindProblem(Slot.Material, Where, Way);
			if (Problem.Len())
				return Problem;
		}
	Way.pop_back();
	Where = NULL;
	return TEXT("");
}

}

std::vector<FMaterialSlot> FindMaterialSlots(UMaterial* Material)
{
	guard(FindMaterialSlots);
	std::vector<FMaterialSlot> Result;
	if (!Material)
		return Result;
	const UBOOL bBitmap = Material->IsA(UBitmapMaterial::StaticClass());
	const auto Add = [&](UProperty* Variable, INT Index, UObjectProperty* Member, const BYTE* Value, const FString& Name)
	{
		FMaterialSlot Slot;
		Slot.Owner = Material;
		Slot.Variable = Variable;
		Slot.Index = Index;
		Slot.Member = Member;
		Slot.Name = Name;
		Slot.Material = Cast<UMaterial>(*(UObject**)Value);
		Result.push_back(Slot);
	};
	for (TFieldIterator<UProperty> It(Material->GetClass()); It; ++It)
	{
		UProperty* const Variable = *It;
		if (!(Variable->PropertyFlags & CPF_Edit) || Material->GetClass()->HideCategories.FindItemIndex(Variable->Category) != INDEX_NONE)
			continue;
		const BYTE* const Value = (BYTE*)Material + Variable->Offset;
		if (IsMaterialVariable(Variable))
		{
			// Each material has one for devices that cannot draw it, and textures have one for what is near.
			const UObject* const Usual = *(UObject**)((BYTE*)Material->GetClass()->GetDefaultObject() + Variable->Offset);
			const UObject* const Now = *(UObject**)Value;
			if ((bBitmap || Variable->GetOuter() == UMaterial::StaticClass()) && (!Now || Now == Usual || Now == Material))
				continue;
			for (INT Index = 0; Index < Variable->ArrayDim; ++Index)
				Add(Variable, Variable->ArrayDim > 1 ? Index : INDEX_NONE, NULL, Value + Index * Variable->ElementSize,
					Variable->ArrayDim > 1 ? FString::Printf(TEXT("%s %i"), Variable->GetName(), Index) : FString(Variable->GetName()));
		}
		else if (UArrayProperty* const List = Cast<UArrayProperty>(Variable))
		{
			const FArray* const Items = (FArray*)Value;
			const UStructProperty* const Structure = Cast<UStructProperty>(List->Inner);
			const std::vector<BYTE> Empty(List->Inner->ElementSize);
			for (INT Index = 0; Index <= Items->Num(); ++Index)
			{
				const BYTE* const Item = Index < Items->Num() ? (BYTE*)Items->GetData() + Index * List->Inner->ElementSize : Empty.data();
				if (IsMaterialVariable(List->Inner))
					Add(List, Index, NULL, Item, FString::Printf(TEXT("%s %i"), List->GetName(), Index));
				else if (Structure)
					for (TFieldIterator<UProperty> Member(Structure->Struct); Member; ++Member)
						if (IsMaterialVariable(*Member))
							Add(List, Index, Cast<UObjectProperty>(*Member), Item + Member->Offset, FString::Printf(TEXT("%s %i"), Member->GetName(), Index));
			}
		}
	}
	return Result;
	unguard;
}

UBOOL HasMaterialPart(UMaterial* Material, UMaterial* Part)
{
	guard(HasMaterialPart);
	std::vector<UMaterial*> Seen;
	return HasPart(Material, Part, Seen);
	unguard;
}

std::vector<UClass*> FindMaterialClasses()
{
	guard(FindMaterialClasses);
	std::vector<UClass*> Result;
	for (TObjectIterator<UClass> It; It; ++It)
		if (It->IsChildOf(UMaterial::StaticClass()) && !It->IsChildOf(UBitmapMaterial::StaticClass()) && !(It->ClassFlags & CLASS_Abstract)
			&& (It->ClassFlags & CLASS_EditInlineNew || It->IsChildOf(UModifier::StaticClass())))
			Result.push_back(*It);
	std::sort(Result.begin(), Result.end(), [](UClass* A, UClass* B) { return appStricmp(A->GetName(), B->GetName()) < 0; });
	return Result;
	unguard;
}

FString FindMaterialProblem(UMaterial* Material, UMaterial*& Where)
{
	guard(FindMaterialProblem);
	std::vector<UMaterial*> Way;
	return FindProblem(Material, Where, Way);
	unguard;
}

UMaterial* GetMainMaterialPart(UMaterial* Material)
{
	const std::vector<FMaterialSlot> Slots = FindMaterialSlots(Material);
	const FMaterialSlot* const Main = FindMainSlot(Slots);
	return Main ? Main->Material : NULL;
}

UBOOL SetMaterialPart(const FMaterialSlot& Slot, UMaterial* Part)
{
	guard(SetMaterialPart);
	if (!Slot.Owner || ReadSlot(Slot) == Part || (Part && HasMaterialPart(Part, Slot.Owner)))
		return 0;
	if (Part && !Part->IsA((Slot.Member ? Slot.Member : Cast<UArrayProperty>(Slot.Variable) ? Cast<UObjectProperty>(Cast<UArrayProperty>(Slot.Variable)->Inner)
		: Cast<UObjectProperty>(Slot.Variable))->PropertyClass))
		return 0;
	SetSlot(Slot, Part);
	return 1;
	unguard;
}

UMaterial* MakeMaterialPart(const FMaterialSlot& Slot, UClass* Class, UBOOL bWrap)
{
	guard(MakeMaterialPart);
	UMaterial* const Old = ReadSlot(Slot);
	UObject* const Place = Slot.Owner->GetOuter();
	FString Name;
	for (INT Number = 1; !Name.Len() || UObject::StaticFindObject(NULL, Place, *Name); ++Number)
		Name = FString::Printf(TEXT("%s_%s%i"), *FString(Slot.Owner->GetName()).Left(32), Class->GetName(), Number);
	GUnrealEd->Trans->Begin(TEXT("New Material"));
	// Without RF_Standalone: it goes away when nothing uses it any more, and is saved as long as something does.
	UMaterial* const Made = CastChecked<UMaterial>(UObject::StaticConstructObject(Class, Place, *Name, RF_Public | RF_Transactional));
	if (bWrap && Old)
	{
		const std::vector<FMaterialSlot> Slots = FindMaterialSlots(Made);
		const FMaterialSlot* const Main = FindMainSlot(Slots);
		if (!Main)
		{
			GUnrealEd->Trans->End();
			return NULL;
		}
		Write(*Main, Old);
	}
	Made->PostEditChange();
	SetSlot(Slot, Made);
	GUnrealEd->Trans->End();
	return Made;
	unguard;
}

UBOOL UnwrapMaterialPart(const FMaterialSlot& Slot)
{
	guard(UnwrapMaterialPart);
	UMaterial* const Inside = GetMainMaterialPart(ReadSlot(Slot));
	return Inside && SetMaterialPart(Slot, Inside);
	unguard;
}
