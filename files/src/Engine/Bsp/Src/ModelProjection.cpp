// The parts of the walls that a projector covers.
//
// OpenUT2k4 by GloriousEggroll and contributors (https://github.com/GloriousEggroll/OpenUT2k4, MIT License)
// was used as closest reference implementation.
#include "Engine.h"

namespace
{

struct FCoveredCorner
{
	FVector	World, Projected;
	FLOAT	Strength;
	FLOAT	U, V;

	// The point on the way to another corner.
	FCoveredCorner Towards(const FCoveredCorner& End, FLOAT Part) const
	{
		return
		{
			World + (End.World - World) * Part, Projected + (End.Projected - Projected) * Part,
			Strength + (End.Strength - Strength) * Part, U + (End.U - U) * Part, V + (End.V - V) * Part
		};
	}
};

// Keeps what is on the front side of a plane.
void ClipCorners(TArray<FCoveredCorner>& Corners, const FPlane& Plane)
{
	TArray<FCoveredCorner> Left;
	for (INT Index = 0; Index < Corners.Num(); ++Index)
	{
		const FCoveredCorner& Previous = Corners((Index ? Index : Corners.Num()) - 1);
		const FCoveredCorner& Current = Corners(Index);
		const FLOAT Before = Plane.PlaneDot(Previous.World), Here = Plane.PlaneDot(Current.World);
		if (Before * Here < 0.f)
			Left.AddItem(Previous.Towards(Current, Before / (Before - Here)));
		if (Here >= 0.f)
			Left.AddItem(Current);
	}
	ExchangeArray(Corners, Left);
}

}

void UModel::AttachProjector(INT iNode, FProjectorRenderInfo* RenderInfo, const FPlane* FrustumPlanes)
{
	guard(UModel::AttachProjector);

	FBspNode& Node = Nodes(iNode);
	const FBspSurf& Surf = Surfs(Node.iSurf);
	if ((Surf.PolyFlags & PF_Invisible) || (Node.NodeFlags & NF_NotVisBlocking))
		return;

	const AProjector* Projector = RenderInfo->Projector;
	RemoveExpiredProjections(Node.Projectors, Projector->Level->TimeSeconds);

	const FVector Direction = Projector->Rotation.Vector();
	const FLOAT Facing = (RenderInfo->ProjectorFlags & PRF_ProjectOnBackfaces) ? 1.f : Max(Node.Plane | -Direction, 0.f);

	FVector AxisU(0, 0, 0), AxisV(0, 0, 0);
	if (Surf.Material)
	{
		AxisU = Vectors(Surf.vTextureU) / Max(Surf.Material->MaterialUSize(), 1);
		AxisV = Vectors(Surf.vTextureV) / Max(Surf.Material->MaterialVSize(), 1);
	}

	TArray<FCoveredCorner> Corners;
	for (INT Index = Node.NumVertices - 1; Index >= 0; --Index)
	{
		FCoveredCorner Corner;
		Corner.World = Points(Verts(Node.iVertPool + Index).pVertex);
		Corner.Projected = RenderInfo->Matrix.TransformFVector(Corner.World);
		Corner.Strength = Facing;
		if (RenderInfo->ProjectorFlags & PRF_Gradient)
			Corner.Strength *= Clamp(1.f - ((Corner.World - Projector->Location) | Direction) / Projector->MaxTraceDistance, 0.f, 1.f);
		Corner.U = (Corner.World - Points(Surf.pBase)) | AxisU;
		Corner.V = (Corner.World - Points(Surf.pBase)) | AxisV;
		Corners.AddItem(Corner);
	}
	for (INT Side = 0; FrustumPlanes && Side < 6; ++Side)
		ClipCorners(Corners, FrustumPlanes[Side]);
	if (Corners.Num() < 3)
		return;

	FStaticProjectorInfo* Covered = NEW FStaticProjectorInfo;
	Covered->RenderInfo = RenderInfo->AddReference();
	Covered->BaseMaterial = Surf.Material;
	Covered->Vertices.Add(Corners.Num());
	if (Surf.Material)
		Covered->BaseUVs.Add(Corners.Num());
	for (INT Index = 0; Index < Corners.Num(); ++Index)
	{
		const FCoveredCorner& Corner = Corners(Index);
		FStaticProjectorVertex& Vertex = Covered->Vertices(Index);
		Vertex.WorldPosition = Corner.World;
		Vertex.Normal = Node.Plane;
		Vertex.Attenuation = Corner.Strength;
		Vertex.ProjectedPosition = Corner.Projected;
		if (Surf.Material)
			Covered->BaseUVs(Index) = {Corner.U, Corner.V};
		if (Index >= 2)
			for (INT Used : {0, Index - 1, Index})
				Covered->Indices.AddItem(Used);
	}
	Node.Projectors.AddItem(Covered);

	unguard;
}
