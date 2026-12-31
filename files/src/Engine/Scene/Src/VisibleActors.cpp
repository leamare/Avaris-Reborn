// What is seen of a level: actors, and the light that they get.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "Engine.h"
#include "VisibleFrame.h"

extern FCoronaRender GCoronaRender;

/*-----------------------------------------------------------------------------
	Which of them are seen.
-----------------------------------------------------------------------------*/

// Small things are left out when they are far away. With a narrow view they are seen from farther.
UBOOL FVisibleFrame::IsNearEnough(const FDynamicActor* Drawn) const
{
	const FLOAT Limit = Drawn->Actor->CullDistance;
	if (Limit == 0.f || bPrecaching)
		return 1;
	const FBox& Box = Drawn->BoundingBox;
	const FVector Nearest(Clamp(Eye.X, Box.Min.X, Box.Max.X), Clamp(Eye.Y, Box.Min.Y, Box.Max.Y), Clamp(Eye.Z, Box.Min.Z, Box.Max.Z));
	return (Eye - Nearest).SizeSquared() * FovFactor <= Square(Limit);
}

void FVisibleFrame::VisitLeaf(INT iLeaf, const FReaching& Reaching)
{
	guard(FVisibleFrame::VisitLeaf);
	if (Reaching.NumLights || Reaching.NumProjectors)
		LeafReaching[iLeaf] = new(GSceneMem) FReaching(Reaching);
	const INT iZone = ViewZone ? Model->Leaves(iLeaf).iZone : 0;
	if (iZone == SceneNode->InvisibleZone)
		return;

	if (GIsEditor)
	{
		for (FDynamicActor* Drawn : Moving->OfLeaf[iLeaf])
			AddEditorAntiPortal(Drawn, iZone);
	}
	else
	{
		TArray<AActor*>& Still = Level->LeafRenderInfo(iLeaf).RenderActors;
		for (INT Index = 0; Index < Still.Num(); )
		{
			AActor* const Actor = Still(Index);
			if (Actor->StaticFilterState == FS_Maybe)
				Actor->StaticFilterState = SceneNode->FilterActor(Actor) ? FS_Yes : FS_No;
			if (Actor->StaticFilterState == FS_Yes)
			{
				AddActor(Actor->GetActorRenderData(), iZone);
				++Index;
			}
			else
				Still.Remove(Index);
		}
	}
	for (FDynamicActor* Drawn : Moving->OfLeaf[iLeaf])
		AddActor(Drawn, iZone);
	unguard;
}

void FVisibleFrame::AddActor(FDynamicActor* Drawn, INT iZone)
{
	AActor* const Actor = Drawn->Actor;
	if (Drawn->VisibilityTag == Tag || (Actor->DrawType == DT_AntiPortal && (ShowFlags & SHOW_PlayerCtrl)))
		return;
	if (!bPrecaching && !(Zones[iZone].Visible(Drawn->BoundingBox) && IsNearEnough(Drawn)))
		return;
	Drawn->VisibilityTag = Tag;

	const UBOOL bHidden = GOcclusionTests.IsHidden(SceneNode, Drawn);
	GOcclusionTests.Ask(SceneNode, Drawn);
	if (bHidden)
		return;
	AddToLists(Drawn);
	if (Actor->bCorona && Viewport->GetOuterUClient()->Coronas
		&& (Actor->LightRadius == 0.f || FDistSquared(Eye, Actor->Location) < Square(Actor->WorldLightRadius()))
		&& Zones[iZone].Visible(FBox(Actor->Location, Actor->Location)))
		GCoronaRender.AddVisibleLight(Actor);
}

// First what is solid, then what glows, then the rest from far to near.
void FVisibleFrame::AddToLists(FDynamicActor* Drawn)
{
	AActor* const Actor = Drawn->Actor;
	Drawn->UpdateSorting();
	if (Actor->IsDTMesh() && Actor->Mesh && Actor->Attached.Num())
		AddAttached(Drawn);

	if (Drawn->IsEmissive)
		Emissive.Add(Drawn);
	else if (Drawn->IsTranslucent)
		AddSorted(Drawn);
	else if (Actor->DrawType == DT_StaticMesh && Actor->StaticMesh && Actor->StaticMesh->Sections.Num() == 1)
	{
		UMaterial* const Skin = Actor->StaticMesh->GetSkin(Actor, 0);
		const FSimpleMesh Mesh = {Skin ? (INT)Skin->GetIndex() : INDEX_NONE, (INT)Actor->StaticMesh->GetIndex(), Drawn};
		SimpleMeshes.Add(Mesh);
	}
	else
		Solid.Add(Drawn);
}

// What a mesh carries is drawn with it, at the place where the bone is now.
void FVisibleFrame::AddAttached(FDynamicActor* Drawn)
{
	USkeletalMesh* const Mesh = Cast<USkeletalMesh>(Drawn->Actor->Mesh);
	if (!Mesh)
		return;
	for (INT Index = 0; Index < Drawn->Actor->Attached.Num(); ++Index)
	{
		AActor* const Attached = Drawn->Actor->Attached(Index);
		if (!Attached || Attached->bDeleteMe || !SceneNode->FilterAttachment(Attached) || !SceneNode->FilterActor(Attached, 1))
			continue;
		if (Attached->AttachmentBone != NAME_None && !Attached->bForceUpdateWhenAttached && !Mesh->SetAttachmentLocation(Drawn->Actor, Attached))
			continue;
		Attached->ClearRenderData();
		AddToLists(Attached->GetActorRenderData());
	}
}

void FVisibleFrame::AddSorted(FDynamicActor* Drawn)
{
	const FLOAT Distance = (Drawn->BoundingSphere - Eye).SizeSquared();
	FSortedItem** Link = Sorted.GetFirst();
	for (; *Link; Link = &(*Link)->Next)
	{
		const FSortedThing& Other = (*Link)->Element;
		if (Other.Drawn)
		{
			if ((Other.Drawn->BoundingSphere - Eye).SizeSquared() <= Distance)
				break;
		}
		else
		{
			// A wall is farther if the actor is on the side of the eye.
			const FPlane& Wall = Model->Nodes(Other.iNode).Plane;
			if (Wall.PlaneDot(Drawn->BoundingSphere) * Wall.PlaneDot(Eye) <= 0.f)
				break;
		}
	}
	const FSortedThing Thing = {Drawn, INDEX_NONE, {NULL, 0, NULL, 0}};
	Sorted.Insert(Link, Thing);
}

/*-----------------------------------------------------------------------------
	What is in the way.
-----------------------------------------------------------------------------*/

void FVisibleFrame::AddAntiPortals(INT iZone)
{
	if (bPrecaching || !Level->ZoneRenderInfo.IsValidIndex(iZone))
		return;
	const TArray<AActor*>& AntiPortals = Level->ZoneRenderInfo(iZone).AntiPortals;
	for (INT Index = 0; Index < AntiPortals.Num(); ++Index)
	{
		FDynamicActor* const Drawn = AntiPortals(Index)->GetActorRenderData();
		if (!IsNearEnough(Drawn) || !Zones[iZone].Visible(Drawn->BoundingBox))
			continue;
		Zones[iZone].AddBlocker(VolumeBehind(Eye, *Drawn->Actor->AntiPortal, Drawn->LocalToWorld));
		if ((ShowFlags & SHOW_Volumes) && Drawn->VisibilityTag != Tag)
			Solid.Add(Drawn);
		Drawn->VisibilityTag = Tag;
	}
}

// In the editor they are found on the way, because they can be moved.
void FVisibleFrame::AddEditorAntiPortal(FDynamicActor* Drawn, INT iZone)
{
	const AActor* const Actor = Drawn->Actor;
	if (Actor->DrawType != DT_AntiPortal || !Actor->AntiPortal || !(ShowFlags & SHOW_PlayerCtrl) || Drawn->VisibilityTag == Tag
		|| !Zones[iZone].Visible(Drawn->BoundingBox) || !IsNearEnough(Drawn))
		return;
	Drawn->VisibilityTag = Tag;
	const FConvexVolume* const Volume = VolumeBehind(Eye, *Actor->AntiPortal, Drawn->LocalToWorld);
	for (INT Leaf = 0; Leaf < Actor->Leaves.Num(); ++Leaf)
		GetZone(Model->Leaves(Actor->Leaves(Leaf)).iZone).AddBlocker(Volume);
}

/*-----------------------------------------------------------------------------
	Light.
-----------------------------------------------------------------------------*/

void FVisibleFrame::FindLights(FDynamicActor* Lit)
{
	guard(FVisibleFrame::FindLights);
	AActor* const Actor = Lit->Actor;
	if (Actor->bUnlit || !Lit->NeedsLightUpdate)
		return;
	FUNC_CLOCK(MeshLight, GStats.DWORDStats(GEngineStats.STATS_Visibility_MeshLightCycles));
	Lit->EmptyLights();

	const UBOOL bSkeletal = Actor->IsDTMesh() && Actor->Mesh && Actor->Mesh->IsA(USkeletalMesh::StaticClass());
	const UBOOL bStaticMesh = Actor->DrawType == DT_StaticMesh;
	FSphere Bounds(Lit->BoundingSphere);
	if (bSkeletal)
		// The animation may have carried it away from its place.
		Bounds += ((USkeletalMeshInstance*)Actor->Mesh->MeshGetInstance(Actor))->GetBoneCoords(0).Origin - Actor->Location;
	else if (bStaticMesh && Actor->bSpecialLit)
		Bounds.W *= 10.5f;

	FDynamicLight* Found[256];
	INT NumFound = 0;
	const auto Consider = [&](FDynamicLight* Light)
	{
		const AActor* const Source = Light->Actor;
		if (NumFound == ARRAY_COUNT(Found) || !Light->MeetFirst() || Source->bSpecialLit != Actor->bSpecialLit)
			return;
		if (bSkeletal ? Source->AffectType < AT_AffectSkeletal : Source->AffectType == AT_AffectSkeletal)
			return;
		if (Source->LightEffect == LE_Sunlight || (Light->Position - Bounds).SizeSquared() <= Square(Light->Radius + Bounds.W))
			Found[NumFound++] = Light;
	};

	// The light of lamps that never change is already in the vertices of static meshes.
	const AMover* const Mover = Cast<AMover>(Actor);
	const UBOOL bHasOwnLight = bStaticMesh && ((Actor->bStatic && !Actor->bLightChanged) || (Mover && !Mover->bDynamicLightMover));
	const UBOOL bTakesMoving = Actor->bUseDynamicLights && !Actor->bSinglePassLighting;
	FDynamicLight::StartGathering();
	for (INT Index = 0; Index < Actor->Leaves.Num(); ++Index)
	{
		const INT iLeaf = Actor->Leaves(Index);
		const INT iPermeating = Model->Leaves(iLeaf).iPermeating;
		if (!bHasOwnLight && iPermeating >= 0)
			for (AActor** Lamp = &Model->Lights(iPermeating); *Lamp; ++Lamp)
				if (*Lamp != (AActor*)FLeaf::INVALID_LIGHT && !(*Lamp)->bDeleteMe)
					Consider((*Lamp)->GetLightRenderData());
		if (const FReaching* const Reaching = bTakesMoving ? LeafReaching[iLeaf] : NULL)
			for (INT Light = 0; Light < Reaching->NumLights; ++Light)
				if (!Reaching->Lights[Light]->Actor->bDeleteMe)
					Consider(Reaching->Lights[Light]);
	}
	if (NumFound || Actor->bSinglePassLighting)
		Lit->ActorLights = GetRelevantLights(SceneNode, Lit, Bounds, Found, NumFound);
	unguard;
}

void FVisibleFrame::FindProjectors(FDynamicActor* Lit)
{
	guard(FVisibleFrame::FindProjectors);
	const AActor* const Actor = Lit->Actor;
	Lit->EmptyProjectors();
	if (!Actor->bAcceptsProjectors)
		return;
	FUNC_CLOCK(Projection, GStats.DWORDStats(GEngineStats.STATS_Projector_RenderCycles));
	const FVector Center = Lit->BoundingBox.GetCenter(), Extent = Lit->BoundingBox.GetExtent();
	const auto Reaches = [&](const FProjectorRenderInfo* Projection)
	{
		for (const FProjectorList* Known = Lit->ActorProjectors; Known; Known = Known->Next)
			if (Known->Element == Projection)
				return 0;
		for (const FPlane& Plane : Projection->FrustumPlanes)
			if (Plane.PlaneDot(Center) < -FBoxPushOut(Plane, Extent))
				return 0;
		return 1;
	};
	for (INT Index = 0; Index < Actor->Leaves.Num(); ++Index)
	{
		const FReaching* const Reaching = LeafReaching[Actor->Leaves(Index)];
		for (INT Number = 0; Reaching && Number < Reaching->NumProjectors; ++Number)
		{
			FProjectorRenderInfo* const Projection = Reaching->Projectors[Number];
			if ((Actor->Mesh && !Projection->Projector->bProjectActor) || (Actor->StaticMesh && !Projection->Projector->bProjectStaticMesh))
				continue;
			if (Reaches(Projection))
				Lit->ActorProjectors = AddProjectorListEntry(Projection, Lit->ActorProjectors);
		}
	}
	unguard;
}
