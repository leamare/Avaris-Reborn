// Pictures as a renderer gets them, wherever they come from: files, the engine itself, or what was drawn before.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#ifndef AVARIS_TEXTURESOURCE_H
#define AVARIS_TEXTURESOURCE_H

#include "RenderResource.h"

// The numbers are in the packages.
enum ETextureFormat
{
	TEXF_P8			= 0x00,
	TEXF_RGBA7		= 0x01,
	TEXF_RGB16		= 0x02,
	TEXF_DXT1		= 0x03,
	TEXF_RGB8		= 0x04,
	TEXF_RGBA8		= 0x05,
	TEXF_NODATA		= 0x06,
	TEXF_DXT3		= 0x07,
	TEXF_DXT5		= 0x08,
	TEXF_L8			= 0x09,
	TEXF_G16		= 0x0a,
	TEXF_RRRGGGBBB	= 0x0b,
	// Slopes for bumps: 8 bits each, 5 bits each with 6 of light, 16 bits each.
	TEXF_V8U8		= 0x0c,
	TEXF_L6V5U5		= 0x0d,
	TEXF_V16U16		= 0x0e,
	TEXF_A8			= 0x0f,
	TEXF_R5G6B5		= 0x10,
	TEXF_MAX		= 0xff
};

enum ETexClampMode
{
	TC_Wrap			= 0x00,
	TC_Clamp		= 0x01
};

enum ETexFilterMode
{
	TF_NEAREST,
	TF_BILINEAR,
	TF_TRILINEAR,
	TF_MAX
};

// The bytes of that many pixels, 0 if the format has none.
inline INT GetBytesPerPixel(ETextureFormat Format, INT NumPixels)
{
	INT Bits = 0;
	switch (Format)
	{
		case TEXF_DXT1:
			Bits = 4;
			break;
		case TEXF_P8: case TEXF_L8: case TEXF_A8: case TEXF_DXT3: case TEXF_DXT5:
			Bits = 8;
			break;
		case TEXF_RGB16: case TEXF_G16: case TEXF_V8U8: case TEXF_L6V5U5: case TEXF_R5G6B5:
			Bits = 16;
			break;
		case TEXF_RGB8:
			Bits = 24;
			break;
		case TEXF_RGBA7: case TEXF_RGBA8: case TEXF_V16U16:
			Bits = 32;
			break;
		default:
			break;
	}
	return NumPixels / 2 * (Bits / 4) + (NumPixels & 1) * Bits / 8;
}

class ENGINE_API FBaseTexture : public FRenderResource
{
public:
	FBaseTexture() : FRenderResource(CH_Texture) {}

	// Itself, if it is one of these.
	virtual class FTexture* GetTextureInterface()				{ return NULL; }
	virtual class FCubemap* GetCubemapInterface()				{ return NULL; }
	virtual class FRenderTarget* GetRenderTargetInterface()		{ return NULL; }

	virtual INT GetWidth() = 0;
	virtual INT GetHeight() = 0;
	// The largest level that is to be used, and how many there are in all.
	virtual INT GetFirstMip() = 0;
	virtual INT GetNumMips() = 0;
	virtual ETextureFormat GetFormat() = 0;
	virtual ETexClampMode GetUClamp() = 0;
	virtual ETexClampMode GetVClamp() = 0;
};

// A picture with pixels in memory.
class ENGINE_API FTexture : public FBaseTexture
{
public:
	virtual FTexture* GetTextureInterface()						{ return this; }

	// A level as it is, NULL if it cannot be had.
	virtual void* GetRawTextureData(INT MipIndex) = 0;
	virtual void UnloadRawTextureData(INT MipIndex) = 0;
	// A level in the wanted format.
	virtual void GetTextureData(INT MipIndex, void* Dest, INT DestStride, ETextureFormat DestFormat, UBOOL ColoredMips = 0) = 0;
	virtual class UTexture* GetUTexture() = 0;

	// New contents only add to what was there, so it may change while earlier ones are still to be drawn.
	virtual UBOOL GrowsInPlace()								{ return 0; }
};

// A picture put together from smaller ones.
class ENGINE_API FCompositeTexture : public FBaseTexture
{
public:
	virtual INT GetNumChildren() = 0;
	virtual FTexture* GetChild(INT ChildIndex, INT* OutChildX, INT* OutChildY) = 0;
};

// Six pictures around a point.
class ENGINE_API FCubemap : public FBaseTexture
{
public:
	virtual FCubemap* GetCubemapInterface()						{ return this; }

	virtual class UCubemap* GetUCubemap()						{ return NULL; }
	virtual FTexture* GetFace(INT Face) = 0;
};

// A picture that the renderer draws. Its edges are not repeated.
class ENGINE_API FRenderTarget : public FBaseTexture
{
public:
	virtual FRenderTarget* GetRenderTargetInterface()			{ return this; }

	virtual INT GetFirstMip()									{ return 0; }
	virtual INT GetNumMips()									{ return 1; }
	virtual ETexClampMode GetUClamp()							{ return TC_Clamp; }
	virtual ETexClampMode GetVClamp()							{ return TC_Clamp; }
};

#endif
