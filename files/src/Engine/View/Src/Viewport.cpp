// A window, or the part of one, in which a player sees the level.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"
#include "SavedGames.h"

IMPLEMENT_CLASS(UViewport);

INT FViewportRenderTarget::GetWidth()	{ return Viewport->SizeX; }
INT FViewportRenderTarget::GetHeight()	{ return Viewport->SizeY; }

// =====================================================================================================================
//  Beginning and end
// =====================================================================================================================

// Everything that is not named here is zero.
UViewport::UViewport() : Profile(NULL), RenderTarget(this)
{
	guard(UViewport::UViewport);
	UClient* const Client = GetOuterUClient();
	Client->Viewports.AddItem(this);

	Canvas = CastChecked<UCanvas>(StaticConstructObject(StaticLoadClass(UCanvas::StaticClass(), NULL, TEXT("ini:Engine.Engine.Canvas"), NULL, LOAD_NoFail, NULL)));
	Canvas->Init(this);
	Input = CastChecked<UInput>(StaticConstructObject(StaticLoadClass(UInput::StaticClass(), NULL, TEXT("ini:Engine.Engine.Input"), NULL, LOAD_NoFail, NULL)));
	InteractionMaster = Client->InteractionMaster;
	if (InteractionMaster)
		Console = InteractionMaster->Console;

	CurrentTime = LastUpdateTime = GIsBenchmarking ? 0.0 : appSeconds();
	MovieTime = -1.f;
	ColorBytes = 4;
	OffsetX = OffsetY = OffsetZ = 0;
	ScaleX = ScaleY = ScaleFOVX = ScaleFOVY = 1.f;
	DirtyViewport = 0;
	bShowMenu = bShowScene = bShowWeather = bShowCameraEffects = 1;
	bDisableDraw = bForceBlobShadows = 0;
	bRenderCinematics = 0;
	CinematicsRatio = 1.66f;
	bShowLargeVertices = bShowProjectorHulls = 0;
	bLockOnSelectedActors = 0;
	LockedActor = NULL;
	TerrainPointAtLocation = MouseScreenPos = MouseClientPos = FVector(0, 0, 0);

	GamepadID = INVALID_GAMEPAD_ID;
	appMemzero(&Gamepad, sizeof(Gamepad));
	GamepadRepeatKey = IK_None;
	GamepadRepeatTime = 0.0;

	if (GIsEditor)
		return;
	UClass* const ProfileClass = CastChecked<ULoadSaveManager>(GLoadSaveManager)->GetProfileClass();
	if (ProfileClass)
		Profile = ConstructObject<UPlayerProfile>(ProfileClass, UObject::GetTransientPackage(), NAME_None, RF_Public | RF_Standalone | RF_Native);
	if (!Profile)
	{
		debugf(NAME_Warning, TEXT("%s has no profile"), GetName());
		return;
	}
	Profile->Stats = CastChecked<UPlayerStats>(StaticConstructObject(UPlayerStats::StaticClass()));
	Profile->Stats->Initialize();
	Profile->DirtyMask |= UCONST_kTransientProfile;		// Nobody has chosen one yet.
	unguard;
}

void UViewport::Destroy()
{
	guard(UViewport::Destroy);
	UClient* const Client = GetOuterUClient();
	UEngine* const Engine = Client->Engine;
	if (Engine->Audio && Engine->Audio->GetViewport() == this)
		Engine->Audio->SetViewport(NULL);
	CloseWindow();

	delete Input;
	for (INT Index = 0; Index < Client->Viewports.Num(); ++Index)
		if (Client->Viewports(Index) != this && Client->Viewports(Index)->Console == Console)
			Console = NULL;				// The last player at the window deletes it.
	delete Console;
	delete Canvas;
	delete Profile;
	Profile = NULL;
	if (RenDev == Engine->GRenDev && RenDev)
		RenDev->Flush(this);
	else if (RenDev)
	{
		RenDev->Exit(this);
		delete RenDev;
	}
	RenDev = NULL;

	Client->Viewports.RemoveItem(this);
	Super::Destroy();
	unguardobj;
}

void UViewport::Serialize(FArchive& Ar)
{
	guard(UViewport::Serialize);
	Super::Serialize(Ar);
	Ar << Console << MiscRes << Canvas << RenDev << Input;
	unguard;
}

void UViewport::Serialize(const TCHAR* Data, EName MsgType)
{
	guard(UViewport::Serialize);
	if (InteractionMaster)
		InteractionMaster->MasterProcessMessage(Data, MsgType);
	GLog->Serialize(Data, MsgType);
	unguard;
}

INT UViewport::GetViewportIndex()
{
	return GetOuterUClient()->Viewports.FindItemIndex(this);
}

// =====================================================================================================================
//  Drawing
// =====================================================================================================================

// Returns 0 if nothing can be drawn at present.
UBOOL UViewport::Lock(BYTE* HitData, INT* HitSize)
{
	guard(UViewport::Lock);
	check(RenDev);
	CurrentTime = GIsBenchmarking ? CurrentTime + 1.f / 30.f : appSeconds();
	HitTesting = HitData != NULL;
	++FrameCount;
	RI = RenDev->Lock(this, HitData, HitSize);
	NextStencilMask = 1 << DEPTH_COMPLEXITY_BITS(this);
	return RI != NULL;
	unguard;
}

void UViewport::Unlock()
{
	guard(UViewport::Unlock);
	check(Actor && RenDev);
	check(!HitSizes.Num());
	RenDev->Unlock(RI);
	PendingFrame = 1;
	unguard;
}

void UViewport::Present()
{
	guard(UViewport::Present);
	check(PendingFrame);
	PendingFrame = 0;
	RenDev->Present(this);
	LastUpdateTime = CurrentTime;
	DirtyViewport = 0;
	unguard;
}

FLOAT UViewport::GetMaterialTime() const
{
	if (MovieTime >= 0.f)
		return MovieTime;
	return Actor && Actor->Level ? Actor->Level->TimeSeconds : 0.f;
}

// =====================================================================================================================
//  The way it shows the level
// =====================================================================================================================

static UBOOL ShowsBody(const APlayerController* Actor)
{
	return Actor->RendMap == REN_TexView && Actor->Misc1 != MVT_TEXTURE;
}

UBOOL UViewport::IsPerspective() const
{
	if (!Actor)
		return 0;
	return (Actor->RendMap >= REN_Wire && Actor->RendMap <= REN_LightingOnly) || Actor->RendMap == REN_MatineePreview || ShowsBody(Actor);
}

UBOOL UViewport::IsLit() const
{
	if (!Actor)
		return 0;
	switch (Actor->RendMap)
	{
		case REN_DynLight:
		case REN_LightingOnly:
		case REN_DepthComplexity:
		case REN_MatineePreview:
			return 1;
		default:
			return ShowsBody(Actor);
	}
}

// Lines only. A level without walls of its own is shown like this too, but not the things that the tools show.
UBOOL UViewport::IsWire() const
{
	guard(UViewport::IsWire);
	if (!Actor)
		return 0;
	switch (Actor->RendMap)
	{
		case REN_Wire:
		case REN_OrthXY:
		case REN_OrthXZ:
		case REN_OrthYZ:
			return 1;
		case REN_TexView:
		case REN_StaticMeshBrowser:
		case REN_MeshView:
		case REN_Prefab:
		case REN_PrefabCompiled:
		case REN_Animation:
		case REN_MatineePreview:
		case REN_MaterialEditor:
			return 0;
		default:
			return !Actor->GetLevel()->Model->Nodes.Num();
	}
	unguard;
}

// The view of the editor goes where the actor is, if the view is tied to it.
void UViewport::LockOnActor(AActor* InActor)
{
	if (!bLockOnSelectedActors)
		return;
	LockedActor = InActor;
	if (InActor)
	{
		Actor->Location = InActor->Location;
		Actor->Rotation = InActor->Rotation;
	}
}

// =====================================================================================================================
//  The way to the next level
// =====================================================================================================================

UBOOL UViewport::InitializeURL(FURL& Url)
{
	guard(UViewport::InitializeURL);
	if (!Profile)
		return 0;
	for (INT Index = 0; Index < PlayerURL.Op.Num(); ++Index)
		Url.AddOption(*PlayerURL.Op(Index));
	return 1;
	unguard;
}

void UViewport::SetClientTravel(const TCHAR* NextURL, UBOOL bItems, ETravelType NextTravelType)
{
	guard(UViewport::SetClientTravel);
	TravelURL = NextURL;
	TravelType = NextTravelType;
	bTravelItems = bItems;
	unguard;
}
