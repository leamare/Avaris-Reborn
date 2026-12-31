// What projectors and decals cover is not drawn at once. It is gathered here, everything with the same picture
// together, and drawn on top of the surfaces when they are finished.
//
// Lumix Engine by Mikulas Florek and contributors (https://github.com/nem0/LumixEngine, MIT License)
// was used as closest reference implementation.
#ifndef AVARIS_PROJECTORBATCHES_H
#define AVARIS_PROJECTORBATCHES_H

struct FProjectedVertex
{
	FVector	Position, Normal;
	FColor	Strength;
	FVector	Place;			// in the picture, still to be divided by Z
	FLOAT	U, V;			// in the material below, if that has holes
};

struct FProjectorBatch
{
	UMaterial*					Picture;
	UMaterial*					BaseMaterial;
	BYTE						BaseBlending, FrameBlending;
	UBOOL						TwoSided;
	INT							NumPieces;
	TArray<FProjectedVertex>	Vertices;
	TArray<_WORD>				Indices;
};

class ENGINE_API FProjectorBatches
{
public:
	// The triangles that a projector has found when it was attached.
	void Add(const FStaticProjectorInfo& Covered);
	// A flat piece of a wall under a projector that moves. U and V tell how the material below lies on the wall.
	void Add(const FProjectorRenderInfo& Projection, UMaterial* BaseMaterial, UBOOL TwoSided, const FPoly& Piece,
		const FVector& Base, const FVector& AxisU, const FVector& AxisV);

	void Draw(FRenderInterface* RI, UBOOL HitTesting);

	// A picture inside of another one, as of a mirror, gathers for itself. What it has not drawn is forgotten.
	class ENGINE_API FOwn
	{
	public:
		FOwn();
		~FOwn();
	private:
		const INT	OuterFirst;
	};

private:
	TArray<FProjectorBatch>	Batches;
	INT						First, NumBatches;		// Those behind are kept for their memory.

	FProjectorBatch& Find(const FProjectorRenderInfo& Projection, UMaterial* BaseMaterial, UBOOL TwoSided, INT NumVertices);
};

extern ENGINE_API FProjectorBatches GProjectorBatches;

#endif
