// The fixed light on a terrain.
//
// OpenUT2k4 by GloriousEggroll and contributors (https://github.com/GloriousEggroll/OpenUT2k4, MIT License)
// was used as closest reference implementation.
#include "Engine.h"

extern ENGINE_API FRebuildTools GRebuildTools;

namespace
{

UBOOL IsForTerrain(const AActor* Light, const ATerrainInfo* Terrain, UBOOL bChangedOnly)
{
	return Light && Light->LightType == LT_Steady && Light->bStatic && Light->bNoDelete
		&& (Light->Region.ZoneNumber == Terrain->Region.ZoneNumber || Cast<ASkyZoneInfo>(Light->Region.Zone))
		&& Light->bSpecialLit == Terrain->bSpecialLit && Light->AffectType != AT_AffectSkeletal
		&& (!bChangedOnly || Light->bLightChanged);
}

UBOOL IsSun(const AActor* Light)
{
	return Light->LightEffect == LE_Sunlight;
}

// Whether the vertex is visible and near the zone of the terrain.
UBOOL NeedsLight(const ATerrainInfo* Terrain, const TArray<UBOOL>& InZone, INT X, INT Y)
{
	UBOOL bInZone = 0;
	for (INT NearY = Max(Y - 1, 0); NearY <= Min(Y + 1, Terrain->HeightmapY - 1); ++NearY)
		for (INT NearX = Max(X - 1, 0); NearX <= Min(X + 1, Terrain->HeightmapX - 1); ++NearX)
			bInZone |= InZone(Terrain->GetGlobalVertex(NearX, NearY));
	if (!bInZone)
		return 0;
	if (X == 0 || Y == 0 || X == Terrain->HeightmapX - 1 || Y == Terrain->HeightmapY - 1)
		return 1;
	return Terrain->GetQuadVisibilityBitmap(X, Y) || Terrain->GetQuadVisibilityBitmap(X - 1, Y)
		|| Terrain->GetQuadVisibilityBitmap(X, Y - 1) || Terrain->GetQuadVisibilityBitmap(X - 1, Y - 1);
}

UBOOL LightReaches(const ATerrainInfo* Terrain, const AActor* Light, const FVector& Point, const FVector& Normal)
{
	FVector Source = Light->Location;
	if (IsSun(Light))
		Source = Point - WORLD_MAX * Light->Rotation.Vector();
	else if ((Source - Point).SizeSquared() >= Square(Light->WorldLightRadius()) || (Normal | (Source - Point)) <= 0)
		return 0;
	FCheckResult Hit;
	return !Terrain->bStaticLighting || Terrain->XLevel->SingleLineCheck(Hit, NULL, Source, Point, TRACE_ShadowCast | TRACE_Level | TRACE_Actors);
}

BYTE AmbientByte(FLOAT Value)
{
	return (BYTE)Min<INT>(255 * Value, 255);
}

}

UBOOL FTerrainSectorLightInfo::ReachesAnything() const
{
	for (INT Index = 0; Index < VisibilityBitmap.Num(); ++Index)
		if (VisibilityBitmap(Index))
			return 1;
	return 0;
}

void UTerrainPrimitive::Illuminate(AActor* Owner, UBOOL bChangedOnly)
{
	guard(UTerrainPrimitive::Illuminate);
	Info->CheckComputeDataOnLoad();
	if ((GRebuildTools.GetCurrent()->Options & REBUILD_OnlyVisible) && Owner->IsHiddenEd())
		return;
	GWarn->BeginSlowTask(TEXT("Raytracing Terrain"), 1);

	TArray<AActor*> Lights;
	const TTransArray<AActor*>& Actors = Owner->XLevel->Actors;
	for (INT Index = 0; Index < Actors.Num(); ++Index)
		if (IsForTerrain(Actors(Index), Info, bChangedOnly))
			Lights.AddItem(Actors(Index));

	TArray<UBOOL> InZone;
	for (INT Vertex = 0; Vertex < Info->Vertices.Num(); ++Vertex)
		InZone.AddItem(Info->XLevel->Model->PointRegion(Info->Level, Info->Vertices(Vertex)).ZoneNumber == Info->Region.ZoneNumber);

	for (INT Index = 0; Index < Info->Sectors.Num(); ++Index)
	{
		GWarn->StatusUpdatef(Index, Info->Sectors.Num(), TEXT("Raytracing Terrain"));
		UTerrainSector* Sector = Info->Sectors(Index);
		const FSphere Bounds(&Sector->BoundingBox.GetExtrema(0), 2);
		if (!bChangedOnly)
			Sector->LightInfos.Empty();

		for (INT LightIndex = 0; LightIndex < Lights.Num(); ++LightIndex)
		{
			AActor* Light = Lights(LightIndex);
			if (!IsSun(Light) && (Light->Location - Bounds).SizeSquared() >= Square(Light->WorldLightRadius() + Bounds.W))
				continue;

			INT Known = 0;
			while (Known < Sector->LightInfos.Num() && Sector->LightInfos(Known).LightActor != Light)
				++Known;
			if (Known == Sector->LightInfos.Num())
				new(Sector->LightInfos) FTerrainSectorLightInfo(Light);
			FTerrainSectorLightInfo& LightInfo = Sector->LightInfos(Known);
			LightInfo.VisibilityBitmap.Empty();
			LightInfo.VisibilityBitmap.AddZeroed((Sector->NumVertices() + 7) / 8);

			for (INT Y = 0; Y <= Sector->QuadsY; ++Y)
			{
				for (INT X = 0; X <= Sector->QuadsX; ++X)
				{
					if (!NeedsLight(Info, InZone, Sector->OffsetX + X, Sector->OffsetY + Y))
						continue;
					const FTerrainVertex& Vertex = Sector->GetVertex(X, Y);
					if (LightReaches(Info, Light, Vertex.Position + Vertex.Normal, Vertex.Normal))
						LightInfo.SetReached(Sector->GetLocalVertex(X, Y));
				}
			}
			if (!LightInfo.ReachesAnything())
				Sector->LightInfos.Remove(Known);
		}
		Sector->StaticLight(1);
	}
	GWarn->EndSlowTask();
	unguard;
}

void UTerrainSector::StaticLight(UBOOL bForce)
{
	guard(UTerrainSector::StaticLight);
	for (INT Index = 0; !bForce && Index < LightInfos.Num(); ++Index)
		bForce = LightInfos(Index).LightActor->bDynamicLight || LightInfos(Index).LightActor->bLightChanged;
	if (!bForce)
		return;

	const AZoneInfo* Zone = Info->Region.Zone;
	const FPlane Ambient = FGetHSV(Zone->AmbientHue, Zone->AmbientSaturation, Zone->AmbientBrightness) * Zone->Level->Brightness * 0.5f;
	const FColor AmbientColor(AmbientByte(Ambient.X), AmbientByte(Ambient.Y), AmbientByte(Ambient.Z), 255);
	FTerrainVertex* Lit = &GetVertex(0, 0);
	for (INT Vertex = 0; Vertex < NumVertices(); ++Vertex)
		Lit[Vertex].Color = AmbientColor;

	for (INT Index = 0; Index < LightInfos.Num(); ++Index)
	{
		FDynamicLight Light(LightInfos(Index).LightActor);
		for (INT Vertex = 0; Vertex < NumVertices(); ++Vertex)
			if (LightInfos(Index).Reaches(Vertex))
				Lit[Vertex].Color += FColor(Light.Color * Light.SampleIntensity(Lit[Vertex].Position, Lit[Vertex].Normal) * 0.5f);
	}
	Block->VertexStream.Revision++;

	for (INT Y = 0; Y <= QuadsY; ++Y)
		for (INT X = 0; X <= QuadsX; ++X)
			Info->VertexColors(GetGlobalVertex(X, Y)) = GetVertex(X, Y).Color;
	unguard;
}
