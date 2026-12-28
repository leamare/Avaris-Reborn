// Camera effects. What they draw needs the graphics hardware of the console; here they only keep the time, because the
// scripts wait for an effect to end.
#include "UCGameplay.h"

IMPLEMENT_CLASS(UUCScreenBerserk);
IMPLEMENT_CLASS(UUCScreenBloom);
IMPLEMENT_CLASS(UUCScreenBlur);
IMPLEMENT_CLASS(UUCScreenDOF);
IMPLEMENT_CLASS(UUCScreenEmissive);
IMPLEMENT_CLASS(UUCScreenEmissiveWithBloom);
IMPLEMENT_CLASS(UUCScreenHeatShimmer);
IMPLEMENT_CLASS(UUCScreenLiandri);
IMPLEMENT_CLASS(UUCScreenMenuPause);
IMPLEMENT_CLASS(UUCScreenMotionBlur);
IMPLEMENT_CLASS(UUCScreenRadialBlur);
IMPLEMENT_CLASS(UUCScreenSniperOverlay);
IMPLEMENT_CLASS(UUCScreenTeleportOverlay);
IMPLEMENT_CLASS(USubActionDepthOfField);

template<class T> static void DeletePart(T*& Part)
{
	delete Part;
	Part = NULL;
}

// The seconds since the last frame that showed the effect. LastTime is 0 before the first one.
static FLOAT TakeFrameTime(FLOAT& LastTime, UViewport* Viewport)
{
	const FLOAT Now = Viewport->Actor->Level->TimeSeconds;
	const FLOAT Passed = LastTime == 0.f ? 0.f : Now - LastTime;
	LastTime = Now;
	return Passed;
}

// =====================================================================================================================
//  Effects made of others
// =====================================================================================================================

UUCScreenEmissiveWithBloom::UUCScreenEmissiveWithBloom()
{
	EmissiveCamEffect = ConstructObject<UUCScreenEmissive>(UUCScreenEmissive::StaticClass());
	BloomCamEffect = ConstructObject<UUCScreenBloom>(UUCScreenBloom::StaticClass());
}

void UUCScreenEmissiveWithBloom::Destroy()
{
	Super::Destroy();
	DeletePart(EmissiveCamEffect);
	DeletePart(BloomCamEffect);
}

void UUCScreenSniperOverlay::Destroy()
{
	Super::Destroy();
	DeletePart(DOFOverlay);
	DeletePart(RadialBlurOverlay);
}

void UUCScreenTeleportOverlay::Destroy()
{
	Super::Destroy();
	DeletePart(RadialBlurOverlay);
}

// =====================================================================================================================
//  Effects that fade in and out
// =====================================================================================================================

// Comes at once, goes slowly after a script has set bFading. A reset runs the time backwards to the start.
void UUCScreenBerserk::PreRender(UViewport* Viewport, FRenderInterface* RI)
{
	if (Reset)
	{
		Reset = 0;
		bFading = 0;
		LastFrameTime = 0.f;
		ElapsedBerserkFadeTime = BerserkFadeTime;
		BerserkFadeDirection = -1.f;
	}
	const FLOAT Passed = TakeFrameTime(LastFrameTime, Viewport);

	if (BerserkFadeDirection == 0.f)
	{
		if (!bFading)
			return;
		BerserkFadeDirection = 1.f;
		ElapsedBerserkFadeTime = 0.f;
	}
	ElapsedBerserkFadeTime += Passed * BerserkFadeDirection;
	if (ElapsedBerserkFadeTime < 0.f || ElapsedBerserkFadeTime > BerserkFadeTime)
	{
		if (BerserkFadeDirection >= 1.f)
			Enabled = 0;
		BerserkFadeDirection = 0.f;
	}
}

void UUCScreenLiandri::PreRender(UViewport* Viewport, FRenderInterface* RI)
{
	if (Reset)
	{
		Reset = 0;
		LastFrameTime = ElapsedTime = 0.f;
	}
	ElapsedTime += TakeFrameTime(LastFrameTime, Viewport);
	if (!bIsFading)
		return;

	const FLOAT Length = bFadeIn ? FadeInTime : FadeOutTime;
	const UBOOL bDone = ElapsedTime > Length;
	const FLOAT Part = bDone ? 1.f : ElapsedTime / Length;
	BlendAmount = bFadeIn ? Part : 1.f - Part;
	if (bDone)
	{
		bIsFading = 0;
		if (!bFadeIn)
			Enabled = 0;
	}
}

// The game stands still behind the menu, so that this effect needs the real time.
void UUCScreenMenuPause::PreRender(UViewport* Viewport, FRenderInterface* RI)
{
	static DOUBLE LastTime = 0.0;
	const DOUBLE Now = appSeconds();

	const UBOOL bStarts = LastFadeMode == MPFM_NoFade && (FadeMode == MPFM_FadeIn || FadeMode == MPFM_FadeOut);
	LastFadeMode = FadeMode;
	if (bStarts || Reset)
	{
		Reset = 0;
		LastTime = Now;
		ElapsedFadeTime = FadeMode == MPFM_FadeOut ? FadeTime : 0.f;
	}

	const FLOAT Direction = FadeMode == MPFM_FadeIn ? 1.f : FadeMode == MPFM_FadeOut ? -1.f : 0.f;
	if (Direction != 0.f)
		ElapsedFadeTime = Clamp<FLOAT>(ElapsedFadeTime + Direction * (FLOAT)(Now - LastTime), 0.f, FadeTime);
	LastTime = Now;
}

// =====================================================================================================================
//  Depth of field in cut scenes
// =====================================================================================================================

// How far in front of the camera a place is, measured along the view.
static FLOAT DepthInView(const FVector& Place, AActor* Camera)
{
	const FVector ToPlace = Place - Camera->Location;
	return ToPlace.Size() * (Camera->Rotation.Vector() | ToPlace.SafeNormal());
}

// Keeps the first target in focus for a while, then moves the focus to the second one.
UBOOL USubActionDepthOfField::Update(FLOAT ScenePct, ASceneManager* Manager)
{
	const UBOOL bGoesOn = Super::Update(ScenePct, Manager);
	if (Status != SASTATUS_Running || !CameraEffect || !FirstTarget)
		return bGoesOn;

	UUCScreenDOF* Effect = Cast<UUCScreenDOF>(CameraEffect);
	check(Effect && "A depth of field action needs a depth of field effect");

	const FLOAT Now = Duration * Clamp<FLOAT>((ScenePct - PctStarting) / PctDuration, 0.0001f, 1.f);
	const FLOAT Passed = Now - ElapsedTime;
	ElapsedTime = Now;

	if (!SecondTarget || ElapsedFocusTime < InitialFocusTime)
	{
		Effect->FocusDistance = DepthInView(FirstTarget->Location, Manager->Viewer);
		ElapsedFocusTime += Passed;
	}
	else if (ElapsedInterpTime < InterpolateTime)
	{
		// The way is taken without the place where it starts, as the scenes of the game expect it.
		ElapsedInterpTime += Passed;
		const FLOAT Part = Clamp<FLOAT>(ElapsedInterpTime / InterpolateTime, 0.0001f, 1.f);
		Effect->FocusDistance = DepthInView((SecondTarget->Location - FirstTarget->Location) * Part, Manager->Viewer);
	}
	return bGoesOn;
}
