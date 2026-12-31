// What is seen of a level: the drawing, in the right order.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "Engine.h"
#include "ProjectorBatches.h"
#include "VisibleFrame.h"

extern FCoronaRender GCoronaRender;

namespace
{

void CountObject()
{
	STAT_INC(GStats.DWORDStats(GEngineStats.STATS_Visibility_VisibleObjects));
}

// Covers the whole view, but only depth and stencil change.
void CoverView(UViewport* Viewport, FRenderInterface* RI, UFinalBlend* Material)
{
	FCanvasUtil(&Viewport->RenderTarget, RI).DrawTile(0, 0, Viewport->SizeX, Viewport->SizeY, 0, 0, 0, 0, 1, Material, FColor(0, 0, 0));
}

}

void FVisibleFrame::Draw()
{
	guard(FVisibleFrame::Draw);
	const UBOOL bMasks = GIsEditor || Viewport->RenDev->UseStencil;
	if (!bMasks)
		DrawInnerPictures();
	if (ShowFlags & SHOW_Terrain)
		DrawTerrains();
	DrawSolid();
	DrawEmissive();
	if (bMasks)
		DrawMasksAndInnerPictures();
	if (SceneNode->IsParentNode())
	{
		// The sky is there, so nothing has to be marked any more.
		RI->ResetStencilOp();
		RI->SetStencilOp(CF_Always, 0, 0xff, SO_Keep, SO_Keep, SO_Keep, 0xff);
	}
	if (Viewport->bShowProjectorHulls)
		DrawProjectorVolumes();
	GOcclusionTests.DrawBoxes(SceneNode);
	if ((ShowFlags & SHOW_Terrain) && Viewport->GetOuterUClient()->DecoLayers)
		DrawDecorations();
	DrawSorted();
	if (SceneNode->IsParentNode() && (ShowFlags & SHOW_Coronas))
	{
		RI->PushState();
		GCoronaRender.RenderCoronas(SceneNode, RI);
		RI->PopState();
	}
	if (GIsEditor)
		DrawBuilderBrush();
	if (SceneNode->IsParentNode())
		RI->ResetStencilOp();
	unguard;
}

/*-----------------------------------------------------------------------------
	The parts of the picture.
-----------------------------------------------------------------------------*/

void FVisibleFrame::DrawActor(FDynamicActor* Drawn)
{
	guard(FVisibleFrame::DrawActor);
	// What is carried can have the light of its carrier. It is worked out once for all views.
	FDynamicActor* const Lit = Drawn->Actor->GetAmbientLightingActor()->GetActorRenderData();
	const FLOAT Now = Lit->Actor->Level->TimeSeconds;
	if (Lit->LastLightUpdateTime != Now)
	{
		Lit->LastLightUpdateTime = Now;
		FindLights(Lit);
		FindProjectors(Lit);
	}
	FOcclusionTests::FCounting Counting(SceneNode, Drawn);
	RI->PushState();
	RI->SetCullMode(Drawn->Determinant * SceneNode->Determinant < 0.f ? CM_CCW : CM_CW);
	Drawn->Render(SceneNode, Lit->ActorLights, Drawn->Actor->bAcceptsProjectors ? Lit->ActorProjectors : NULL, RI);
	RI->PopState();
	CountObject();
	unguard;
}

template <class TDraw> void FVisibleFrame::ForEachTerrain(TDraw DrawOne)
{
	for (INT iZone = 0; iZone < Model->NumZones; ++iZone)
	{
		AZoneInfo* const Zone = Level->GetZoneActor(iZone);
		if (!Zone->bTerrainZone || !IsZoneSeen(iZone))
			continue;
		for (INT Index = 0; Index < Zone->Terrains.Num(); ++Index)
		{
			ATerrainInfo* const Terrain = Zone->Terrains(Index);
			RI->PushState();
			if (Terrain->Inverted)
				RI->SetCullMode(SceneNode->Determinant < 0.f ? CM_CW : CM_CCW);
			DrawOne(Terrain, &GetZone(iZone));
			RI->PopState();
		}
	}
}

void FVisibleFrame::DrawTerrains()
{
	FUNC_CLOCK(Terrains, GStats.DWORDStats(GEngineStats.STATS_Terrain_RenderCycles));
	const FReaching& All = Moving->All;
	ForEachTerrain([&](ATerrainInfo* Terrain, FVisibleZone* Zone)
	{
		Terrain->Render(SceneNode, RI, Zone, All.Lights, All.NumLights, All.Projectors, All.NumProjectors);
		CountObject();
	});
}

void FVisibleFrame::DrawDecorations()
{
	FUNC_CLOCK(Decorations, GStats.DWORDStats(GEngineStats.STATS_DecoLayer_RenderCycles));
	ForEachTerrain([&](ATerrainInfo* Terrain, FVisibleZone* Zone) { Terrain->RenderDecorations(SceneNode, RI, Zone); });
}

void FVisibleFrame::DrawSolid()
{
	RI->PushState();
	RI->SetTransform(TT_LocalToWorld, FMatrix::Identity);
	for (const FBspDrawList* List : Walls)
	{
		List->Render(SceneNode, RI);
		CountObject();
	}

	SceneNode->FilterMode = FSceneNode::Filter_Solid;
	for (FDynamicActor* Drawn : Solid)
		DrawActor(Drawn);
	// The same material and the same vertices one after another.
	FSimpleMesh* const Meshes = New<FSimpleMesh>(GSceneMem, SimpleMeshes.Num());
	INT NumMeshes = 0;
	for (const FSimpleMesh& Mesh : SimpleMeshes)
		Meshes[NumMeshes++] = Mesh;
	Sort(Meshes, NumMeshes, [](const FSimpleMesh& A, const FSimpleMesh& B)
	{
		return A.Material != B.Material ? (A.Material < B.Material ? -1 : 1) : A.Mesh != B.Mesh ? (A.Mesh < B.Mesh ? -1 : 1) : 0;
	});
	for (INT Index = 0; Index < NumMeshes; ++Index)
		DrawActor(Meshes[Index].Drawn);
	GProjectorBatches.Draw(RI, Viewport->HitTesting);
	RI->PopState();
}

void FVisibleFrame::DrawEmissive()
{
	SceneNode->FilterMode = FSceneNode::Filter_Emissive;
	for (FDynamicActor* Drawn : Emissive)
		DrawActor(Drawn);
	GProjectorBatches.Draw(RI, Viewport->HitTesting);
}

// Without a stencil the sky and what is seen in mirrors go first, and everything else over them.
void FVisibleFrame::DrawInnerPictures()
{
	for (FLevelSceneNode* Child : Inner)
		Child->Render(RI);
	if (Inner.Num())
		RI->Clear(0, FColor(0, 0, 0), 1, 1.f, 0, 0);
}

// Now it is known where nothing else is.
void FVisibleFrame::DrawMasksAndInnerPictures()
{
	static FSolidColorTexture Black(FColor(0, 0, 0));
	DECLARE_STATIC_UOBJECT(UProxyBitmapMaterial, Picture, { Picture->SetTextureInterface(&Black); });
	DECLARE_STATIC_UOBJECT(UFinalBlend, OnlyStencil,
	{
		OnlyStencil->Material = Picture;
		OnlyStencil->FrameBufferBlending = FB_Invisible;
		OnlyStencil->ZWrite = 0;
		OnlyStencil->ZTest = 0;
		OnlyStencil->TwoSided = 1;
	});
	DECLARE_STATIC_UOBJECT(UFinalBlend, FarAway,
	{
		FarAway->Material = Picture;
		FarAway->FrameBufferBlending = FB_Invisible;
		FarAway->ZWrite = 1;
		FarAway->ZTest = 0;
		FarAway->TwoSided = 1;
	});

	for (const FBspStencilList* Mask : Masks)
		Mask->Render(SceneNode, RI);
	if (GIsEditor)
	{
		// The tools of the editor may have left other marks.
		RI->SetStencilOp(CF_Equal, 1, 0xff, SO_Zero, SO_Keep, SO_Keep, 0xff);
		CoverView(Viewport, RI, OnlyStencil);
		RI->ResetStencilOp();
	}
	RI->SetStencilOp(CF_Equal, 0, 0xff, SO_Keep, SO_Keep, SO_Replace, 0xff);
	for (FLevelSceneNode* Child : Inner)
		Child->Render(RI);
	// The depth of the sky is not that of the level.
	CoverView(Viewport, RI, FarAway);
	RI->ResetStencilOp();
}

void FVisibleFrame::DrawProjectorVolumes()
{
	for (INT Index = 0; Index < Level->Actors.Num(); ++Index)
		if (AProjector* const Projector = Cast<AProjector>(Level->Actors(Index)))
			Projector->RenderWireframe(RI);
}

void FVisibleFrame::DrawSorted()
{
	SceneNode->FilterMode = FSceneNode::Filter_Translucent;
	for (const FSortedThing& Thing : Sorted)
	{
		if (Thing.Drawn)
			DrawActor(Thing.Drawn);
		else
		{
			const FReaching& Reaching = Thing.Reaching;
			FBspDrawList Wall(Model, Model->Nodes(Thing.iNode).iSection, 1);
			Wall.AddNode(Thing.iNode, Reaching.Lights, Reaching.NumLights, Reaching.Projectors, Reaching.NumProjectors, Level->TimeSeconds);
			RI->PushState();
			Wall.Render(SceneNode, RI);
			RI->PopState();
			CountObject();
		}
		GProjectorBatches.Draw(RI, Viewport->HitTesting);
	}
}

void FVisibleFrame::DrawBuilderBrush()
{
	if (!SceneNode->FilterActor(Level->Brush()))
		return;
	FDynamicActor* const Drawn = Level->Brush()->GetActorRenderData();
	if (SceneNode->GetViewFrustum().BoxCheck(Drawn->BoundingBox.GetCenter(), Drawn->BoundingBox.GetExtent()) & CF_Inside)
		Drawn->Render(SceneNode, NULL, NULL, RI);
}
