// What the emitters need to draw their particles.
#pragma once

namespace Particles
{

// Vertices or indices that are written when the video card takes them.
template<class TVertex, class TFill> class TVertexSource : public FVertexStream
{
public:
	TVertexSource(INT InCount, TFill InFill) : Count(InCount), Fill(InFill)	{}

	virtual INT GetRevision()							{ return 1; }
	virtual INT GetStride()								{ return sizeof(TVertex); }
	virtual INT GetSize()								{ return Count * sizeof(TVertex); }
	virtual INT GetComponents(FVertexComponent* Out)	{ return TVertex::GetComponents(Out); }
	virtual void GetStreamData(void* Target)			{ Fill((TVertex*)Target); }
	virtual void GetRawStreamData(void** Target, INT)	{ *Target = NULL; }

private:
	INT		Count;
	TFill	Fill;
};
template<class TVertex, class TFill> TVertexSource<TVertex, TFill> VertexSource(INT Count, TFill Fill)
{
	return TVertexSource<TVertex, TFill>(Count, Fill);
}

template<class TFill> class TIndexSource : public FIndexBuffer
{
public:
	TIndexSource(INT InCount, TFill InFill) : Count(InCount), Fill(InFill)	{}

	virtual INT GetRevision()							{ return 1; }
	virtual INT GetIndexSize()							{ return sizeof(_WORD); }
	virtual INT GetSize()								{ return Count * sizeof(_WORD); }
	virtual void GetContents(void* Target)				{ Fill((_WORD*)Target); }

private:
	INT		Count;
	TFill	Fill;
};

// Two triangles between two pairs of vertices.
inline _WORD* AddQuad(_WORD* Target, INT First)
{
	for (INT Corner : { 0, 1, 2, 2, 1, 3 })
		*Target++ = First + Corner;
	return Target;
}

INT CountActive(const UParticleEmitter& Emitter);

// The pivot of the actor and of the one that carries it.
FVector GetPivot(const AActor& Owner);

// For particles that are relative to their actor or not.
FMatrix GetLocalToWorld(const UParticleEmitter& Emitter, const FRotator& Rotation);

struct FLook
{
	UMaterial*	Material;
	UBOOL		BlendSubdivisions	= 0;
	UBOOL		TwoSided			= 1;
	UBOOL		GlobalColor			= 0;		// The colour comes from the interface and not from the vertices.
};
INT SetMaterial(const UParticleEmitter& Emitter, const FLook& Look, FLevelSceneNode* SceneNode, FRenderInterface* RI);

// Those styles take the opacity from alpha, the others from the colour.
inline UBOOL UsesAlpha(BYTE DrawStyle)
{
	return DrawStyle == PTDS_AlphaBlend || DrawStyle == PTDS_Modulated || DrawStyle == PTDS_AlphaModulate_MightNotFogCorrectly;
}

}

// Lines and bands.
struct FParticleStripVertex
{
	FVector	Position;
	FColor	Color;
	FLOAT	U, V;

	void Set(const FVector& InPosition, const FColor& InColor, FLOAT InU, FLOAT InV)
	{
		Position = InPosition;
		Color = InColor;
		U = InU;
		V = InV;
	}
	static INT GetComponents(FVertexComponent* Out)
	{
		Out[0] = FVertexComponent(CT_Float3, FVF_Position);
		Out[1] = FVertexComponent(CT_Color, FVF_Diffuse);
		Out[2] = FVertexComponent(CT_Float2, FVF_TexCoord0);
		return 3;
	}
};
