// The layers of materials of a terrain: their weights and their places on the ground.
//
// OpenUT2k4 by GloriousEggroll and contributors (https://github.com/GloriousEggroll/OpenUT2k4, MIT License)
// was used as closest reference implementation.
#include "Engine.h"

namespace
{

// The old picture again if it has the right size.
UTexture* GetWeightPicture(UObject* Outer, UTexture* Old, const UTexture* SizeOf)
{
	if (Old && Old->USize == SizeOf->USize && Old->VSize == SizeOf->VSize && Old->Format == TEXF_RGBA8)
		return Old;
	UTexture* Picture = ConstructObject<UTexture>(UTexture::StaticClass(), Outer, NAME_None, RF_Public);
	Picture->Format = TEXF_RGBA8;
	Picture->Init(SizeOf->USize, SizeOf->VSize);
	Picture->PostLoad();
	Picture->LODSet = LODSET_None;
	return Picture;
}

}

// From the alpha of the layers, which are painted over each other, to the part that stays visible of each. Layers that
// are transparent or not simple pictures end the row: they and those above are blended one by one.
void ATerrainInfo::PrecomputeLayerWeights()
{
	guard(ATerrainInfo::PrecomputeLayerWeights);
	INT Num = 0;
	for (; Num < MAX_LAYERS; ++Num)
	{
		FTerrainLayer& Layer = Layers[Num];
		if (!Layer.AlphaMap || !Cast<UTexture>(Layer.Texture) || Layer.Texture->IsTransparent())
			break;
		Layer.LayerWeightMap = GetWeightPicture(Level, Layer.LayerWeightMap, Layer.AlphaMap);
	}

	for (INT Upper = 0; Upper < Num; ++Upper)
	{
		if (Upper == 0)
			Layers[0].LayerWeightMap->Clear(FColor(255, 255, 255, 255));
		else
			Layers[Upper].LayerWeightMap->ArithOp(Layers[Upper].AlphaMap, TAO_AssignAlpha);
		for (INT Lower = 0; Lower < Upper; ++Lower)
			Layers[Lower].LayerWeightMap->ArithOp(Layers[Upper].AlphaMap, TAO_MultiplyOneMinusAlpha);
	}
	for (INT Index = 0; Index < Num; ++Index)
		Layers[Index].LayerWeightMap->CreateMips(1, 1);
	unguard;
}

// Puts the weights of the layers that are drawn together into the channels of one picture.
void ATerrainInfo::CombineLayerWeights()
{
	guard(ATerrainInfo::CombineLayerWeights);
	static const ETextureArithOp Channels[] = {TAO_AssignLtoR, TAO_AssignLtoG, TAO_AssignLtoB, TAO_AssignLtoA};
	for (INT Index = 0; Index < RenderCombinations.Num(); ++Index)
	{
		FTerrainRenderCombination& Combination = RenderCombinations(Index);
		if (Combination.RenderMethod != RM_CombinedWeightMap)
			continue;
		UTexture* Picture = GetWeightPicture(Level, Combination.CombinedWeightMaps, Layers[Combination.Layers(0)].AlphaMap);
		Picture->Clear(FColor(0, 0, 0, 0));
		for (INT Channel = 0; Channel < Min(Combination.Layers.Num(), 4); ++Channel)
			Picture->ArithOp(Layers[Combination.Layers(Channel)].LayerWeightMap, Channels[Channel]);
		Picture->CreateMips(1, 1);
		Combination.CombinedWeightMaps = Picture;
	}
	unguard;
}

static UBOOL AreSame(const TArray<INT>& A, const TArray<INT>& B)
{
	if (A.Num() != B.Num())
		return 0;
	for (INT Index = 0; Index < A.Num(); ++Index)
		if (A(Index) != B(Index))
			return 0;
	return 1;
}

INT ATerrainInfo::GetRenderCombination(const TArray<INT>& InLayers, ETerrainRenderMethod Method)
{
	guard(ATerrainInfo::GetRenderCombination);
	for (INT Index = 0; Index < RenderCombinations.Num(); ++Index)
		if (RenderCombinations(Index).RenderMethod == Method && AreSame(RenderCombinations(Index).Layers, InLayers))
			return Index;

	FTerrainRenderCombination* Combination = new(RenderCombinations) FTerrainRenderCombination;
	Combination->Layers = InLayers;
	Combination->RenderMethod = Method;
	Combination->CombinedWeightMaps = NULL;
	return RenderCombinations.Num() - 1;
	unguard;
}

// The matrices from the world to the pictures of the layers.
void ATerrainInfo::CalcLayerTexCoords()
{
	guard(ATerrainInfo::CalcLayerTexCoords);
	for (INT Index = 0; Index < MAX_LAYERS; ++Index)
	{
		FTerrainLayer& Layer = Layers[Index];
		if (!Layer.Texture || !Layer.AlphaMap)
			continue;

		// Pictures with a palette have the alpha as grey.
		if (Layer.AlphaMap->Format == TEXF_P8)
			for (INT Color = 0; Color < Layer.AlphaMap->Palette->Colors.Num(); ++Color)
				Layer.AlphaMap->Palette->Colors(Color).A = Layer.AlphaMap->Palette->Colors(Color).R;

		FCoords Coords = GMath.UnitCoords / FRotator(0, Layer.TextureRotation, 0);
		Coords *= ToHeightmap.Transpose();
		Coords.XAxis /= Layer.UScale;
		Coords.YAxis /= Layer.VScale;
		Coords.Origin += FVector(Layer.UPan * Layer.UScale, Layer.VPan * Layer.VScale, 0).TransformVectorBy(ToWorld);

		// A picture that stands upright.
		FVector &Origin = Coords.Origin, &XAxis = Coords.XAxis, &YAxis = Coords.YAxis, &ZAxis = Coords.ZAxis;
		if (Layer.TextureMapAxis == TEXMAPAXIS_XZ)
		{
			Origin = FVector(Origin.Y, Origin.Z, Origin.X);
			XAxis = FVector(XAxis.Z, XAxis.Y, XAxis.X);
			YAxis = FVector(YAxis.Y, YAxis.X, YAxis.Z);
			ZAxis = FVector(ZAxis.X, ZAxis.Z, ZAxis.Y);
		}
		else if (Layer.TextureMapAxis == TEXMAPAXIS_YZ)
		{
			Origin = FVector(Origin.Z, Origin.Y, Origin.X);
			XAxis = FVector(XAxis.Z, XAxis.Y, XAxis.X);
			ZAxis = FVector(ZAxis.Z, ZAxis.Y, ZAxis.X);
		}
		Layer.TextureMatrix = (Coords * (GMath.UnitCoords / Layer.LayerRotation)).Matrix();
	}
	unguard;
}

// The layer whose material a shot or a step meets on each quad.
void ATerrainInfo::FindDominantLayers()
{
	guard(ATerrainInfo::FindDominantLayers);
	const INT NumVertices = HeightmapX * HeightmapY;
	INT Num = 0;
	while (Num < MAX_LAYERS && Layers[Num].Texture && Layers[Num].AlphaMap)
		++Num;
	QuadDomMaterialBitmap.Empty();
	QuadDomMaterialBitmap.AddZeroed(NumVertices);
	if (Num < 2)
		return;

	// The weights count in steps of one byte that run over, as the console does it. The materials of its levels were
	// chosen with that.
	TArray<BYTE> Weights;
	Weights.AddZeroed(NumVertices * Num);
	for (INT Layer = 0; Layer < Num; ++Layer)
	{
		const FTerrainPicture Picture(Layers[Layer].AlphaMap);
		for (INT Y = 0; Y < HeightmapY; ++Y)
		{
			for (INT X = 0; X < HeightmapX; ++X)
			{
				BYTE* Vertex = &Weights(GetGlobalVertex(X, Y) * Num);
				Vertex[Layer] = Layer ? Picture.GetAlpha(X * Picture.SizeX / HeightmapX, Y * Picture.SizeY / HeightmapY) : 1;
				for (INT Lower = 0; Lower < Layer; ++Lower)
					Vertex[Lower] *= 1 - Vertex[Layer];
			}
		}
	}

	for (INT Y = 0; Y < HeightmapY - 1; ++Y)
	{
		for (INT X = 0; X < HeightmapX - 1; ++X)
		{
			INT Best = 0;
			for (INT Layer = 0; Layer < Num; ++Layer)
			{
				INT Weight = 0;
				for (INT Corner = 0; Corner < 4; ++Corner)
					Weight += Weights(GetGlobalVertex(X + TerrainQuad::X(Corner), Y + TerrainQuad::Y(Corner)) * Num + Layer);
				if (Weight > Best)
				{
					Best = Weight;
					QuadDomMaterialBitmap(GetGlobalVertex(X, Y)) = Layer;
				}
			}
		}
	}
	unguard;
}
