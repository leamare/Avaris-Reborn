// What a renderer keeps on the video card: textures, streams of vertices, and indices. The engine owns the content,
// the renderer notes in each object under which number it has a copy.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#ifndef AVARIS_RENDERRESOURCE_H
#define AVARIS_RENDERRESOURCE_H

#include "Color.h"

// The number of a resource that no renderer has.
#define INVALID_CACHEID	65535

// Each kind has numbers of its own.
enum ECacheHint
{
	CH_Texture,
	CH_VertexBuffer,
	CH_IndexBuffer
};

class ENGINE_API FRenderResource
{
public:
	// The renderer with the copy.
	class URenderDevice*	CacheDevice;

	explicit FRenderResource(ECacheHint InKind) : CacheDevice(NULL), Kind(InKind), CacheId(INVALID_CACHEID) {}
	virtual ~FRenderResource()									{ Flush(); }

	// The copy on the video card belongs to one object only.
	FRenderResource(const FRenderResource& Other) : CacheDevice(NULL), Kind(Other.Kind), CacheId(INVALID_CACHEID) {}
	FRenderResource& operator=(const FRenderResource&)			{ Flush(); return *this; }

	// Rises when the content changes.
	virtual INT GetRevision() = 0;

	_WORD GetCacheId() const									{ return CacheId; }
	void SetCacheId(_WORD NewCacheId, URenderDevice* NewDevice)	{ CacheId = NewCacheId; CacheDevice = NewDevice; }

	// The renderer throws its copy away.
	void Flush();

private:
	const ECacheHint		Kind;
	_WORD					CacheId;
};

/*-----------------------------------------------------------------------------
	Vertices.
-----------------------------------------------------------------------------*/

enum EComponentType
{
	CT_Float4,
	CT_Float3,
	CT_Float2,
	CT_Float1,
	CT_Color,
	CT_RGBA4,
	// A direction in 11, 11 and 10 bits.
	CT_NormPacked3,
	// 16 bits each, for -1 to 1.
	CT_NormShort1,
	CT_NormShort2,
	CT_NormShort3,
	CT_NormShort4,
	// 16 bits each, whole numbers.
	CT_Short1,
	CT_Short2,
	CT_Short3,
	CT_Short4,
	// 8 bits each, for 0 to 1.
	CT_PByte1,
	CT_PByte2,
	CT_PByte3,
	CT_PByte4
};

// What a component is for.
enum EFixedVertexFunction
{
	FVF_Position,
	FVF_Normal,
	FVF_Diffuse,
	FVF_Specular,
	FVF_TexCoord0,
	FVF_TexCoord1,
	FVF_TexCoord2,
	FVF_TexCoord3,
	FVF_TexCoord4,
	FVF_TexCoord5,
	FVF_TexCoord6,
	FVF_TexCoord7,
	FVF_BoneIndices,
	FVF_BlendWeights
};

struct FVertexComponent
{
	EComponentType			Type;
	EFixedVertexFunction	Function;

	FVertexComponent() {}
	FVertexComponent(EComponentType InType, EFixedVertexFunction InFunction) : Type(InType), Function(InFunction) {}
};

enum { MAX_VERTEX_COMPONENTS = 8 };

class ENGINE_API FVertexStream : public FRenderResource
{
public:
	// The vertices of a package of the Xbox disc may be in a file beside it, see UnXboxData.h. Only used while loading.
	BYTE					bInXPR;

	FVertexStream() : FRenderResource(CH_VertexBuffer), bInXPR(0) {}

	// In bytes.
	virtual INT GetStride() = 0;
	virtual INT GetSize() = 0;

	// Fills in at most MAX_VERTEX_COMPONENTS and returns their number. They follow each other without gaps.
	virtual INT GetComponents(FVertexComponent* Components) = 0;

	// All vertices, and where they are if there is no need to copy them.
	virtual void GetStreamData(void* Dest) = 0;
	virtual void GetRawStreamData(void** Dest, INT FirstVertex) = 0;
};

class ENGINE_API FIndexBuffer : public FRenderResource
{
public:
	FIndexBuffer() : FRenderResource(CH_IndexBuffer) {}

	// In bytes.
	virtual INT GetSize() = 0;
	virtual INT GetIndexSize() = 0;
	virtual void GetContents(void* Data) = 0;
};

#endif
