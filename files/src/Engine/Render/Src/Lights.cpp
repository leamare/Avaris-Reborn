// How bright the light of an actor is at the moment, and what of it arrives at a place.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "Engine.h"

IMPLEMENT_POOL(FLightList)

DWORD FDynamicLight::Gathering = 1;

namespace
{

// A wave between -1 and 1.
FLOAT Swing(DOUBLE Turns)
{
	return appSin((Turns - appFloor((FLOAT)Turns)) * (2. * PI));
}

// Switches with each frame, for all lights together.
FLOAT Strobe(FLOAT Time)
{
	static FLOAT LastTime = 0.f;
	static UBOOL Dark = 0;
	if (LastTime != Time)
	{
		LastTime = Time;
		Dark = !Dark;
	}
	return Dark ? 0.f : 1.f;
}

// A colour of the palette of the actor's picture; its brightness goes to Intensity.
FPlane FromPalette(AActor* Actor, INT Index, FLOAT& Intensity)
{
	UTexture* const Picture = Actor->Skins.Num() ? Cast<UTexture>(Actor->Skins(0)) : NULL;
	if (!Picture || !Picture->Palette || !Picture->Palette->Colors.IsValidIndex(Index))
		return FPlane(0.f, 0.f, 0.f, 0.f);
	const FColor Color = Picture->Palette->Colors(Index);
	Intensity = Color.FBrightness() * 2.8f;
	return FVector(Color.R, Color.G, Color.B).SafeNormal();
}

}

FDynamicLight::FDynamicLight(AActor* InActor)
:	Actor(InActor)
,	Revision(INDEX_NONE)
,	Color(0.f, 0.f, 0.f, 0.f)
,	Position(0.f, 0.f, 0.f), Direction(0.f, 0.f, 1.f)
,	Radius(0.f), Alpha(1.f)
,	Dynamic(0), Changed(0)
,	LightEffect(LE_None)
,	LastGathering(0)
{
	Update();
}

FDynamicLight::~FDynamicLight()
{
	for (FDynamicActor* User : Users)
		User->RemoveLight(this);
}

void FDynamicLight::RemoveUser(FDynamicActor* User)
{
	const INT Index = Users.FindItemIndex(User);
	if (Index != INDEX_NONE)
		Users.Remove(Index);
}

void FDynamicLight::Update()
{
	if (!Actor || !Actor->Level)
		return;

	const FLOAT Time = Actor->Level->TimeSeconds;
	const DOUBLE Beats = Time * 35.;				// The periods are in ticks of 1/35 second.
	const DOUBLE Turns = Beats / Max<INT>(Actor->LightPeriod, 1) + Actor->LightPhase / 256.;
	FPlane Hue = FGetHSV(Actor->LightHue, Actor->LightSaturation, 255);
	FLOAT Intensity = 0.f;
	switch (Actor->LightType)
	{
		case LT_Steady:
			Intensity = 1.f;
			break;
		case LT_Pulse:
			Intensity = 0.6f + 0.39f * Swing(Turns);
			break;
		case LT_SubtlePulse:
			Intensity = 0.9f + 0.09f * Swing(Turns);
			break;
		case LT_Blink:
			Intensity = (SQWORD)((Beats / (Actor->LightPeriod + 1) + Actor->LightPhase / 256.) * 65536.) & 1 ? 0.f : 1.f;
			break;
		case LT_Flicker:
			Intensity = appFrand();
			if (Intensity < 0.5f)
				Intensity = 0.f;
			break;
		case LT_Strobe:
			Intensity = Strobe(Time);
			break;
		case LT_TexturePaletteOnce:
			Hue = FromPalette(Actor, appFloor(255.f * Actor->LifeFraction()), Intensity);
			break;
		case LT_TexturePaletteLoop:
			Hue = FromPalette(Actor, ((INT)((Beats / Max<INT>(Actor->LightPeriod, 1) + Actor->LightPhase) * 256.) & 255) % 255, Intensity);
			break;
		case LT_FadeOut:
			Intensity = Min(1.f, 1.5f * (1.f - Actor->LifeFraction()));
			break;
	}
	Color = Hue * (Actor->LightBrightness / 255.f * Intensity * Actor->Level->Brightness);

	LightEffect = Actor->LightEffect;
	Position = Actor->Location;
	Radius = LightEffect == LE_Sunlight ? 65536.f : Actor->WorldLightRadius();
	if (LightEffect == LE_Sunlight || LightEffect == LE_Spotlight || LightEffect == LE_StaticSpot)
		Direction = Actor->Rotation.Vector();
	Alpha = 1.f;
	Dynamic = Actor->bDynamicLight;
	Changed = !Actor->bDynamicLight && (Actor->bLightChanged || Actor->bDeleteMe);
	Revision = Actor->RenderRevision;
}

FLOAT FDynamicLight::SampleIntensity(const FVector& Place, const FVector& Normal) const
{
	if (!Actor)
		return 0.f;
	if (LightEffect == LE_Sunlight)
		return Max(0.f, -(Direction | Normal)) * 0.875f;

	const FVector ToLight = Position - Place;
	const FLOAT DistanceSquared = ToLight.SizeSquared();
	if (DistanceSquared >= Square(Radius))
		return 0.f;
	if (LightEffect == LE_Cylinder)
		return Max(0.f, 1.f - (Square(ToLight.X) + Square(ToLight.Y)) / Square(Radius));

	const FLOAT Height = ToLight | Normal;
	if (Height <= 0.f)
		return 0.f;
	const FLOAT Distance = appSqrt(DistanceSquared);
	if (LightEffect == LE_NonIncidence)
		return appSqrt(1.02f - Distance / Radius);
	if (LightEffect == LE_QuadraticNonIncidence)
		return Square(Radius) / (16.f * DistanceSquared);

	FLOAT Cone = 1.f;
	if (LightEffect == LE_Spotlight || LightEffect == LE_StaticSpot)
	{
		// From nothing at the edge of the cone to everything in its middle.
		const FLOAT Width = Actor->LightCone / 256.f;
		const FLOAT Off = 1.f + (ToLight | Direction) / Distance;
		if (Off >= Width)
			return 0.f;
		Cone = Square(1.f - Off / Width);
	}
	return Falloff(Distance / Radius) * Height / Distance * Cone;
}

FLOAT FDynamicLight::SampleLightAtten(const FSphere& Bounds) const
{
	const FLOAT Part = appSqrt((Position - Bounds).SizeSquared()) / Radius;
	return Part > 1.f ? 0.f : Falloff(Part);
}
