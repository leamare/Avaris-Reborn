// Starting point: ArenaSPData.cpp of OpenUT2k4 by GloriousEggroll (https://github.com/GloriousEggroll/OpenUT2k4, MIT License).
// The systems of Unreal Championship 2 were written anew for Avaris Reborn, no code was copied.

// The rungs of the ladders of the single player game. Their settings are not in the file of the class, but in files of
// their own in the directory Ladders.
#include "UCGameplay.h"

IMPLEMENT_CLASS(UTournamentLadderRung);

// The name of a rung is Ladder_Index or Character_Ladder_Index. All rungs of a character are in one file; what the rungs
// of a ladder have in common is in a section without the index.
void UTournamentLadderRung::LoadConfig(UBOOL Propagate, UClass* Class, const TCHAR* Filename)
{
	if (!(GetClass()->ClassFlags & CLASS_PerObjectConfig) || GetIndex() == INDEX_NONE)
	{
		Super::LoadConfig(Propagate, Class, Filename);
		return;
	}

	const FString Rung = GetName();
	const INT IndexStart = Rung.InStr(TEXT("_"), 1);
	if (IndexStart == INDEX_NONE)
		return;

	const FString Ladder = Rung.Left(IndexStart);
	const INT LadderStart = Ladder.InStr(TEXT("_"));
	const FString File = FString(TEXT("Ladders")) * (LadderStart > 0 ? Ladder.Left(LadderStart) : Ladder);
	LoadSection(*File, *Ladder);
	LoadSection(*File, *Rung);
}

void UTournamentLadderRung::LoadSection(const TCHAR* Filename, const TCHAR* Section)
{
	for (TFieldIterator<UProperty, CLASS_IsAUProperty> Property(GetClass()); Property; ++Property)
	{
		if (!(Property->PropertyFlags & CPF_Config))
			continue;

		BYTE* const Value = (BYTE*)this + Property->Offset;
		if (UArrayProperty* List = Cast<UArrayProperty>(*Property))
		{
			// A section that exists replaces the list, even if it has no lines for it.
			TMultiMap<FName, FString>* const Lines = GConfig->GetSectionPrivate(Section, 0, 1, Filename);
			if (!Lines)
				continue;
			TArray<FString> Found;
			Lines->MultiFind(List->GetFName(), Found);

			List->DestroyValue(Value);
			FArray* const Items = (FArray*)Value;
			const INT Size = List->Inner->ElementSize;
			Items->AddZeroed(Size, Found.Num());
			// The map gives the line that was added last first.
			for (INT Index = 0; Index < Found.Num(); ++Index)
				List->Inner->ImportText(*Found(Found.Num() - 1 - Index), (BYTE*)Items->GetData() + Index * Size, 0);
			continue;
		}

		for (INT Index = 0; Index < Property->ArrayDim; ++Index)
		{
			const FString Key = Property->ArrayDim == 1 ? FString(Property->GetName()) : FString::Printf(TEXT("%s[%i]"), Property->GetName(), Index);
			TCHAR Text[1024] = TEXT("");
			if (GConfig->GetString(Section, *Key, Text, ARRAY_COUNT(Text), Filename))
				Property->ImportText(Text, Value + Index * Property->ElementSize, 0);
		}
	}
}
