// Block compressed (DXT) textures: decoding, encoding and the conversions that need the plain colors.
// Decoding by bcdec (src/ThirdParty/bcdec), encoding by stb_dxt (src/ThirdParty/stb).

#include "EnginePrivate.h"

#define BCDEC_STATIC
#define BCDEC_IMPLEMENTATION
#include "../../ThirdParty/bcdec/bcdec.h"
#define STB_DXT_STATIC
#define STB_DXT_IMPLEMENTATION
#include "../../ThirdParty/stb/stb_dxt.h"

namespace
{

const INT BlockSide = 4;

UBOOL IsBlockFormat( INT Format )
{
	return Format==TEXF_DXT1 || Format==TEXF_DXT3 || Format==TEXF_DXT5;
}

INT BlockBytes( INT Format )
{
	return Format==TEXF_DXT1 ? BCDEC_BC1_BLOCK_SIZE : BCDEC_BC3_BLOCK_SIZE;
}

INT BlocksAlong( INT Side )
{
	return Max( (Side + BlockSide - 1) / BlockSide, 1 );
}

INT ByteOffset( const FMipmap& Mip, INT X, INT Y )
{
	return (Y * Mip.USize + X) * sizeof(FColor);
}

void LoadMip( FMipmap& Mip )
{
	if( !Mip.DataArray.Num() )
		Mip.DataArray.Load();
	check( Mip.DataArray.Num() );
}

// The libraries keep red in the first byte, FColor keeps blue there.
FColor FromBytes( const BYTE* Pixel )
{
	return FColor( Pixel[0], Pixel[1], Pixel[2], Pixel[3] );
}

void EncodeBlocks( const TArray<FColor>& Colors, INT Format, INT Width, INT Height, BYTE* Dest )
{
	for( INT Top=0; Top<Height; Top+=BlockSide )
	{
		for( INT Left=0; Left<Width; Left+=BlockSide )
		{
			// Small mips repeat their pixels to fill the block.
			BYTE Pixels[BlockSide*BlockSide][4];
			for( INT i=0; i<BlockSide*BlockSide; i++ )
			{
				const FColor& Color = Colors( (Top + i/BlockSide) % Height * Width + (Left + i%BlockSide) % Width );
				Pixels[i][0] = Color.R;
				Pixels[i][1] = Color.G;
				Pixels[i][2] = Color.B;
				Pixels[i][3] = Format==TEXF_DXT1 ? 255 : Color.A;
			}
			stb_compress_dxt_block( Dest, Pixels[0], Format==TEXF_DXT5, STB_DXT_HIGHQUAL );
			if( Format==TEXF_DXT3 )
			{
				// Four bits of alpha for each pixel, then the block of colors.
				BYTE Alpha[8];
				for( INT i=0; i<8; i++ )
					Alpha[i] = (Pixels[i*2][3] + 8) / 17 | (Pixels[i*2+1][3] + 8) / 17 << 4;
				appMemmove( Dest+8, Dest, 8 );
				appMemcpy( Dest, Alpha, 8 );
			}
			Dest += BlockBytes(Format);
		}
	}
}

// The colors of the largest mip.
UBOOL ReadColors( UTexture* Texture, TArray<FColor>& Colors )
{
	FMipmap& Mip = Texture->Mips(0);
	LoadMip( Mip );
	const INT Pixels = Mip.USize * Mip.VSize;
	if( IsBlockFormat(Texture->Format) )
		DecodeTextureBlocks( Mip.DataArray, Texture->Format, Mip.USize, Mip.VSize, Colors );
	else if( Texture->Format==TEXF_RGBA8 )
	{
		Colors.Empty( Pixels );
		Colors.Add( Pixels );
		appMemcpy( &Colors(0), &Mip.DataArray(0), Pixels * sizeof(FColor) );
	}
	else if( Texture->Format==TEXF_P8 && Texture->Palette )
	{
		Colors.Empty( Pixels );
		for( INT i=0; i<Pixels; i++ )
			Colors.AddItem( Texture->Palette->Colors(Mip.DataArray(i)) );
	}
	else return 0;
	return 1;
}

// Whether every pixel of a mip has full alpha, seen from the alpha half of the blocks alone.
UBOOL AlphaIsFull( const TArray<BYTE>& Blocks, INT Format )
{
	for( INT i=0; i+16<=Blocks.Num(); i+=16 )
	{
		if( Format==TEXF_DXT5 && (Blocks(i)!=255 || Blocks(i+1)!=255) )
			return 0;
		for( INT j=0; Format==TEXF_DXT3 && j<8; j++ )
			if( Blocks(i+j)!=255 )
				return 0;
	}
	return 1;
}

// Drops the alpha half. In DXT1 the order of the two colors says whether a block can have transparent pixels.
void KeepColorBlocks( TArray<BYTE>& Blocks )
{
	const INT Count = Blocks.Num() / 16;
	TArray<BYTE> Result( Count * 8 );
	for( INT i=0; i<Count; i++ )
	{
		BYTE Color[8];
		appMemcpy( Color, &Blocks(i*16 + 8), 8 );
		if( (Color[0] | Color[1]<<8) < (Color[2] | Color[3]<<8) )
		{
			Exchange( Color[0], Color[2] );
			Exchange( Color[1], Color[3] );
			for( INT Row=4; Row<8; Row++ )
				Color[Row] ^= 0x55;
		}
		appMemcpy( &Result(i*8), Color, 8 );
	}
	Blocks = Result;
}

void HalveMip( TArray<FColor>& Colors, INT& Width, INT& Height )
{
	const INT NewWidth = Max(Width/2,1), NewHeight = Max(Height/2,1);
	const INT StepX = Width>1, StepY = Height>1;
	TArray<FColor> Smaller( NewWidth * NewHeight );
	for( INT Y=0; Y<NewHeight; Y++ )
		for( INT X=0; X<NewWidth; X++ )
		{
			INT Sum[4] = { 2, 2, 2, 2 };
			for( INT i=0; i<4; i++ )
			{
				const FColor& Color = Colors( ((Y<<StepY) + (i>>1)*StepY) * Width + (X<<StepX) + (i&1)*StepX );
				Sum[0] += Color.R;
				Sum[1] += Color.G;
				Sum[2] += Color.B;
				Sum[3] += Color.A;
			}
			Smaller(Y*NewWidth + X) = FColor( Sum[0]/4, Sum[1]/4, Sum[2]/4, Sum[3]/4 );
		}
	Colors	= Smaller;
	Width	= NewWidth;
	Height	= NewHeight;
}

// Replaces the content of a texture by an empty one of the same size.
void Restart( UTexture* Texture, INT Format )
{
	const INT Width = Texture->Mips(0).USize, Height = Texture->Mips(0).VSize;
	Texture->Format = Format;
	Texture->Init( Width, Height );
	Texture->bRealtimeChanged = 1;
}

}

void DecodeTextureBlocks( const TArray<BYTE>& Source, INT Format, INT Width, INT Height, TArray<FColor>& Colors )
{
	const INT Across = BlocksAlong(Width), Down = BlocksAlong(Height), Size = BlockBytes(Format);
	Colors.Empty( Width * Height );
	Colors.AddZeroed( Width * Height );
	for( INT Block=0; Block<Across*Down && (Block+1)*Size<=Source.Num(); Block++ )
	{
		BYTE Pixels[BlockSide][BlockSide][4];
		const BYTE* Data = &Source(Block * Size);
		switch( Format )
		{
		case TEXF_DXT1:	bcdec_bc1( Data, Pixels, sizeof(Pixels[0]) ); break;
		case TEXF_DXT3:	bcdec_bc2( Data, Pixels, sizeof(Pixels[0]) ); break;
		default:		bcdec_bc3( Data, Pixels, sizeof(Pixels[0]) ); break;
		}
		const INT Left = Block % Across * BlockSide, Top = Block / Across * BlockSide;
		for( INT Y=Top; Y<Min(Top+BlockSide,Height); Y++ )
			for( INT X=Left; X<Min(Left+BlockSide,Width); X++ )
				Colors(Y*Width + X) = FromBytes( Pixels[Y-Top][X-Left] );
	}
}

UBOOL UTexture::Compress( ETextureFormat InFormat, UBOOL Mipmaps, FDXTCompressionOptions* Options )
{
	guard(UTexture::Compress);
	if( !IsBlockFormat(InFormat) || (Format!=TEXF_RGBA8 && Format!=TEXF_P8) )
		return 0;
	if( USize<BlockSide || VSize<BlockSide )
	{
		warnf( TEXT("Texture [%s] is %ix%i, compression needs at least %i pixels on each side"), GetPathName(), USize, VSize, BlockSide );
		return 0;
	}

	TArray<FColor> Colors;
	if( !ReadColors(this,Colors) )
		return 0;
	Mips.Empty();
	INT Width = USize, Height = VSize;
	for( ; ; )
	{
		TArray<FColor> Faded = Colors;
		if( Options && Options->Fade )
		{
			// Every level goes the same part of the way that is left to the color.
			const FLOAT Keep = appPow( 1.f - Options->FadeAmount / 100.f, Mips.Num() );
			for( INT i=0; i<Faded.Num(); i++ )
				Faded(i) = FColor( Faded(i).Plane() * Keep + Options->FadeToColor.Plane() * (1.f - Keep) );
		}
		FMipmap* Mip = new(Mips)FMipmap( appCeilLogTwo(Width), appCeilLogTwo(Height), BlocksAlong(Width)*BlocksAlong(Height)*BlockBytes(InFormat) );
		EncodeBlocks( Faded, InFormat, Width, Height, &Mip->DataArray(0) );
		if( !Mipmaps || (Width==1 && Height==1) )
			break;
		HalveMip( Colors, Width, Height );
	}
	Format				= InFormat;
	bRealtimeChanged	= 1;
	return 1;
	unguard;
}

UBOOL UTexture::Decompress( ETextureFormat InFormat )
{
	guard(UTexture::Decompress);
	if( InFormat!=TEXF_RGBA8 || !IsBlockFormat(Format) )
		return 0;
	for( INT i=0; i<Mips.Num(); i++ )
	{
		TArray<FColor> Colors;
		LoadMip( Mips(i) );
		DecodeTextureBlocks( Mips(i).DataArray, Format, Mips(i).USize, Mips(i).VSize, Colors );
		Mips(i).DataArray.Empty();
		Mips(i).DataArray.Add( Colors.Num() * sizeof(FColor) );
		appMemcpy( &Mips(i).DataArray(0), &Colors(0), Colors.Num() * sizeof(FColor) );
	}
	Format				= TEXF_RGBA8;
	bRealtimeChanged	= 1;
	return 1;
	unguard;
}

// Plain colors of one mip, in memory that the caller deletes.
ETextureFormat UTexture::ConvertDXT( INT MipLevel, UBOOL ForceRGBA, UBOOL Use4444, BYTE** Data )
{
	guard(UTexture::ConvertDXT);
	FMipmap& Mip = Mips(MipLevel);
	TArray<FColor> Colors;
	LoadMip( Mip );
	DecodeTextureBlocks( Mip.DataArray, Format, Mip.USize, Mip.VSize, Colors );
	Mip.DataArray.Unload();
	*Data = new BYTE[Colors.Num() * sizeof(FColor)];
	appMemcpy( *Data, &Colors(0), Colors.Num() * sizeof(FColor) );
	return TEXF_RGBA8;
	unguard;
}

// Makes a texture with alpha smaller if it does not use the alpha, otherwise plain colors.
ETextureFormat UTexture::ConvertDXT()
{
	guard(UTexture::ConvertDXT);
	if( Format!=TEXF_DXT3 && Format!=TEXF_DXT5 )
		return (ETextureFormat)Format;

	LoadMip( Mips(0) );
	if( !AlphaIsFull(Mips(0).DataArray,Format) )
	{
		Decompress( TEXF_RGBA8 );
		return TEXF_RGBA8;
	}
	for( INT i=0; i<Mips.Num(); i++ )
	{
		LoadMip( Mips(i) );
		KeepColorBlocks( Mips(i).DataArray );
	}
	Format = TEXF_DXT1;
	return TEXF_DXT1;
	unguard;
}

// Reads the texture as heights and stores the slopes.
void UTexture::GenerateBumpmap( INT FormatToUse )
{
	guard(UTexture::GenerateBumpmap);
	TArray<FColor> Heights;
	if( !ReadColors(this,Heights) )
	{
		debugf( NAME_Progress, TEXT("Can't make a bump map from texture format %s"), *GetFormatDesc() );
		return;
	}
	Restart( this, FormatToUse );

	FMipmap& Mip = Mips(0);
	for( INT Y=0; Y<VSize; Y++ )
	{
		for( INT X=0; X<USize; X++ )
		{
			const INT Row	= Y * USize;
			const INT Here	= Heights(Row + X).B;
			const INT Left	= Heights(Row + Max(X-1,0)).B;
			const INT Right	= Heights(Row + Min(X+1,USize-1)).B;
			const INT Above	= Heights(Max(Y-1,0) * USize + X).B;
			const INT Below	= Heights(Min(Y+1,VSize-1) * USize + X).B;
			// The bottom of a groove takes the slope of its left side, both sides together would cancel out.
			const INT SlopeU = Here<Left && Here<Right ? Left-Here : Left-Right;
			const INT SlopeV = Above-Below;
			BYTE* Dest = &Mip.DataArray(0) + (Row + X) * 2;
			switch( Format )
			{
			case TEXF_V8U8:
				Dest[0] = (BYTE)SlopeU;
				Dest[1] = (BYTE)SlopeV;
				break;
			case TEXF_L6V5U5:
				*(_WORD*)Dest = ((SlopeU>>3) & 31) | ((SlopeV>>3) & 31)<<5 | (Heights(Row + X).A>>2)<<10;
				break;
			case TEXF_V16U16:
				((_WORD*)&Mip.DataArray(ByteOffset(Mip,X,Y)))[0] = (_WORD)(SlopeU * 128);
				((_WORD*)&Mip.DataArray(ByteOffset(Mip,X,Y)))[1] = (_WORD)(SlopeV * 128);
				break;
			case TEXF_RGBA8:
				*(FColor*)&Mip.DataArray(ByteOffset(Mip,X,Y)) = FColor( (BYTE)SlopeV, (BYTE)SlopeU, 0, 255 );
				break;
			default:
				appErrorf( TEXT("No bump map in texture format %i"), Format );
			}
		}
	}
	unguard;
}

// Reads red and green as the directions of the distortion.
void UTexture::GenerateDistortionMap( INT FormatToUse )
{
	guard(UTexture::GenerateDistortionMap);
	TArray<FColor> Colors;
	if( !ReadColors(this,Colors) )
	{
		debugf( NAME_Progress, TEXT("Can't make a distortion map from texture format %s"), *GetFormatDesc() );
		return;
	}
	check( FormatToUse==TEXF_V8U8 || FormatToUse==TEXF_RGBA8 );
	Restart( this, FormatToUse );
	BYTE* Dest = &Mips(0).DataArray(0);
	for( INT i=0; i<Colors.Num(); i++ )
	{
		if( FormatToUse==TEXF_V8U8 )
		{
			Dest[i*2]	= Colors(i).R;
			Dest[i*2+1]	= Colors(i).G;
		}
		else ((FColor*)Dest)[i] = FColor( Colors(i).R, Colors(i).G, 255, 255 );
	}
	unguard;
}

// Keeps only the alpha or only the brightness.
UBOOL UTexture::ConvertFormat( INT FormatToUse )
{
	guard(UTexture::ConvertFormat);
	TArray<FColor> Colors;
	if( FormatToUse==Format || (FormatToUse!=TEXF_L8 && FormatToUse!=TEXF_A8) || Format==TEXF_P8 || !ReadColors(this,Colors) )
		return 0;
	const UBOOL HadMips = Mips.Num()>1;
	Restart( this, FormatToUse );
	for( INT i=0; i<Colors.Num(); i++ )
	{
		const FColor& Color = Colors(i);
		Mips(0).DataArray(i) = FormatToUse==TEXF_A8 ? Color.A : (BYTE)((Color.R*30 + Color.G*59 + Color.B*11) / 100);
	}
	CreateMips( HadMips, 1 );
	return 1;
	unguard;
}
