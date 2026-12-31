// The light on static meshes that do not move. The editor finds out which lights reach which vertices, the colors follow from that.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "Engine.h"
#include "UnRenderPrivate.h"

static UBOOL Reaches(const AActor* Light, const AActor* Owner, const FSphere& Bounds, const FLeaf& Leaf)
{
	if (Light->LightType == LT_None || Light->bDeleteMe || Light->bDynamicLight || Light->bHiddenEd || Light->bHiddenEdGroup)
		return 0;
	if (Light->AffectType == AT_AffectSkeletal || Light->bSpecialLit != Owner->bSpecialLit)
		return 0;
	if (Light->LightEffect == LE_Sunlight)
		return Light->Region.ZoneNumber == Leaf.iZone || Cast<ASkyZoneInfo>(Light->Region.Zone);
	return (Light->Location - Bounds).SizeSquared() < Square(Light->WorldLightRadius() + Bounds.W);
}

// Each leaf of the level has a list of lights, which ends with nothing.
static void FindLights(const AActor* Owner, const FSphere& Bounds, TArray<AActor*>& Lights)
{
	const UModel* const Model = Owner->XLevel->Model;
	for (INT Index = 0; Index < Owner->Leaves.Num(); ++Index)
	{
		const FLeaf& Leaf = Model->Leaves(Owner->Leaves(Index));
		if (Leaf.iPermeating < 0)
			continue;
		for (INT Entry = Leaf.iPermeating; AActor* const Light = Model->Lights(Entry); ++Entry)
			if (Reaches(Light, Owner, Bounds, Leaf))
				Lights.AddUniqueItem(Light);
	}
}

static UBOOL IsLit(const AActor* Owner, const AActor* Light, const FVector& Place, const FVector& Normal)
{
	const DWORD Blocking = TRACE_ShadowCast | TRACE_Level | TRACE_Actors;
	FCheckResult Hit(0);
	if (Light->LightEffect == LE_Sunlight)
	{
		const FVector Direction = Light->Rotation.Vector();
		if ((Direction | Normal) > 0.f)
			return 0;
		return !Owner->bStaticLighting || Owner->XLevel->SingleLineCheck(Hit, NULL, Place - Direction * HALF_WORLD_MAX, Place - Direction * 4.f, Blocking);
	}
	const FVector ToLight = Light->Location - Place;
	if ((ToLight | Normal) < 0.f)
		return 0;
	return !Owner->bStaticLighting || Owner->XLevel->SingleLineCheck(Hit, NULL, Place + ToLight.SafeNormal() * 4.f, Light->Location, Blocking);
}

void UStaticMesh::Illuminate(AActor* Owner, UBOOL ChangedOnly)
{
	guard(UStaticMesh::Illuminate);
	const AMover* const Mover = Owner->IsAMover() ? Cast<AMover>(Owner) : NULL;
	if (!Owner->bStatic && (!Mover || Mover->bDynamicLightMover))
	{
		Owner->StaticMeshInstance = NULL;
		return;
	}
	if (Owner->bHiddenEd || Owner->bHiddenEdGroup)
		return;

	FDynamicActor* const Drawn = Owner->GetActorRenderData();
	TArray<AActor*> Lights;
	FindLights(Owner, Drawn->BoundingSphere, Lights);

	const INT NumVertices = VertexStream.Vertices.Num();
	const UBOOL bAll = !ChangedOnly || Owner->bLightChanged || !Owner->StaticMeshInstance;
	if (bAll)
	{
		Owner->StaticMeshInstance = new(Owner->GetOuter(), NAME_None, 0) UStaticMeshInstance;
		Owner->StaticMeshInstance->ColorStream.Colors.AddZeroed(NumVertices);
	}
	TArray<FStaticMeshLightInfo>& Known = Owner->StaticMeshInstance->Lights;
	for (INT Index = Known.Num() - 1; Index >= 0; --Index)
		if (!Known(Index).LightActor || Known(Index).LightActor->bLightChanged)
			Known.Remove(Index);

	for (INT Index = 0; Index < Lights.Num(); ++Index)
	{
		AActor* const Light = Lights(Index);
		if (!bAll && !Light->bLightChanged)
			continue;
		TArray<BYTE>& Bits = (new(Known) FStaticMeshLightInfo(Light))->VisibilityBits;
		Bits.AddZeroed((NumVertices + 7) / 8);
		for (INT Vertex = 0; Vertex < NumVertices; ++Vertex)
		{
			const FStaticMeshVertex& V = VertexStream.Vertices(Vertex);
			const FVector Place = Drawn->LocalToWorld.TransformFVector(V.Position);
			const FVector Normal = Drawn->LocalToWorld.TransformNormal(V.Normal).SafeNormal();
			if (IsLit(Owner, Light, Place, Normal))
				Bits(Vertex / 8) |= 1 << (Vertex & 7);
		}
	}
	CalculateStaticMeshLighting(this, Owner->StaticMeshInstance, Drawn);
	Owner->bLightChanged = 0;
	unguard;
}

// Adds up the lights that shine steadily. The others are drawn on top.
void CalculateStaticMeshLighting(UStaticMesh* Mesh, UStaticMeshInstance* Instance, FDynamicActor* Drawn)
{
	guard(CalculateStaticMeshLighting);
	TArray<FColor>& Colors = Instance->ColorStream.Colors;
	const TArray<FStaticMeshVertex>& Vertices = Mesh->VertexStream.Vertices;
	for (INT Vertex = 0; Vertex < Colors.Num(); ++Vertex)
		Colors(Vertex) = FColor(0, 0, 0, 0);
	++Instance->ColorStream.Revision;

	for (INT Index = 0; Index < Instance->Lights.Num(); ++Index)
	{
		FStaticMeshLightInfo& Info = Instance->Lights(Index);
		FDynamicLight* const Light = Info.LightActor ? Info.LightActor->GetLightRenderData() : NULL;
		Info.Applied = Light && !Light->Changed && !Light->Dynamic;
		if (!Info.Applied)
			continue;
		for (INT Vertex = 0; Vertex < Vertices.Num(); ++Vertex)
		{
			if (!(Info.VisibilityBits(Vertex / 8) & (1 << (Vertex & 7))))
				continue;
			const FVector Place = Drawn->LocalToWorld.TransformFVector(Vertices(Vertex).Position);
			const FVector Normal = Drawn->LocalToWorld.TransformNormal(Vertices(Vertex).Normal).SafeNormal();
			Colors(Vertex) += FColor(0.5f * Light->Color * Light->SampleIntensity(Place, Normal));
		}
	}

	for (INT Vertex = 0; Vertex < Vertices.Num(); ++Vertex)
	{
		const FColor& Own = Mesh->ColorStream.Colors(Vertex);
		FColor& Color = Colors(Vertex);
		if (Mesh->UseVertexColor)
		{
			Color.R = Color.R * Own.R / 255;
			Color.G = Color.G * Own.G / 255;
			Color.B = Color.B * Own.B / 255;
		}
		Color.A = Own.A;
	}
	unguard;
}
