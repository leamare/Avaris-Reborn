// Palettes and the colors of lights.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "Engine.h"

IMPLEMENT_CLASS(UPalette);

FPlane FGetHSV(BYTE H, BYTE S, BYTE V)
{
	// Dark lights are brighter than their number tells.
	const FLOAT Given = V * 1.4f / 255.f;
	const FLOAT Brightness = Clamp(Given * (0.7f / (0.01f + appSqrt(Given))), 0.f, 1.f);

	// Red at 0, green at 85, blue at 170.
	FVector Hue;
	if (H <= 85)
		Hue = FVector((85 - H) / 85.f, H / 85.f, 0.f);
	else if (H <= 170)
		Hue = FVector(0.f, (170 - H) / 85.f, (H - 85) / 85.f);
	else
		Hue = FVector((H - 170) / 85.f, 0.f, (255 - H) / 84.f);

	// The saturation of lights counts from the other end: 255 is white.
	const FLOAT White = S / 255.f;
	return FPlane((Hue + White * (FVector(1, 1, 1) - Hue)) * Brightness, 1.f);
}

UPalette::UPalette()
{
}

void UPalette::Serialize(FArchive& Ar)
{
	guard(UPalette::Serialize);

	Super::Serialize(Ar);
	Ar << Colors;

	// The first packages had no alpha.
	if (Ar.Ver() < 66)
		for (INT i = 0; i < Colors.Num(); ++i)
			Colors(i).A = 255;

	unguard;
}

// The eye sees differences of green best and those of blue least.
BYTE UPalette::BestMatch(FColor Color, INT First)
{
	guard(UPalette::BestMatch);

	INT Best = First, BestDistance = MAXINT;
	for (INT i = First; i < Colors.Num() && BestDistance > 0; ++i)
	{
		const FColor& Other = Colors(i);
		const INT Green = 8 * Square(Other.G - Color.G);
		if (Green >= BestDistance)
			continue;
		const INT Distance = Green + 4 * Square(Other.R - Color.R) + Square(Other.B - Color.B);
		if (Distance < BestDistance)
		{
			Best = i;
			BestDistance = Distance;
		}
	}
	return Best;

	unguard;
}

UPalette* UPalette::ReplaceWithExisting()
{
	guard(UPalette::ReplaceWithExisting);

	for (TObjectIterator<UPalette> It; It; ++It)
	{
		UPalette* Other = *It;
		if (Other == this || Other->GetOuter() != GetOuter() || Other->Colors.Num() != Colors.Num())
			continue;
		if (!Colors.Num() || !appMemcmp(&Colors(0), &Other->Colors(0), Colors.Num() * sizeof(FColor)))
		{
			debugf(NAME_Log, TEXT("Palette %s is the same as %s"), GetName(), Other->GetName());
			delete this;
			return Other;
		}
	}
	return this;

	unguard;
}
