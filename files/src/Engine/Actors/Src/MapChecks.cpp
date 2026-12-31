// The map check of the editor: mistakes of the author that would show up only in the game.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"

template<class... T> static void Complain(INT Type, AActor* Actor, const TCHAR* Format, T... Values)
{
	GWarn->MapCheck_Add(Type, Actor, *FString::Printf(Format, Values...));
}

template<class F> static bool Exists(ULevel* Level, F IsWanted)
{
	for (INT Index = 0; Index < Level->Actors.Num(); ++Index)
	{
		AActor* const Actor = Level->Actors(Index);
		if (Actor && !Actor->bDeleteMe && IsWanted(Actor))
			return true;
	}
	return false;
}

static bool LooksTheSame(const AActor* A, const AActor* B)
{
	return A->GetClass() == B->GetClass() && (A->Location - B->Location).SizeSquared() < 1.f && A->Rotation == B->Rotation
		&& A->DrawType == B->DrawType && A->DrawScale3D == B->DrawScale3D
		&& (A->DrawType != DT_StaticMesh || A->StaticMesh == B->StaticMesh);
}

void AActor::CheckForErrors()
{
	guard(AActor::CheckForErrors);
	const TCHAR* const Name = GetName();
	if (bObsolete)
	{
		Complain(MCTYPE_WARNING, this, TEXT("%s is obsolete and has to be removed"), Name);
		return;
	}

	// A client loads the level itself, so it has to agree with the server about what is part of it.
	const AActor* const Default = GetClass()->GetDefaultActor();
	if (Default->bStatic && !bStatic)
		Complain(MCTYPE_WARNING, this, TEXT("%s: bStatic is off, but on by default. The map will not work in network games"), Name);
	if (Default->bNoDelete && !bNoDelete)
		Complain(MCTYPE_WARNING, this, TEXT("%s: bNoDelete is off, but on by default. The map will not work in network games"), Name);

	if (Event != NAME_None && !Exists(GetLevel(), [this](AActor* Other) { return Other->Tag == Event; }))
		Complain(MCTYPE_ERROR, this, TEXT("%s: no actor has the Tag %s of its Event"), Name, *Event);
	if (AttachTag != NAME_None && !Exists(GetLevel(), [this](AActor* Other) { return Other->Tag == AttachTag || Other->GetFName() == AttachTag; }))
		Complain(MCTYPE_ERROR, this, TEXT("%s: no actor has the Tag or name %s of its AttachTag"), Name, *AttachTag);

	if (GetClass()->ClassFlags & CLASS_Placeable)
		for (INT Index = 0; Index < GetLevel()->Actors.Num(); ++Index)
		{
			AActor* const Other = GetLevel()->Actors(Index);
			if (Other && Other != this && !Other->bDeleteMe && LooksTheSame(this, Other))
				Complain(MCTYPE_WARNING, this, TEXT("%s is in the same place as %s"), Name, Other->GetName());
		}

	if (!bStatic && Mass == 0.f)
		Complain(MCTYPE_WARNING, this, TEXT("%s: Mass has to be more than zero"), Name);
	if (DrawType == DT_StaticMesh && !StaticMesh)
		Complain(MCTYPE_WARNING, this, TEXT("%s: DrawType is DT_StaticMesh, but there is no StaticMesh"), Name);
	if (DrawType == DT_Sprite && !Texture)
		Complain(MCTYPE_WARNING, this, TEXT("%s: DrawType is DT_Sprite, but there is no Texture"), Name);
	if (IsDTMesh() && !Mesh)
		Complain(MCTYPE_WARNING, this, TEXT("%s: DrawType is DT_Mesh, but there is no Mesh"), Name);
	if (LightEffect == LE_WateryShimmer || LightEffect == LE_FireWaver || LightEffect == LE_TorchWaver || LightEffect == LE_CloudCast)
		Complain(MCTYPE_WARNING, this, TEXT("%s: this LightEffect is obsolete"), Name);
	unguard;
}

void ALevelInfo::CheckForErrors()
{
	guard(ALevelInfo::CheckForErrors);
	if (!bPathsRebuilt)
		Complain(MCTYPE_WARNING, this, TEXT("The paths have to be rebuilt"));
	if (!Title.Len())
		Complain(MCTYPE_WARNING, this, TEXT("The level has no title"));
	unguard;
}

void ANote::CheckForErrors()
{
	guard(ANote::CheckForErrors);
	GWarn->MapCheck_Add(MCTYPE_NOTE, this, *Text);
	AActor::CheckForErrors();
	unguard;
}

void ABrush::CheckForErrors()
{
	guard(ABrush::CheckForErrors);
	// The builder brush and the volumes are never drawn.
	if (Brush && Brush->Polys && this != GetLevel()->Brush() && !IsVolumeBrush())
		for (INT Index = 0; Index < Brush->Polys->Element.Num(); ++Index)
			if (!Brush->Polys->Element(Index).Material)
			{
				Complain(MCTYPE_WARNING, this, TEXT("%s: sides of the brush have no material"), GetName());
				break;
			}
	AActor::CheckForErrors();
	unguard;
}

void ATerrainInfo::CheckForErrors()
{
	guard(ATerrainInfo::CheckForErrors);
	bool bAlphaBelow = false;
	for (INT Index = 0; Index < ARRAY_COUNT(Layers); ++Index)
	{
		UTexture* const Texture = Cast<UTexture>(Layers[Index].Texture);
		if (Texture && Texture->bAlphaTexture)
			bAlphaBelow = true;
		else if (Texture && bAlphaBelow)
			Complain(MCTYPE_WARNING, this, TEXT("Layer %i of the terrain (%s) has no alpha, but one below it has. Those with alpha have to be the last ones"), Index, Texture->GetPathName());

		UTexture* const AlphaMap = Layers[Index].AlphaMap;
		if (AlphaMap && AlphaMap->Mips.Num() > 1)
			Complain(MCTYPE_WARNING, this, TEXT("The alpha map %s of the terrain has more than one mip level, which will be visible"), AlphaMap->GetPathName());
	}
	unguard;
}

void APawn::CheckForErrors()
{
	guard(APawn::CheckForErrors);
	AActor::CheckForErrors();
	if (AIScriptTag != NAME_None && !Exists(GetLevel(), [this](AActor* Other) { return Other->Tag == AIScriptTag && Other->IsA(AAIScript::StaticClass()); }))
		Complain(MCTYPE_ERROR, this, TEXT("%s: no AIScript has the Tag %s of its AIScriptTag"), GetName(), *AIScriptTag);
	unguard;
}

void ANavigationPoint::CheckForErrors()
{
	guard(ANavigationPoint::CheckForErrors);
	AActor::CheckForErrors();
	if (!GetLevel()->GetLevelInfo()->bHasPathNodes)
		return;
	if (!PathList.Num())
		Complain(MCTYPE_WARNING, this, TEXT("No path leads away from %s"), GetName());
	if (ExtraCost < 0)
		Complain(MCTYPE_ERROR, this, TEXT("%s: ExtraCost can not be less than zero"), GetName());
	unguard;
}

void APickup::CheckForErrors()
{
	guard(APickup::CheckForErrors);
	AActor::CheckForErrors();
	if (!MyMarker)
	{
		Complain(MCTYPE_ERROR, this, TEXT("%s has no inventory spot"), GetName());
		return;
	}

	// The way between both has to be free, there with a line and back with a small box.
	const DWORD Flags = TRACE_World | TRACE_StopAtFirstHit;
	FCheckResult Hit(1.f);
	GetLevel()->SingleLineCheck(Hit, this, MyMarker->Location, Location, Flags);
	if (!Hit.Actor)
		GetLevel()->SingleLineCheck(Hit, this, Location, MyMarker->Location, Flags, FVector(2, 2, 2));
	if (Hit.Actor)
		Complain(MCTYPE_ERROR, this, TEXT("%s is inside of something"), GetName());
	unguard;
}
