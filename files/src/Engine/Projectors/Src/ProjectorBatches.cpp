// Draws what projectors and decals cover.
//
// Lumix Engine by Mikulas Florek and contributors (https://github.com/nem0/LumixEngine, MIT License)
// was used as closest reference implementation.
#include "Engine.h"
#include "ProjectorBatches.h"

FProjectorBatches GProjectorBatches;

namespace
{

const INT EnoughVertices	= 2048;		// Then another batch is begun.
const INT MostVertices		= 65535;	// The indices have 16 bits.

class FProjectedStream : public FVertexStream
{
public:
	explicit FProjectedStream(const TArray<FProjectedVertex>& InVertices) : Vertices(InVertices) {}

	INT GetRevision() override									{ return 1; }
	INT GetStride() override									{ return sizeof(FProjectedVertex); }
	INT GetSize() override										{ return Vertices.Num() * sizeof(FProjectedVertex); }
	INT GetComponents(FVertexComponent* Components) override
	{
		Components[0] = FVertexComponent(CT_Float3, FVF_Position);
		Components[1] = FVertexComponent(CT_Float3, FVF_Normal);
		Components[2] = FVertexComponent(CT_Color, FVF_Diffuse);
		Components[3] = FVertexComponent(CT_Float3, FVF_TexCoord0);
		Components[4] = FVertexComponent(CT_Float2, FVF_TexCoord1);
		return 5;
	}
	void GetStreamData(void* Dest) override						{ appMemcpy(Dest, &Vertices(0), GetSize()); }
	void GetRawStreamData(void** Dest, INT First) override		{ *Dest = (void*)&Vertices(First); }

private:
	const TArray<FProjectedVertex>& Vertices;
};

class FProjectedIndices : public FIndexBuffer
{
public:
	explicit FProjectedIndices(const TArray<_WORD>& InIndices) : Indices(InIndices) {}

	INT GetRevision() override									{ return 1; }
	INT GetSize() override										{ return Indices.Num() * sizeof(_WORD); }
	INT GetIndexSize() override									{ return sizeof(_WORD); }
	void GetContents(void* Data) override						{ appMemcpy(Data, &Indices(0), GetSize()); }

private:
	const TArray<_WORD>& Indices;
};

// In its last second a decal fades.
FLOAT GetLife(const FProjectorRenderInfo& Projection)
{
	return Projection.Expires == 0. ? 1.f : Clamp((FLOAT)(Projection.Expires - Projection.LastRenderTime), 0.f, 1.f);
}

FColor GetStrength(FLOAT Strength)
{
	const BYTE Part = Clamp(appFloor(Strength * 255.f), 0, 255);
	return FColor(Part, Part, Part, Part);
}

}

FProjectorBatches::FOwn::FOwn() : OuterFirst(GProjectorBatches.First)
{
	GProjectorBatches.First = GProjectorBatches.NumBatches;
}

FProjectorBatches::FOwn::~FOwn()
{
	GProjectorBatches.NumBatches = GProjectorBatches.First;
	GProjectorBatches.First = OuterFirst;
}

FProjectorBatch& FProjectorBatches::Find(const FProjectorRenderInfo& Projection, UMaterial* BaseMaterial, UBOOL TwoSided, INT NumVertices)
{
	for (INT Index = NumBatches - 1; Index >= First; --Index)
	{
		FProjectorBatch& Batch = Batches(Index);
		if (Batch.Picture == Projection.Material && Batch.BaseMaterial == BaseMaterial && Batch.BaseBlending == Projection.MaterialBlendingOp
			&& Batch.FrameBlending == Projection.FrameBufferBlendingOp && Batch.TwoSided == TwoSided
			&& Batch.Vertices.Num() < EnoughVertices && Batch.Vertices.Num() + NumVertices <= MostVertices)
			return Batch;
	}

	if (NumBatches == Batches.Num())
		Batches.AddZeroed();
	FProjectorBatch& Batch = Batches(NumBatches++);
	Batch.Picture = Projection.Material;
	Batch.BaseMaterial = BaseMaterial;
	Batch.BaseBlending = Projection.MaterialBlendingOp;
	Batch.FrameBlending = Projection.FrameBufferBlendingOp;
	Batch.TwoSided = TwoSided;
	Batch.NumPieces = 0;
	Batch.Vertices.Reset();
	Batch.Indices.Reset();
	return Batch;
}

void FProjectorBatches::Add(const FStaticProjectorInfo& Covered)
{
	const INT Num = Covered.Vertices.Num();
	if (!Num || Num > MostVertices || !Covered.Indices.Num())
		return;
	const FProjectorRenderInfo& Projection = *Covered.RenderInfo;
	FProjectorBatch& Batch = Find(Projection, Covered.BaseMaterial, Covered.TwoSided, Num);
	const FLOAT Life = GetLife(Projection);
	const UBOOL Widens = Projection.ProjectorFlags & PRF_Projected;

	const INT FirstVertex = Batch.Vertices.Add(Num);
	for (INT Index = 0; Index < Num; ++Index)
	{
		const FStaticProjectorVertex& From = Covered.Vertices(Index);
		FProjectedVertex& To = Batch.Vertices(FirstVertex + Index);
		To.Position = From.WorldPosition;
		To.Normal = From.Normal;
		To.Strength = GetStrength(From.Attenuation * Life);
		To.Place = From.ProjectedPosition;
		if (!Widens)
			To.Place.Z = 1.f;
		To.U = Covered.BaseMaterial ? Covered.BaseUVs(Index).U : 0.f;
		To.V = Covered.BaseMaterial ? Covered.BaseUVs(Index).V : 0.f;
	}
	const INT FirstIndex = Batch.Indices.Add(Covered.Indices.Num());
	for (INT Index = 0; Index < Covered.Indices.Num(); ++Index)
		Batch.Indices(FirstIndex + Index) = FirstVertex + Covered.Indices(Index);
	++Batch.NumPieces;
}

void FProjectorBatches::Add(const FProjectorRenderInfo& Projection, UMaterial* BaseMaterial, UBOOL TwoSided, const FPoly& Piece,
	const FVector& Base, const FVector& AxisU, const FVector& AxisV)
{
	if (Piece.NumVertices < 3)
		return;
	FProjectorBatch& Batch = Find(Projection, BaseMaterial, TwoSided, Piece.NumVertices);
	const AProjector* const Projector = Projection.Projector;
	const FVector Direction = Projector->Rotation.Vector();
	FLOAT Whole = GetLife(Projection);
	if (!(Projection.ProjectorFlags & PRF_ProjectOnBackfaces))
		Whole *= Max(Piece.Normal | -Direction, 0.f);

	const INT FirstVertex = Batch.Vertices.Add(Piece.NumVertices);
	for (INT Index = 0; Index < Piece.NumVertices; ++Index)
	{
		FProjectedVertex& To = Batch.Vertices(FirstVertex + Index);
		To.Position = Piece.Vertex[Piece.NumVertices - 1 - Index];
		To.Normal = Piece.Normal;
		To.Place = Projection.Matrix.TransformFVector(To.Position);
		if (!(Projection.ProjectorFlags & PRF_Projected))
			To.Place.Z = 1.f;
		FLOAT Strength = Whole;
		if (Projection.ProjectorFlags & PRF_Gradient)
			Strength *= Clamp(1.f - ((To.Position - Projector->Location) | Direction) / Projector->MaxTraceDistance, 0.f, 1.f);
		To.Strength = GetStrength(Strength);
		To.U = (To.Position - Base) | AxisU;
		To.V = (To.Position - Base) | AxisV;
		if (Index >= 2)
			for (INT Corner : {0, Index - 1, Index})
				Batch.Indices.AddItem(FirstVertex + Corner);
	}
	++Batch.NumPieces;
}

void FProjectorBatches::Draw(FRenderInterface* RI, UBOOL HitTesting)
{
	guard(FProjectorBatches::Draw);
	if (NumBatches > First && !HitTesting)
	{
		FUNC_CLOCK(Projectors, GStats.DWORDStats(GEngineStats.STATS_Projector_RenderCycles));
		DECLARE_STATIC_UOBJECT(UProjectorMaterial, Material, {});
		Material->bStaticProjector = 1;

		RI->PushState();
		RI->SetTransform(TT_LocalToWorld, FMatrix::Identity);
		RI->EnableLighting(0, 1, 0, NULL, 0);
		RI->SetZBias(1);
		// The stencil decides nothing here, and stays as it is.
		RI->SetStencilOp(CF_Always, 1, 0xff, SO_Keep, SO_Keep, SO_Keep, 0xff);
		for (INT Index = NumBatches - 1; Index >= First; --Index)
		{
			Material->Projected = Batches(Index).Picture;
			Material->BaseMaterial = Batches(Index).BaseMaterial;
			Material->BaseMaterialBlending = Batches(Index).BaseBlending;
			Material->FrameBufferBlending = Batches(Index).FrameBlending;
			Material->bTwoSided = Batches(Index).TwoSided;
			RI->SetMaterial(Material);

			// A picture may have been drawn for it just now, with batches of its own.
			const FProjectorBatch& Batch = Batches(Index);
			FProjectedStream Stream(Batch.Vertices);
			FProjectedIndices Indices(Batch.Indices);
			const INT BaseVertex = RI->SetDynamicStream(VS_FixedFunction, &Stream);
			const INT BaseIndex = RI->SetDynamicIndexBuffer(&Indices, BaseVertex);
			RI->DrawPrimitive(PT_TriangleList, BaseIndex, Batch.Indices.Num() / 3, 0, Batch.Vertices.Num() - 1);
			STAT_INC_BY(GStats.DWORDStats(GEngineStats.STATS_Projector_Projectors), Batch.NumPieces);
			STAT_INC_BY(GStats.DWORDStats(GEngineStats.STATS_Projector_Triangles), Batch.Indices.Num() / 3);
		}
		Material->Projected = Material->BaseMaterial = NULL;		// They may leave with the map.
		RI->ResetStencilOp();
		RI->PopState();
	}
	NumBatches = First;
	unguard;
}
