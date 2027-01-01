// The small meshes that are strewn over a terrain.
//
// OpenUT2k4 by GloriousEggroll and contributors (https://github.com/GloriousEggroll/OpenUT2k4, MIT License)
// was used as closest reference implementation.
#include "Engine.h"

namespace
{

struct FSectorDistance
{
	INT	Sector;
	INT	Distance;
};

FVector GetUpwardNormal(const FVector& A, const FVector& B)
{
	const FVector Normal = (A ^ B).SafeNormal();
	return Normal.Z < 0 ? -Normal : Normal;
}

// A point of a quad, on the surface.
FVector GetPlaceInQuad(const FVector* Corners, FLOAT X, FLOAT Y, FVector& Normal)
{
	const INT Corner = X > Y ? 1 : 3;
	const FVector ToFirst = Corners[0] - Corners[Corner], ToThird = Corners[2] - Corners[Corner];
	Normal = GetUpwardNormal(ToFirst, ToThird);
	return Corners[Corner] + ToFirst * (Corner == 1 ? 1 - X : X) + ToThird * (Corner == 1 ? Y : 1 - Y);
}

FLOAT GetMeshExtent(const FDecorationLayer& Layer)
{
	return Layer.StaticMesh ? Layer.StaticMesh->BoundingBox.GetExtent().GetMax() * Layer.ScaleMultiplier.GetMax().GetMax() : 0;
}

void SetSuns(FRenderInterface* RI, const UTerrainSector* Sector)
{
	enum { MAX_LIGHTS = 8 };
	INT Num = 0;
	for (INT Index = 0; Index < Sector->LightInfos.Num() && Num < MAX_LIGHTS; ++Index)
	{
		AActor* Source = Sector->LightInfos(Index).LightActor;
		if (Source->LightEffect != LE_Sunlight)
			continue;
		FDynamicLight Sun(Source);
		Sun.Color = FPlane(0.572f, 0.572f, 0.572f, 1.f);	// The colour is already in the decorations.
		RI->SetLight(Num++, &Sun);
	}
	while (Num < MAX_LIGHTS)
		RI->SetLight(Num++, NULL);
}

// Finds how visible each one is. They vanish with the distance. Returns how many are left.
INT FadeDecorations(FDecoSectorInfo& Decorations, const FDecorationLayer& Layer, const FVector& Eye)
{
	const FRange& Fade = Layer.FadeoutRadius;
	const FLOAT Length = Fade.Max - Fade.Min;
	INT NumVisible = 0;
	for (INT Index = 0; Index < Decorations.DecoInfo.Num(); ++Index)
	{
		FDecoInfo& Decoration = Decorations.DecoInfo(Index);
		const FLOAT Distance = FDist(Eye, Decoration.Location);
		Decoration.TempScale.Y = Distance;
		if (Distance > Fade.Max)
			Decoration.TempScale.X = -1;
		else
		{
			Decoration.TempScale.X = Distance > Fade.Min ? 1 - (Distance - Fade.Min) / (Length ? Length : 1.f) : 1.f;
			++NumVisible;
		}
	}
	return NumVisible;
}

// Whether what is behind shows through a part of it.
UBOOL IsBlended(UStaticMesh* Mesh)
{
	for (INT Section = 0; Section < Mesh->Sections.Num(); ++Section)
		if (Mesh->Sections(Section).NumPrimitives && Mesh->Materials(Section).Material && Mesh->Materials(Section).Material->RequiresSorting())
			return 1;
	return 0;
}

struct FBlendedPlant
{
	const FDecoInfo*		Decoration;
	INT						Layer;
	const UTerrainSector*	Sector;
};

// Draws decorations one by one and only tells the renderer what is different from the one before.
class FDecorationPainter
{
public:
	FDecorationPainter(FLevelSceneNode* SceneNode, FRenderInterface* InRI)
		: Viewport(SceneNode->Viewport), RI(InRI), Layer(NULL), Sector(NULL), SectionIndex(INDEX_NONE) {}

	void SetLayer(const FDecorationLayer& NewLayer, const UTerrainSector* NewSector)
	{
		if (NewLayer.LitDirectional && (Layer != &NewLayer || Sector != NewSector))
			SetSuns(RI, NewSector);
		Sector = NewSector;
		if (Layer == &NewLayer)
			return;
		Layer = &NewLayer;
		SectionIndex = INDEX_NONE;
		RI->EnableLighting(Layer->LitDirectional && !Viewport->IsWire(), 0, 1, NULL, Viewport->Actor->RendMap == REN_LightingOnly);

		UStaticMesh* Mesh = Layer->StaticMesh;
		enum { MAX_STREAMS = 9 };
		FVertexStream* Streams[MAX_STREAMS] = {&Mesh->VertexStream};
		INT NumStreams = 1;
		for (INT Stream = 0; Stream < Mesh->UVStreams.Num() && NumStreams < MAX_STREAMS; ++Stream)
			Streams[NumStreams++] = &Mesh->UVStreams(Stream);
		RI->SetVertexStreams(VS_FixedFunction, Streams, NumStreams);
		RI->SetIndexBuffer(&Mesh->IndexBuffer, 0);
	}

	// Returns whether there is something to draw in it.
	UBOOL SetSection(INT NewSection)
	{
		UStaticMesh* Mesh = Layer->StaticMesh;
		if (!Mesh->Sections(NewSection).NumPrimitives)
			return 0;
		if (SectionIndex == NewSection)
			return 1;
		SectionIndex = NewSection;
		DECLARE_STATIC_UOBJECT(UColorModifier, Tinted, {});
		DECLARE_STATIC_UOBJECT(UShader, WireShader, { WireShader->Wireframe = 1; });
		UMaterial* Material = Mesh->Materials(SectionIndex).Material;
		if (Viewport->IsWire())
			Material = WireShader;
		else if (!Material)
			Material = Viewport->Actor->Level->DefaultTexture->Get(Viewport->CurrentTime, Viewport);
		Tinted->Material = Material;
		RI->SetMaterial(Tinted);
		return 1;
	}

	void Draw(const FDecoInfo& Decoration)
	{
		const FStaticMeshSection& Section = Layer->StaticMesh->Sections(SectionIndex);
		RI->SetTransform(TT_LocalToWorld,
			FScaleMatrix(Decoration.Scale) * FRotationMatrix(Decoration.Rotation) * FTranslationMatrix(Decoration.Location));
		FColor Color = Decoration.Color;
		Color.A *= Decoration.TempScale.X;
		RI->SetGlobalColor(Color);
		STAT_INC_BY(GStats.DWORDStats(GEngineStats.STATS_DecoLayer_Triangles), Section.NumPrimitives);
		RI->DrawPrimitive(Section.IsStrip ? PT_TriangleStrip : PT_TriangleList, Section.FirstIndex, Section.NumPrimitives,
			Section.MinVertexIndex, Section.MaxVertexIndex);
	}

private:
	UViewport*				Viewport;
	FRenderInterface*		RI;
	const FDecorationLayer*	Layer;
	const UTerrainSector*	Sector;
	INT						SectionIndex;
};

}

// Strews the decorations of a sector. The seed makes them the same each time and on each computer,
// so the random numbers have to be taken in this order.
void ATerrainInfo::UpdateDecorations(INT SectorIndex)
{
	guard(ATerrainInfo::UpdateDecorations);
	if (!DecoLayerData.Num())
	{
		DecoLayerData.AddZeroed(DecoLayers.Num());
		for (INT Layer = 0; Layer < DecoLayers.Num(); ++Layer)
			DecoLayerData(Layer).Sectors.AddZeroed(Sectors.Num());
	}

	const UTerrainSector* Sector = Sectors(SectorIndex);
	for (INT LayerIndex = 0; LayerIndex < Min(DecoLayers.Num(), DecoLayerData.Num()); ++LayerIndex)
	{
		const FDecorationLayer& Layer = DecoLayers(LayerIndex);
		FDecoSectorInfo& Decorations = DecoLayerData(LayerIndex).Sectors(SectorIndex);
		Decorations.DecoInfo.Empty();
		Decorations.Location = Sector->Location;
		Decorations.Radius = Sector->Radius;
		if (!Layer.StaticMesh || !Layer.DensityMap)
			continue;

		appSRandInit(Layer.Seed + SectorIndex);
		for (INT QuadY = 0; QuadY < Sector->QuadsY; ++QuadY)
		{
			for (INT QuadX = 0; QuadX < Sector->QuadsX; ++QuadX)
			{
				const INT X = Sector->OffsetX + QuadX, Y = Sector->OffsetY + QuadY;
				if (!Layer.ShowOnInvisibleTerrain && !GetQuadVisibilityBitmap(X, Y))
					continue;

				FVector Corners[4];
				GetCorners(X, Y, Corners);
				const FLOAT Density = GetLayerAlpha(X, Y, Layer.DensityMap) / 255.f;
				FColor Color = Layer.DisregardTerrainLighting ? FColor(127, 127, 127, 255) : Sector->GetVertex(QuadX, QuadY).Color;
				if (Layer.ColorMap)
				{
					const FVector Tint = GetTextureColor(X, Y, Layer.ColorMap);
					Color.R *= Tint.X;
					Color.G *= Tint.Y;
					Color.B *= Tint.Z;
				}

				for (INT Try = 0; Try < Layer.MaxPerQuad; ++Try)
				{
					const FLOAT Chance = appSRand();
					if (Chance >= Density * Layer.DensityMultiplier.GetSRand())
						continue;

					const FLOAT PlaceX = appSRand(), PlaceY = appSRand();
					FVector Normal;
					const FVector Place = GetPlaceInQuad(Corners, PlaceX, PlaceY, Normal);
					if (!Layer.AlignToTerrain)
						Normal = FVector(0, 0, 1);
					if (Inverted)
						Normal *= -1;

					FDecoInfo& Decoration = Decorations.DecoInfo(Decorations.DecoInfo.AddZeroed());
					Decoration.Location = Place + Normal * DecoLayerOffset;
					Decoration.Rotation = Normal.Rotation();
					Decoration.Rotation.Pitch -= 16384;		// The meshes stand along Z.
					if (Layer.RandomYaw)
						Decoration.Rotation.Yaw = 65535 * appSRand();
					Decoration.Scale = Layer.ScaleMultiplier.GetSRand();
					if (Layer.ScaleMap)
						Decoration.Scale *= (FVector)GetTextureColor(X, Y, Layer.ScaleMap);
					Decoration.Color = Color;
					Decoration.Distance = Decorations.DecoInfo.Num() - 1;
				}
			}
		}
	}
	unguard;
}

void ATerrainInfo::RenderDecorations(FLevelSceneNode* SceneNode, FRenderInterface* RI, FVisibilityInterface* VI)
{
	guard(ATerrainInfo::RenderDecorations);
	if (!TerrainMap || !DecoLayers.Num() || IsHiddenFromView() || (Level && DecoDetailLevel > Level->DetailMode))
		return;
	CheckComputeDataOnLoad();
	if (DecoLayerData.Num() < DecoLayers.Num() || !Sectors.Num())
		return;

	const FVector Eye = SceneNode->ViewOrigin;
	FLOAT MaxExtent = 0;
	for (INT Layer = 0; Layer < DecoLayers.Num(); ++Layer)
		MaxExtent = Max(MaxExtent, GetMeshExtent(DecoLayers(Layer)));

	FDecorationPainter Painter(SceneNode, RI);
	TArray<FBlendedPlant> Blended;

	// The first layer decides about the order of the sectors.
	const BYTE SectorOrder = DecoLayers(0).DrawOrder;
	TArray<FSectorDistance> Order;
	for (INT Index = 0; Index < Sectors.Num(); ++Index)
	{
		FSectorDistance& Entry = Order(Order.Add());
		Entry.Sector = Index;
		Entry.Distance = SectorOrder == SORT_NoSort ? 0 : (INT)FDist(Eye, DecoLayerData(0).Sectors(Index).Location);
	}
	const INT SectorSign = SectorOrder == SORT_FrontToBack ? 1 : -1;
	Sort(&Order(0), Order.Num(), [SectorSign](const FSectorDistance& A, const FSectorDistance& B)
	{
		return SectorSign * (A.Distance != B.Distance ? A.Distance - B.Distance : A.Sector - B.Sector);
	});

	for (INT Index = 0; Index < Order.Num(); ++Index)
	{
		const UTerrainSector* Sector = Sectors(Order(Index).Sector);
		if (!VI->Visible(Sector->BoundingBox.ExpandBy(MaxExtent)))
			continue;
		for (INT LayerIndex = 0; LayerIndex < DecoLayers.Num(); ++LayerIndex)
		{
			const FDecorationLayer& Layer = DecoLayers(LayerIndex);
			FDecoSectorInfo& Decorations = DecoLayerData(LayerIndex).Sectors(Order(Index).Sector);
			if (!Layer.StaticMesh || !Layer.ShowOnTerrain || !Decorations.DecoInfo.Num())
				continue;
			if (FDistSquared(Eye, Decorations.Location) > Square(Layer.FadeoutRadius.Max + MaxExtent + Decorations.Radius))
				continue;
			const INT NumVisible = FadeDecorations(Decorations, Layer, Eye);
			if (!NumVisible)
				continue;
			STAT_INC_BY(GStats.DWORDStats(GEngineStats.STATS_DecoLayer_Decorations), NumVisible);
			if (IsBlended(Layer.StaticMesh))
			{
				for (INT Number = 0; Number < Decorations.DecoInfo.Num(); ++Number)
				{
					const FDecoInfo& Decoration = Decorations.DecoInfo(Number);
					if (Decoration.TempScale.X < 0)
						continue;
					FBlendedPlant& Plant = Blended(Blended.Add());
					Plant.Decoration = &Decoration;
					Plant.Layer = LayerIndex;
					Plant.Sector = Sector;
				}
				continue;
			}
			if (Layer.DrawOrder != SORT_NoSort)
			{
				const INT Sign = Layer.DrawOrder == SORT_FrontToBack ? 1 : -1;
				Sort(&Decorations.DecoInfo(0), Decorations.DecoInfo.Num(), [Sign](const FDecoInfo& A, const FDecoInfo& B)
				{
					const INT DistanceA = A.TempScale.Y, DistanceB = B.TempScale.Y;
					return Sign * (DistanceA != DistanceB ? DistanceA - DistanceB : A.Distance - B.Distance);
				});
			}

			Painter.SetLayer(Layer, Sector);
			for (INT Section = 0; Section < Layer.StaticMesh->Sections.Num(); ++Section)
				if (Painter.SetSection(Section))
					for (INT Number = 0; Number < Decorations.DecoInfo.Num(); ++Number)
						if (Decorations.DecoInfo(Number).TempScale.X >= 0)
							Painter.Draw(Decorations.DecoInfo(Number));
		}
	}

	// Grass with soft edges has to come from far to near, whatever its layer asks for and wherever its sector ends.
	if (Blended.Num())
		Sort(&Blended(0), Blended.Num(), [](const FBlendedPlant& A, const FBlendedPlant& B)
		{
			const FLOAT DistanceA = A.Decoration->TempScale.Y, DistanceB = B.Decoration->TempScale.Y;
			return DistanceA < DistanceB ? 1 : DistanceA > DistanceB ? -1 : A.Decoration < B.Decoration ? -1 : A.Decoration > B.Decoration;
		});
	for (INT Number = 0; Number < Blended.Num(); ++Number)
	{
		const FBlendedPlant& Plant = Blended(Number);
		const FDecorationLayer& Layer = DecoLayers(Plant.Layer);
		const INT NumSections = Layer.StaticMesh->Sections.Num();
		Painter.SetLayer(Layer, Plant.Sector);
		for (INT Section = 0; Section < NumSections; ++Section)
			if (Painter.SetSection(Section))
				Painter.Draw(*Plant.Decoration);
	}
	unguard;
}
