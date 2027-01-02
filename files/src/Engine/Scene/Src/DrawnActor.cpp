// What the renderer knows about an actor, and the drawing of one.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "Engine.h"
#include "SceneParts.h"

IMPLEMENT_POOL(FProjectorList)

namespace
{

// Whether Test is true for one of the materials of the actor.
template <class TTest> UBOOL HasMaterial(AActor* Actor, TTest Test)
{
	const auto AnySkin = [&](INT Num, auto GetSkin)
	{
		for (INT Index = 0; Index < Num; ++Index)
			if (UMaterial* const Material = GetSkin(Index))
				if (Test(Material))
					return 1;
		return 0;
	};
	if (Actor->DrawType == DT_StaticMesh && Actor->StaticMesh)
		return AnySkin(Actor->StaticMesh->Materials.Num(), [=](INT Index) { return Actor->StaticMesh->GetSkin(Actor, Index); });
	if (Actor->IsDTMesh() && Actor->Mesh)
	{
		ULodMesh* const Mesh = (ULodMesh*)Actor->Mesh;
		return AnySkin(Mesh->Materials.Num(), [=](INT Index) { return Mesh->GetSkin(Actor, Index); });
	}
	if (Actor->DrawType == DT_FluidSurface)
		return AnySkin(Actor->Skins.Num(), [=](INT Index) { return Actor->Skins(Index); });
	return 0;
}

}

FDynamicActor::FDynamicActor(AActor* InActor)
:	Actor(InActor), Revision(INDEX_NONE)
,	Determinant(1.f), BoundingBox(0), PredictedBox(0), BoundingSphere(InActor->Location, 0.f)
,	VisibilityTag(0), DistanceLODFactor(1.f)
,	ActorLights(NULL), ActorProjectors(NULL), LastLightUpdateTime(0.f)
,	IsTranslucent(0), IsEmissive(0), NeedsSortUpdate(1), NeedsLightUpdate(1)
{
	Occlusion.bTested = Actor->bUseHWOcclusionTests && !GIsEditor;
	Occlusion.bByDrawing = Actor->bUseDeferredHWOcclusionTests && !GIsEditor;
}

FDynamicActor::~FDynamicActor()
{
	EmptyLights();
	EmptyProjectors();
}

/*-----------------------------------------------------------------------------
	What is known.
-----------------------------------------------------------------------------*/

void FDynamicActor::Update()
{
	guard(FDynamicActor::Update);
	LocalToWorld = Actor->IsDTMesh() && Actor->Mesh ? Actor->Mesh->MeshGetInstance(Actor)->MeshToWorld() : Actor->LocalToWorld();
	Determinant = LocalToWorld.Determinant();

	if (Actor->DrawType == DT_Particle)
	{
		if (const AEmitter* const Emitter = Cast<AEmitter>(Actor))
			BoundingBox = Emitter->BoundingBox;
		else if (Actor->IsA(AxWeatherEffect::StaticClass()))
			BoundingBox = ((AxWeatherEffect*)Actor)->box.ExpandBy(65535.f);
		if (GIsEditor)
		{
			// With its picture.
			BoundingBox += Actor->Location;
			BoundingBox = BoundingBox.ExpandBy(Abs(Actor->DrawScale) * Actor->DrawScale3D.GetAbsMax());
		}
		BoundingSphere = FSphere(&BoundingBox.Min, 2);
	}
	else if (UPrimitive* const Shape = Actor->GetPrimitive())
	{
		BoundingBox = Shape->GetRenderBoundingBox(Actor).TransformBy(LocalToWorld);
		BoundingSphere = Shape->GetRenderBoundingSphere(Actor).TransformBy(LocalToWorld);
	}
	else
	{
		BoundingBox = FBox(Actor->Location, Actor->Location);
		BoundingSphere = FSphere(Actor->Location, 0.f);
	}

	// Large things are nearly always seen, and their boxes cost much.
	if (Occlusion.bTested)
		Occlusion.bTested = Actor->bUseHWOcclusionTests && (BoundingBox.Max - BoundingBox.Min).SizeSquared() <= Square(2048.f);
	unguard;
}

void FDynamicActor::UpdateSorting()
{
	if (!NeedsSortUpdate && !Actor->bSkinsChanged)
		return;
	NeedsSortUpdate = 0;
	Actor->bSkinsChanged = 0;

	// What glows has the strength of it in the alpha of its texture, so it cannot have holes.
	IsEmissive = HasMaterial(Actor, [](UMaterial* Material) { return Material->IsEmissive(); });
	IsTranslucent = 0;
	if (IsEmissive || Actor->bDisableSorting)
		return;
	switch (Actor->DrawType)
	{
		case DT_Brush:
		case DT_AntiPortal:
		case DT_Particle:
			IsTranslucent = 1;
			break;
		case DT_Sprite:
			IsTranslucent = Actor->Texture != NULL;
			break;
		default:
			IsTranslucent = HasMaterial(Actor, [](UMaterial* Material) { return Material->RequiresSorting(); });
	}
}

void FDynamicActor::EmptyLights()
{
	while (FLightList* const Entry = ActorLights)
	{
		ActorLights = Entry->Next;
		Entry->Element->RemoveUser(this);
		DestroyLightList(Entry);
	}
}

void FDynamicActor::RemoveLight(FDynamicLight* Light)
{
	for (FLightList** Link = &ActorLights; *Link; Link = &(*Link)->Next)
		if ((*Link)->Element == Light)
		{
			FLightList* const Entry = *Link;
			*Link = Entry->Next;
			DestroyLightList(Entry);
			return;
		}
}

void FDynamicActor::EmptyProjectors()
{
	while (FProjectorList* const Entry = ActorProjectors)
	{
		ActorProjectors = Entry->Next;
		FProjectorListPool::ReturnInstance((FProjectorListPool*)Entry);
	}
}

void FDynamicActor::AddProjector(FProjectorRenderInfo* Projection)
{
	FProjectorList* const Entry = &FProjectorListPool::GetInstance(NULL)->Element;
	Entry->Element = Projection;
	Entry->Next = ActorProjectors;
	ActorProjectors = Entry;
}

UBOOL FDynamicActor::Accepts(const FProjectorRenderInfo* Projection) const
{
	if ((Actor->Mesh && !Projection->Projector->bProjectActor) || (Actor->StaticMesh && !Projection->Projector->bProjectStaticMesh))
		return 0;
	for (const FProjectorList* Known = ActorProjectors; Known; Known = Known->Next)
		if (Known->Element == Projection)
			return 0;
	const FVector Center = BoundingBox.GetCenter(), Extent = BoundingBox.GetExtent();
	for (const FPlane& Plane : Projection->FrustumPlanes)
		if (Plane.PlaneDot(Center) < -FBoxPushOut(Plane, Extent))
			return 0;
	return 1;
}

/*-----------------------------------------------------------------------------
	Drawing.
-----------------------------------------------------------------------------*/

void FDynamicActor::Render(FLevelSceneNode* SceneNode, FLightList* Lights, FProjectorList* Projectors, FRenderInterface* RI)
{
	guard(FDynamicActor::Render);
	UViewport* const Viewport = SceneNode->Viewport;
	PUSH_HIT(Viewport, HActor(Actor));
	if (Viewport->bShowBounds)
	{
		RI->SetTransform(TT_LocalToWorld, FMatrix::Identity);
		FLineBatcher Lines(RI);
		Lines.DrawBox(BoundingBox, FColor(255, 0, 0));
		Lines.DrawBox(PredictedBox, FColor(0, 255, 0));
	}

	const UBOOL bStaticMesh = Actor->DrawType == DT_StaticMesh && Actor->StaticMesh;
	const UBOOL bTurned = !GIsEditor && Actor->bFacePlayer;
	if (bTurned)
	{
		// It looks at the player, but stays upright.
		FVector ToViewer = Viewport->Actor->CurrentCameraLocation - Actor->Location;
		ToViewer.Z = 0.f;
		Actor->Rotation = ToViewer.Rotation();
	}
	if (bStaticMesh && (bTurned || Actor->PrePivot != Actor->OldPrePivot))
	{
		LocalToWorld = Actor->LocalToWorld();
		Actor->OldPrePivot = Actor->PrePivot;
	}
	Actor->LastRenderTime = Actor->Level->TimeSeconds;

	RenderShape(SceneNode, Lights, Projectors, RI);
	const DWORD ShowFlags = Viewport->Actor->ShowFlags;
	if (Actor->DrawType == DT_AntiPortal && Actor->AntiPortal && (GIsEditor ? !(ShowFlags & SHOW_PlayerCtrl) : ShowFlags & SHOW_Volumes))
		RenderAntiPortal(SceneNode, RI);
	if (GIsEditor && Viewport->Actor->RendMap != REN_MatineePreview)
		Actor->RenderEditorInfo(SceneNode, RI, this);
	if (ShowFlags & SHOW_ActorRadii)
		RenderSizes(SceneNode, RI);
	POP_HIT(Viewport);
	unguard;
}

void FDynamicActor::RenderShape(FLevelSceneNode* SceneNode, FLightList* Lights, FProjectorList* Projectors, FRenderInterface* RI)
{
	UBOOL bHasPicture = 0;		// In the editor there is a picture to click on.
	if (Actor->DrawType == DT_StaticMesh && Actor->StaticMesh)
		RenderStaticMesh(this, SceneNode, Lights, Projectors, RI);
	else if (Actor->IsDTMesh() && Actor->Mesh)
		Actor->Mesh->MeshGetInstance(Actor)->Render(this, SceneNode, Lights, Projectors, RI);
	else if (Actor->DrawType == DT_Sprite)
	{
		if (Actor->Texture && SceneNode->Viewport->Actor->RendMap != REN_MatineePreview)
			DrawActorSprite(Actor, SceneNode, RI);
	}
	else if (Actor->DrawType == DT_Particle && Actor->IsA(AEmitter::StaticClass()))
	{
		((AEmitter*)Actor)->Render(this, SceneNode, Lights, RI);
		bHasPicture = 1;
	}
	else if (Actor->DrawType == DT_FluidSurface && Actor->IsA(AFluidSurfaceInfo::StaticClass()))
	{
		((AFluidSurfaceInfo*)Actor)->Render(this, SceneNode, Lights, RI);
		bHasPicture = 1;
	}
	else if (Actor->IsA(AxWeatherEffect::StaticClass()))
	{
		((AxWeatherEffect*)Actor)->Render(SceneNode, RI);
		bHasPicture = 1;
	}
	else if (Actor->DrawType == DT_Brush && Actor->Brush && Actor->IsA(ABrush::StaticClass()))
		Actor->Brush->Render(this, SceneNode, RI);

	if (GIsEditor && bHasPicture && Actor->Texture && SceneNode->Viewport->Actor->RendMap != REN_MatineePreview)
		DrawActorSprite(Actor, SceneNode, RI);
}

void FDynamicActor::RenderAntiPortal(FLevelSceneNode* SceneNode, FRenderInterface* RI)
{
	FLineBatcher Lines(RI, 0);
	const FColor Color = Actor->bSelected ? FColor(255, 128, 0) : FColor(128, 64, 0);
	RI->SetTransform(TT_LocalToWorld, LocalToWorld);
	for (INT Face = 0; Face < Actor->AntiPortal->Faces.Num(); ++Face)
	{
		const auto& Corners = Actor->AntiPortal->Faces(Face).Vertices;
		for (INT Index = 0; Index < Corners.Num(); ++Index)
			Lines.DrawLine(Corners(Index), Corners((Index + 1) % Corners.Num()), Color);
	}
}

// What it bumps into others with, and how far its light goes.
void FDynamicActor::RenderSizes(FLevelSceneNode* SceneNode, FRenderInterface* RI)
{
	const UEngine* const Engine = SceneNode->Viewport->GetOuterUClient()->Engine;
	const FVector X(1.f, 0.f, 0.f), Y(0.f, 1.f, 0.f), Z(0.f, 0.f, 1.f);
	RI->SetTransform(TT_LocalToWorld, FMatrix::Identity);
	FLineBatcher Lines(RI);

	if (Actor->bDirectional)
		Lines.DrawDirectionalArrow(Actor->Location, Actor->Rotation, Engine->C_ActorArrow, Actor->DrawScale);
	if (Actor->IsMovingBrush())
		Lines.DrawBox(BoundingBox, Engine->C_ActorArrow);
	else if (!Actor->IsBrush() && Actor->bCollideActors)
	{
		Lines.DrawCylinder(Actor->Location, X, Y, Z, Engine->C_BrushWire, Actor->CollisionRadius, Actor->CollisionHeight, 16);
		if (Actor->IsAPawn())
		{
			// Weapons may hit in a wider or lower place.
			FVector Middle = Actor->Location;
			const FVector Size = ((APawn*)Actor)->GetWeaponExtent(&Middle);
			Lines.DrawCylinder(Middle, X, Y, Z, Engine->C_Select, Size.X, Size.Z, 16);
		}
	}
	if (Actor->LightType != LT_None && Actor->LightBrightness > 0.f && Actor->LightRadius > 0.f)
		Lines.DrawCircle(Actor->Location, SceneNode->CameraToWorld.GetAxis(0), SceneNode->CameraToWorld.GetAxis(1), Engine->C_ActorArrow,
			Actor->WorldLightRadius(), 16);
}
