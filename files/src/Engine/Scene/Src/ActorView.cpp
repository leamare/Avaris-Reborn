// A single actor over a picture that is there already: the weapon of the player, things in the HUD and in menus, and
// what throws a shadow.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "Engine.h"
#include "ProjectorBatches.h"
#include "SceneParts.h"
#include "VisibleZones.h"

namespace
{

// The models of some weapons end where the right edge of a television was, and a wide window would show the hole. How
// far they have to move for that, as a part of the way to the edge of the window. All others stay where they were made
// to be.
FLOAT GetWeaponShift(const UViewport* Viewport, const AActor* Drawn)
{
	const APawn* const Pawn = Viewport->Actor->Pawn;
	const AWeapon* const Weapon = Pawn ? Pawn->Weapon : NULL;
	if (!Weapon || (Drawn != Weapon && (Drawn->Location != Weapon->Location || Drawn->Rotation != Weapon->Rotation)))
		return 0.f;
	static const struct { const TCHAR* Class; FLOAT Shift; } Shifts[] =
	{
		{TEXT("UCWeap_RocketLauncher"),	0.4f},
		{TEXT("UCWeap_FlakCannon"),		0.25f},
		{TEXT("UCWeap_CanisterGun"),	0.8f},
	};
	for (const UClass* Class = Weapon->GetClass(); Class; Class = Class->GetSuperClass())
		for (const auto& Entry : Shifts)
			if (!appStricmp(Class->GetName(), Entry.Class))
				return Entry.Shift;
	return 0.f;
}

// The order in which they are drawn.
enum EKind
{
	KIND_Solid,
	KIND_Emissive,
	KIND_Translucent,
	KIND_MAX
};
typedef TSceneList<FDynamicActor*> FKinds[KIND_MAX];

// The actor comes before what it carries, and of that the last one comes first.
void AddWithAttached(FLevelSceneNode* SceneNode, FDynamicActor* Drawn, FKinds& Kinds)
{
	AActor* const Actor = Drawn->Actor;
	Drawn->UpdateSorting();
	if (Actor->IsDTMesh() && Actor->Attached.Num())
		if (USkeletalMesh* const Mesh = Cast<USkeletalMesh>(Actor->Mesh))
		{
			// The bones have to be where they will be drawn.
			INT Level;
			((USkeletalMeshInstance*)Mesh->MeshGetInstance(Actor))->GetFrame(Actor, SceneNode, NULL, 0, Level, GF_BonesOnly);
			ForEachAttached(SceneNode, Actor, [&](FDynamicActor* Attached) { AddWithAttached(SceneNode, Attached, Kinds); });
		}
	auto& Kind = Kinds[Drawn->IsEmissive ? KIND_Emissive : Drawn->IsTranslucent ? KIND_Translucent : KIND_Solid];
	Kind.Insert(Kind.GetFirst(), Drawn);
}

}

FActorSceneNode::FActorSceneNode(UViewport* InViewport, FRenderTarget* InRenderTarget, AActor* InActor, AActor* CameraActor, FVector Location, FRotator Rotation, FLOAT FOV)
:	FCameraSceneNode(InViewport, InRenderTarget, CameraActor, Location, Rotation, FOV), RenderActor(InActor)
{
	const FLOAT Shift = TelevisionPart < 1.f ? GetWeaponShift(InViewport, InActor) * (1.f - TelevisionPart) : 0.f;
	if (Shift > 0.f)
	{
		CameraToScreen = CameraToScreen * FMatrix(FPlane(1, 0, 0, 0), FPlane(0, 1, 0, 0), FPlane(0, 0, 1, 0), FPlane(Shift, 0, 0, 1));
		ScreenToCamera = CameraToScreen.Inverse();
		CombineMatrices();
	}
}

// All around the actor, because nobody has looked through the level for this view.
void FActorSceneNode::FindLights(FDynamicActor* Drawn)
{
	guard(FActorSceneNode::FindLights);
	const UBOOL bOnlyChanged = RenderActor->DrawType == DT_StaticMesh && RenderActor->bStatic && !RenderActor->bLightChanged;
	FDynamicLight* Found[256];
	INT NumFound = 0;
	const auto Consider = [&](FDynamicLight* Light)
	{
		if (NumFound == ARRAY_COUNT(Found) || !Light->MeetFirst())
			return;
		if (Light->Actor->LightEffect == LE_Sunlight
			|| (Light->Position - Drawn->BoundingSphere).SizeSquared() <= Square(Light->Radius + Drawn->BoundingSphere.W))
			Found[NumFound++] = Light;
	};

	FDynamicLight::StartGathering();
	for (INT Index = 0; Index < RenderActor->Leaves.Num(); ++Index)
	{
		const INT iPermeating = Model->Leaves(RenderActor->Leaves(Index)).iPermeating;
		if (iPermeating < 0)
			continue;
		for (AActor** Lamp = &Model->Lights(iPermeating); *Lamp; ++Lamp)
		{
			if (*Lamp == (AActor*)FLeaf::INVALID_LIGHT || (*Lamp)->bDeleteMe || (*Lamp)->bSpecialLit != RenderActor->bSpecialLit)
				continue;
			FDynamicLight* const Light = (*Lamp)->GetLightRenderData();
			if (!bOnlyChanged || Light->Dynamic || Light->Changed)
				Consider(Light);
		}
	}
	for (INT Index = Level->iFirstDynamicActor; Index < Level->Actors.Num(); ++Index)
	{
		AActor* const Lamp = Level->Actors(Index);
		if (!Lamp || Lamp->bDeleteMe || Lamp->bStatic || !Lamp->bDynamicLight || Lamp->LightType == LT_None)
			continue;
		FDynamicLight* const Light = Lamp->GetLightRenderData();
		Light->Update();
		Consider(Light);
	}

	Drawn->EmptyLights();
	Drawn->ActorLights = GetRelevantLights(this, Drawn, Drawn->BoundingSphere, Found, NumFound);
	unguard;
}

void FActorSceneNode::FindProjectors(FDynamicActor* Drawn)
{
	guard(FActorSceneNode::FindProjectors);
	Drawn->EmptyProjectors();
	if (!RenderActor->bAcceptsProjectors)
		return;
	TArray<FProjectorRenderInfo*>& Projections = Level->DynamicProjectors;
	for (INT Index = 0; Index < Projections.Num(); )
	{
		FProjectorRenderInfo* const Projection = Projections(Index);
		if (!Projection->Render(Level->GetLevelInfo()->TimeSeconds))
		{
			// It is over.
			Projections(Index) = Projections.Last();
			Projections.Pop();
			continue;
		}
		++Index;
		check(Projection->Projector);
		if (FilterProjector(Projection->Projector) && Drawn->Accepts(Projection))
			Drawn->AddProjector(Projection);
	}
	unguard;
}

void FActorSceneNode::Render(FRenderInterface* RI)
{
	guard(FActorSceneNode::Render);
	if (RenderActor->bDeleteMe)
		return;
	FMemMark Mark(GSceneMem);
	FProjectorBatches::FOwn OwnBatches;
	RI->PushState();
	RI->SetTransform(TT_WorldToCamera, Viewport->Actor->UseFixedVisibility ? Viewport->Actor->RenderWorldToCamera : WorldToCamera);
	RI->SetTransform(TT_CameraToScreen, CameraToScreen);

	FDynamicActor* const Drawn = RenderActor->GetActorRenderData();
	if (!IsShadowSceneNode())
	{
		const FLOAT Now = RenderActor->Level->TimeSeconds;
		if (Viewport->IsLit() && Drawn->LastLightUpdateTime != Now)
		{
			Drawn->LastLightUpdateTime = Now;
			FindLights(Drawn);
		}
		FindProjectors(Drawn);
	}

	if (FilterAttachment(RenderActor))
	{
		FKinds Kinds;
		AddWithAttached(this, Drawn, Kinds);
		const FActorLighting::FInUse Light(Drawn->Lighting, Drawn->ActorLights);
		for (INT Kind = 0; Kind < KIND_MAX; ++Kind)
		{
			// Where solid things are, the marks for the effects of the camera go away.
			const UBOOL bUnmark = Kind != KIND_Translucent && Kinds[Kind].Num() && RI->IsDefaultRenderTarget();
			if (bUnmark)
				RI->SetStencilOp(CF_Always, 0xce, 0xffffffff, SO_Keep, SO_Keep, SO_Replace, 0xff);
			for (FDynamicActor* Part : Kinds[Kind])
				Part->Render(this, Drawn->ActorLights, Drawn->ActorProjectors, RI);
			if (bUnmark)
				RI->ResetStencilOp();
		}
	}
	RI->PopState();
	Mark.Pop();
	unguard;
}
