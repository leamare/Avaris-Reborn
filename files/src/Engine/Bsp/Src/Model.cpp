// The contents of a model: making, emptying and changing it, and which of its leaves something is in.
#include "Engine.h"

IMPLEMENT_CLASS(UModel);

namespace
{

void DropProjections(UModel& Model)
{
	for (INT Index = 0; Index < Model.Nodes.Num(); ++Index)
	{
		TArray<FStaticProjectorInfo*>& List = Model.Nodes(Index).Projectors;
		while (List.Num())
		{
			FStaticProjectorInfo* Surface = List.Pop();
			Surface->RenderInfo->RemoveReference();
			Surface->RemoveRef();
		}
	}
}

AActor* const DeadLight = (AActor*)FLeaf::INVALID_LIGHT;

}

UModel::UModel()
:	Nodes(this), Verts(this), Vectors(this), Points(this), Surfs(this)
,	RootOutside(1)
,	bInvalidLightsRemoved(0)
,	bSectionsChanged(0)
{
	EmptyModel(1, 0);
}

UModel::UModel(ABrush* Owner, UBOOL InRootOutside)
:	Nodes(this), Verts(this), Vectors(this), Points(this), Surfs(this)
,	RootOutside(InRootOutside)
,	bInvalidLightsRemoved(0)
,	bSectionsChanged(0)
{
	SetFlags(RF_Transactional);
	EmptyModel(1, 1);
	if (Owner)
	{
		Owner->Brush = this;
		Owner->InitPosRotScale();
	}
}

void UModel::Destroy()
{
	guard(UModel::Destroy);

	DropProjections(*this);
	Super::Destroy();

	unguard;
}

// The polygons of a brush go wherever it goes.
void UModel::Rename(const TCHAR* InName, UObject* NewOuter)
{
	guard(UModel::Rename);

	if (NewOuter && Polys && Polys->GetOuter() == GetOuter())
		Polys->Rename(Polys->GetName(), NewOuter);
	Super::Rename(InName, NewOuter);

	unguard;
}

void UModel::EmptyModel(INT EmptySurfInfo, INT EmptyPolys)
{
	guard(UModel::EmptyModel);

	DropProjections(*this);
	Nodes.Empty();
	Verts.Empty();
	Bounds.Empty();
	LeafHulls.Empty();
	Leaves.Empty();
	Lights.Empty();
	Sections.Empty();
	LightMaps.Empty();
	LightMapTextures.Empty();
	DynamicLightMaps.Empty();

	if (EmptySurfInfo)
	{
		Surfs.Empty();
		Vectors.Empty();
		Points.Empty();
	}
	if (EmptyPolys)
		Polys = new(GetOuter(), NAME_None, RF_Transactional) UPolys;

	NumSharedSides = 4;
	NumZones = 0;
	for (FZoneProperties& Zone : Zones)
		Zone.ZoneActor = NULL;

	unguard;
}

void UModel::ShrinkModel()
{
	guard(UModel::ShrinkModel);

	Nodes.Shrink();
	Verts.Shrink();
	Surfs.Shrink();
	Vectors.Shrink();
	Points.Shrink();
	Bounds.Shrink();
	LeafHulls.Shrink();
	if (Polys)
		Polys->Element.Shrink();

	unguard;
}

void UModel::BuildBound()
{
	guard(UModel::BuildBound);

	TArray<FVector> Corners;
	for (INT Index = 0; Polys && Index < Polys->Element.Num(); ++Index)
	{
		const FPoly& Poly = Polys->Element(Index);
		for (INT Corner = 0; Corner < Poly.NumVertices; ++Corner)
			Corners.AddItem(Poly.Vertex[Corner]);
	}

	if (Corners.Num())
	{
		BoundingBox = FBox(&Corners(0), Corners.Num());
		BoundingSphere = FSphere(&Corners(0), Corners.Num());
	}
	else
		BoundingBox = FBox(0);

	unguard;
}

// Moves the polygons from the coordinates of the brush into the world.
void UModel::Transform(ABrush* Owner)
{
	guard(UModel::Transform);
	check(Owner);

	FModelCoords Coords;
	const FLOAT Orientation = Owner->BuildCoords(&Coords, NULL);
	Polys->Element.ModifyAllItems();
	for (INT Index = 0; Index < Polys->Element.Num(); ++Index)
		Polys->Element(Index).Transform(Coords, Owner->PrePivot, Owner->Location, Orientation);

	unguard;
}

// The model itself cannot be kept for an undo, only its polygons.
void UModel::Modify(UBOOL DoTransArrays)
{
	guard(UModel::Modify);

	if (Polys)
		Polys->Modify();

	unguard;
}

void UModel::ModifySurf(INT Index, UBOOL UpdateMaster)
{
	guard(UModel::ModifySurf);

	Surfs.ModifyItem(Index);
	const FBspSurf& Surf = Surfs(Index);
	if (UpdateMaster && Surf.Actor)
		Surf.Actor->Brush->Polys->Element.ModifyItem(Surf.iBrushPoly);

	unguard;
}

void UModel::ModifyAllSurfs(UBOOL UpdateMaster)
{
	for (INT Index = 0; Index < Surfs.Num(); ++Index)
		ModifySurf(Index, UpdateMaster);
}

void UModel::ModifySelectedSurfs(UBOOL UpdateMaster)
{
	for (INT Index = 0; Index < Surfs.Num(); ++Index)
		if (Surfs(Index).PolyFlags & PF_Selected)
			ModifySurf(Index, UpdateMaster);
}

// Adds the leaves that a box touches. It is taken a bit too large rather than too small.
void UModel::BoxLeaves(TArray<INT>& Result, FBox Box)
{
	guard(UModel::BoxLeaves);

	if (!Nodes.Num())
		return;

	FVector Center, Extent;
	Box.GetCenterAndExtents(Center, Extent);

	// A sphere is enough around a box with about equal sides, that is much faster to compare.
	const FLOAT Shortest = Min(Min(Extent.X, Extent.Y), Extent.Z), Longest = Max(Max(Extent.X, Extent.Y), Extent.Z);
	const UBOOL Round = 2.f * Shortest > Longest;
	const FLOAT Radius = Extent.Size();

	static TArray<INT> Pending;		// Keeps its size, this is asked for every moving actor.
	if (Pending.Num() < Nodes.Num())
		Pending.Add(Nodes.Num() - Pending.Num());
	INT Count = 0;
	Pending(Count++) = 0;
	while (Count)
	{
		const FBspNode& Node = Nodes(Pending(--Count));
		const FLOAT Reach = Round ? Radius : FBoxPushOut(Node.Plane, Extent);
		const FLOAT Distance = Node.Plane.PlaneDot(Center);
		for (INT Side = 0; Side < 2; ++Side)
		{
			if ((Side ? -Distance : Distance) >= Reach)
				continue;
			const INT Child = Side ? Node.iFront : Node.iBack;
			if (Child != INDEX_NONE)
				Pending(Count++) = Child;
			else if (Node.iLeaf[Side] != INDEX_NONE)
				Result.AddItem(Node.iLeaf[Side]);
		}
	}

	unguard;
}

UBOOL UModel::HasInvalidLeafLights()
{
	return !bInvalidLightsRemoved && Lights.FindItemIndex(DeadLight) != INDEX_NONE;
}

// Closes the gaps that destroyed lights have left in the lists of the leaves.
void UModel::RemoveInvalidLeafLights()
{
	guard(UModel::RemoveInvalidLeafLights);

	TArray<AActor*> Left;
	TArray<INT> NewPlaces(Lights.Num());
	for (INT Index = 0; Index < Lights.Num(); ++Index)
	{
		NewPlaces(Index) = Left.Num();
		if (Lights(Index) != DeadLight)
			Left.AddItem(Lights(Index));
	}
	if (Left.Num() && Left.Last())		// Nothing may read past the end of the last list.
		Left.AddItem(NULL);

	for (INT Index = 0; Index < Leaves.Num(); ++Index)
	{
		INT& List = Leaves(Index).iPermeating;
		if (List >= 0)
			List = NewPlaces.IsValidIndex(List) ? NewPlaces(List) : INDEX_NONE;
	}

	debugf(NAME_DevSam, TEXT("%i of %i entries for lights of leaves are left"), Left.Num(), Lights.Num());
	Lights = Left;
	bInvalidLightsRemoved = 1;

	unguard;
}
