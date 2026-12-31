// What is seen of a level: the way through the BSP tree, from near to far.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "Engine.h"
#include "VisibleFrame.h"

namespace
{

// Those of the things that a side needs. The list is only copied if some are left out.
template <class T, class TFilter> void Select(T** All, INT NumAll, T**& Selected, INT& NumSelected, TFilter IsNeeded)
{
	NumSelected = 0;
	for (INT Index = 0; Index < NumAll; ++Index)
		NumSelected += IsNeeded(All[Index]) != 0;
	Selected = All;
	if (NumSelected == NumAll)
		return;
	Selected = New<T*>(GSceneMem, NumSelected);
	for (INT Index = 0, Next = 0; Index < NumAll; ++Index)
		if (IsNeeded(All[Index]))
			Selected[Next++] = All[Index];
}

}

/*-----------------------------------------------------------------------------
	The tree.
-----------------------------------------------------------------------------*/

UBOOL FVisibleFrame::IsSubtreeSeen(const FBspNode& Node)
{
	STAT_INC(GStats.DWORDStats(GEngineStats.STATS_Visibility_MaskTests));
	if (ViewZone && !(Node.ZoneMask & SeenZoneMask))
	{
		STAT_INC(GStats.DWORDStats(GEngineStats.STATS_Visibility_MaskRejects));
		return 0;
	}
	if (Node.iRenderBound == INDEX_NONE)
		return 1;
	STAT_INC(GStats.DWORDStats(GEngineStats.STATS_Visibility_BoxTests));
	const FBox& Box = Model->Bounds(Node.iRenderBound);
	if (!ViewZone)
	{
		if (Zones[0].Visible(Box))
			return 1;
	}
	else
		for (INT iZone : SeenZones)
			if ((Node.ZoneMask & ((QWORD)1 << iZone)) && Zones[iZone].Visible(Box))
				return 1;
	STAT_INC(GStats.DWORDStats(GEngineStats.STATS_Visibility_BoxRejects));
	return 0;
}

void FVisibleFrame::Split(const FReaching& All, const FPlane& Plane, FReaching* Sides) const
{
	for (INT Side = 0; Side < 2; ++Side)
	{
		const FLOAT Sign = Side ? 1.f : -1.f;
		Select(All.Lights, All.NumLights, Sides[Side].Lights, Sides[Side].NumLights, [&](const FDynamicLight* Light)
		{
			return Light->Actor->LightEffect == LE_Sunlight || Sign * Plane.PlaneDot(Light->Position) > -Light->Radius;
		});
		Select(All.Projectors, All.NumProjectors, Sides[Side].Projectors, Sides[Side].NumProjectors, [&](const FProjectorRenderInfo* Projection)
		{
			return Sign * Plane.PlaneDot(Projection->BoundingBoxCenter) > -FBoxPushOut(Plane, Projection->BoundingBoxExtent);
		});
	}
}

void FVisibleFrame::VisitNode(INT iNode, const FReaching& Reaching)
{
	const FBspNode& Node = Model->Nodes(iNode);
	if (!IsSubtreeSeen(Node))
		return;
	FReaching Sides[2];
	Split(Reaching, Node.Plane, Sides);
	const INT Near = Node.Plane.PlaneDot(Eye) > 0.f, Far = 1 - Near;
	VisitSide(iNode, Near, Sides[Near]);
	// All walls in this plane.
	for (INT iWall = iNode; iWall != INDEX_NONE; iWall = Model->Nodes(iWall).iPlane)
		AddWall(iWall, Sides[Far]);
	VisitSide(iNode, Far, Sides[Far]);
}

void FVisibleFrame::VisitSide(INT iNode, INT Side, const FReaching& Reaching)
{
	const FBspNode& Node = Model->Nodes(iNode);
	if (Node.iChild[Side] != INDEX_NONE)
		VisitNode(Node.iChild[Side], Reaching);
	else if (Node.iLeaf[Side] != INDEX_NONE)
		VisitLeaf(Node.iLeaf[Side], Reaching);
}

/*-----------------------------------------------------------------------------
	Walls.
-----------------------------------------------------------------------------*/

void FVisibleFrame::AddWall(INT iNode, const FReaching& Reaching)
{
	const FBspNode& Node = Model->Nodes(iNode);
	const FBspSurf& Surf = Model->Surfs(Node.iSurf);
	const INT Side = Node.Plane.PlaneDot(Eye) > 0.f;
	if (!Side && ViewZone && !(Surf.PolyFlags & (PF_TwoSided | PF_Portal)))
		return;
	if (!GetZone(Node.iZone[Side]).Visible(Node.ExclusiveSphereBound))
		return;

	const UBOOL bInvisible = (Surf.PolyFlags & PF_Invisible) != 0;
	UBOOL bShown = !bInvisible;
	DWORD StencilMask = 0;
	if (Surf.PolyFlags & PF_FakeBackdrop)
	{
		if (FindSky(Node.iZone[Side]))
			bShown = 0;
	}
	else if (Surf.PolyFlags & PF_Mirrored)
	{
		StencilMask = FindMirror(Node, Side);
		bShown = 1;
	}
	else if (ViewZone && (Surf.PolyFlags & PF_Portal))
	{
		if (bLooksThrough)
			LookThrough(Node, Surf, Side);
		else
			bShown = 1;
	}
	else if (Surf.PolyFlags & PF_AntiPortal)
	{
		if (bLooksThrough)
			HideBehind(Node, Surf, Side);
		else
			bShown = 1;
	}
	else if (!(ShowFlags & SHOW_PlayerCtrl))
		bShown = 1;

	if (bShown && Node.iZone[Side] != SceneNode->InvisibleZone && Node.iSection != INDEX_NONE && (ShowFlags & SHOW_BSP))
		AddWallToLists(iNode, Reaching, StencilMask);
}

void FVisibleFrame::AddWallToLists(INT iNode, const FReaching& Reaching, DWORD StencilMask)
{
	const FBspNode& Node = Model->Nodes(iNode);
	const FBspSurf& Surf = Model->Surfs(Node.iSurf);
	if (StencilMask)
	{
		FBspStencilList* Mask = NULL;
		for (FBspStencilList* Other : Masks)
			if (Other->StencilMask == StencilMask && Other->SectionIndex == Node.iSection)
				Mask = Other;
		if (!Mask)
			Masks.Add(Mask = new(GSceneMem) FBspStencilList(Model, Node.iSection, StencilMask));
		Mask->AddNode(iNode);
	}
	if ((Surf.PolyFlags & PF_Mirrored) && (Surf.PolyFlags & PF_Invisible))
		return;

	if (Surf.Material && Surf.Material->RequiresSorting())
	{
		// Everything that was found before is nearer.
		const FSortedThing Thing = {NULL, iNode, Reaching};
		Sorted.Insert(Sorted.GetFirst(), Thing);
		return;
	}
	FBspDrawList*& List = WallsOfSection[Node.iSection];
	if (!List)
		Walls.Add(List = new(GSceneMem) FBspDrawList(Model, Node.iSection));
	List->AddNode(iNode, Reaching.Lights, Reaching.NumLights, Reaching.Projectors, Reaching.NumProjectors, Level->TimeSeconds);
	MarkLightMap(Node, Reaching);
}

// In the editor a light that was changed is put into the light map while it is shown.
void FVisibleFrame::MarkLightMap(const FBspNode& Node, const FReaching& Reaching)
{
	if (!GIsEditor || !Model->LightMaps.IsValidIndex(Node.iLightMap))
		return;
	FLightMap& LightMap = Model->LightMaps(Node.iLightMap);
	for (INT Index = 0; Index < Reaching.NumLights; ++Index)
	{
		const FDynamicLight* const Light = Reaching.Lights[Index];
		if (!Light->Changed || LightMap.DynamicLights.FindItemIndex(Light->Actor) != INDEX_NONE)
			continue;
		if (!LightMap.DynamicLights.Num())
			Model->DynamicLightMaps.AddItem(Node.iLightMap);
		LightMap.DynamicLights.AddItem(Light->Actor);
		++LightMap.Revision;
		++Model->LightMapTextures(LightMap.iTexture).Revision;
	}
}

/*-----------------------------------------------------------------------------
	Openings, and what else walls can be.
-----------------------------------------------------------------------------*/

// A surface may be cut into many nodes, but it is looked at as a whole. Returns 0 if it was already.
UBOOL FVisibleFrame::MarkSurface(INT iSurf)
{
	BYTE& Marks = SurfaceMarks[iSurf >> 3];
	const BYTE Mark = 1 << (iSurf & 7);
	if (Marks & Mark)
		return 0;
	Marks |= Mark;
	return 1;
}

// The side of the brush that the surface was made from.
UBOOL FVisibleFrame::GetWholeSurface(const FBspSurf& Surf, FPoly& Polygon) const
{
	if (!Surf.Actor || !Surf.Actor->Brush || !Surf.Actor->Brush->Polys || !Surf.Actor->Brush->Polys->Element.IsValidIndex(Surf.iBrushPoly))
		return 0;
	Polygon = Surf.Actor->Brush->Polys->Element(Surf.iBrushPoly);
	const FMatrix& LocalToWorld = Surf.Actor->GetActorRenderData()->LocalToWorld;
	for (INT Index = 0; Index < Polygon.NumVertices; ++Index)
		Polygon.Vertex[Index] = LocalToWorld.TransformFVector(Polygon.Vertex[Index]);
	// A mirrored brush has its corners the other way round.
	return !Polygon.CalcNormal(1);
}

UBOOL FVisibleFrame::SeesInnerPictures() const
{
	return SceneNode->Recursion < MAX_RECURSION_DEPTH - 1 && Viewport->NextStencilMask;
}

// Returns 0 if the zone has no sky to be drawn.
UBOOL FVisibleFrame::FindSky(INT iZone)
{
	if (!(ShowFlags & SHOW_Backdrop) || !SeesInnerPictures())
		return 0;
	ASkyZoneInfo* Sky = NULL;
	if (GIsEditor && Viewport->IsPerspective())
	{
		// The zones may not know their sky yet.
		for (INT Index = 0; Index < Model->NumZones; ++Index)
			if (ASkyZoneInfo* const Found = Cast<ASkyZoneInfo>(Level->GetZoneActor(Index)))
				Sky = Found;
	}
	else
		Sky = Level->GetZoneActor(iZone)->SkyZone;
	if (!Sky || Level->GetZoneActor(ViewZone)->bLonelyZone)
		return 0;

	Sky->LastRenderTime = Level->TimeSeconds;
	for (FLevelSceneNode* Child : Inner)
		if (Child->GetSkySceneNode() && Child->ViewZone == Sky->Region.ZoneNumber)
			return 1;
	Inner.Add(NEW FSkySceneNode(SceneNode, Sky->Region.ZoneNumber));
	return 1;
}

// Returns the bit of the stencil for what is seen in the mirror, 0 if nothing is.
DWORD FVisibleFrame::FindMirror(const FBspNode& Node, INT Side)
{
	if (!bLooksThrough || !SeesInnerPictures())
		return 0;
	for (FLevelSceneNode* Child : Inner)
	{
		const FMirrorSceneNode* const Mirror = Child->GetMirrorSceneNode();
		if (Mirror && Mirror->MirrorSurface == Node.iSurf && Mirror->ViewZone == Node.iZone[Side])
			return Mirror->StencilMask;
	}
	FMirrorSceneNode* const Mirror = NEW FMirrorSceneNode(SceneNode, Node.Plane, Node.iZone[Side], Node.iSurf);
	Inner.Add(Mirror);
	return Mirror->StencilMask;
}

// What is seen of this zone also shows a part of the one behind.
void FVisibleFrame::LookThrough(const FBspNode& Node, const FBspSurf& Surf, INT Side)
{
	const INT iHere = Node.iZone[Side], iThere = Node.iZone[1 - Side];
	FPoly Polygon;
	if (iHere == iThere || !GetWholeSurface(Surf, Polygon) || !MarkSurface(Node.iSurf))
		return;

	AZoneInfo* const ThereInfo = Level->GetZoneActor(iThere);
	AZoneInfo* const ViewInfo = Level->GetZoneActor(ViewZone);
	if (ThereInfo->bLonelyZone || ViewInfo->bLonelyZone || ViewInfo->ManualExcludes.FindItemIndex(ThereInfo) != INDEX_NONE)
		return;

	FVisibleZone& Here = Zones[iHere];
	FVisibleZone& There = Zones[iThere];
	const FLOAT Area = Polygon.Area();
	for (const FConvexVolume* Blocker : Here.Blockers)
	{
		const FLOAT Hidden = Blocker->ClipPolygon(Polygon).Area();
		if (Hidden >= Area)
			return;
		if (Hidden > 0.f)
			There.AddBlocker(Blocker);
	}
	const UBOOL bInside = Abs(Node.Plane.PlaneDot(Eye)) <= 1.f;
	for (const FConvexVolume* Opening : Here.Openings)
	{
		if (bInside)
		{
			There.Openings.Add(Opening);
			continue;
		}
		const FPoly Rest = Opening->ClipPolygon(Polygon);
		if (!Rest.NumVertices)
			continue;
		FConvexVolume* const Volume = VolumeBehind(Eye, Rest);
		if (Volume && bFar && Volume->NumPlanes < FConvexVolume::MAX_VOLUME_PLANES)
			Volume->BoundingPlanes[Volume->NumPlanes++] = FarPlane;
		There.Openings.Add(Volume ? Volume : Opening);
	}
	SeeZone(iThere);
}

void FVisibleFrame::HideBehind(const FBspNode& Node, const FBspSurf& Surf, INT Side)
{
	FPoly Polygon;
	if (bPrecaching || !GetWholeSurface(Surf, Polygon) || !MarkSurface(Node.iSurf))
		return;
	GetZone(Node.iZone[Side]).AddBlocker(VolumeBehind(Eye, Polygon));
}
