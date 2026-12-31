// The level in the editor: its viewports and placing of actors.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"

extern FCoronaRender GCoronaRender;

/*-----------------------------------------------------------------------------
	The windows of the editor outlive a level. Each needs a camera in the new one.
-----------------------------------------------------------------------------*/

// Before another level is loaded: notes the settings of all cameras of this one.
void ULevel::RememberActors()
{
	guard(ULevel::RememberActors);
	if (!Engine->Client)
		return;
	for (INT Index = 0; Index < Engine->Client->Viewports.Num(); ++Index)
	{
		UViewport* const Viewport = Engine->Client->Viewports(Index);
		const APlayerController* const Camera = Viewport->Actor;

		// The browsers of the editor show levels of their own.
		if (!Camera || Camera->XLevel != this)
			continue;
		Viewport->SavedOrthoZoom = Camera->OrthoZoom;
		Viewport->SavedFovAngle = Camera->FovAngle;
		Viewport->SavedShowFlags = Camera->ShowFlags;
		Viewport->SavedRendMap = Camera->RendMap;
		Viewport->SavedMisc1 = Camera->Misc1;
		Viewport->SavedMisc2 = Camera->Misc2;
		Viewport->Actor = NULL;
	}
	unguard;
}

// After loading: finds the camera with the name of each viewport or makes one, and removes the others.
void ULevel::ReconcileActors()
{
	guard(ULevel::ReconcileActors);
	check(GIsEditor);
	GCoronaRender.Reset();

	for (INT Index = 0; Index < Actors.Num(); ++Index)
		if (Actors(Index) && Actors(Index)->IsAPlayerController())
			((APlayerController*)Actors(Index))->Player = NULL;

	TArray<UViewport*>& Viewports = Engine->Client->Viewports;
	for (INT Index = 0; Index < Viewports.Num(); ++Index)
	{
		UViewport* const Viewport = Viewports(Index);
		for (INT Other = 0; !Viewport->Actor && Other < Actors.Num(); ++Other)
		{
			ACamera* const Camera = Cast<ACamera>(Actors(Other));
			if (Camera && !Camera->Player && appStricmp(*Camera->Tag, Viewport->GetName()) == 0)
			{
				Viewport->Actor = Camera;
				Camera->Player = Viewport;
			}
		}
	}
	for (INT Index = 0; Index < Viewports.Num(); ++Index)
		if (!Viewports(Index)->Actor)
			SpawnViewActor(Viewports(Index));

	for (INT Index = 0; Index < Actors.Num(); ++Index)
	{
		ACamera* const Camera = Cast<ACamera>(Actors(Index));
		if (!Camera)
			continue;
		const UViewport* const Viewport = Cast<UViewport>(Camera->Player);
		if (!Viewport)
		{
			DestroyActor(Camera);
			continue;
		}
		Camera->ClearFlags(RF_Transactional);
		Camera->OrthoZoom = Viewport->SavedOrthoZoom;
		Camera->FovAngle = Viewport->SavedFovAngle;
		Camera->ShowFlags = Viewport->SavedShowFlags;
		Camera->RendMap = Viewport->SavedRendMap;
		Camera->Misc1 = Viewport->SavedMisc1;
		Camera->Misc2 = Viewport->SavedMisc2;
	}
	unguard;
}

/*-----------------------------------------------------------------------------
	Placing.
-----------------------------------------------------------------------------*/

// Lets an actor down onto the ground. InAlign puts it upright on a slope.
UBOOL ULevel::ToFloor(AActor* InActor, UBOOL InAlign, AActor* InIgnoreActor)
{
	guard(ULevel::ToFloor);
	check(InActor);
	FVector Extent(InActor->CollisionRadius, InActor->CollisionRadius, InActor->CollisionHeight);
	if (Extent.IsZero() && InActor->DrawType == DT_StaticMesh && InActor->StaticMesh)
	{
		const FLOAT Radius = InActor->StaticMesh->GetRenderBoundingSphere(NULL).W;
		Extent = FVector(Radius, Radius, InActor->StaticMesh->GetRenderBoundingBox(NULL).GetExtent().Z);
	}

	FCheckResult Hit(1.f);
	if (SingleLineCheck(Hit, InActor, InActor->Location - FVector(0, 0, WORLD_MAX), InActor->Location, TRACE_World, Extent))
		return 0;

	// The end of the world is no ground.
	FCheckResult Inside(1.f);
	if (Hit.Actor == GetLevelInfo() && !Model->PointCheck(Inside, NULL, Hit.Location, Extent, 0))
		return 0;

	FarMoveActor(InActor, Hit.Location);
	if (InAlign)
	{
		InActor->Rotation = Hit.Normal.Rotation();
		InActor->Rotation.Pitch -= 16384;
	}
	return 1;
	unguard;
}
