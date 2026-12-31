// Puts the light of a wall together from the lights that reach it. The editor shows that until the finished textures are
// made, and the finished textures are made from it.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "Engine.h"
#include "LightView.h"

namespace
{

// One light on one wall.
class FWallLight
{
public:
	FWallLight(const FDynamicLight& InLight, const FPlane& InWall, UBOOL TwoSided);

	// How bright it is at a place, given as seen from the light. 1 is full brightness.
	FLOAT At(const FVector& Offset) const;

private:
	const FDynamicLight&	Light;
	const FPlane&			Wall;
	const FLOAT				Time;
	const FLOAT				Radius;
	FLOAT					Facing;			// of the sun
	FLOAT					Height;			// of any other light over the wall, as a part of the radius

	FLOAT Pattern(const FVector& Offset, FLOAT Distance) const;
};

FLOAT Wave(FLOAT Turns)
{
	return appSin((Turns - appFloor(Turns)) * (2.f * PI));
}

FWallLight::FWallLight(const FDynamicLight& InLight, const FPlane& InWall, UBOOL TwoSided)
:	Light(InLight), Wall(InWall)
,	Time(InLight.Actor->Level->TimeSeconds)
,	Radius(Max(InLight.Radius, 1.f))
,	Facing(-(InLight.Direction | InWall))
,	Height(Abs(InWall.PlaneDot(InLight.Position)) / Radius)
{
	Facing = TwoSided ? Abs(Facing) : Max(Facing, 0.f);
}

FLOAT FWallLight::At(const FVector& Offset) const
{
	if (Light.LightEffect == LE_Sunlight)
		return Facing;
	if (Light.LightEffect == LE_Cylinder)
		return Max(0.f, 1.f - (Square(Offset.X) + Square(Offset.Y)) / Square(Radius));

	const FLOAT Distance = Offset.Size(), Part = Distance / Radius;
	if (Part >= 1.f)
		return 0.f;
	switch (Light.LightEffect)
	{
		case LE_NonIncidence:			return 1.f - Part;
		case LE_QuadraticNonIncidence:	return 1.f - Square(Part);
		case LE_Shell:					return Part > 0.8f ? 1.f - 10.f * Abs(Part - 0.9f) : 0.f;
	}

	// Not endlessly bright next to the light.
	const FLOAT Soft = appSqrt(Square(Part) + 1.f / 4096.f);
	return Max(0.f, FDynamicLight::Falloff(Soft)) / Soft * Height * Pattern(Offset, Distance);
}

// What the light paints on the wall. The numbers are the ones that maps were made for.
FLOAT FWallLight::Pattern(const FVector& Offset, FLOAT Distance) const
{
	const FLOAT Flat = Square(Offset.X) + Square(Offset.Y);
	switch (Light.LightEffect)
	{
		case LE_Searchlight:
		{
			FLOAT Angle = 2.f * PI + Light.Actor->LightPhase * (8.f * PI / 256.f) + 4.f * appAtan2(Offset.X, Offset.Y);
			if (Light.Actor->LightPeriod)
				Angle += 35.f * Time / Light.Actor->LightPeriod;
			Angle = appFmod(Angle, (FLOAT)(8.f * PI));
			if (Angle < PI || Angle > 3.f * PI)
				return 0.f;
			return (0.5f + 0.5f * appCos(Angle)) * Min(1.f, 0.00006f * Flat);
		}
		case LE_Rotor:
		{
			const FLOAT Blades = 0.5f + 0.5f * appCos(6.f * appAtan2(Offset.X, Offset.Y) + Time * 3.5f);
			return Lerp(1.f, Blades, Min(1.f, 0.0001f * Flat));
		}
		case LE_SlowWave:
			return 0.7f + 0.3f * Wave((Distance - Time * 35.f) / 64.f);
		case LE_FastWave:
			return 0.7f + 0.3f * Wave((Distance / 4.f - Time * 35.f) / 32.f);
		case LE_Shock:
		{
			const FLOAT Way = Distance * 8.f, Moved = Time * 4000.f;
			return (0.9f + 0.1f * Wave((Way * 2.f - Moved) / 4096.f))
				* (0.9f + 0.1f * Wave((Way + Moved) / 4096.f + 0.25f))
				* (0.9f + 0.1f * Wave((Way / 2.f - Moved) / 4096.f));
		}
		case LE_Disco:
		{
			const FLOAT Across = 0.5f + 0.5f * appCos(11.f * appAtan2(Offset.X, Offset.Y) + Time * 5.f);
			const FLOAT Down = 0.5f + 0.5f * appCos(11.f * appAtan2(appSqrt(Flat), Offset.Z) + Time * 5.f);
			return 1.f - (Across + Down - Across * Down) * Min(1.f, 0.00005f * Flat);
		}
		case LE_Interference:
			return 0.5f + 0.5f * appCos(11.f * appAtan2(appSqrt(Flat), Offset.Z) + Time * 5.f);
		case LE_Spotlight:
		case LE_StaticSpot:
		{
			const FLOAT Width = Light.Actor->LightCone / 256.f;
			const FLOAT Off = Distance > 0.f ? 1.f - (Offset | Light.Direction) / Distance : 1.f;
			return Off < Width ? Square(1.f - Off / Width) : 0.f;
		}
	}
	return 1.f;
}

// How much of a texel is lit, from 0 to 1: its neighbours count too, so that shadows have soft edges.
FLOAT Lit(const FLightBitmap& Bitmap, INT X, INT Y)
{
	static const INT Weights[3] = {24, 40, 24}, MiddleWeights[3] = {40, 64, 40};
	INT Sum = 0;
	for (INT Row = -1; Row <= 1; ++Row)
	{
		const BYTE* const Bits = &Bitmap.Bits(Clamp(Y + Row, 0, Bitmap.SizeY - 1) * Bitmap.Stride);
		for (INT Column = -1; Column <= 1; ++Column)
		{
			const INT Neighbour = Clamp(X + Column, 0, Bitmap.SizeX - 1);
			if (Bits[Neighbour / 8] & 1 << (Neighbour & 7))
				Sum += (Row ? Weights : MiddleWeights)[Column + 1];
		}
	}
	return Sum / 320.f;
}

void AddLight(const FLightMap& Map, const FBspSurf& Surf, const FLightBitmap& Bitmap, FColor* Texels, INT TexelsPerRow)
{
	const FDynamicLight& Light = *Bitmap.LightActor->GetLightRenderData();
	const FWallLight WallLight(Light, Surf.Plane, (Surf.PolyFlags & PF_TwoSided) != 0);
	const FVector Brightest = Light.Color * (0.5f * 255.f);			// The renderer doubles it again.

	for (INT Y = 0; Y < Bitmap.SizeY; ++Y)
	{
		FColor* Texel = Texels + (Bitmap.MinY + Y) * TexelsPerRow + Bitmap.MinX;
		FVector Offset = Map.LightMapBase - Light.Position + Map.LightMapX * (Bitmap.MinX + 0.5f) + Map.LightMapY * (Bitmap.MinY + Y + 0.5f);
		for (INT X = 0; X < Bitmap.SizeX; ++X, ++Texel, Offset += Map.LightMapX)
		{
			const FLOAT Shade = Lit(Bitmap, X, Y);
			if (Shade > 0.f)
			{
				const FVector Color = Brightest * (Shade * WallLight.At(Offset));
				*Texel += FColor((BYTE)Clamp<INT>(Color.X, 0, 255), (BYTE)Clamp<INT>(Color.Y, 0, 255), (BYTE)Clamp<INT>(Color.Z, 0, 255), 0);
			}
		}
	}
}

// The light that does not change is kept: first the texels, then a byte for each bitmap that says whether it is in there.
class FStaticLight
{
public:
	FStaticLight(const FLightMap& Map, UModel* Model)
	:	NumTexels(Map.SizeX * Map.SizeY), IsNew(0)
	{
		const QWORD Id = MakeCacheID(CID_StaticMap, (INT)(&Map - &Model->LightMaps(0)), Map.iZone, Model);
		const INT Size = NumTexels * sizeof(FColor) + Map.Bitmaps.Num() + sizeof(INT);
		Data = GCache.Get(Id, Item);
		if (Data && *(INT*)Data != Size)
		{
			Item->Unlock();
			GCache.Flush(Id);
			Data = NULL;
		}
		if (!Data)
		{
			Data = GCache.Create(Id, Item, Size);
			*(INT*)Data = Size;
			IsNew = 1;
		}
	}
	~FStaticLight()						{ Item->Unlock(); }

	FColor* Texels() const				{ return (FColor*)(Data + sizeof(INT)); }
	BYTE& Has(INT Bitmap) const			{ return Data[sizeof(INT) + NumTexels * sizeof(FColor) + Bitmap]; }

	const INT				NumTexels;
	UBOOL					IsNew;

private:
	BYTE*					Data;
	FMemCache::FCacheItem*	Item;
};

// Lights that were changed in the editor are not in the static light until they are built again.
UBOOL IsStatic(const FLightBitmap& Bitmap)
{
	return Bitmap.LightActor && !Bitmap.LightActor->bDeleteMe && !(GIsEditor && Bitmap.LightActor->bLightChanged);
}

}

FLightMap::FLightMap(ULevel* InLevel, INT InSurfaceIndex, INT InZoneIndex)
:	Level(InLevel), iSurf(InSurfaceIndex), iZone(InZoneIndex), Revision(0)
{}

void FLightMap::GetTextureData(INT, void* Dest, INT DestStride, ETextureFormat, UBOOL)
{
	guard(FLightMap::GetTextureData);
	FUNC_CLOCK(LMCyc, GStats.DWORDStats(GEngineStats.STATS_LightMap_Cycles));

	const FBspSurf& Surf = Level->Model->Surfs(iSurf);
	const FStaticLight Static(*this, Level->Model);
	UBOOL UpToDate = !Static.IsNew;
	for (INT Index = 0; Index < Bitmaps.Num() && UpToDate; ++Index)
		UpToDate = Static.Has(Index) == IsStatic(Bitmaps(Index));
	if (!UpToDate)
	{
		const AZoneInfo* const Zone = Level->GetZoneActor(iZone);
		const FColor Ambient(FGetHSV(Zone->AmbientHue, Zone->AmbientSaturation, Zone->AmbientBrightness) * 0.5f);
		for (INT Index = 0; Index < Static.NumTexels; ++Index)
			Static.Texels()[Index] = Ambient;
		for (INT Index = 0; Index < Bitmaps.Num(); ++Index)
		{
			Static.Has(Index) = IsStatic(Bitmaps(Index));
			if (Static.Has(Index))
				AddLight(*this, Surf, Bitmaps(Index), Static.Texels(), SizeX);
		}
	}

	for (INT Y = 0; Y < SizeY; ++Y)
		appMemcpy((BYTE*)Dest + Y * DestStride, Static.Texels() + Y * SizeX, SizeX * sizeof(FColor));

	// Lights that were moved shine through everything for the time being.
	for (INT Index = 0; Index < DynamicLights.Num() && GIsEditor; ++Index)
		if (DynamicLights(Index)->GetLightRenderData()->Changed)
		{
			FLightBitmap Bitmap = MakeLightBitmap(DynamicLights(Index), *this, Surf.Plane);
			appMemset(&Bitmap.Bits(0), 0xff, Bitmap.Bits.Num());
			AddLight(*this, Surf, Bitmap, (FColor*)Dest, DestStride / sizeof(FColor));
		}

	++GStats.DWORDStats(GEngineStats.STATS_LightMap_Updates);
	unguard;
}

FLightMapTexture::FLightMapTexture(ULevel* InLevel) : Level(InLevel), Revision(0) {}

FTexture* FLightMapTexture::GetChild(INT ChildIndex, INT* OutChildX, INT* OutChildY)
{
	FLightMap& LightMap = Level->Model->LightMaps(LightMaps(ChildIndex));
	*OutChildX = LightMap.OffsetX;
	*OutChildY = LightMap.OffsetY;
	LightMap.Level = Level;
	return &LightMap;
}

void* FStaticLightMapTexture::GetRawTextureData(INT MipIndex)
{
	if (!Data[MipIndex].Num())
		Data[MipIndex].Load();
	return Data[MipIndex].GetData();
}

void FStaticLightMapTexture::UnloadRawTextureData(INT MipIndex)
{
	Data[MipIndex].Unload();
}

void FStaticLightMapTexture::GetTextureData(INT MipIndex, void* Dest, INT, ETextureFormat, UBOOL)
{
	const void* const Source = GetRawTextureData(MipIndex);
	appMemcpy(Dest, Source, Data[MipIndex].Num());
	UnloadRawTextureData(MipIndex);
}

// The half size one, if the player wants less detail and there is one.
INT FStaticLightMapTexture::GetFirstMip()
{
	if (bSingleMip || !UTexture::__Client || UTexture::__Client->GetTextureLODBias(LODSET_Lightmap) <= 0)
		return 0;
	// A map of the Xbox disc has no second one after UnrealEd saved it either.
	const UBOOL HasSmall = GetRawTextureData(1) && Data[1].Num() > 0;
	UnloadRawTextureData(1);
	return HasSmall;
}
