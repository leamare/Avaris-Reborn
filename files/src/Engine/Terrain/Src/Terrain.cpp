// The terrain object: loading, sizes, places and the pictures of heights and layers.
//
// OpenUT2k4 by GloriousEggroll and contributors (https://github.com/GloriousEggroll/OpenUT2k4, MIT License)
// was used as closest reference implementation.
#include "Engine.h"

IMPLEMENT_CLASS(ATerrainInfo);
IMPLEMENT_CLASS(UTerrainMaterial);

namespace
{

// Gives a bitmap of the quads its size. What was there before stays only on demand.
void FitBitmap(TArray<DWORD>& Bitmap, INT NumQuads, DWORD Fill, UBOOL bKeep)
{
	const INT Num = (NumQuads + 31) / 32;
	if (Bitmap.Num() == Num || (bKeep && Bitmap.Num() > Num))
		return;
	if (!bKeep)
		Bitmap.Empty();
	while (Bitmap.Num() < Num)
		Bitmap.AddItem(Fill);
	Bitmap.Shrink();
}

const DWORD AllVisible = 0xFFFFFFFF, NoneTurned = 0;

// What the console keeps of a decorated and layered terrain for its graphics chip. It is read past.
struct FConsoleTerrain
{
	TArray<FDecorationLayerData>		Decorations;
	TArray<FTerrainRenderCombination>	Combinations;
	UTexture*							Collapsed = NULL;
	TArray<BYTE>						Materials;
};

}

ATerrainInfo::ATerrainInfo()
{
	CalcCoords();
}

void ATerrainInfo::Serialize(FArchive& Ar)
{
	guard(ATerrainInfo::Serialize);
	Super::Serialize(Ar);

	Ar << Sectors << Vertices << SectorsX << SectorsY << FaceNormals;
	Ar << ToWorld << ToHeightmap << HeightmapX << HeightmapY;
	if (Ar.IsLoading())
		OldTerrainMap = TerrainMap;
	Ar << VertexColors;

	if (IsXboxPackage(Ar))
	{
		FConsoleTerrain Console;
		Ar << Console.Decorations << Primitive << Console.Combinations << Console.Collapsed << Console.Materials;
		Ar << QuadVisibilityBitmap << EdgeTurnBitmap << SectorBlocks;
	}
	else if (!Ar.IsSaving() && !Ar.IsLoading())
	{
		Ar << SelectedVertices << DecoLayerData << ShowGrid << OldTerrainMap << Projectors << Primitive << PaintedColor;
		Ar << RenderCombinations << CollapsedLayers << QuadDomMaterialBitmap << QuadVisibilityBitmap << EdgeTurnBitmap << SectorBlocks;
	}
	unguard;
}

void ATerrainInfo::PostLoad()
{
	guard(ATerrainInfo::PostLoad);
	Super::PostLoad();

	JustLoaded = 1;
	RestoreFromXbox();
	if (Sectors.Num())
		SetupSectorBlocks();
	else
		SetupSectors();

	FitBitmap(QuadVisibilityBitmap, HeightmapX * HeightmapY, AllVisible, 0);
	FitBitmap(EdgeTurnBitmap, HeightmapX * HeightmapY, NoneTurned, 0);
	if (!GIsEditor)
		FindDominantLayers();
	unguard;
}

// The console has neither a picture of heights nor colours. Both are in the vertices of its blocks.
void ATerrainInfo::RestoreFromXbox()
{
	guard(ATerrainInfo::RestoreFromXbox);
	UBOOL bFound = 0;
	for (INT Index = 0; Index < SectorBlocks.Num(); ++Index)
		bFound |= SectorBlocks(Index) && SectorBlocks(Index)->XboxVertices.Num();
	if (!bFound || !TerrainMap || TerrainMap->Format != TEXF_G16 || TerrainMap->USize != HeightmapX || TerrainMap->VSize != HeightmapY)
		return;

	const INT Num = HeightmapX * HeightmapY;
	TerrainMap->Mips.Empty();
	(new(TerrainMap->Mips) FMipmap(TerrainMap->UBits, TerrainMap->VBits, Num * sizeof(_WORD)))->Clear();
	VertexColors.Empty(Num);
	for (INT Index = 0; Index < Num; ++Index)
		VertexColors.AddItem(FColor(255, 255, 255, 255));

	for (INT Index = 0; Index < SectorBlocks.Num(); ++Index)
	{
		UTerrainSectorBlock* Block = SectorBlocks(Index);
		if (!Block)
			continue;
		for (INT Vertex = 0; Vertex < Block->XboxVertices.Num(); ++Vertex)
		{
			const FXboxTerrainVertex& Source = Block->XboxVertices(Vertex);
			const INT X = Block->OffsetX + Source.OffsetXY[0], Y = Block->OffsetY + Source.OffsetXY[1];
			if (HasVertex(X, Y))
			{
				SetHeightmap(X, Y, (_WORD)(Source.Height + 32768));
				VertexColors(GetGlobalVertex(X, Y)) = Source.Color;
			}
		}
		Block->XboxVertices.Empty();
	}

	// They are made with the passes.
	for (INT Layer = 0; Layer < MAX_LAYERS; ++Layer)
		Layers[Layer].LayerWeightMap = NULL;
	unguard;
}

void ATerrainInfo::PostEditChange()
{
	guard(ATerrainInfo::PostEditChange);
	Super::PostEditChange();
	Level->XLevel->UpdateTerrainArrays();
	DecoLayerData.Empty();
	RenderCombinations.Empty();
	SetupSectors();
	CalcCoords();
	Update(0);
	unguard;
}

void ATerrainInfo::Destroy()
{
	guard(ATerrainInfo::Destroy);
	if (Level && Level->XLevel)
		Level->XLevel->UpdateTerrainArrays();
	Super::Destroy();
	unguard;
}

UPrimitive* ATerrainInfo::GetPrimitive()
{
	if (!Sectors.Num())
		return AActor::GetPrimitive();
	if (!Primitive)
		Primitive = new(this) UTerrainPrimitive(this);
	return Primitive;
}

// The actor is in the middle of the picture of heights, its place has the height 32767.
void ATerrainInfo::CalcCoords()
{
	const FVector Scale(TerrainScale.X, TerrainScale.Y, TerrainScale.Z / 256);
	FVector Origin(-Location.X / TerrainScale.X, -Location.Y / TerrainScale.Y, -256 * Location.Z / TerrainScale.Z);
	if (TerrainMap)
		Origin += FVector(HeightmapX / 2, HeightmapY / 2, 32767);
	ToWorld = FCoords(Origin, FVector(Scale.X, 0, 0), FVector(0, Scale.Y, 0), FVector(0, 0, Scale.Z));
	ToHeightmap = ToWorld.Inverse();
}

// Makes the sectors for the size of the picture of heights.
void ATerrainInfo::SetupSectors()
{
	guard(ATerrainInfo::SetupSectors);
	const UBOOL bPasted = !HeightmapX && !HeightmapY;	// An actor pasted as text brings its bitmaps, perhaps shortened.
	HeightmapX = TerrainMap ? TerrainMap->USize : 0;
	HeightmapY = TerrainMap ? TerrainMap->VSize : 0;
	TerrainSectorSize = Clamp(TerrainSectorSize, 2, TerrainMap ? Clamp(Min(HeightmapX, HeightmapY), 2, 128) : 128);
	SectorsX = HeightmapX / TerrainSectorSize;
	SectorsY = HeightmapY / TerrainSectorSize;
	FitBitmap(QuadVisibilityBitmap, HeightmapX * HeightmapY, AllVisible, bPasted);
	FitBitmap(EdgeTurnBitmap, HeightmapX * HeightmapY, NoneTurned, bPasted);

	// The number alone could be the same for 128x64 and 64x128 quads or for another size of the sectors.
	const UTerrainSector* Second = Sectors.Num() > 1 ? Sectors(1) : NULL;
	if (Sectors.Num() == SectorsX * SectorsY && (!Second || Second->OffsetX == (SectorsX > 1 ? TerrainSectorSize : 0)))
		return;

	Sectors.Empty();
	RenderCombinations.Empty();
	for (INT Y = 0; Y < SectorsY; ++Y)
	{
		for (INT X = 0; X < SectorsX; ++X)
		{
			// There is one quad less than vertices.
			Sectors.AddItem(new(this) UTerrainSector(this, X * TerrainSectorSize, Y * TerrainSectorSize,
				TerrainSectorSize - (X == SectorsX - 1), TerrainSectorSize - (Y == SectorsY - 1)));
		}
	}
	SetupSectorBlocks();
	unguard;
}

// The sectors join their blocks when their triangles are made.
void ATerrainInfo::SetupSectorBlocks()
{
	guard(ATerrainInfo::SetupSectorBlocks);
	SectorBlocks.Empty();
	const INT Size = GetSectorBlockSize();
	for (INT Y = 0; Y < HeightmapY; Y += Size)
		for (INT X = 0; X < HeightmapX; X += Size)
			SectorBlocks.AddItem(new(this) UTerrainSectorBlock(this, X, Y, Size, Size));
	for (INT Index = 0; Index < Sectors.Num(); ++Index)
		Sectors(Index)->Block = NULL;
	unguard;
}

UTerrainSectorBlock* ATerrainInfo::GetSectorBlock(INT X, INT Y) const
{
	const INT Size = GetSectorBlockSize();
	return SectorBlocks(X / Size + Y / Size * ((HeightmapX + Size - 1) / Size));
}

void ATerrainInfo::GetCorners(INT X, INT Y, FVector* Corners) const
{
	for (INT Corner = 0; Corner < 4; ++Corner)
		Corners[Corner] = GetVertexPos(X + TerrainQuad::X(Corner), Y + TerrainQuad::Y(Corner));
}

// The mean of the triangles of the quads around.
FVector ATerrainInfo::GetVertexNormal(INT X, INT Y) const
{
	FVector Sum(0, 0, 0);
	for (INT QuadY = Y; QuadY >= Max(Y - 1, 0); --QuadY)
	{
		for (INT QuadX = X; QuadX >= Max(X - 1, 0); --QuadX)
		{
			const FTerrainNormalPair& Quad = FaceNormals(GetGlobalVertex(QuadX, QuadY));
			Sum += Quad.Normal1 + Quad.Normal2;
		}
	}
	return Inverted ? -Sum.SafeNormal() : Sum.SafeNormal();
}

/*-----------------------------------------------------------------------------
	Updates.
-----------------------------------------------------------------------------*/

void ATerrainInfo::CheckComputeDataOnLoad()
{
	if (JustLoaded)
	{
		Update(0);
		JustLoaded = 0;
	}
}

void ATerrainInfo::Update(FLOAT Time, INT StartX, INT StartY, INT EndX, INT EndY, UBOOL bUpdateLighting)
{
	guard(ATerrainInfo::Update);
	EndX = EndX ? EndX : HeightmapX;
	EndY = EndY ? EndY : HeightmapY;

	if (!GIsEditor)
		PrecomputeLayerWeights();
	CalcLayerTexCoords();
	if (TerrainMap)
	{
		UpdateVertices(StartX, StartY, EndX, EndY);
		for (INT Index = 0; Index < Sectors.Num(); ++Index)
		{
			UTerrainSector* Sector = Sectors(Index);
			if (Sector->OffsetX > EndX || Sector->OffsetX + Sector->QuadsX < StartX || Sector->OffsetY > EndY || Sector->OffsetY + Sector->QuadsY < StartY)
				continue;
			Sector->UpdateVertices();
			if (bUpdateLighting && Sector->LightInfos.Num())	// Else no light was built, and it would only get black.
				Sector->StaticLight(1);
			Sector->GenerateTriangles();
			UpdateDecorations(Index);
		}
	}
	if (!GIsEditor)
		CombineLayerWeights();

	// Some ways of drawing take the weight from the alpha.
	for (INT Layer = 0; Layer < MAX_LAYERS; ++Layer)
	{
		if (UTexture* Weights = Layers[Layer].LayerWeightMap)
		{
			Weights->ArithOp(Weights, TAO_AssignLtoA);
			Weights->CreateMips(1, 1);
		}
	}
	unguard;
}

void ATerrainInfo::UpdateVertices(INT StartX, INT StartY, INT EndX, INT EndY)
{
	guard(ATerrainInfo::UpdateVertices);
	const INT Num = HeightmapX * HeightmapY;
	if (Vertices.Num() < Num)
		Vertices.AddZeroed(Num - Vertices.Num());
	if (FaceNormals.Num() < Num)
		FaceNormals.AddZeroed(Num - FaceNormals.Num());
	if (VertexColors.Num() < Num)
	{
		VertexColors.Empty(Num);
		while (VertexColors.Num() < Num)
			VertexColors.AddItem(FColor(255, 255, 255, 255));
	}

	for (INT Y = StartY; Y < EndY; ++Y)
		for (INT X = StartX; X < EndX; ++X)
			Vertices(GetGlobalVertex(X, Y)) = HeightmapToWorld(FVector(X, Y, GetHeightmap(X, Y)));

	// The quads that have one of these vertices.
	for (INT Y = Max(StartY - 1, 0); Y < Min(EndY, HeightmapY - 1); ++Y)
	{
		for (INT X = Max(StartX - 1, 0); X < Min(EndX, HeightmapX - 1); ++X)
		{
			FVector Corners[4], Normals[2];
			GetCorners(X, Y, Corners);
			for (INT Triangle = 0; Triangle < 2; ++Triangle)
			{
				const BYTE* Corner = TerrainQuad::Upward[GetEdgeTurnBitmap(X, Y)][Triangle];
				Normals[Triangle] = FPlane(Corners[Corner[0]], Corners[Corner[1]], Corners[Corner[2]]).SafeNormal();
			}
			FTerrainNormalPair& Quad = FaceNormals(GetGlobalVertex(X, Y));
			Quad.Normal1 = Normals[0];
			Quad.Normal2 = Normals[1];
		}
	}
	unguard;
}

/*-----------------------------------------------------------------------------
	Pictures.
-----------------------------------------------------------------------------*/

FTerrainPicture::FTerrainPicture(UTexture* InTexture)
:	SizeX(InTexture ? InTexture->USize : 0)
,	SizeY(InTexture ? InTexture->VSize : 0)
,	Texture(InTexture)
,	Format(InTexture ? InTexture->Format : 0)
,	Data(NULL)
{
	if (Texture && Texture->Mips.Num())
	{
		if (!Texture->bParametric)
			Texture->Mips(0).DataArray.Load();
		if (Texture->Mips(0).DataArray.Num())
			Data = &Texture->Mips(0).DataArray(0);
	}
}

BYTE FTerrainPicture::GetAlpha(INT X, INT Y) const
{
	if (!Has(X, Y))
		return 0;
	const INT Texel = X + Y * SizeX;
	switch (Format)
	{
		case TEXF_L8:		return Data[Texel];
		case TEXF_P8:		return Texture->Palette->Colors(Data[Texel]).R;
		case TEXF_RGBA8:	return ((const FColor*)Data)[Texel].A;
		default:			return 0;
	}
}

void FTerrainPicture::SetAlpha(INT X, INT Y, BYTE Alpha)
{
	if (!Has(X, Y))
		return;
	if (Format == TEXF_L8 || Format == TEXF_P8)
		Data[X + Y * SizeX] = Alpha;
	else if (Format == TEXF_RGBA8)
		((FColor*)Data)[X + Y * SizeX].A = Alpha;
}

void FTerrainPicture::SetColor(INT X, INT Y, FColor Color)
{
	if (Has(X, Y) && Format == TEXF_RGBA8)
	{
		FColor& Texel = ((FColor*)Data)[X + Y * SizeX];
		Texel = FColor(Color.R, Color.G, Color.B, Texel.A);
	}
}

BYTE ATerrainInfo::GetLayerAlpha(INT X, INT Y, UTexture* Picture) const
{
	const FTerrainPicture Texels(Picture);
	return Texels.GetAlpha(X * Texels.SizeX / HeightmapX, Y * Texels.SizeY / HeightmapY);
}

void ATerrainInfo::SetLayerAlpha(INT X, INT Y, BYTE Alpha, UTexture* Picture)
{
	FTerrainPicture Texels(Picture);
	Texels.SetAlpha(X * Texels.SizeX / HeightmapX, Y * Texels.SizeY / HeightmapY, Alpha);
}

FColor ATerrainInfo::GetTextureColor(INT X, INT Y, UTexture* Picture) const
{
	const FTerrainPicture Texels(Picture);
	return Texels.GetColor(X * Texels.SizeX / HeightmapX, Y * Texels.SizeY / HeightmapY);
}

void ATerrainInfo::SetTextureColor(INT X, INT Y, UTexture* Picture, FColor Color)
{
	FTerrainPicture Texels(Picture);
	Texels.SetColor(X * Texels.SizeX / HeightmapX, Y * Texels.SizeY / HeightmapY, Color);
}

_WORD ATerrainInfo::GetHeightmap(INT X, INT Y) const
{
	if (!HasVertex(X, Y))
		return 0;
	TerrainMap->Mips(0).DataArray.Load();
	const BYTE* Data = &TerrainMap->Mips(0).DataArray(0);
	const INT Texel = X + Y * TerrainMap->USize;
	return TerrainMap->Format == TEXF_G16 ? ((const _WORD*)Data)[Texel] : TerrainMap->Format == TEXF_P8 ? Data[Texel] << 8 : 0;
}

void ATerrainInfo::SetHeightmap(INT X, INT Y, _WORD Height)
{
	if (HasVertex(X, Y) && TerrainMap->Format == TEXF_G16)
	{
		TerrainMap->Mips(0).DataArray.Load();
		((_WORD*)&TerrainMap->Mips(0).DataArray(0))[X + Y * TerrainMap->USize] = Height;
	}
}

void ATerrainInfo::ConvertHeightmapFormat()
{
	guard(ATerrainInfo::ConvertHeightmapFormat);
	if (!TerrainMap || TerrainMap->Format != TEXF_P8)
		return;
	TerrainMap->Mips(0).DataArray.Load();
	const TArray<BYTE> Old = TerrainMap->Mips(0).DataArray;
	TerrainMap->Palette = NULL;
	TerrainMap->Format = TEXF_G16;
	TerrainMap->Init(TerrainMap->USize, TerrainMap->VSize);
	TerrainMap->bRealtimeChanged = 1;
	_WORD* Heights = (_WORD*)&TerrainMap->Mips(0).DataArray(0);
	for (INT Texel = 0; Texel < TerrainMap->USize * TerrainMap->VSize; ++Texel)
		Heights[Texel] = Old(Texel) << 8;
	unguard;
}
