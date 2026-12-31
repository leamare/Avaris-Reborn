// The selected vertices of a terrain in the editor.
//
// Lumix Engine by Mikulas Florek and contributors (https://github.com/nem0/LumixEngine, MIT License)
// was used as closest reference implementation.
#include "Engine.h"

namespace
{

FLOAT GetToolStrength()
{
	return GTerrainTools.GetStrength() / 100.f;
}

}

UBOOL ATerrainInfo::GetClosestVertex(const FVector& Place, FVector* OutVertex, INT* OutX, INT* OutY) const
{
	const FVector Local = WorldToHeightmap(Place);
	const INT X = appRound(Local.X), Y = appRound(Local.Y);
	if (OutX)
		*OutX = X;
	if (OutY)
		*OutY = Y;
	if (!HasVertex(X, Y))
		return 0;
	if (OutVertex)
		*OutVertex = GetVertexPos(X, Y);
	return 1;
}

INT ATerrainInfo::FindSelectedVertex(INT X, INT Y) const
{
	for (INT Index = 0; Index < SelectedVertices.Num(); ++Index)
		if (SelectedVertices(Index).X == X && SelectedVertices(Index).Y == Y)
			return Index;
	return INDEX_NONE;
}

void ATerrainInfo::AddSelectedVertex(INT X, INT Y, FLOAT Weight)
{
	FSelectedTerrainVertex& Vertex = SelectedVertices(SelectedVertices.Add());
	Vertex.X = X;
	Vertex.Y = Y;
	Vertex.OldHeight = GetHeightmap(X, Y);
	Vertex.Weight = Weight;
	Vertex.Delta = 0;
}

// Selects a vertex, or takes it out if it was selected. Answers 1 if it is selected now.
UBOOL ATerrainInfo::SelectVertex(const FVector& Place)
{
	guard(ATerrainInfo::SelectVertex);
	INT X, Y;
	if (!GetClosestVertex(Place, NULL, &X, &Y))
		return 0;
	if (GTerrainTools.bFirstClick)
	{
		GTerrainTools.RefHeight = GetHeightmap(X, Y);
		GTerrainTools.bFirstClick = 0;
	}

	const UBOOL bSelect = FindSelectedVertex(X, Y) == INDEX_NONE;
	const INT Mirror = GTerrainTools.GetMirrorAxis();
	for (INT Side = 0; Side < 4; ++Side)
	{
		const INT SideX = Side & MIRRORAXIS_X ? HeightmapX - X : X, SideY = Side & MIRRORAXIS_Y ? HeightmapY - Y : Y;
		if ((Side & Mirror) != Side || !HasVertex(SideX, SideY))
			continue;
		const INT Known = FindSelectedVertex(SideX, SideY);
		if (bSelect && Known == INDEX_NONE)
			AddSelectedVertex(SideX, SideY, GetToolStrength());
		else if (!bSelect && Known != INDEX_NONE)
			SelectedVertices.Remove(Known);
	}
	return bSelect;
	unguard;
}

void ATerrainInfo::SelectVerticesInBox(const FBox& Box)
{
	guard(ATerrainInfo::SelectVerticesInBox);
	const FVector From = WorldToHeightmap(Box.Min), To = WorldToHeightmap(Box.Max);
	SelectedVertices.Empty();
	for (INT Y = Max(appTrunc(From.Y), 0); Y <= Min(appTrunc(To.Y), HeightmapY - 1); ++Y)
		for (INT X = Max(appTrunc(From.X), 0); X <= Min(appTrunc(To.X), HeightmapX - 1); ++X)
			AddSelectedVertex(X, Y, 1);
	unguard;
}

// Adds the vertices around the selected ones. Up to the inner radius with the full weight, then less and less.
void ATerrainInfo::SoftSelect(FLOAT InnerRadius, FLOAT OuterRadius)
{
	guard(ATerrainInfo::SoftSelect);
	TArray<INT> Numbers;		// 1 + the place among the selected ones, for each vertex
	Numbers.AddZeroed(Vertices.Num());
	for (INT Index = 0; Index < SelectedVertices.Num(); ++Index)
	{
		FSelectedTerrainVertex& Vertex = SelectedVertices(Index);
		Vertex.Delta = 0;
		Vertex.OldHeight = GetHeightmap(Vertex.X, Vertex.Y);
		Numbers(GetGlobalVertex(Vertex.X, Vertex.Y)) = Index + 1;
	}

	const INT Reach = (INT)((Rotation.Vector() * OuterRadius).TransformVectorBy(ToHeightmap).Size2D() + 1);
	const INT NumCenters = SelectedVertices.Num();
	for (INT Index = 0; Index < NumCenters; ++Index)
	{
		const INT CenterX = SelectedVertices(Index).X, CenterY = SelectedVertices(Index).Y;
		const FVector& Center = GetVertexPos(CenterX, CenterY);
		const INT MinX = Max(CenterX - Reach, 0), MaxX = Min(CenterX + Reach, HeightmapX - 1);
		const INT MinY = Max(CenterY - Reach, 0), MaxY = Min(CenterY + Reach, HeightmapY - 1);

		// The weight ends at the last vertex in the radius.
		INT Farthest = 0;
		for (INT Y = MinY; Y <= MaxY; ++Y)
		{
			for (INT X = MinX; X <= MaxX; ++X)
			{
				const FLOAT Distance = (Center - GetVertexPos(X, Y)).Size2D();
				if (Distance < OuterRadius && Distance > Farthest)
					Farthest = (INT)Distance;
			}
		}
		const INT Length = (INT)(Farthest - InnerRadius);

		for (INT Y = MinY; Y <= MaxY; ++Y)
		{
			for (INT X = MinX; X <= MaxX; ++X)
			{
				const FLOAT Distance = (Center - GetVertexPos(X, Y)).Size2D() - InnerRadius;
				if (Distance > Length)
					continue;
				FLOAT Weight = GetToolStrength();
				if (Distance > 0)
					Weight *= SelectedVertices(Index).Weight * (0.5f + 0.5f * appCos(PI * Distance / Length));
				if (Weight <= 0)
					continue;
				INT& Number = Numbers(GetGlobalVertex(X, Y));
				if (Number)
					SelectedVertices(Number - 1).Weight = Max(SelectedVertices(Number - 1).Weight, Weight);
				else
				{
					AddSelectedVertex(X, Y, Weight);
					Number = SelectedVertices.Num();
				}
			}
		}
	}
	unguard;
}

void ATerrainInfo::SoftDeselect()
{
	guard(ATerrainInfo::SoftDeselect);
	for (INT Index = SelectedVertices.Num() - 1; Index >= 0; --Index)
		if (SelectedVertices(Index).Weight != 1.f)
			SelectedVertices.Remove(Index);
	unguard;
}

void ATerrainInfo::MoveVertices(FLOAT Delta)
{
	guard(ATerrainInfo::MoveVertices);
	for (INT Index = 0; Index < SelectedVertices.Num(); ++Index)
	{
		FSelectedTerrainVertex& Vertex = SelectedVertices(Index);
		Vertex.Delta += Delta;
		SetHeightmap(Vertex.X, Vertex.Y, Clamp<INT>(Vertex.OldHeight - 8.f * Vertex.Delta * Vertex.Weight, 0, MAXWORD));
	}
	UpdateFromSelectedVertices();
	unguard;
}

void ATerrainInfo::ResetMove()
{
	guard(ATerrainInfo::ResetMove);
	for (INT Index = 0; Index < SelectedVertices.Num(); ++Index)
	{
		FSelectedTerrainVertex& Vertex = SelectedVertices(Index);
		Vertex.Delta = 0;
		SetHeightmap(Vertex.X, Vertex.Y, Vertex.OldHeight);
	}
	UpdateFromSelectedVertices();
	unguard;
}

// The neighbours change too, because their normals do.
void ATerrainInfo::UpdateFromSelectedVertices()
{
	guard(ATerrainInfo::UpdateFromSelectedVertices);
	if (!SelectedVertices.Num())
		return;
	INT MinX = HeightmapX, MinY = HeightmapY, MaxX = 0, MaxY = 0;
	for (INT Index = 0; Index < SelectedVertices.Num(); ++Index)
	{
		MinX = Min(MinX, SelectedVertices(Index).X);
		MinY = Min(MinY, SelectedVertices(Index).Y);
		MaxX = Max(MaxX, SelectedVertices(Index).X);
		MaxY = Max(MaxY, SelectedVertices(Index).Y);
	}
	Update(0, Max(MinX - 1, 0), Max(MinY - 1, 0), Min(MaxX + 2, HeightmapX), Min(MaxY + 2, HeightmapY), 1);
	unguard;
}
