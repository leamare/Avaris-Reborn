// Simple contents for the video card: lists of indices and colours, a single colour, a picture to draw to.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#ifndef AVARIS_RENDERBUFFERS_H
#define AVARIS_RENDERBUFFERS_H

#include "TextureSource.h"

class ENGINE_API FRawIndexBuffer : public FIndexBuffer
{
public:
	TArray<_WORD>	Indices;
	INT				Revision;

	FRawIndexBuffer() : Revision(0) {}

	// Puts triangles into an order that is quicker to draw, see MeshIndices.cpp. Returns their number.
	virtual INT Stripify(UBOOL bCacheOptimize, UBOOL bTriStrip);

	virtual INT GetRevision()									{ return Revision; }
	virtual INT GetSize()										{ return Indices.Num() * sizeof(_WORD); }
	virtual INT GetIndexSize()									{ return sizeof(_WORD); }
	virtual void GetContents(void* Data)						{ appMemcpy(Data, Indices.GetData(), GetSize()); }

	friend FArchive& operator<<(FArchive& Ar, FRawIndexBuffer& Buffer)
	{
		return Ar << Buffer.Indices << Buffer.Revision;
	}
};

// A colour for each vertex.
class ENGINE_API FRawColorStream : public FVertexStream
{
public:
	TArray<FColor>	Colors;
	INT				Revision;

	FRawColorStream() : Revision(0) {}

	virtual INT GetRevision()									{ return Revision; }
	virtual INT GetStride()										{ return sizeof(FColor); }
	virtual INT GetSize()										{ return Colors.Num() * sizeof(FColor); }
	virtual INT GetComponents(FVertexComponent* Components);
	virtual void GetStreamData(void* Dest)						{ appMemcpy(Dest, Colors.GetData(), GetSize()); }
	virtual void GetRawStreamData(void** Dest, INT FirstVertex)	{ *Dest = Colors.GetData() + FirstVertex; }

	friend ENGINE_API FArchive& operator<<(FArchive& Ar, FRawColorStream& Stream);
};

// A texture of a single pixel.
class ENGINE_API FSolidColorTexture : public FTexture
{
public:
	FColor			Color;

	explicit FSolidColorTexture(FColor InColor) : Color(InColor) {}

	virtual INT GetRevision()									{ return 1; }
	virtual INT GetWidth()										{ return 1; }
	virtual INT GetHeight()										{ return 1; }
	virtual INT GetFirstMip()									{ return 0; }
	virtual INT GetNumMips()									{ return 1; }
	virtual ETextureFormat GetFormat()							{ return TEXF_RGBA8; }
	virtual ETexClampMode GetUClamp()							{ return TC_Wrap; }
	virtual ETexClampMode GetVClamp()							{ return TC_Wrap; }

	virtual void* GetRawTextureData(INT MipIndex)				{ return &Color; }
	virtual void UnloadRawTextureData(INT MipIndex) {}
	virtual void GetTextureData(INT MipIndex, void* Dest, INT DestStride, ETextureFormat DestFormat, UBOOL ColoredMips = 0);
	virtual UTexture* GetUTexture()								{ return NULL; }
};

// A picture that is drawn first and used in another one after that.
class ENGINE_API FAuxRenderTarget : public FRenderTarget
{
public:
	INT				Width, Height;
	ETextureFormat	Format;
	// To be raised to get a new one.
	INT				Revision;

	FAuxRenderTarget(INT InWidth, INT InHeight, ETextureFormat InFormat) : Width(InWidth), Height(InHeight), Format(InFormat), Revision(1) {}

	virtual INT GetRevision()									{ return Revision; }
	virtual INT GetWidth()										{ return Width; }
	virtual INT GetHeight()										{ return Height; }
	virtual ETextureFormat GetFormat()							{ return Format; }
};

// A place on the video card for vertices that are computed for each frame. Free ones are used again, those that
// nothing needs for a while are given up. The stream is bound to it until the end of the frame.
ENGINE_API FVertexStream* GetVertexPool(FVertexStream* Client);
void UpdateVertexPools();

// How well the triangles are ordered for a video card.
ENGINE_API void CalculateVertexCacheHits(UBOOL bIsTriStrip, DWORD dwVertexSize, _WORD* pIndices, DWORD dwNumIndices,
	DWORD* pdwNumDegenTris, DWORD* pdwNumCacheMisses, DWORD* pdwNumPagesCrossed);

// Without content, but the scripts name them.
class ENGINE_API UVertexBuffer : public UObject
{
	DECLARE_CLASS(UVertexBuffer,UObject,0,Engine)
	UVertexBuffer() {}
};

class ENGINE_API UIndexBuffer : public UObject
{
	DECLARE_CLASS(UIndexBuffer,UObject,0,Engine)
	UIndexBuffer() {}
};

#endif
