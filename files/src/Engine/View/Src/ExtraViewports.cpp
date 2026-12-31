// Views of an actor in a part of the window, for scripts. The game has none of them.

#include "Engine.h"
#include "NativeBinding.h"

IMPLEMENT_CLASS(UViewportMgr);

// Returns a number for RemoveViewport. A player sees through their own eyes there, anything else is watched by a camera.
INT UViewportMgr::AddViewport(AActor* ViewActor, INT OffsetX, INT OffsetY, INT SizeX, INT SizeY, INT Z)
{
	guard(UViewportMgr::AddViewport);
	if (!ViewActor || ViewActor->bDeleteMe)
		return INDEX_NONE;
	UGameEngine* const Engine = CastChecked<UGameEngine>(UEngine::GEngine);
	UClient* const Client = Engine->Client;
	UViewport* const Viewport = Client->NewViewport(NAME_None);
	if (APlayerController* const Player = Cast<APlayerController>(ViewActor))
		Player->SetPlayer(Viewport);
	else
		Engine->GLevel->SpawnChaseCameraActor(ViewActor, Viewport, ROLE_SimulatedProxy);

	INT Index = 0;
	while (Index < ViewportEntries.Num() && ViewportEntries(Index).Viewport)
		++Index;
	if (Index == ViewportEntries.Num())
		ViewportEntries.AddZeroed();
	FViewportEntry& Entry = ViewportEntries(Index);
	Entry.Viewport = Viewport;
	Entry.PlayerController = Viewport->Actor;
	Entry.ViewActor = ViewActor;

	Viewport->Console = Client->InteractionMaster->eventAddInteraction(TEXT("ini:Engine.Engine.Console"), Viewport, 0);
	Viewport->Input->Init(Viewport);
	Viewport->OpenWindow(0, 0, INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE);
	Viewport->OffsetX = OffsetX;
	Viewport->OffsetY = OffsetY;
	Viewport->OffsetZ = Z;
	Viewport->SizeX = SizeX;
	Viewport->SizeY = SizeY;
	Viewport->bForceBlobShadows = 1;
	Viewport->bShowCameraEffects = 0;
	Client->ZSortViewports();
	return Index;
	unguard;
}
SCRIPT_BODY(UViewportMgr, AddViewport)

void UViewportMgr::RemoveViewport(INT RemoveIndex)
{
	guard(UViewportMgr::RemoveViewport);
	if (!ViewportEntries.IsValidIndex(RemoveIndex))
		return;
	const FViewportEntry Entry = ViewportEntries(RemoveIndex);
	appMemzero(&ViewportEntries(RemoveIndex), sizeof(FViewportEntry));
	UGameEngine* const Engine = CastChecked<UGameEngine>(UEngine::GEngine);
	if (AChaseCameraController* const Camera = Cast<AChaseCameraController>(Entry.PlayerController))
		Engine->GLevel->DestroyActor(Camera);
	UViewport* const Viewport = Cast<UViewport>(Entry.Viewport);
	if (!Viewport)
		return;
	if (Viewport->Console)
	{
		Viewport->Console->ViewportOwner = NULL;
		Engine->Client->InteractionMaster->eventRemoveInteraction(Viewport->Console);
	}
	Viewport->Actor = NULL;						// It belongs to the level.
	delete Viewport;
	unguard;
}
SCRIPT_BODY(UViewportMgr, RemoveViewport)
