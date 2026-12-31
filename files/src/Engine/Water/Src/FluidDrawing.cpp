// The picture of a fluid surface.
//
// WebGL Water by Evan Wallace (https://github.com/evanw/webgl-water, MIT License)
// was used as closest reference implementation.
#include "Engine.h"

namespace
{

struct FFluidVertex
{
	FVector	Position, Normal;
	FColor	Color;
	FLOAT	U, V;
};

class FFluidVertices : public FVertexStream
{
public:
	explicit FFluidVertices(const AFluidSurfaceInfo* InFluid) : Fluid(InFluid)	{}

	virtual INT GetRevision()										{ return 0; }
	virtual INT GetStride()											{ return sizeof(FFluidVertex); }
	virtual INT GetSize()											{ return Fluid->FluidXSize * Fluid->FluidYSize * sizeof(FFluidVertex); }
	virtual void GetStreamData(void* Dest)							{ Fluid->FillVertexBuffer(Dest); }
	virtual void GetRawStreamData(void** Dest, INT FirstVertex)		{ *Dest = NULL; }
	virtual INT GetComponents(FVertexComponent* Components)
	{
		static const FVertexComponent Layout[] =
		{
			{ CT_Float3, FVF_Position }, { CT_Float3, FVF_Normal }, { CT_Color, FVF_Diffuse }, { CT_Float2, FVF_TexCoord0 }
		};
		for (INT Index = 0; Index < ARRAY_COUNT(Layout); ++Index)
			Components[Index] = Layout[Index];
		return ARRAY_COUNT(Layout);
	}

private:
	const AFluidSurfaceInfo* Fluid;
};

INT NumTriangles(const AFluidSurfaceInfo* Fluid)
{
	return 2 * (Fluid->FluidXSize - 1) * (Fluid->FluidYSize - 1);
}

class FFluidIndices : public FIndexBuffer
{
public:
	explicit FFluidIndices(const AFluidSurfaceInfo* InFluid) : Fluid(InFluid)	{}

	virtual INT GetRevision()			{ return 1; }
	virtual INT GetIndexSize()			{ return sizeof(_WORD); }
	virtual INT GetSize()				{ return 3 * NumTriangles(Fluid) * sizeof(_WORD); }
	virtual void GetContents(void* Data){ Fluid->FillIndexBuffer(Data); }

private:
	const AFluidSurfaceInfo* Fluid;
};

}

void AFluidSurfaceInfo::FillVertexBuffer(void* Dest) const
{
	guard(AFluidSurfaceInfo::FillVertexBuffer);
	FUNC_CLOCK(FillVertices, GStats.DWORDStats(GEngineStats.STATS_Fluid_VertexGenCycles));

	// The game has always shown the heights of one step before.
	const FLOAT* Heights = &(LatestVerts ? Verts1 : Verts0)(0);
	const UBOOL bHexagonal = FluidGridType == FGT_Hexagonal;
	const FLOAT Row = RowStep(), Across = FluidGridSpacing;
	const FLOAT PerColumn = UTiles / (FluidXSize - (bHexagonal ? 0.5f : 1.f)), PerRow = VTiles / (FluidYSize - 1);

	FFluidVertex* Vertex = (FFluidVertex*)Dest;
	for (INT Y = 0; Y < FluidYSize; ++Y)
		for (INT X = 0; X < FluidXSize; ++X, ++Vertex)
		{
			const FLOAT Column = X + RowShift(Y);
			Vertex->Position = FluidOrigin + FVector(Column * Across, Y * Row, 0.f);
			Vertex->Normal = FVector(0.f, 0.f, 1.f);
			Vertex->Color = FluidColor;
			Vertex->Color.A = 0;
			Vertex->U = UOffset + PerColumn * Column;
			Vertex->V = VOffset + PerRow * Y;
			if (!IsInside(X, Y))
				continue;

			const FLOAT* Height = Heights + PointIndex(X, Y);
			Vertex->Position.Z += *Height * FluidHeightScale;
			Vertex->Color.A = VertAlpha(PointIndex(X, Y));

			// The slope from the neighbours on both sides. The renderers bring it to the length of one.
			const FLOAT* Above = Height + FluidXSize;
			const FLOAT* Below = Height - FluidXSize;
			if (bHexagonal)
			{
				const INT Left = (Y & 1) ? 0 : -1, Right = Left + 1;
				Vertex->Normal.X = FluidHeightScale * Row * (2.f * (Height[-1] - Height[1]) + Above[Left] - Above[Right] + Below[Left] - Below[Right]);
				Vertex->Normal.Y = FluidHeightScale * 1.5f * Across * (Below[Left] + Below[Right] - Above[Left] - Above[Right]);
				Vertex->Normal.Z = 4.f * Row * Across;
			}
			else
			{
				Vertex->Normal.X = FluidHeightScale * 2.f * Across * (Height[-1] - Height[1]);
				Vertex->Normal.Y = FluidHeightScale * 2.f * Across * (*Below - *Above);
				Vertex->Normal.Z = -4.f * Square(Across);	// Downwards: the water of the game was painted with it.
			}
		}

	unguard;
}

void AFluidSurfaceInfo::FillIndexBuffer(void* Dest) const
{
	_WORD* Index = (_WORD*)Dest;
	for (INT Y = 0; Y < FluidYSize - 1; ++Y)
	{
		// In the rows that are not moved the short diagonal goes the other way.
		const UBOOL bOther = FluidGridType == FGT_Hexagonal && !(Y & 1);
		for (INT X = 0; X < FluidXSize - 1; ++X)
		{
			const _WORD Near = PointIndex(X, Y), NearRight = Near + 1, Far = Near + FluidXSize, FarRight = Far + 1;
			*Index++ = Near;
			*Index++ = bOther ? Far : FarRight;
			*Index++ = NearRight;
			*Index++ = bOther ? Far : Near;
			*Index++ = bOther ? FarRight : Far;
			*Index++ = bOther ? NearRight : FarRight;
		}
	}
}

void AFluidSurfaceInfo::Render(FDynamicActor* Actor, FLevelSceneNode* SceneNode, TList<FDynamicLight*>* Lights, FRenderInterface* RI)
{
	guard(AFluidSurfaceInfo::Render);

	// Some water is not shown to a camera below it.
	if (bUseNoRenderZ && SceneNode->CameraToWorld.TransformFVector(FVector(0.f, 0.f, 0.f)).Z < NoRenderZ)
		return;

	FUNC_CLOCK(Draw, GStats.DWORDStats(GEngineStats.STATS_Fluid_RenderCycles));
	const UViewport* Viewport = SceneNode->Viewport;
	if (FluidXSize > 1 && FluidYSize > 1 && Verts0.Num())
	{
		RI->PushState();
		RI->SetTransform(TT_LocalToWorld, LocalToWorld());

		if (GetAmbientLightingActor()->bUnlit || !SceneNode->Viewport->IsLit())
			RI->EnableLighting(0, 0);
		else
		{
			const FVector Extent = FluidBoundingBox.GetExtent();
			RI->EnableLighting(1, 1, 1, NULL, Viewport->Actor->RendMap == REN_LightingOnly, FSphere(FVector(0.f, 0.f, 0.f), Max(Extent.X, Extent.Y)));
			for (INT Index = 0; Lights; Lights = Lights->Next)
				RI->SetLight(Index++, Lights->Element);
		}

		if (SceneNode->Viewport->IsWire())
		{
			DECLARE_STATIC_UOBJECT(UShader, FluidWireframe, { FluidWireframe->Wireframe = 1; });
			RI->SetMaterial(FluidWireframe);
		}
		else
			RI->SetMaterial(Skins.Num() ? Skins(0) : NULL);

		FFluidVertices Vertices(this);
		FFluidIndices Triangles(this);
		const INT FirstVertex = RI->SetDynamicStream(0, &Vertices);
		const INT FirstIndex = RI->SetDynamicIndexBuffer(&Triangles, FirstVertex);
		RI->DrawPrimitive(PT_TriangleList, FirstIndex, NumTriangles(this), 0, FluidXSize * FluidYSize - 1);
		RI->PopState();
	}

	if (bShowBoundingBox)
		FLineBatcher(RI).DrawBox(FluidBoundingBox.TransformBy(LocalToWorld()), FColor(255, 255, 255));

	unguard;
}
