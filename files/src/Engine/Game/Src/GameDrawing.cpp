// The picture of the game in a window.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"
#include "UnNet.h"

// Sends textures to the graphics card that the scripts will need soon, so that the game does not stutter then.
void UGameEngine::Precache(UViewport* Viewport, BYTE* HitData, INT* HitSize, AActor* CameraActor, const FVector& Location, const FRotator& Rotation)
{
	guard(UGameEngine::Precache);
	ALevelInfo* const Info = Viewport->Actor->Level;
	TArray<UMaterial*>& Materials = Info->PrecacheMaterials;
	for (INT Index = 0; Index < Info->PrecacheStaticMeshes.Num(); ++Index)
		if (const UStaticMesh* const Mesh = Info->PrecacheStaticMeshes(Index))
			for (INT Part = 0; Part < Mesh->Materials.Num(); ++Part)
				Materials.AddUniqueItem(Mesh->Materials(Part).Material);
	for (INT Index = 0; Index < Info->PrecacheMeshes.Num(); ++Index)
		if (const USkeletalMesh* const Mesh = Cast<USkeletalMesh>(Info->PrecacheMeshes(Index)))
			for (INT Part = 0; Part < Mesh->Materials.Num(); ++Part)
				Materials.AddUniqueItem(Mesh->Materials(Part));
	Info->PrecacheStaticMeshes.Empty();
	Info->PrecacheMeshes.Empty();
	if (!Materials.Num())
		return;

	Viewport->Precaching = 1;
	if (Viewport->Lock(HitData, HitSize))
	{
		FPlayerSceneNode Scene(Viewport, &Viewport->RenderTarget, CameraActor, Location, Rotation, Viewport->Actor->FovAngle);
		Viewport->LodSceneNode = &Scene;
		for (INT Index = 0; Index < Materials.Num(); ++Index)
			if (Materials(Index))
				Viewport->RI->SetMaterial(Materials(Index));
		Materials.Empty();
		Viewport->LodSceneNode = NULL;
		Viewport->Unlock();
	}
	Viewport->Precaching = 0;
	unguard;
}

void UGameEngine::Draw(UViewport* Viewport, FLOAT DeltaSeconds, UBOOL Blit, BYTE* HitData, INT* HitSize)
{
	guard(UGameEngine::Draw);
	if (!GIsRunning)
		return;
	FUNC_CLOCK(RenCyc, GStats.DWORDStats(GEngineStats.STATS_Frame_RenderCycles));

	APlayerController* const Player = Viewport->Actor;
	AActor* CameraActor = Player;
	FVector Location = Player->Location;
	FRotator Rotation = Player->Rotation;
	Player->eventPlayerCalcView(DeltaSeconds, CameraActor, Location, Rotation, Player->GetLevel()->IsPaused());
	if (!CameraActor)
	{
		debugf(TEXT("Warning: NULL CameraActor returned from PlayerCalcView for %s"), Player->GetPathName());
		CameraActor = Player;
	}
	if (Player->XLevel != GLevel)
		return;				// Not in the game yet.

	UpdateConnectingMessage();
	if (Viewport->PendingFrame)
		Viewport->Present();
	Precache(Viewport, HitData, HitSize, CameraActor, Location, Rotation);
	if (!Viewport->Lock(HitData, HitSize))
		return;

	if (Player->UseFixedVisibility)
	{
		// Shows from here what would be drawn from there.
		Player->RenderWorldToCamera = FPlayerSceneNode(Viewport, &Viewport->RenderTarget, CameraActor, Location, Rotation, Player->FovAngle).WorldToCamera;
		Location = Player->FixedLocation;
		Rotation = Player->FixedRotation;
		Viewport->RI->Clear();
	}

	// In split screen one window has the menus of all players, and the others have only the level.
	// The sound starts with the second picture: only then the first is on the screen, which takes long where the renderer has to
	// prepare its shaders.
	static UBOOL bHasPicture = 0;
	if (Viewport->bShowMenu && Audio && bHasPicture)
		Audio->Update();
	bHasPicture = 1;
	if (Viewport->bShowScene)
	{
		FPlayerSceneNode Scene(Viewport, &Viewport->RenderTarget, CameraActor, Location, Rotation, Player->FovAngle);
		Viewport->LodSceneNode = &Scene;
		Viewport->RI->Clear(0, FColor(0, 0, 0), 1, 1.f, 1, Viewport->IsDepthComplexity() ? ~DEPTH_COMPLEXITY_MASK(Viewport) : 0);
		Scene.Render(Viewport->RI);
	}
	else if (Viewport->bShowMenu)
	{
		FInteractionRenderSceneNode Scene(Viewport, &Viewport->RenderTarget, CameraActor, Location, Rotation, Player->FovAngle);
		Viewport->LodSceneNode = &Scene;
		Scene.Render(Viewport->RI);
	}
	Viewport->LodSceneNode = NULL;
	if (Viewport->Canvas->GetCanvasUtil())
		Viewport->Canvas->GetCanvasUtil()->Flush();
	Viewport->Unlock();
	Viewport->PendingFrame = Blit;
	GLevel->FinishedPrecaching = 1;
	unguard;
}

// A single picture while the game does something that takes long.
void UGameEngine::PaintProgress()
{
	guard(UGameEngine::PaintProgress);
	UViewport* const Viewport = GetMainViewport();
	if (!Viewport || !Viewport->Canvas || !Viewport->RI || !Viewport->Actor)
		return;
	Viewport->Canvas->Update();
	Viewport->RI->Clear(0, FColor(0, 0, 0), 1, 1.f);
	Draw(Viewport, 0.f);
	if (Viewport->PendingFrame)
		Viewport->Present();
	unguard;
}
