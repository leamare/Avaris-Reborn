// The characters of the game as their pawn classes put them together.
#include "CharacterAssets.h"
#include <algorithm>

// A default of a class that only script knows. NULL if there is none of this kind.
template <class TProperty> static BYTE* FindDefault(UClass* Class, const TCHAR* Name)
{
	TProperty* const Property = FindField<TProperty>(Class, Name);
	return Property && Class->Defaults.Num() ? &Class->Defaults(0) + Property->Offset : NULL;
}

static FString DefaultText(UClass* Class, const TCHAR* Name)
{
	const BYTE* const Value = FindDefault<UStrProperty>(Class, Name);
	return Value ? *(const FString*)Value : FString();
}

static UObject* LoadNamed(UClass* Class, const FString& Name)
{
	return Name.Len() ? UObject::StaticLoadObject(Class, NULL, *Name, NULL, LOAD_NoWarn | LOAD_Quiet, NULL) : NULL;
}

std::vector<UObject*> FindCharacters()
{
	guard(FindCharacters);
	std::vector<UObject*> Result;
	UObject::LoadPackage(NULL, TEXT("UCCharacters"), LOAD_NoWarn);
	UClass* const Base = FindObject<UClass>(NULL, TEXT("UCGameplay.UCPawn"));
	if (!Base)
		return Result;
	// Those of mods are only named in their int files until something loads them.
	TArray<FRegistryObjectInfo> Entries;
	UObject::GetRegistryObjects(Entries, UClass::StaticClass(), Base, 0);
	for (INT Index = 0; Index < Entries.Num(); ++Index)
		UObject::StaticLoadClass(Base, NULL, *Entries(Index).Object, NULL, LOAD_NoWarn | LOAD_Quiet, NULL);
	for (TObjectIterator<UClass> It; It; ++It)
		if (It->IsChildOf(Base) && !(It->ClassFlags & CLASS_Abstract) && DefaultText(*It, TEXT("BodyMeshString")).Len())
			Result.push_back(*It);
	std::sort(Result.begin(), Result.end(), [](UObject* A, UObject* B) { return appStricmp(A->GetName(), B->GetName()) < 0; });
	return Result;
	unguard;
}

UBOOL GetCharacterLook(UObject* Object, FCharacterLook& Look)
{
	guard(GetCharacterLook);
	UClass* const Class = Cast<UClass>(Object);
	if (!Class)
		return 0;
	Look.Body = Cast<UMesh>(LoadNamed(UMesh::StaticClass(), DefaultText(Class, TEXT("BodyMeshString"))));
	if (!Look.Body)
		return 0;
	Look.Head = Cast<UMesh>(LoadNamed(UMesh::StaticClass(), DefaultText(Class, TEXT("HeadMeshString"))));
	Look.HeadSkin = Cast<UMaterial>(LoadNamed(UMaterial::StaticClass(), DefaultText(Class, TEXT("HeadSkinString"))));
	Look.BodySkins.Empty();
	if (const BYTE* const Value = FindDefault<UArrayProperty>(Class, TEXT("BodySkinStrings")))
	{
		const TArray<FString>& Names = *(const TArray<FString>*)Value;
		for (INT Index = 0; Index < Names.Num(); ++Index)
			Look.BodySkins.AddItem(Cast<UMaterial>(LoadNamed(UMaterial::StaticClass(), Names(Index))));
	}
	return 1;
	unguard;
}
