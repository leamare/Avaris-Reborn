// What is seen of a level: the preparations.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "Engine.h"
#include "UnRenderPrivate.h"
#include "ProjectorBatches.h"
#include "VisibleFrame.h"

extern FCoronaRender GCoronaRender;

FVisibleFrame* FVisibleFrame::Outermost = NULL;

namespace
{

// So that an actor in several leaves is taken once for each picture.
DWORD PictureNumber = 0;

}

void RenderLevel(FLevelSceneNode* SceneNode, FRenderInterface* RI)
{
	guard(RenderLevel);
	const INT OldBytes = GSceneMem.GetByteCount();
	FMemMark Mark(GSceneMem);
	{
		FProjectorBatches::FOwn ProjectorBatches;
		FVisibleFrame Frame(SceneNode, RI);
		Frame.Find();
		Frame.Draw();
	}
	STAT_INC_BY(GStats.DWORDStats(GEngineStats.STATS_Visibility_ScratchBytes), GSceneMem.GetByteCount() - OldBytes);
	Mark.Pop();
	unguard;
}

FVisibleFrame::FVisibleFrame(FLevelSceneNode* InSceneNode, FRenderInterface* InRI)
:	SceneNode(InSceneNode), RI(InRI), Level(InSceneNode->Level), Model(InSceneNode->Model), Viewport(InSceneNode->Viewport)
,	Eye(InSceneNode->ViewOrigin), ViewZone(InSceneNode->ViewZone), ShowFlags(InSceneNode->Viewport->Actor->ShowFlags)
,	Tag(++PictureNumber), bPrecaching(InSceneNode->Viewport->Precaching)
,	bLooksThrough(!GIsEditor || (InSceneNode->Viewport->Actor->ShowFlags & SHOW_PlayerCtrl)), bFar(0), Moving(NULL), SeenZoneMask(0)
{
	FovFactor = Square(appTan(Clamp(Viewport->Actor->FovAngle, 10.f, 85.f) * (FLOAT)(PI / 360.)));
	const AZoneInfo* const Zone = Level->GetZoneActor(ViewZone);
	if (Zone->bDistanceFog && (ShowFlags & SHOW_DistanceFog))
	{
		const FVector Ahead = (SceneNode->Deproject(FPlane(0.f, 0.f, 0.f, NEAR_CLIPPING_PLANE)) - Eye).SafeNormal();
		bFar = 1;
		FarPlane = FPlane(Eye + Ahead * Max(Zone->DistanceFogEnd, Viewport->Actor->CurrentDistanceFogEnd), Ahead);
	}
	SurfaceMarks = NewZeroed<BYTE>(GSceneMem, (Model->Surfs.Num() + 7) / 8);
	LeafReaching = NewZeroed<const FReaching*>(GSceneMem, Model->Leaves.Num());
	WallsOfSection = NewZeroed<FBspDrawList*>(GSceneMem, Model->Sections.Num());
}

FVisibleFrame::~FVisibleFrame()
{
	if (Outermost == this)
		Outermost = NULL;
	for (FLevelSceneNode* Child : Inner)
		delete Child;
}

void FVisibleFrame::Find()
{
	guard(FVisibleFrame::Find);
	LOCAL_CLOCK(SetupTime);
	SceneNode->FilterMode = FSceneNode::Filter_All;
	if (SceneNode->IsParentNode())
	{
		GCoronaRender.iVisible = 0;
		appMemzero(GCoronaRender.VisibleLights, sizeof(GCoronaRender.VisibleLights));
	}
	RI->SetTransform(TT_WorldToCamera, Viewport->Actor->UseFixedVisibility ? Viewport->Actor->RenderWorldToCamera : SceneNode->WorldToCamera);
	RI->SetTransform(TT_CameraToScreen, SceneNode->CameraToScreen);
	RI->SetCullMode(SceneNode->Determinant < 0.f ? CM_CCW : CM_CW);

	if (Outermost && Outermost->Level == Level)
		Moving = Outermost->Moving;
	else
	{
		GatherMoving();
		Moving = &OwnMoving;
		if (!Outermost)
			Outermost = this;
	}

	if (bPrecaching)
	{
		// Everything, from everywhere.
		for (INT iZone = 0; iZone < Model->NumZones; ++iZone)
		{
			Zones[iZone].Openings.Add(new(GSceneMem) FConvexVolume);
			SeenZoneMask |= (QWORD)1 << iZone;
			if (iZone)
				SeenZones.Add(iZone);
		}
	}
	else
	{
		Zones[ViewZone].Openings.Add(new(GSceneMem) FConvexVolume(SceneNode->GetViewFrustum()));
		SeeZone(ViewZone);
	}
	ClearPicture();
	STAT_INC_BY(GStats.DWORDStats(GEngineStats.STATS_Visibility_SetupCycles), LOCAL_UNCLOCK(SetupTime));

	GOcclusionTests.ReadAnswers(SceneNode);

	LOCAL_CLOCK(TraverseTime);
	for (FDynamicActor* Drawn : Moving->Outside)
		if (Drawn->Actor->DrawType == DT_AntiPortal && Drawn->Actor->AntiPortal && (ShowFlags & SHOW_PlayerCtrl)
			&& IsNearEnough(Drawn) && Zones[0].Visible(Drawn->BoundingBox))
			Zones[0].AddBlocker(VolumeBehind(Eye, *Drawn->Actor->AntiPortal, Drawn->LocalToWorld));
	if (Model->Nodes.Num() && !(GIsEditor && Viewport->IsWire()))
		VisitNode(0, Moving->All);
	for (FDynamicActor* Drawn : Moving->Outside)
		AddActor(Drawn, 0);
	STAT_INC_BY(GStats.DWORDStats(GEngineStats.STATS_Visibility_TraverseCycles), LOCAL_UNCLOCK(TraverseTime));
	unguard;
}

void FVisibleFrame::SeeZone(INT iZone)
{
	const QWORD Mask = (QWORD)1 << iZone;
	if (SeenZoneMask & Mask)
		return;
	SeenZoneMask |= Mask;
	SeenZones.Add(iZone);
	if (!GIsEditor)
		AddAntiPortals(iZone);
}

// The colour of the fog also fills what is outside of the level.
void FVisibleFrame::ClearPicture()
{
	if (!SceneNode->IsParentNode())
		return;
	if (!GIsEditor)
	{
		const AZoneInfo* const Zone = Level->GetZoneActor(ViewZone);
		FColor Color(0, 0, 0, 0);
		if (Zone->bClearToFogColor && Zone->bDistanceFog)
		{
			Color = Zone->DistanceFogColor;
			Color.A = 0;
		}
		RI->Clear(1, Color, 0, 0.f, 0);
	}
	// Whatever is drawn from now on keeps the sky away.
	RI->SetStencilOp(CF_Always, 1, 0xff, SO_Keep, SO_Keep, SO_Replace, 0xff);
}

void FVisibleFrame::GatherMoving()
{
	guard(FVisibleFrame::GatherMoving);
	FReaching& All = OwnMoving.All;
	All.Lights = New<FDynamicLight*>(GSceneMem, FMoving::MAX_EACH);
	All.Projectors = New<FProjectorRenderInfo*>(GSceneMem, FMoving::MAX_EACH);
	All.NumLights = All.NumProjectors = 0;
	OwnMoving.OfLeaf = New<TSceneList<FDynamicActor*>>(GSceneMem, Model->Leaves.Num());
	for (INT iLeaf = 0; iLeaf < Model->Leaves.Num(); ++iLeaf)
		new(&OwnMoving.OfLeaf[iLeaf]) TSceneList<FDynamicActor*>;

	const UBOOL bLit = Viewport->IsLit(), bLightsMove = !Viewport->GetOuterUClient()->NoDynamicLights;
	// The editor leaves out the level itself and the builder brush.
	for (INT Index = GIsEditor ? 2 : Level->iFirstDynamicActor; Index < Level->Actors.Num(); ++Index)
	{
		AActor* const Actor = Level->Actors(Index);
		if (!Actor || (Actor->bStatic && !GIsEditor))
			continue;
		if (SceneNode->FilterActor(Actor))
		{
			FDynamicActor* const Drawn = Actor->GetActorRenderData();
			if (!ViewZone)
				OwnMoving.Outside.Add(Drawn);
			else
				for (INT Leaf = 0; Leaf < Actor->Leaves.Num(); ++Leaf)
					OwnMoving.OfLeaf[Actor->Leaves(Leaf)].Add(Drawn);
		}
		if (bLit && Actor->LightType != LT_None)
		{
			FDynamicLight* const Light = Actor->GetLightRenderData();
			if (Actor->bDynamicLight || Actor->bLightChanged || Actor->bDeleteMe || Light->Dynamic || Light->Changed)
				Light->Update();
			if (bLightsMove && (Light->Dynamic || Light->Changed) && All.NumLights < FMoving::MAX_EACH)
				All.Lights[All.NumLights++] = Light;
		}
	}
	GatherProjectors();
	if (bLit)
		ForgetMovingLightMaps();
	unguard;
}

// Those that are over leave the level here.
void FVisibleFrame::GatherProjectors()
{
	FReaching& All = OwnMoving.All;
	TArray<FProjectorRenderInfo*>& Projectors = Level->DynamicProjectors;
	for (INT Index = 0; Index < Projectors.Num() && All.NumProjectors < FMoving::MAX_EACH; )
	{
		FProjectorRenderInfo* const Projection = Projectors(Index);
		if (!Projection->Render(Level->GetLevelInfo()->TimeSeconds))
		{
			Projectors(Index) = Projectors.Last();
			Projectors.Remove(Projectors.Num() - 1);
			continue;
		}
		check(Projection->Projector);
		if (SceneNode->FilterProjector(Projection->Projector))
			All.Projectors[All.NumProjectors++] = Projection;
		++Index;
	}
}

// In the editor light maps show the lights that were changed. They are found anew in each picture.
void FVisibleFrame::ForgetMovingLightMaps()
{
	for (INT Index = 0; Index < Model->DynamicLightMaps.Num(); ++Index)
	{
		FLightMap& LightMap = Model->LightMaps(Model->DynamicLightMaps(Index));
		LightMap.DynamicLights.Empty();
		++LightMap.Revision;
		++Model->LightMapTextures(LightMap.iTexture).Revision;
	}
	Model->DynamicLightMaps.Empty();
}
