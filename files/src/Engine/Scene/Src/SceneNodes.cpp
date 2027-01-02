// The views of a level: where they look from and what belongs to them.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "Engine.h"
#include "SceneParts.h"

FSceneMemStack GSceneMem;

/*-----------------------------------------------------------------------------
	FSceneNode.
-----------------------------------------------------------------------------*/

FSceneNode::FSceneNode(UViewport* InViewport, FRenderTarget* InRenderTarget)
:	Viewport(InViewport), RenderTarget(InRenderTarget), Parent(NULL), Recursion(0)
{}

FSceneNode::FSceneNode(FSceneNode* InParent)
:	Viewport(InParent->Viewport), RenderTarget(InParent->RenderTarget), Parent(InParent), Recursion(InParent->Recursion + 1)
,	WorldToCamera(InParent->WorldToCamera), CameraToWorld(InParent->CameraToWorld)
,	CameraToScreen(InParent->CameraToScreen), ScreenToCamera(InParent->ScreenToCamera)
,	WorldToScreen(InParent->WorldToScreen), ScreenToWorld(InParent->ScreenToWorld)
,	Determinant(InParent->Determinant)
,	ViewOrigin(InParent->ViewOrigin), CameraX(InParent->CameraX), CameraY(InParent->CameraY)
{}

void FSceneNode::CombineMatrices()
{
	WorldToScreen = WorldToCamera * CameraToScreen;
	ScreenToWorld = ScreenToCamera * CameraToWorld;
	Determinant = WorldToScreen.Determinant();
	CameraX = ScreenToWorld.TransformNormal(FVector(2.f / Viewport->SizeX, 0, 0));
	CameraY = ScreenToWorld.TransformNormal(FVector(0, 2.f / Viewport->SizeY, 0));
}

FPlane FSceneNode::Project(FVector Place)
{
	const FPlane Screen = WorldToScreen.TransformFPlane(FPlane(Place, 1.f));
	const FLOAT Scale = 1.f / Screen.W;
	return FPlane(Screen.X * Scale, Screen.Y * Scale, Screen.Z * Scale, Screen.W);
}

FVector FSceneNode::Deproject(FPlane Place)
{
	return ScreenToWorld.TransformFPlane(FPlane(Place.X * Place.W, Place.Y * Place.W, Place.Z * Place.W, Place.W));
}

/*-----------------------------------------------------------------------------
	FLevelSceneNode.
-----------------------------------------------------------------------------*/

FLevelSceneNode::FLevelSceneNode(UViewport* InViewport, FRenderTarget* InRenderTarget)
:	FSceneNode(InViewport, InRenderTarget)
,	Level(InViewport->Actor->XLevel), Model(Level->Model), ViewActor(NULL)
,	ViewZone(INDEX_NONE), InvisibleZone(INDEX_NONE), StencilMask(0)
{
	// The first view of a level prepares it.
	if (!Model->Sections.Num() || Model->bSectionsChanged)
		Model->BuildRenderData();
	if (!Level->BuiltRenderData)
		Level->BuildRenderData();
	if (Model->HasInvalidLeafLights())
		Model->RemoveInvalidLeafLights();
}

FLevelSceneNode::FLevelSceneNode(FLevelSceneNode* InParent, INT InViewZone, const FMatrix& LocalToParent)
:	FSceneNode(InParent)
,	Level(InParent->Level), Model(InParent->Model), ViewActor(NULL)
,	ViewZone(InViewZone), InvisibleZone(INDEX_NONE), StencilMask(InParent->Viewport->NextStencilMask)
{
	Viewport->NextStencilMask <<= 1;
	const FMatrix ParentToLocal = LocalToParent.Inverse();
	WorldToCamera = LocalToParent * InParent->WorldToCamera;
	CameraToWorld = InParent->CameraToWorld * ParentToLocal;
	ViewOrigin = ParentToLocal.TransformFVector(InParent->ViewOrigin);
	CombineMatrices();
}

FConvexVolume FLevelSceneNode::GetViewFrustum()
{
	const UBOOL bOrtho = Viewport->IsOrtho(), bMirrored = Determinant < 0.f;
	FConvexVolume Volume;
	Volume.NumPlanes = 0;

	// A plane goes through each side of the window, away from the eye or, without perspective, straight on.
	static const FLOAT Corners[4][2] = {{-1.f, -1.f}, {1.f, -1.f}, {1.f, 1.f}, {-1.f, 1.f}};
	const auto Corner = [&](INT Index, FLOAT Z, FLOAT W) { return Deproject(FPlane(Corners[Index & 3][0], Corners[Index & 3][1], Z, W)); };
	for (INT Side = 0; Side < 4; ++Side)
	{
		const FVector From = bOrtho ? Corner(Side, -1.f, 1.f) : ViewOrigin;
		const FVector First = bOrtho ? Corner(Side, 1.f, 1.f) : Corner(Side, 0.f, NEAR_CLIPPING_PLANE);
		const FVector Second = bOrtho ? Corner(Side + 1, 1.f, 1.f) : Corner(Side + 1, 0.f, NEAR_CLIPPING_PLANE);
		Volume.BoundingPlanes[Volume.NumPlanes++] = bMirrored ? FPlane(From, First, Second) : FPlane(From, Second, First);
	}
	if (!bOrtho && !Viewport->IsWire())
	{
		// Nothing is seen behind the fog. While it changes, the farther of the two counts.
		const AZoneInfo* const Zone = Level->GetZoneActor(ViewZone);
		const APlayerController* const Viewer = Viewport->Actor;
		const UBOOL bFog = Zone->bDistanceFog && (Viewer->ShowFlags & SHOW_DistanceFog);
		const FLOAT Farthest = bFog ? Max(Zone->DistanceFogEnd, Viewer->CurrentDistanceFogEnd) : FAR_CLIPPING_PLANE;
		const FVector Ahead = (Deproject(FPlane(0.f, 0.f, 0.f, NEAR_CLIPPING_PLANE)) - ViewOrigin).SafeNormal();
		Volume.BoundingPlanes[Volume.NumPlanes++] = FPlane(ViewOrigin + Ahead * Farthest, Ahead);
	}
	return Volume;
}

UBOOL FLevelSceneNode::FilterActor(AActor* Actor, UBOOL DrawAttached)
{
	const APlayerController* const Viewer = Viewport->Actor;
	const DWORD ShowFlags = Viewer->ShowFlags;
	if (!(ShowFlags & SHOW_Actors) && !Actor->IsA(ABrush::StaticClass()))
		return 0;
	if (!(ShowFlags & SHOW_StaticMeshes) && Actor->StaticMesh)
		return 0;
	if (!(ShowFlags & SHOW_FluidSurfaces) && Actor->IsA(AFluidSurfaceInfo::StaticClass()))
		return 0;
	if ((ShowFlags & SHOW_Collision) && Actor->IsA(ABlockingVolume::StaticClass()))
		return 1;

	if (GIsEditor)
	{
		if (!(ShowFlags & SHOW_Volumes) && (Actor->IsVolumeBrush() || Actor->IsA(AAntiPortalActor::StaticClass())))
			return 0;
		if (!(ShowFlags & SHOW_MovingBrushes) && Actor->IsMovingBrush())
			return 0;
		if (Actor->IsHiddenEd() || (Viewer->RendMap == REN_MatineePreview && Actor->bHidden && !Actor->bCorona))
			return 0;
	}
	else if (Actor->bCorona)
	{
		// Only its glare is drawn.
		Actor->DrawType = DT_None;
		return 1;
	}
	else if (!(ShowFlags & SHOW_Volumes) || !Actor->IsVolumeBrush())
	{
		if (Actor->bHidden || (Actor->bOnlyDrawIfAttached && !Actor->Base) || Actor->DetailLevel > Actor->Level->DetailMode
			|| Actor->IsNoRender(Viewport))
			return 0;
		if (!Actor->IsOwnedBy(ViewActor))
		{
			if (Actor->bOnlyOwnerSee)
				return 0;
		}
		else if (Actor->bOwnerNoSee && !Viewer->bBehindView && !Viewer->bTransThirdToFirst)
			return 0;
	}
	else
		return 1;
	return DrawAttached || !Actor->Base || !Actor->Base->Mesh;
}

UBOOL FLevelSceneNode::FilterProjector(AProjector* Projector)
{
	if (!Projector)
		return 1;
	if (Viewport->IsWire() || Projector->DetailLevel > Projector->Level->DetailMode)
		return 0;
	return Projector->IsOwnedBy(ViewActor) ? !Projector->bOwnerNoSee || Viewport->Actor->bBehindView : !Projector->bOnlyOwnerSee;
}

/*-----------------------------------------------------------------------------
	The picture of a level.
-----------------------------------------------------------------------------*/

// From one zone to the next the fog changes slowly.
void FLevelSceneNode::BlendFog(FFog& Fog, FLOAT BlendTime)
{
	APlayerController* const Viewer = Viewport->Actor;
	const FLOAT Finished = 1000000.f;
	if (Viewer->LastZone != ViewZone)
	{
		// Where there was no fog there was no colour.
		if (Fog.bVisible && Viewer->LastDistanceFogStart == FAR_CLIPPING_PLANE)
			Viewer->LastDistanceFogColor = Fog.Color;
		Viewer->TimeSinceLastFogChange = Viewer->LastZone ? 0.f : Finished;
		Viewer->LastZone = ViewZone;
	}
	if (!Fog.bVisible)
	{
		Fog.Start = Fog.End = FAR_CLIPPING_PLANE;
		Fog.Color = Viewer->LastDistanceFogColor;
	}

	const FLOAT Part = BlendTime ? Viewer->TimeSinceLastFogChange / BlendTime : 1.f;
	// Outside of the level there is nothing to blend with.
	if (Part > 1.f || !ViewZone)
	{
		Viewer->LastDistanceFogStart = Fog.Start;
		Viewer->LastDistanceFogEnd = Fog.End;
		Viewer->LastDistanceFogColor = Fog.Color;
		Viewer->TimeSinceLastFogChange = Finished;
	}
	else
	{
		Fog.bVisible |= Part < 1.f;
		Fog.Start = Lerp(Viewer->LastDistanceFogStart, Fog.Start, Part);
		Fog.End = Lerp(Viewer->LastDistanceFogEnd, Fog.End, Part);
		Fog.Color.Lerp(Viewer->LastDistanceFogColor, FColor(Fog.Color), Part);
	}
	Viewer->CurrentDistanceFogEnd = Fog.End;
}

FLevelSceneNode::FFog FLevelSceneNode::GetFog()
{
	// That of the water around the head goes before that of the zone.
	if (IsParentNode())
	{
		const AActor* const Target = Viewport->Actor->GetViewTarget();
		const APawn* const Pawn = Viewport->Actor->ViewTarget && Viewport->Actor->ViewTarget->IsAPawn() ? (APawn*)Viewport->Actor->ViewTarget : NULL;
		const APhysicsVolume* const Around = Pawn ? Pawn->HeadVolume : Target->PhysicsVolume;
		if (Around && Around->bDistanceFog)
		{
			const FFog Fog = {GEdShowFogInViewports && !Viewport->IsWire(), Around->DistanceFogStart, Around->DistanceFogEnd, Around->DistanceFogColor};
			return Fog;
		}
	}

	const AZoneInfo* const Zone = Level->GetZoneActor(ViewZone);
	FFog Fog = {(UBOOL)Zone->bDistanceFog, Zone->DistanceFogStart, Zone->DistanceFogEnd, Zone->DistanceFogColor};
	if (IsParentNode() && Viewport->IsRealtime())
		BlendFog(Fog, Zone->DistanceFogBlendTime);
	Fog.bVisible = Fog.bVisible && (Viewport->Actor->ShowFlags & SHOW_DistanceFog);
	return Fog;
}

void FLevelSceneNode::Render(FRenderInterface* RI)
{
	guard(FLevelSceneNode::Render);
	RI->PushState();
	const FFog Fog = GetFog();
	RI->SetDistanceFog(Fog.bVisible, Fog.Start, Fog.End, Fog.Color);
	RenderLevel(this, RI);

	// Help for those who look for mistakes, once over the whole picture.
	if (IsParentNode())
	{
		if (GTempLineBatcher)
		{
			RI->PushState();
			RI->SetTransform(TT_WorldToCamera, WorldToCamera);
			RI->SetTransform(TT_CameraToScreen, CameraToScreen);
			GTempLineBatcher->Render(RI);
			RI->PopState();
		}
		if (Viewport->Actor->myHUD)
			Viewport->Actor->myHUD->eventWorldSpaceOverlays();
		GStatGraph.Render(Viewport);
	}
	RI->PopState();
	unguard;
}

/*-----------------------------------------------------------------------------
	The sky and mirrors.
-----------------------------------------------------------------------------*/

UBOOL FSkySceneNode::bDrawing = 0;

namespace
{

FMatrix SkyToLevel(const AActor* Sky, const FVector& Eye)
{
	return FTranslationMatrix(-Sky->Location) * FInverseRotationMatrix(Sky->Rotation) * FTranslationMatrix(Eye);
}

// Every place goes to the other side of the plane.
FMatrix Reflection(const FPlane& Mirror)
{
	const FVector Normal = Mirror;
	const auto Row = [&](INT Axis)
	{
		FVector Unit(0.f, 0.f, 0.f);
		Unit[Axis] = 1.f;
		return FPlane(Unit - Normal * (2.f * (Unit | Normal)), 0.f);
	};
	return FMatrix(Row(0), Row(1), Row(2), FPlane(Normal * (2.f * Mirror.W), 1.f));
}

}

FSkySceneNode::FSkySceneNode(FLevelSceneNode* InParent, INT InViewZone)
:	FLevelSceneNode(InParent, InViewZone, SkyToLevel(InParent->Level->GetZoneActor(InViewZone), InParent->ViewOrigin))
{}

void FSkySceneNode::Render(FRenderInterface* RI)
{
	const UBOOL bBefore = bDrawing;
	bDrawing = 1;
	FLevelSceneNode::Render(RI);
	bDrawing = bBefore;
}

FMirrorSceneNode::FMirrorSceneNode(FLevelSceneNode* InParent, const FPlane& Mirror, INT InViewZone, INT InMirrorSurface)
:	FLevelSceneNode(InParent, InViewZone, Reflection(Mirror)), MirrorSurface(InMirrorSurface)
{}
