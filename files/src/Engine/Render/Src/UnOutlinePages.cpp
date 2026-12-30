/*=============================================================================
	UnOutlinePages.cpp: The textures with letters and shapes that were drawn.
=============================================================================*/

#include "Engine.h"
#include "OutlinePages.h"

class FOutlinePage : public FTexture
{
public:
	FOutlinePage( UBOOL InShared ) : Shared( InShared ) {}

	void SetSize( INT InWidth, INT InHeight )
	{
		Width = InWidth;
		Height = InHeight;
		Pixels.assign( Width * Height, FColor(255,255,255,0) );
		Shelves.clear();
		Bottom = 0;
		Used = 0;
		Revision++;
	}

	// Pictures stand side by side on shelves, on the lowest one that they fit in.
	UBOOL Reserve( INT PictureWidth, INT PictureHeight, INT& X, INT& Y )
	{
		FShelf* Best = NULL;
		for( FShelf& Shelf : Shelves )
			if( Shelf.Height >= PictureHeight && Shelf.Used + PictureWidth <= Width && (!Best || Shelf.Height < Best->Height) )
				Best = &Shelf;
		const UBOOL Fits = Bottom + PictureHeight <= Height && PictureWidth <= Width;
		if( Fits && (!Best || Best->Height > PictureHeight + PictureHeight / 4 + 2) )
		{
			Shelves.push_back( FShelf{ Bottom, PictureHeight, 0 } );
			Best = &Shelves.back();
			Bottom += PictureHeight;
		}
		if( !Best )
			return 0;
		X = Best->Used;
		Y = Best->Top;
		Best->Used += PictureWidth;
		Used = 1;
		return 1;
	}
	void Write( INT X, INT Y, INT PictureWidth, INT PictureHeight, const FColor* Colors )
	{
		for( INT Row=0; Row<PictureHeight; Row++ )
			appMemcpy( &Pixels[(Y + Row) * Width + X], &Colors[Row * PictureWidth], PictureWidth * sizeof(FColor) );
		Revision++;
	}
	UBOOL IsUsed() const { return Used; }

	INT GetRevision() { return Revision; }
	INT GetWidth() { return Width; }
	INT GetHeight() { return Height; }
	INT GetFirstMip() { return 0; }
	INT GetNumMips() { return 1; }
	ETextureFormat GetFormat() { return TEXF_RGBA8; }
	ETexClampMode GetUClamp() { return TC_Clamp; }
	ETexClampMode GetVClamp() { return TC_Clamp; }
	void* GetRawTextureData( INT MipIndex ) { return MipIndex ? NULL : &Pixels[0]; }
	void GetTextureData( INT MipIndex, void* Dest, INT DestStride, ETextureFormat DestFormat, UBOOL )
	{
		if( MipIndex == 0 && DestFormat == TEXF_RGBA8 )
			for( INT Y=0; Y<Height; Y++ )
				appMemcpy( (BYTE*)Dest + Y * DestStride, &Pixels[Y * Width], Width * sizeof(FColor) );
	}
	void UnloadRawTextureData( INT ) {}
	UTexture* GetUTexture() { return NULL; }
	UBOOL GrowsInPlace() { return Shared; }	// Others get another size when they are used again.

private:
	struct FShelf
	{
		INT Top, Height, Used;
	};
	std::vector<FColor>	Pixels;
	std::vector<FShelf>	Shelves;
	INT					Width = 0, Height = 0, Bottom = 0, Revision = 1;
	UBOOL				Shared, Used = 0;
};

enum
{
	SHARED_SIDE		= 1024,
	SHARED_PAGES	= 4,
	MAX_PAGES		= 40,
	LARGE			= 384,		// Pixels of width or height from which a picture gets its own page.
	MAX_OWN_PIXELS	= 24 * 1024 * 1024,
	MAX_SIDE		= 8192
};

// Pages stay when they are cleared, the renderer knows them by their address.
static FOutlinePage* Pages[MAX_PAGES];
static INT Generation = 1, OwnPixels = 0;
static UBOOL Full = 0;

INT FOutlinePages::Reserve( INT Width, INT Height, INT& U, INT& V )
{
	guard(FOutlinePages::Reserve);

	Width += 2;
	Height += 2;
	const UBOOL Own = Width > LARGE || Height > LARGE;
	if( Width > MAX_SIDE || Height > MAX_SIDE || (Own && Width * Height > MAX_OWN_PIXELS) )
		return INDEX_NONE;
	if( !Own || OwnPixels + Width * Height <= MAX_OWN_PIXELS )
		for( INT i=(Own ? SHARED_PAGES : 0); i<(Own ? MAX_PAGES : SHARED_PAGES); i++ )
		{
			if( !Pages[i] )
			{
				Pages[i] = NEW FOutlinePage( !Own );
				if( !Own )
					Pages[i]->SetSize( SHARED_SIDE, SHARED_SIDE );
			}
			if( Own && Pages[i]->IsUsed() )
				continue;
			if( Own )
			{
				Pages[i]->SetSize( Width, Height );
				OwnPixels += Width * Height;
			}
			if( Pages[i]->Reserve( Width, Height, U, V ) )
			{
				U++;
				V++;
				return i;
			}
		}
	Full = 1;
	return INDEX_NONE;

	unguard;
}

void FOutlinePages::Write( INT Page, INT U, INT V, INT Width, INT Height, const FColor* Colors )
{
	guard(FOutlinePages::Write);
	Pages[Page]->Write( U - 1, V - 1, Width + 2, Height + 2, Colors );
	unguard;
}

UMaterial* FOutlinePages::GetMaterial( INT Page )
{
	guard(FOutlinePages::GetMaterial);
	DECLARE_STATIC_UOBJECT_ARRAY( UProxyBitmapMaterial, Materials, MAX_PAGES, {} );
	UProxyBitmapMaterial* Material = Materials[Page];
	if( Material->GetRenderInterface() != Pages[Page] || Material->USize != Pages[Page]->GetWidth() || Material->VSize != Pages[Page]->GetHeight() )
	{
		Material->SetTextureInterface( Pages[Page] );
		Material->RenderHint |= MRH_Texture;
	}
	return Material;
	unguard;
}

INT FOutlinePages::GetGeneration()
{
	// What waited for the last frame is drawn, so the textures can be used again.
	static QWORD LastTicks = 0;
	if( LastTicks != GTicks )
	{
		LastTicks = GTicks;
		if( Full )
		{
			for( INT i=0; i<MAX_PAGES; i++ )
				if( Pages[i] )
					Pages[i]->SetSize( i < SHARED_PAGES ? SHARED_SIDE : 1, i < SHARED_PAGES ? SHARED_SIDE : 1 );
			OwnPixels = 0;
			Full = 0;
			Generation++;
		}
	}
	return Generation;
}

ENGINE_API UBOOL ReadTexturePicture( UTexture* Texture, INT& Width, INT& Height, TArray<FColor>& Colors )
{
	guard(ReadTexturePicture);

	Colors.Empty();
	if( !Texture || !Texture->Mips.Num() )
		return 0;
	FMipmap& Mip = Texture->Mips(0);
	if( !Mip.DataArray.Num() )
		Mip.DataArray.Load();
	Width = Mip.USize;
	Height = Mip.VSize;
	if( Texture->Format == TEXF_DXT1 || Texture->Format == TEXF_DXT3 || Texture->Format == TEXF_DXT5 )
		DecodeTextureBlocks( Mip.DataArray, Texture->Format, Width, Height, Colors );
	else if( Texture->Format == TEXF_RGBA8 && Mip.DataArray.Num() >= Width * Height * (INT)sizeof(FColor) )
	{
		Colors.Add( Width * Height );
		appMemcpy( &Colors(0), &Mip.DataArray(0), Colors.Num() * sizeof(FColor) );
	}
	return Width > 0 && Height > 0 && Colors.Num() >= Width * Height;

	unguard;
}
