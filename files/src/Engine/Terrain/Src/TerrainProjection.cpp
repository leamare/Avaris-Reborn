// The parts of a terrain that a projector covers.
//
// OpenUT2k4 by GloriousEggroll and contributors (https://github.com/GloriousEggroll/OpenUT2k4, MIT License)
// was used as closest reference implementation.
#include "Engine.h"

// A triangle is outside if one of the planes has all of it behind.
UBOOL UTerrainSector::IsInFrustum(INT X, INT Y, INT Triangle, const FPlane* FrustumPlanes) const
{
	const BYTE* Corner = GetTriangle(X, Y, Triangle);
	const FVector* Points[3];
	for (INT Index = 0; Index < 3; ++Index)
		Points[Index] = &GetVertex(X + TerrainQuad::X(Corner[Index]), Y + TerrainQuad::Y(Corner[Index])).Position;
	for (INT Side = 0; Side < 6; ++Side)
	{
		const FPlane& Plane = FrustumPlanes[Side];
		if (Plane.PlaneDot(*Points[0]) <= 0 && Plane.PlaneDot(*Points[1]) <= 0 && Plane.PlaneDot(*Points[2]) <= 0)
			return 0;
	}
	return 1;
}

void UTerrainSector::GetProjectorTriangles(FTerrainTriangles& Triangles, const FPlane* FrustumPlanes, INT MinQuadX, INT MinQuadY, INT MaxQuadX, INT MaxQuadY) const
{
	for (INT Y = MinQuadY; Y <= MaxQuadY; ++Y)
		for (INT X = MinQuadX; X <= MaxQuadX; ++X)
			for (INT Triangle = 0; Triangle < 2 && IsQuadVisible(X, Y); ++Triangle)
				if (IsInFrustum(X, Y, Triangle, FrustumPlanes))
					AddTriangle(Triangles, X, Y, Triangle);
}

void UTerrainSector::AttachProjector(AProjector* Projector, FProjectorRenderInfo* RenderInfo, INT MinQuadX, INT MinQuadY, INT MaxQuadX, INT MaxQuadY)
{
	guard(UTerrainSector::AttachProjector);
	Info->CheckComputeDataOnLoad();
	RemoveExpiredProjections(Projectors, Projector->Level->TimeSeconds);

	FStaticProjectorInfo* Surface = new FStaticProjectorInfo;
	const INT Width = MaxQuadX - MinQuadX + 2;
	for (INT Y = MinQuadY; Y <= MaxQuadY; ++Y)
	{
		for (INT X = MinQuadX; X <= MaxQuadX; ++X)
		{
			for (INT Triangle = 0; Triangle < 2 && IsQuadVisible(X, Y); ++Triangle)
			{
				if (!IsInFrustum(X, Y, Triangle, Projector->FrustumPlanes))
					continue;
				const BYTE* Corner = GetTriangle(X, Y, Triangle);
				for (INT Index = 0; Index < 3; ++Index)
				{
					const INT Number = Corner[Info->Inverted ? (3 - Index) % 3 : Index];	// A ceiling is seen from the other side.
					Surface->Indices.AddItem(X - MinQuadX + TerrainQuad::X(Number) + (Y - MinQuadY + TerrainQuad::Y(Number)) * Width);
				}
			}
		}
	}
	if (!Surface->Indices.Num())
	{
		Surface->RemoveRef();
		return;
	}

	const AProjector* Source = RenderInfo->Projector;
	const FVector Direction = Source->Rotation.Vector();
	for (INT Y = MinQuadY; Y <= MaxQuadY + 1; ++Y)
	{
		for (INT X = MinQuadX; X <= MaxQuadX + 1; ++X)
		{
			const FTerrainVertex& Vertex = GetVertex(X, Y);
			FLOAT Strength = 1.f;
			if (!(RenderInfo->ProjectorFlags & PRF_ProjectOnBackfaces))
				Strength = Max(Vertex.Normal | -Direction, 0.f);
			if (RenderInfo->ProjectorFlags & PRF_Gradient)
				Strength *= Clamp(1.f - ((Vertex.Position - Source->Location) | Direction) / Source->MaxTraceDistance, 0.f, 1.f);

			FStaticProjectorVertex* Covered = new(Surface->Vertices) FStaticProjectorVertex;
			Covered->WorldPosition = Vertex.Position;
			Covered->Normal = Vertex.Normal;
			Covered->Attenuation = Strength;
			Covered->ProjectedPosition = RenderInfo->Matrix.TransformFVector(Vertex.Position);
		}
	}
	Surface->BaseMaterial = NULL;
	Surface->TwoSided = 0;
	Surface->RenderInfo = RenderInfo->AddReference();
	Projectors.AddItem(Surface);
	unguard;
}
