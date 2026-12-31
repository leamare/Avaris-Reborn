// The sectors of a terrain: their vertices, and which triangles are drawn in which pass.
//
// OpenUT2k4 by GloriousEggroll and contributors (https://github.com/GloriousEggroll/OpenUT2k4, MIT License)
// was used as closest reference implementation.
#include "Engine.h"

IMPLEMENT_CLASS(UTerrainSector);
IMPLEMENT_CLASS(UTerrainSectorBlock);

namespace
{

// The passes in the packages of the console. They are read past.
struct FConsolePass
{
	INT				Combination, NumTriangles, NumIndices;
	DWORD			MinIndex, MaxIndex;
	TArray<_WORD>	Indices;

	friend FArchive& operator<<(FArchive& Ar, FConsolePass& Pass)
	{
		return Ar << Pass.Combination << Pass.Indices << Pass.NumTriangles << Pass.NumIndices << Pass.MinIndex << Pass.MaxIndex;
	}
};

UBOOL HasLayer(const ATerrainInfo* Info, INT Layer)
{
	return Layer < ATerrainInfo::MAX_LAYERS && Info->Layers[Layer].AlphaMap && Info->Layers[Layer].Texture;
}

// Layers that can share a pass with others.
UBOOL IsSimpleLayer(const ATerrainInfo* Info, INT Layer)
{
	const UTexture* Texture = Cast<UTexture>(Info->Layers[Layer].Texture);
	return Texture && !Info->Layers[Layer].Texture->IsTransparent();
}

}

/*-----------------------------------------------------------------------------
	Vertices and blocks.
-----------------------------------------------------------------------------*/

INT FTerrainVertexStream::GetComponents(FVertexComponent* Components)
{
	static const FVertexComponent Layout[] =
	{
		{CT_Float3, FVF_Position}, {CT_Float3, FVF_Normal}, {CT_Color, FVF_Diffuse}, {CT_Float2, FVF_TexCoord0}
	};
	for (INT Index = 0; Index < ARRAY_COUNT(Layout); ++Index)
		Components[Index] = Layout[Index];
	return ARRAY_COUNT(Layout);
}

UTerrainSectorBlock::UTerrainSectorBlock(ATerrainInfo* InTerrainInfo, INT InOffsetX, INT InOffsetY, INT InSizeX, INT InSizeY)
:	TerrainInfo(InTerrainInfo)
,	OffsetX(InOffsetX)
,	OffsetY(InOffsetY)
,	SizeX(InSizeX)
,	SizeY(InSizeY)
{}

void UTerrainSectorBlock::Serialize(FArchive& Ar)
{
	guard(UTerrainSectorBlock::Serialize);
	Super::Serialize(Ar);

	const UBOOL bXbox = IsXboxPackage(Ar);
	if (!bXbox && (Ar.IsLoading() || Ar.IsSaving()))
		return;
	Ar << OffsetX << OffsetY << SizeX << SizeY;
	if (bXbox)
	{
		FMatrix ToWorld;
		INT Revision = 0;
		Ar << ToWorld << Sectors << TerrainInfo << XboxVertices << Revision;
	}
	else
	{
		Ar << Sectors << TerrainInfo << VertexStream;
	}
	unguard;
}

UTerrainSector::UTerrainSector(ATerrainInfo* InInfo, INT InOffsetX, INT InOffsetY, INT InQuadsX, INT InQuadsY)
:	Info(InInfo)
,	OffsetX(InOffsetX)
,	OffsetY(InOffsetY)
,	QuadsX(InQuadsX)
,	QuadsY(InQuadsY)
,	Block(NULL)
{}

void UTerrainSector::Serialize(FArchive& Ar)
{
	guard(UTerrainSector::Serialize);
	Super::Serialize(Ar);

	Ar << Info << QuadsX << QuadsY << OffsetX << OffsetY << BoundingBox << LightInfos;
	if (IsXboxPackage(Ar))
	{
		TArray<FConsolePass> Passes;
		INT BlockIndex = 0;
		_WORD VertexOffset = 0;
		Ar << Passes << BlockIndex << VertexOffset;
	}
	else if (!Ar.IsLoading() && !Ar.IsSaving())
	{
		Ar << Projectors << RenderPasses << Block;
	}
	unguard;
}

void UTerrainSector::Destroy()
{
	guard(UTerrainSector::Destroy);
	while (Projectors.Num())
	{
		FStaticProjectorInfo* Surface = Projectors.Pop();
		Surface->RenderInfo->RemoveReference();
		Surface->RemoveRef();
	}
	Super::Destroy();
	unguard;
}

void UTerrainSector::UpdateVertices()
{
	guard(UTerrainSector::UpdateVertices);
	if (!Block)
	{
		Block = Info->GetSectorBlock(OffsetX, OffsetY);
		Block->Sectors.AddItem(this);
		FirstVertex = Block->VertexStream.Vertices.AddZeroed(NumVertices());
	}

	BoundingBox.Init();
	for (INT Y = 0; Y <= QuadsY; ++Y)
	{
		for (INT X = 0; X <= QuadsX; ++X)
		{
			const INT Global = GetGlobalVertex(X, Y);
			FTerrainVertex& Vertex = GetVertex(X, Y);
			Vertex.Position = Info->Vertices(Global);
			Vertex.Normal = Info->GetVertexNormal(OffsetX + X, OffsetY + Y);
			Vertex.Color = Info->VertexColors(Global);
			Vertex.U = (OffsetX + X + 0.5f) / Info->HeightmapX;
			Vertex.V = (OffsetY + Y + 0.5f) / Info->HeightmapY;
			BoundingBox += Vertex.Position;
		}
	}
	Block->VertexStream.Revision++;

	const FVector& First = GetVertex(0, 0).Position;
	Location = First + (GetVertex(0, QuadsY).Position - First) / 2.f + (GetVertex(QuadsX, 0).Position - First) / 2.f;
	Radius = FDist(Location, First);
	unguard;
}

/*-----------------------------------------------------------------------------
	Triangles.
-----------------------------------------------------------------------------*/

const BYTE* UTerrainSector::GetTriangle(INT X, INT Y, INT Triangle) const
{
	return TerrainQuad::Drawn[Info->GetEdgeTurnBitmap(OffsetX + X, OffsetY + Y)][Triangle];
}

UBOOL UTerrainSector::IsQuadVisible(INT X, INT Y) const
{
	return Info->GetQuadVisibilityBitmap(OffsetX + X, OffsetY + Y);
}

void UTerrainSector::AddTriangle(FTerrainTriangles& Triangles, INT X, INT Y, INT Triangle) const
{
	const BYTE* Corner = GetTriangle(X, Y, Triangle);
	Triangles.Add(GetCornerIndex(X, Y, Corner[0]), GetCornerIndex(X, Y, Corner[1]), GetCornerIndex(X, Y, Corner[2]));
}

void UTerrainSector::GetAllTriangles(FTerrainTriangles& Triangles) const
{
	for (INT Y = 0; Y < QuadsY; ++Y)
		for (INT X = 0; X < QuadsX; ++X)
			for (INT Triangle = 0; Triangle < 2 && IsQuadVisible(X, Y); ++Triangle)
				AddTriangle(Triangles, X, Y, Triangle);
}

void UTerrainSector::GenerateTriangles()
{
	guard(UTerrainSector::GenerateTriangles);
	TArray<INT> Layers;
	FindLayers(Layers);
	MakePasses(Layers);

	// The first pass has to cover the ground.
	if (RenderPasses.Num())
		GetAllTriangles(RenderPasses(0).Triangles);
	for (INT Pass = 1; Pass < RenderPasses.Num(); ++Pass)
		for (INT Y = 0; Y < QuadsY; ++Y)
			for (INT X = 0; X < QuadsX; ++X)
				for (INT Triangle = 0; Triangle < 2 && IsQuadVisible(X, Y); ++Triangle)
					if (PassNeedsTriangle(Pass, X, Y, Triangle))
						AddTriangle(RenderPasses(Pass).Triangles, X, Y, Triangle);

	for (INT Pass = RenderPasses.Num() - 1; Pass >= 0; --Pass)
		if (!RenderPasses(Pass).Triangles.Num())
			RenderPasses.Remove(Pass);
	RenderPasses.Shrink();
	unguard;
}

// The layers that are to be seen somewhere on the sector.
void UTerrainSector::FindLayers(TArray<INT>& Layers) const
{
	for (INT Layer = 0; HasLayer(Info, Layer); ++Layer)
	{
		UBOOL bHidden = IsSectorAll(Layer, 0);
		for (INT Upper = Layer + 1; !bHidden && HasLayer(Info, Upper); ++Upper)
			bHidden = !Info->Layers[Upper].Texture->IsTransparent() && IsSectorAll(Upper, 255);
		if (!bHidden)
			Layers.AddItem(Layer);
	}
}

// Simple layers share passes up to the first one that is not simple. That one and all above are blended one by one.
void UTerrainSector::MakePasses(const TArray<INT>& Layers)
{
	URenderDevice* Device = Info->XLevel->Engine->GRenDev;
	const INT MaxLayers = Device ? Max(Device->GetRenderCaps()->MaxSimultaneousTerrainLayers, 1) : 1;
	UBOOL bBlend = GIsEditor || (Device && Device->IsVoodoo3);

	RenderPasses.Empty();
	for (INT Next = 0; Next < Layers.Num(); )
	{
		bBlend = bBlend || !IsSimpleLayer(Info, Layers(Next));
		TArray<INT> Together;
		do
			Together.AddItem(Layers(Next++));
		while (!bBlend && Next < Layers.Num() && Together.Num() < MaxLayers && IsSimpleLayer(Info, Layers(Next)));

		FTerrainSectorRenderPass* Pass = new(RenderPasses) FTerrainSectorRenderPass;
		Pass->Combination = Info->GetRenderCombination(Together, bBlend ? RM_AlphaMap : Together.Num() > 2 ? RM_CombinedWeightMap : RM_WeightMap);
	}
}

UBOOL UTerrainSector::PassNeedsTriangle(INT Pass, INT X, INT Y, INT Triangle) const
{
	const FTerrainRenderCombination& Combination = Info->RenderCombinations(RenderPasses(Pass).Combination);
	if (Combination.RenderMethod == RM_AlphaMap)
	{
		// Not if it is fully transparent or fully covered.
		UBOOL bVisible = 0;
		for (INT Index = 0; !bVisible && Index < Combination.Layers.Num(); ++Index)
			bVisible = !IsTriangleAll(Combination.Layers(Index), X, Y, Triangle, 0);
		for (INT Above = Pass + 1; bVisible && Above < RenderPasses.Num(); ++Above)
		{
			const TArray<INT>& Layers = Info->RenderCombinations(RenderPasses(Above).Combination).Layers;
			for (INT Index = 0; bVisible && Index < Layers.Num(); ++Index)
				bVisible = Info->Layers[Layers(Index)].Texture->IsTransparent() || !IsTriangleAll(Layers(Index), X, Y, Triangle, 255);
		}
		return bVisible;
	}

	// These passes are added. Where all weights are black nothing changes.
	for (INT Index = 0; Index < Combination.Layers.Num(); ++Index)
	{
		UTexture* Weights = Info->Layers[Combination.Layers(Index)].LayerWeightMap;
		for (INT Corner = 0; Corner < 4; ++Corner)
			if (Info->GetTextureColor(OffsetX + X + TerrainQuad::X(Corner), OffsetY + Y + TerrainQuad::Y(Corner), Weights) != FColor(0, 0, 0, 255))
				return 1;
	}
	return 0;
}

UBOOL UTerrainSector::IsSectorAll(INT Layer, BYTE Alpha) const
{
	const FTerrainPicture Picture(Info->Layers[Layer].AlphaMap);
	const FLOAT ScaleX = (FLOAT)Picture.SizeX / Info->HeightmapX, ScaleY = (FLOAT)Picture.SizeY / Info->HeightmapY;
	const INT EndX = Min(appCeil(ScaleX * (OffsetX + QuadsX)), Picture.SizeX - 1), EndY = Min(appCeil(ScaleY * (OffsetY + QuadsY)), Picture.SizeY - 1);
	for (INT Y = appFloor(ScaleY * OffsetY); Y <= EndY; ++Y)
		for (INT X = appFloor(ScaleX * OffsetX); X <= EndX; ++X)
			if (Picture.GetAlpha(X, Y) != Alpha)
				return 0;
	return 1;
}

UBOOL UTerrainSector::IsTriangleAll(INT Layer, INT X, INT Y, INT Triangle, BYTE Alpha) const
{
	const FTerrainPicture Picture(Info->Layers[Layer].AlphaMap);
	const FLOAT ScaleX = (FLOAT)Picture.SizeX / Info->HeightmapX, ScaleY = (FLOAT)Picture.SizeY / Info->HeightmapY;
	const INT StartX = appFloor(ScaleX * (OffsetX + X)), RangeX = appCeil(ScaleX * (OffsetX + X + 1)) - StartX;
	const INT StartY = appFloor(ScaleY * (OffsetY + Y)), RangeY = appCeil(ScaleY * (OffsetY + Y + 1)) - StartY;
	const UBOOL bTurned = Info->GetEdgeTurnBitmap(OffsetX + X, OffsetY + Y);

	for (INT V = 0; V <= RangeY; ++V)
	{
		for (INT U = 0; U <= RangeX; ++U)
		{
			// On which side of the diagonal? Below 0 belongs to the first triangle, above to the second.
			const INT Side = bTurned ? U * RangeY + V * RangeX - RangeX * RangeY : U * RangeY - V * RangeX;
			if (Triangle ? Side < 0 : Side > 0)
				continue;
			if (Picture.GetAlpha(Min(StartX + U, Picture.SizeX - 1), Min(StartY + V, Picture.SizeY - 1)) != Alpha)
				return 0;
		}
	}
	return 1;
}
