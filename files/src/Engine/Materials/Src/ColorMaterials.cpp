// Materials whose color changes with the time, and those that fade from one to the next.
//
// OpenUT2k4 by GloriousEggroll and contributors (https://github.com/GloriousEggroll/OpenUT2k4, MIT License)
// was used as closest reference implementation.
#include "Engine.h"

IMPLEMENT_CLASS(UConstantMaterial);
IMPLEMENT_CLASS(UConstantColor);
IMPLEMENT_CLASS(UFadeColor);
IMPLEMENT_CLASS(UColorModifier);
IMPLEMENT_CLASS(UMaterialSequence);

// There and back in two periods.
FColor UFadeColor::GetColor(FLOAT TimeSeconds)
{
	guard(UFadeColor::GetColor);

	if (FadePeriod == 0.f)
		return Color1;

	const FLOAT Time = (TimeSeconds + FadePhase) / FadePeriod;
	FLOAT First;
	switch (ColorFadeType)
	{
		case FC_Linear:
		{
			const INT Period = appFloor(Time);
			const FLOAT Part = Time - Period;
			First = Period & 1 ? Part : 1.f - Part;
			break;
		}
		case FC_Sinusoidal:
			First = 0.5f + 0.5f * appCos(0.5f * PI * Time);
			break;
		default:
			return Color1;
	}
	return FColor(Color1.Plane() * First + Color2.Plane() * (1.f - First));

	unguard;
}

void UColorModifier::PreSetMaterial(FLOAT TimeSeconds)
{
	guard(UColorModifier::PreSetMaterial);

	Super::PreSetMaterial(TimeSeconds);
	if (ColorInterpMode == CIM_None)
		return;

	if (LastTime == 0.f)
		LastTime = TimeSeconds;
	ElapsedTime = Clamp(ElapsedTime + InterpolateDir * (TimeSeconds - LastTime), 0.f, InterpolationTime);
	LastTime = TimeSeconds;

	const FLOAT Part = InterpolationTime > 0.f ? ElapsedTime / InterpolationTime : 1.f;
	const UBOOL Over = Part >= 1.f;
	switch (ColorInterpMode)
	{
		case CIM_Cycle:
			Color.Lerp(StartColor, EndColor, Part);
			if (Over)
				ElapsedTime = 0.f;
			break;
		case CIM_ReverseAtEnd:
			Color.Lerp(StartColor, EndColor, Part);
			if (Over || Part <= 0.f)
				InterpolateDir = -InterpolateDir;
			break;
		case CIM_RandomInRange:
			if (Over)
			{
				Color.Lerp(StartColor, EndColor, appFrand());
				ElapsedTime = 0.f;
			}
			break;
		case CIM_Once:
			Color.Lerp(StartColor, EndColor, Part);
			break;
	}

	unguard;
}

/*-----------------------------------------------------------------------------
	UMaterialSequence.
-----------------------------------------------------------------------------*/

namespace
{

// One picture that goes over into the other. All sequences share it: it is drawn right after this.
UMaterial* Fade(UMaterial* From, UMaterial* To, FLOAT Part)
{
	DECLARE_STATIC_UOBJECT(UConstantColor, Amount, {});
	DECLARE_STATIC_UOBJECT(UCombiner, Mixture, { Mixture->CombineOperation = CO_AlphaBlend_With_Mask; });

	Amount->Color = FColor(255, 255, 255, Clamp(appRound(255.f * Part), 0, 255));
	Mixture->Mask = Amount;
	Mixture->Material1 = From;
	Mixture->Material2 = To;
	return Mixture;
}

}

void UMaterialSequence::Serialize(FArchive& Ar)
{
	guard(UMaterialSequence::Serialize);

	// It may be the shared mixture of Fade().
	if (Ar.IsSaving())
		Material = NULL;
	Super::Serialize(Ar);

	unguard;
}

void UMaterialSequence::GetParts(TArray<UMaterial*>& Parts)
{
	Super::GetParts(Parts);
	for (INT i = 0; i < SequenceItems.Num(); ++i)
		Parts.AddItem(SequenceItems(i).Material);
}

void UMaterialSequence::PostEditChange()
{
	Super::PostEditChange();

	CurrentTime = LastTime = TotalTime = 0.f;
	for (INT i = 0; i < SequenceItems.Num(); ++i)
		TotalTime += SequenceItems(i).Time;
}

void UMaterialSequence::PreSetMaterial(FLOAT TimeSeconds)
{
	guard(UMaterialSequence::PreSetMaterial);

	if (!Paused)
	{
		// The time of a new level starts again.
		if (TimeSeconds < LastTime)
			CurrentTime = 0.f;
		else if (LastTime > 0.f)
			CurrentTime += TimeSeconds - LastTime;
		LastTime = TimeSeconds;

		if (Loop && TotalTime > 0.f && CurrentTime > TotalTime)
		{
			CurrentTime -= appFloor(CurrentTime / TotalTime) * TotalTime;
			while (CurrentTime > TotalTime)
				CurrentTime -= TotalTime;
		}

		FLOAT Start = 0.f;
		for (INT i = 0; i < SequenceItems.Num(); ++i)
		{
			const FMaterialSequenceItem& Item = SequenceItems(i);
			const FLOAT End = Start + Item.Time;
			const UBOOL Stays = !Loop && i == SequenceItems.Num() - 1;
			if (CurrentTime >= Start && (CurrentTime < End || Stays))
			{
				if (Item.Action == MSA_FadeToMaterial && CurrentTime < End)
					Material = Fade(SequenceItems(i > 0 ? i - 1 : SequenceItems.Num() - 1).Material, Item.Material, (CurrentTime - Start) / Item.Time);
				else if (Item.Action < MSA_MAX)
					Material = Item.Material;
				break;
			}
			Start = End;
		}
	}
	Super::PreSetMaterial(TimeSeconds);

	unguard;
}
