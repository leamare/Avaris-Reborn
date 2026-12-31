// Gives the pixels of textures to the renderer, in the format that it asks for.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "Engine.h"
#include "TextureResource.h"

namespace
{

UBOOL IsBlockFormat(INT Format)
{
	return Format == TEXF_DXT1 || Format == TEXF_DXT3 || Format == TEXF_DXT5;
}

// The number goes up with each change of the pixels.
struct FRevision
{
	INT	Number = 1;

	void Check(UTexture* Texture)
	{
		if (Texture && Texture->bRealtimeChanged)
		{
			++Number;
			Texture->bRealtimeChanged = 0;
		}
	}
};

void CopyRows(const BYTE* Source, INT SourceStride, void* Dest, INT DestStride, INT Rows)
{
	if (SourceStride == DestStride)
		appMemcpy(Dest, Source, SourceStride * Rows);
	else
		for (INT Y = 0; Y < Rows; ++Y)
			appMemcpy((BYTE*)Dest + Y * DestStride, Source + Y * SourceStride, SourceStride);
}

// For looking at the detail: each size in a color of its own.
void FillWithMipColor(INT Mip, const FMipmap& Size, void* Dest, INT DestStride, INT Format)
{
	static const FColor Colors[] =
	{
		FColor(255, 0, 0, 128), FColor(0, 0, 255, 128), FColor(0, 255, 0, 128), FColor(255, 0, 255, 128),
		FColor(255, 255, 0, 128), FColor(0, 255, 255, 128), FColor(0, 0, 0, 128), FColor(255, 255, 255, 128),
		FColor(64, 128, 192, 128), FColor(128, 192, 64, 128), FColor(192, 64, 128, 128), FColor(128, 128, 128, 128)
	};
	const FColor Color = Colors[Clamp(Mip, 0, (INT)ARRAY_COUNT(Colors) - 1)];

	if (Format == TEXF_RGBA8)
	{
		for (INT Y = 0; Y < Size.VSize; ++Y)
			for (INT X = 0; X < Size.USize; ++X)
				((FColor*)((BYTE*)Dest + Y * DestStride))[X] = Color;
	}
	else if (IsBlockFormat(Format))
	{
		// All pixels of the block are its first color. The alpha in front of it is one half.
		const QWORD Plain = Color.HiColor565(), HalfOfDXT3 = 0x7777777777777777ull, HalfOfDXT5 = 0x8080ull;
		const INT Columns = (Size.USize + 3) / 4, Rows = (Size.VSize + 3) / 4;
		for (INT Y = 0; Y < Rows; ++Y)
		{
			QWORD* Block = (QWORD*)((BYTE*)Dest + Y * DestStride);
			for (INT X = 0; X < Columns; ++X)
			{
				if (Format != TEXF_DXT1)
					*Block++ = Format == TEXF_DXT3 ? HalfOfDXT3 : HalfOfDXT5;
				*Block++ = Plain;
			}
		}
	}
}

void ConvertToColors(UTexture* Texture, FMipmap& Mip, void* Dest, INT DestStride)
{
	const auto Row = [Dest, DestStride](INT Y) { return (FColor*)((BYTE*)Dest + Y * DestStride); };
	const BYTE* Pixels = &Mip.DataArray(0);

	if (IsBlockFormat(Texture->Format))
	{
		TArray<FColor> Colors;
		DecodeTextureBlocks(Mip.DataArray, Texture->Format, Mip.USize, Mip.VSize, Colors);
		CopyRows((const BYTE*)&Colors(0), Mip.USize * sizeof(FColor), Dest, DestStride, Mip.VSize);
	}
	else if (Texture->Format == TEXF_P8)
	{
		FColor Colors[NUM_PAL_COLORS];
		const TArray<FColor>& Palette = Texture->Palette->Colors;
		for (INT i = 0; i < NUM_PAL_COLORS; ++i)
			Colors[i] = i < Palette.Num() ? Palette(i) : FColor(0, 0, 0, 0);
		if (Texture->bMasked)
			Colors[0] = FColor(0, 0, 0, 0);

		for (INT Y = 0; Y < Mip.VSize; ++Y)
			for (INT X = 0; X < Mip.USize; ++X)
				Row(Y)[X] = Colors[*Pixels++];
	}
	else if (Texture->Format == TEXF_G16)
	{
		// The upper half is enough.
		for (INT Y = 0; Y < Mip.VSize; ++Y)
		{
			for (INT X = 0; X < Mip.USize; ++X, Pixels += 2)
			{
				const BYTE Gray = *(const _WORD*)Pixels >> 8;
				Row(Y)[X] = FColor(Gray, Gray, Gray, 255);
			}
		}
	}
}

class FPictureOfTexture : public FTexture
{
public:
	explicit FPictureOfTexture(UTexture* InTexture) : Texture(InTexture) {}

	virtual INT GetRevision()			{ Revision.Check(Texture); return Revision.Number; }
	virtual INT GetWidth()				{ return Texture->USize; }
	virtual INT GetHeight()				{ return Texture->VSize; }
	virtual INT GetNumMips()			{ return Texture->Mips.Num(); }
	virtual ETextureFormat GetFormat()	{ return (ETextureFormat)Texture->Format; }
	virtual ETexClampMode GetUClamp()	{ return (ETexClampMode)Texture->UClampMode; }
	virtual ETexClampMode GetVClamp()	{ return (ETexClampMode)Texture->VClampMode; }
	virtual UTexture* GetUTexture()		{ return Texture; }

	// The settings leave out the largest sizes, but at least one side keeps 64 pixels.
	virtual INT GetFirstMip()
	{
		INT Mip = Texture->DefaultLOD();
		while (Mip > 0 && Max(GetWidth(), GetHeight()) >> Mip < 64)
			--Mip;
		return Max(Mip, Texture->MinLOD);
	}

	virtual void* GetRawTextureData(INT Mip)
	{
		guard(FPictureOfTexture::GetRawTextureData);
		return &Load(Mip).DataArray(0);
		unguard;
	}

	virtual void UnloadRawTextureData(INT Mip)
	{
		// The editor saves the pixels again. Computed ones are nowhere else.
		if (!GIsEditor && !Texture->bParametric)
			Texture->Mips(Mip).DataArray.Unload();
	}

	virtual void GetTextureData(INT MipIndex, void* Dest, INT DestStride, ETextureFormat DestFormat, UBOOL ColoredMips)
	{
		guard(FPictureOfTexture::GetTextureData);

		FMipmap& Mip = Load(MipIndex);
		Texture->MemUsage += Mip.DataArray.Num();
		if (!Mip.DataArray.Num())
		{
			debugf(TEXT("WARNING: Texture [%s] is corrupted."), Texture->GetPathName());
			return;
		}

		if (ColoredMips)
			FillWithMipColor(MipIndex, Mip, Dest, DestStride, DestFormat);
		else if (Texture->Format == DestFormat)
		{
			// Blocks are four rows high, also in the smallest sizes.
			const INT Height = IsBlockFormat(DestFormat) ? 4 : 1, Width = IsBlockFormat(DestFormat) ? Max(Mip.USize, 4) : Mip.USize;
			CopyRows(&Mip.DataArray(0), GetBytesPerPixel(DestFormat, Width) * Height, Dest, DestStride, Max(Mip.VSize / Height, 1));
		}
		else
		{
			check(!IsBlockFormat(DestFormat));
			if (DestFormat == TEXF_RGBA8)
				ConvertToColors(Texture, Mip, Dest, DestStride);
		}
		UnloadRawTextureData(MipIndex);

		unguardf((TEXT("%s"), Texture->GetPathName()));
	}

private:
	UTexture*	Texture;
	FRevision	Revision;

	FMipmap& Load(INT Mip)
	{
		if (!Texture->bParametric)
			Texture->Mips(Mip).DataArray.Load();
		return Texture->Mips(Mip);
	}
};

// All that the renderer asks comes from the first side.
class FPictureOfCubemap : public FCubemap
{
public:
	explicit FPictureOfCubemap(UCubemap* InCubemap) : Cubemap(InCubemap) {}

	virtual INT GetRevision()
	{
		Revision.Check(Cubemap);
		for (UTexture* Face : Cubemap->Faces)
			Revision.Check(Face);
		return Revision.Number;
	}

	virtual INT GetWidth()				{ return First() ? First()->GetWidth() : 4; }
	virtual INT GetHeight()				{ return First() ? First()->GetHeight() : 4; }
	virtual INT GetFirstMip()			{ return First() ? First()->GetFirstMip() : 0; }
	virtual INT GetNumMips()			{ return First() ? First()->GetNumMips() : 1; }
	virtual ETextureFormat GetFormat()	{ return First() ? First()->GetFormat() : TEXF_RGBA8; }
	virtual ETexClampMode GetUClamp()	{ return First() ? First()->GetUClamp() : TC_Wrap; }
	virtual ETexClampMode GetVClamp()	{ return First() ? First()->GetVClamp() : TC_Wrap; }
	virtual UCubemap* GetUCubemap()		{ return Cubemap; }

	virtual FTexture* GetFace(INT Face)
	{
		UTexture* Texture = Cubemap->Faces[Face];
		return Texture ? (FTexture*)Texture->Get(Cubemap->GetLastUpdateTime(), NULL)->GetRenderInterface() : NULL;
	}

private:
	UCubemap*	Cubemap;
	FRevision	Revision;

	FBaseTexture* First() const			{ return Cubemap->Faces[0] ? Cubemap->Faces[0]->GetRenderInterface() : NULL; }
};

}

FTexture* NewTextureResource(UTexture* Texture)
{
	return NEW FPictureOfTexture(Texture);
}

FCubemap* NewCubemapResource(UCubemap* Cubemap)
{
	return NEW FPictureOfCubemap(Cubemap);
}
