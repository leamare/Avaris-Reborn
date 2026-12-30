// Which part of which texture is the light map of a wall.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "Engine.h"
#include "LightView.h"
#include "LightMapLayout.h"
#include <algorithm>

UBOOL FRectanglePacker::Place(INT SizeX, INT SizeY, INT& OutX, INT& OutY)
{
	INT LeastWaste = MAXINT;
	for (INT Y = 0; Y + SizeY <= Height; ++Y)
	{
		INT X = 0, Used = 0;
		for (INT Row = Y; Row < Y + SizeY; ++Row)
		{
			X = Max(X, Filled(Row));
			Used += Filled(Row);
		}
		const INT Waste = X * SizeY - Used;
		if (X + SizeX <= Width && Waste < LeastWaste)
		{
			LeastWaste = Waste;
			OutX = X;
			OutY = Y;
		}
	}
	if (LeastWaste == MAXINT)
		return 0;

	for (INT Row = OutY; Row < OutY + SizeY; ++Row)
		Filled(Row) = OutX + SizeX;
	return 1;
}

namespace
{

// How far the pieces of a wall reach along the axes of its light map.
struct FWallExtent
{
	FVector	AxisU, AxisV;
	FLOAT	MinU, MinV, MaxU, MaxV;
};

class FLightMapLayout
{
public:
	FLightMapLayout(ULevel* InLevel);
	void Run();

private:
	ULevel*				Level;
	UModel*				Model;
	const INT			Step;		// Compressed textures are made of blocks.
	FRectanglePacker	Packer;
	TArray<FWallExtent>	Walls;

	void MeasureWalls();
	void AddTexture();
	INT AddLightMap(INT iSurf, INT iZone);

	INT TexelsFor(FLOAT Length, FLOAT Scale) const
	{
		return Align(appCeil(Length / Scale) + 2, Step);		// with one to blend with at each end
	}
};

FLightMapLayout::FLightMapLayout(ULevel* InLevel)
:	Level(InLevel)
,	Model(InLevel->Model)
,	Step(GRebuildTools.GetCurrent()->LightmapFormat == TEXF_RGBA8 ? 1 : 8)
,	Packer(LIGHTMAP_TEXTURE_WIDTH, LIGHTMAP_TEXTURE_HEIGHT)
{
}

void FLightMapLayout::MeasureWalls()
{
	Walls.Add(Model->Surfs.Num());
	for (INT Index = 0; Index < Walls.Num(); ++Index)
	{
		FWallExtent& Wall = Walls(Index);
		Model->Vectors(Model->Surfs(Index).vNormal).FindBestAxisVectors(Wall.AxisU, Wall.AxisV);
		Wall.MinU = Wall.MinV = 1.e30f;
		Wall.MaxU = Wall.MaxV = -1.e30f;
	}
	for (INT Index = 0; Index < Model->Nodes.Num(); ++Index)
	{
		const FBspNode& Node = Model->Nodes(Index);
		FWallExtent& Wall = Walls(Node.iSurf);
		for (INT Corner = 0; Corner < Node.NumVertices; ++Corner)
		{
			const FVector& Point = Model->Points(Model->Verts(Node.iVertPool + Corner).pVertex);
			const FLOAT U = Point | Wall.AxisU, V = Point | Wall.AxisV;
			Wall.MinU = Min(Wall.MinU, U);
			Wall.MaxU = Max(Wall.MaxU, U);
			Wall.MinV = Min(Wall.MinV, V);
			Wall.MaxV = Max(Wall.MaxV, V);
		}
	}
}

void FLightMapLayout::AddTexture()
{
	FLightMapTexture* Texture = new(Model->LightMapTextures) FLightMapTexture(Level);
	Texture->Revision++;
	Packer.Clear();
}

INT FLightMapLayout::AddLightMap(INT iSurf, INT iZone)
{
	const FBspSurf& Surf = Model->Surfs(iSurf);
	const FWallExtent& Wall = Walls(iSurf);
	const FLOAT Width = Max(Wall.MaxU - Wall.MinU, 0.01f), Height = Max(Wall.MaxV - Wall.MinV, 0.01f);

	const INT Index = Model->LightMaps.Num();
	FLightMap& LightMap = *new(Model->LightMaps) FLightMap(Level, iSurf, iZone);
	LightMap.Revision++;

	// Walls that are too large get a coarser light.
	FLOAT Scale = Surf.LightMapScale > 0.f ? Surf.LightMapScale : 32.f;
	while (TexelsFor(Width, Scale) > LIGHTMAP_MAX_WIDTH || TexelsFor(Height, Scale) > LIGHTMAP_MAX_HEIGHT)
		Scale *= 2.f;
	LightMap.SizeX = TexelsFor(Width, Scale);
	LightMap.SizeY = TexelsFor(Height, Scale);

	if (!Packer.Place(LightMap.SizeX, LightMap.SizeY, LightMap.OffsetX, LightMap.OffsetY))
	{
		AddTexture();
		verify(Packer.Place(LightMap.SizeX, LightMap.SizeY, LightMap.OffsetX, LightMap.OffsetY));
	}
	LightMap.iTexture = Model->LightMapTextures.Num() - 1;
	Model->LightMapTextures.Last().LightMaps.AddItem(Index);

	// The wall fills everything but the texels at the ends.
	const FLOAT StepU = Width / (LightMap.SizeX - 2), StepV = Height / (LightMap.SizeY - 2);
	LightMap.WorldToLightMap =
		FCoords(FVector(0, 0, 0), Wall.AxisU, Wall.AxisV, Wall.AxisU ^ Wall.AxisV).Matrix()
		* FTranslationMatrix(FVector(StepU - Wall.MinU, StepV - Wall.MinV, 0))
		* FScaleMatrix(FVector(1.f / StepU, 1.f / StepV, 1.f));

	const FMatrix ToWorld = LightMap.WorldToLightMap.Inverse();
	LightMap.LightMapBase = ToWorld.TransformFVector(FVector(0, 0, 0));
	LightMap.LightMapX = ToWorld.TransformNormal(FVector(1, 0, 0));
	LightMap.LightMapY = ToWorld.TransformNormal(FVector(0, 1, 0));
	FProjectTextureToPlane(LightMap.LightMapBase, LightMap.LightMapX, LightMap.LightMapY, Surf.Plane);
	return Index;
}

void FLightMapLayout::Run()
{
	Model->LightMaps.Empty();
	Model->LightMapTextures.Empty();
	for (FBspSection& Section : Model->Sections)
		Section.iLightMapTexture = INDEX_NONE;

	TArray<INT> Order;
	for (INT Index = 0; Index < Model->Nodes.Num(); ++Index)
	{
		FBspNode& Node = Model->Nodes(Index);
		Node.iLightMap = INDEX_NONE;
		if (Model->Sections.IsValidIndex(Node.iSection) && Node.iZone[1] < Model->NumZones
			&& !(Model->Surfs(Node.iSurf).PolyFlags & PF_NoShadows))
			Order.AddItem(Index);
	}

	// What is drawn together shares a texture if possible, and so does what is seen together.
	const auto Before = [this](INT A, INT B)
	{
		const FBspNode &First = Model->Nodes(A), &Second = Model->Nodes(B);
		return First.iSection != Second.iSection ? First.iSection < Second.iSection
			: First.iZone[1] != Second.iZone[1] ? First.iZone[1] < Second.iZone[1] : A < B;
	};
	std::sort(Order.begin(), Order.end(), Before);

	MeasureWalls();
	AddTexture();
	TMap<QWORD, INT> Known;		// The pieces of a wall in one zone have a light map together.
	for (INT Index : Order)
	{
		FBspNode& Node = Model->Nodes(Index);
		const QWORD Key = (QWORD)Node.iSurf << 8 | Node.iZone[1];
		if (const INT* Found = Known.Find(Key))
			Node.iLightMap = *Found;
		else
			Known.Set(Key, Node.iLightMap = AddLightMap(Node.iSurf, Node.iZone[1]));
	}
}

}

void LayOutLightMaps(ULevel* Level)
{
	guard(LayOutLightMaps);

	FLightMapLayout(Level).Run();

	unguard;
}
