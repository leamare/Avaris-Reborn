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

	UViewport* Viewport = SceneNode->Viewport;
	const FVector Eye = SceneNode->ViewOrigin;
	FLOAT MaxExtent = 0;
	for (INT Layer = 0; Layer < DecoLayers.Num(); ++Layer)
		MaxExtent = Max(MaxExtent, GetMeshExtent(DecoLayers(Layer)));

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
			if (Layer.DrawOrder != SORT_NoSort)
			{
				const INT Sign = Layer.DrawOrder == SORT_FrontToBack ? 1 : -1;
				Sort(&Decorations.DecoInfo(0), Decorations.DecoInfo.Num(), [Sign](const FDecoInfo& A, const FDecoInfo& B)
				{
					const INT DistanceA = A.TempScale.Y, DistanceB = B.TempScale.Y;
					return Sign * (DistanceA != DistanceB ? DistanceA - DistanceB : A.Distance - B.Distance);
				});
			}

			if (Layer.LitDirectional)
				SetSuns(RI, Sector);
			RI->EnableLighting(Layer.LitDirectional && !Viewport->IsWire(), 0, 1, NULL, Viewport->Actor->RendMap == REN_LightingOnly);

			UStaticMesh* Mesh = Layer.StaticMesh;
			enum { MAX_STREAMS = 9 };
			FVertexStream* Streams[MAX_STREAMS] = {&Mesh->VertexStream};
			INT NumStreams = 1;
			for (INT Stream = 0; Stream < Mesh->UVStreams.Num() && NumStreams < MAX_STREAMS; ++Stream)
				Streams[NumStreams++] = &Mesh->UVStreams(Stream);
			RI->SetVertexStreams(VS_FixedFunction, Streams, NumStreams);
			RI->SetIndexBuffer(&Mesh->IndexBuffer, 0);

			for (INT SectionIndex = 0; SectionIndex < Mesh->Sections.Num(); ++SectionIndex)
			{
				const FStaticMeshSection& Section = Mesh->Sections(SectionIndex);
				if (!Section.NumPrimitives)
					continue;
				DECLARE_STATIC_UOBJECT(UColorModifier, Tinted, {});
				DECLARE_STATIC_UOBJECT(UShader, WireShader, { WireShader->Wireframe = 1; });
				UMaterial* Material = Mesh->Materials(SectionIndex).Material;
				if (Viewport->IsWire())
					Material = WireShader;
				else if (!Material)
					Material = Viewport->Actor->Level->DefaultTexture->Get(Viewport->CurrentTime, Viewport);
				Tinted->Material = Material;
				RI->SetMaterial(Tinted);
				STAT_INC_BY(GStats.DWORDStats(GEngineStats.STATS_DecoLayer_Triangles), NumVisible * Section.NumPrimitives);

				for (INT Number = 0; Number < Decorations.DecoInfo.Num(); ++Number)
				{
					const FDecoInfo& Decoration = Decorations.DecoInfo(Number);
					if (Decoration.TempScale.X < 0)
						continue;
					RI->SetTransform(TT_LocalToWorld,
						FScaleMatrix(Decoration.Scale) * FRotationMatrix(Decoration.Rotation) * FTranslationMatrix(Decoration.Location));
					FColor Color = Decoration.Color;
					Color.A *= Decoration.TempScale.X;
					RI->SetGlobalColor(Color);
					RI->DrawPrimitive(Section.IsStrip ? PT_TriangleStrip : PT_TriangleList, Section.FirstIndex, Section.NumPrimitives,
						Section.MinVertexIndex, Section.MaxVertexIndex);
				}
			}
		}
	}
	unguard;
}
