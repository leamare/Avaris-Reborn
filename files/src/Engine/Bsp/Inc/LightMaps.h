// Light maps: which texels of the walls each light reaches, and the textures that are made from that.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#ifndef AVARIS_LIGHTMAPS_H
#define AVARIS_LIGHTMAPS_H

enum
{
	LIGHTMAP_MAX_WIDTH		= 256,	// of one surface
	LIGHTMAP_MAX_HEIGHT		= 256,
	LIGHTMAP_TEXTURE_WIDTH	= 512,	// Many surfaces share a texture.
	LIGHTMAP_TEXTURE_HEIGHT	= 512
};

// The texels of a light map that one light reaches, a bit for each.
class FLightBitmap
{
public:
	AActor*			LightActor;
	TArray<BYTE>	Bits;
	INT				SizeX, SizeY;
	INT				MinX, MinY, MaxX, MaxY;		// its place in the light map
	INT				Stride;						// bytes in a row

	FLightBitmap() {}
	FLightBitmap(AActor* InActor, INT InMinX, INT InMinY, INT InMaxX, INT InMaxY)
	:	LightActor(InActor)
	,	SizeX(InMaxX - InMinX + 1), SizeY(InMaxY - InMinY + 1)
	,	MinX(InMinX), MinY(InMinY), MaxX(InMaxX), MaxY(InMaxY)
	,	Stride((SizeX + 7) / 8)
	{
		Bits.AddZeroed(Stride * SizeY);
	}

	void Mark(INT X, INT Y)		{ Bits(Y * Stride + X / 8) |= 1 << (X & 7); }

	UBOOL IsDark() const
	{
		for (INT Index = 0; Index < Bits.Num(); ++Index)
			if (Bits(Index))
				return 0;
		return 1;
	}

	friend FArchive& operator<<(FArchive& Ar, FLightBitmap& B)
	{
		Ar << *(UObject**)&B.LightActor << B.Bits << B.SizeX << B.SizeY;
		if (Ar.Ver() >= 91)
			Ar << B.Stride;
		if (Ar.Ver() >= 107)
			Ar << B.MinX << B.MinY << B.MaxX << B.MaxY;
		return Ar;
	}
};

// The light on one surface, as far as it is in one zone.
class ENGINE_API FLightMap : public FTexture
{
public:
	ULevel*					Level;
	INT						iTexture, iSurf, iZone;
	INT						OffsetX, OffsetY;		// its place in the texture
	INT						SizeX, SizeY;
	INT						Revision;
	FMatrix					WorldToLightMap;
	FVector					LightMapBase, LightMapX, LightMapY;		// the first texel and the steps to the next ones, in the world
	TArray<FLightBitmap>	Bitmaps;
	TArray<AActor*>			DynamicLights;

	FLightMap() {}
	FLightMap(ULevel* InLevel, INT InSurfaceIndex, INT InZoneIndex);

	virtual void* GetRawTextureData(INT MipIndex)			{ return NULL; }
	virtual void UnloadRawTextureData(INT MipIndex)			{}
	virtual void GetTextureData(INT MipIndex, void* Dest, INT DestStride, ETextureFormat DestFormat, UBOOL ColoredMips);
	virtual UTexture* GetUTexture()							{ return NULL; }
	virtual INT GetWidth()									{ return SizeX; }
	virtual INT GetHeight()									{ return SizeY; }
	virtual INT GetFirstMip()								{ return 0; }
	virtual INT GetNumMips()								{ return 1; }
	virtual ETextureFormat GetFormat()						{ return TEXF_RGBA8; }
	virtual ETexClampMode GetUClamp()						{ return TC_Clamp; }
	virtual ETexClampMode GetVClamp()						{ return TC_Clamp; }
	virtual INT GetRevision()								{ return Revision; }

	friend FArchive& operator<<(FArchive& Ar, FLightMap& L)
	{
		for (INT* Number : {&L.iTexture, &L.iSurf, &L.iZone, &L.OffsetX, &L.OffsetY, &L.SizeX, &L.SizeY})
			Ar << AR_INDEX(*Number);
		Ar << L.WorldToLightMap << L.LightMapBase << L.LightMapX << L.LightMapY;

		if (Ar.Ver() >= 107)
			Ar << L.Bitmaps;
		if (Ar.Ver() == 107)
		{
			UBOOL Dirty = 0;
			Ar << Dirty;
		}

		if (Ar.Ver() >= 110)
			Ar << *(UObject**)&L.Level << L.Revision;
		else if (Ar.IsLoading())
		{
			L.Level = NULL;
			L.Revision = 0;
		}
		return Ar;
	}
};

// The finished light of a texture, compressed, at full and at half size.
class ENGINE_API FStaticLightMapTexture : public FTexture
{
public:
	TLazyArray<BYTE>	Data[2];
	BYTE				Format;
	INT					Width, Height;
	INT					Revision = 0;
	BYTE				bSingleMip = 0;		// The disc has only the full size.

	virtual void* GetRawTextureData(INT MipIndex);
	virtual void UnloadRawTextureData(INT MipIndex);
	virtual void GetTextureData(INT MipIndex, void* Dest, INT DestStride, ETextureFormat DestFormat, UBOOL ColoredMips);
	virtual UTexture* GetUTexture()							{ return NULL; }
	virtual INT GetWidth()									{ return Width; }
	virtual INT GetHeight()									{ return Height; }
	virtual INT GetFirstMip();
	virtual INT GetNumMips()								{ return Data[1].Num() > 0 ? 2 : 1; }
	virtual ETextureFormat GetFormat()						{ return (ETextureFormat)Format; }
	virtual ETexClampMode GetUClamp()						{ return TC_Wrap; }
	virtual ETexClampMode GetVClamp()						{ return TC_Wrap; }
	virtual INT GetRevision()								{ return Revision; }

	friend FArchive& operator<<(FArchive& Ar, FStaticLightMapTexture& T)
	{
		if (Ar.IsLoading())
			T.bSingleMip = IsXboxPackage(Ar);
		return Ar << T.Data[0] << T.Data[1] << T.Format << T.Width << T.Height << T.Revision;
	}
};

// A texture with the light maps of many surfaces. They are put together while drawing until StaticTexture is up to date.
class ENGINE_API FLightMapTexture : public FCompositeTexture
{
public:
	ULevel*					Level;
	TArray<INT>				LightMaps;
	FStaticLightMapTexture	StaticTexture;
	INT						Revision;

	FLightMapTexture() {}
	FLightMapTexture(ULevel* InLevel);

	virtual INT GetNumChildren()							{ return LightMaps.Num(); }
	virtual FTexture* GetChild(INT ChildIndex, INT* OutChildX, INT* OutChildY);
	virtual INT GetWidth()									{ return LIGHTMAP_TEXTURE_WIDTH; }
	virtual INT GetHeight()									{ return LIGHTMAP_TEXTURE_HEIGHT; }
	virtual INT GetFirstMip()								{ return 0; }
	virtual INT GetNumMips()								{ return 1; }
	virtual ETextureFormat GetFormat()						{ return TEXF_RGBA8; }
	virtual ETexClampMode GetUClamp()						{ return TC_Wrap; }
	virtual ETexClampMode GetVClamp()						{ return TC_Wrap; }
	virtual INT GetRevision()								{ return Revision; }

	friend FArchive& operator<<(FArchive& Ar, FLightMapTexture& T)
	{
		QWORD Unused = MakeCacheID(CID_RenderTexture);		// Has its place in the file, but nobody asks for it.
		Ar << *(UObject**)&T.Level << T.LightMaps << Unused << T.Revision;
		if (Ar.Ver() >= 116)
			Ar << T.StaticTexture;

		// The disc has nothing but the finished light, so that is always up to date.
		if (IsXboxPackage(Ar))
			T.Revision = T.StaticTexture.Revision;
		return Ar;
	}
};

#endif
