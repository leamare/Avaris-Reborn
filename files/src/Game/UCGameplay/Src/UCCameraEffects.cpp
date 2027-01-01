// ArenaViewShake.cpp of OpenUT2k4 by GloriousEggroll and contributors (https://github.com/GloriousEggroll/OpenUT2k4,
// MIT License) was used as closest reference implementation.

// Camera effects. The passes over the screen are those of Engine/Inc/ScreenEffect.h. A renderer without them
// still gets the timing right, because the scripts wait for an effect to end.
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

template<class T> static void MakePart(T*& Part)
{
	Part = ConstructObject<T>(T::StaticClass());
}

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

static void DrawRemap(FRenderInterface* RI, UMaterial* Ramp, UMaterial* Mask, FLOAT Amount, UBOOL bSpareMarked = 0)
{
	if (!Ramp || Amount <= 0.f)
		return;
	FScreenEffect Effect(SE_Remap);
	Effect.Textures[0] = Ramp;
	Effect.Textures[1] = Mask;
	Effect.W = Min(Amount, 1.f);
	DrawScreenEffect(RI, Effect, bSpareMarked);
}

// Distance is in pixels of a screen with 480 lines.
static void DrawRadialBlur(FRenderInterface* RI, UPSMotionBlurMaterial* Material, FLOAT Distance, INT Copies, FLOAT Amount)
{
	if (!Material || Distance <= 0.f)
		return;
	FScreenEffect Effect(SE_RadialBlur);
	Effect.Textures[1] = Material->SourceMask;
	Effect.X = Distance / 480.f;
	Effect.Y = Copies;
	Effect.W = Material->FalloffRate * Amount;
	DrawScreenEffect(RI, Effect);
}

// =====================================================================================================================
//  Effects made of others
// =====================================================================================================================

UUCScreenEmissiveWithBloom::UUCScreenEmissiveWithBloom()
{
	MakePart(EmissiveCamEffect);
	MakePart(BloomCamEffect);
}

void UUCScreenEmissiveWithBloom::Destroy()
{
	Super::Destroy();
	DeletePart(EmissiveCamEffect);
	DeletePart(BloomCamEffect);
}

// What is bright and what glows by itself shine over their surroundings.
void UUCScreenEmissiveWithBloom::PostRender(UViewport* Viewport, FRenderInterface* RI)
{
	FScreenEffect Effect(SE_Glow);
	Effect.X = GSceneLevels.GetGlowThreshold();
	Effect.Y = Min(1.f / (1.f - Effect.X), 2.f);
	Effect.Z = Effect.W = 0.5f * Alpha;
	DrawScreenEffect(RI, Effect);
}

void UUCScreenRadialBlur::PostRender(UViewport* Viewport, FRenderInterface* RI)
{
	DrawRadialBlur(RI, PixelShaderMotionBlurMaterial, RadialBlurDistance, NumRadialPolys, Reset ? 1.f : Alpha);
	Reset = 0;
}

void UUCScreenSniperOverlay::PostRender(UViewport* Viewport, FRenderInterface* RI)
{
	DrawRadialBlur(RI, SniperRadialMaterial, RadialBlurAmount, 4, 1.f);
	DrawRemap(RI, RemapTexture, RemapMask, 1.f);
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

// Coming out of a teleporter starts with a very wide, bright view, going in ends with it.
void UUCScreenTeleportOverlay::PreRender(UViewport* Viewport, FRenderInterface* RI)
{
	APlayerController* Player = Viewport->Actor;
	if (Reset)
	{
		Reset = 0;
		OriginalFOV = Player->FovAngle;
		LastTime = ElapsedTime = 0.f;
	}
	ElapsedTime += TakeFrameTime(LastTime, Viewport);

	if (TeleportType == TELET_Both && ElapsedTime > TeleportOutTime)
	{
		TeleportType = TELET_In;
		ElapsedTime = 0.f;
	}
	const UBOOL bIn = TeleportType == TELET_In;
	const FLOAT Length = bIn ? TeleportInTime : TeleportOutTime;
	if (TeleportType == TELET_None || ElapsedTime > Length)
	{
		Enabled = 0;
		CurrentFOV = OriginalFOV;
		CurrentBlurAmount = 0.f;
	}
	else
	{
		const FLOAT Part = ElapsedTime / Max(Length, 0.01f);
		const FLOAT Strength = bIn ? 1.f - Part : Part;
		CurrentFOV = Lerp(OriginalFOV, MaxFOV, Strength);
		CurrentBlurAmount = Lerp(MinRadialBlurAmount, MaxRadialBlurAmount, Strength);
		Alpha = 1.f - Strength;
	}
	Player->FovAngle = CurrentFOV;
}

void UUCScreenTeleportOverlay::PostRender(UViewport* Viewport, FRenderInterface* RI)
{
	DrawRadialBlur(RI, RadialBlurMaterial, CurrentBlurAmount, 6, 1.f);
	if (Enabled)
		DrawRemap(RI, RemapTexture, NULL, 1.f - Alpha);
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

void UUCScreenBerserk::PostRender(UViewport* Viewport, FRenderInterface* RI)
{
	const UBOOL bBlending = BerserkFadeDirection != 0.f && BerserkFadeTime > 0.f;
	DrawRemap(RI, RemapTexture, RemapMask, bBlending ? 1.f - ElapsedBerserkFadeTime / BerserkFadeTime : 1.f, 1);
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

void UUCScreenLiandri::PostRender(UViewport* Viewport, FRenderInterface* RI)
{
	FScreenEffect Effect(SE_Static);
	Effect.Textures[0] = Noise1;
	Effect.Textures[1] = Noise2;
	Effect.Textures[2] = Noise3;
	Effect.W = BlendAmount;
	DrawScreenEffect(RI, Effect, 1);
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

void UUCScreenMenuPause::PostRender(UViewport* Viewport, FRenderInterface* RI)
{
	const FLOAT Faded = FadeMode == MPFM_NoFade || FadeTime <= 0.f ? 1.f : ElapsedFadeTime / FadeTime;
	DrawRemap(RI, RemapTexture, NULL, bUseAlphaWhileFading ? Alpha : Faded);
	if (FadeMode == MPFM_FadeOut)
		Enabled = ElapsedFadeTime > 0.f;
	else if (FadeMode == MPFM_FadeIn && ElapsedFadeTime >= FadeTime)
		FadeMode = MPFM_NoFade;
}

// Blurs the view for a while, when the player is hit for example.
void UUCScreenBlur::PostRender(UViewport* Viewport, FRenderInterface* RI)
{
	BlurTime -= TakeFrameTime(LastBlurTime, Viewport);
	if (BlurTime <= 0.f || !BlurMaterial)
	{
		Enabled = 0;
		return;
	}
	FScreenEffect Effect(SE_Blur);
	Effect.Textures[0] = BlurMaterial->BlurSourceOffset0;
	Effect.Textures[1] = BlurMaterial->BlurSourceOffset1;
	Effect.Textures[2] = BlurMaterial->BlurSourceOffset2;
	Effect.Textures[3] = BlurMaterial->BlurSourceOffset3;
	// The modifiers turn around a place that is given in pixels of the console's screen.
	DECLARE_STATIC_UOBJECT(UProxyBitmapMaterial, ConsoleScreen, { ConsoleScreen->USize = 640; ConsoleScreen->VSize = 480; });
	for (UMaterial* Offset : Effect.Textures)
		if (UTexModifier* Modifier = Cast<UTexModifier>(Offset))
			Modifier->Material = ConsoleScreen;
	Effect.X = BlurMaterial->Weights[0].R;
	Effect.Y = BlurMaterial->Weights[1].R;
	Effect.Z = BlurMaterial->Weights[2].R;
	Effect.W = BlurMaterial->Weights[3].R;
	DrawScreenEffect(RI, Effect);
}

// =====================================================================================================================
//  Depth of field
// =====================================================================================================================

// What the depth buffer has for a place so far in front of the camera.
static FLOAT DepthFromDistance(FLOAT Distance)
{
	return Clamp(FAR_CLIPPING_PLANE / (FAR_CLIPPING_PLANE - NEAR_CLIPPING_PLANE) * (1.f - NEAR_CLIPPING_PLANE / Max(Distance, NEAR_CLIPPING_PLANE)), 0.f, 1.f);
}

// In a match everything far away is a little out of focus: from StartZ on, more and more up to the end of the view.
static INT LayersFromDepth(FScreenLayer* Layers, FLOAT Start)
{
	const INT Count = MAX_SCREEN_LAYERS - 4;
	for (INT Index = 0; Index < Count; ++Index)
		Layers[Index] = { Start + (1.f - Start) * Index / Count, (Index + 0.5f) / Count };
	return Count;
}

// In a scene there is a middle that is sharp. In front of Near and behind Far nothing is.
static INT LayersAroundFocus(FScreenLayer* Layers, FLOAT Near, FLOAT Far)
{
	// Never closer than that, the whole range moves away from the camera.
	const FLOAT Nearest = NEAR_CLIPPING_PLANE + 40.f;
	const FLOAT Moved = Max(Nearest - Near, 0.f);
	const FLOAT First = DepthFromDistance(Near + Moved), Last = Max(DepthFromDistance(Far + Moved), First + 0.00001f);
	const INT Count = MAX_SCREEN_LAYERS - 2;
	Layers[0] = { 0.f, 1.f };
	for (INT Index = 0; Index < Count; ++Index)
	{
		const FLOAT Part = (Index + 0.5f) / Count * 2.f - 1.f;
		Layers[Index + 1] = { First + (Last - First) * Index / Count, Part * Part };
	}
	Layers[Count + 1] = { Min(Last, 1.f), 1.f };
	return Count + 2;
}

void UUCScreenDOF::PostRender(UViewport* Viewport, FRenderInterface* RI)
{
	FScreenLayer Layers[MAX_SCREEN_LAYERS];
	INT NumLayers;
	FLOAT Amount = ModulateBlurColor.A;
	if (FocusType == FOCUS_Depth)
	{
		NumLayers = LayersFromDepth(Layers, Clamp(StartZ, 0.f, 0.999f));
		Amount = AbsoluteBlurAlpha;
	}
	else if (FocusType == FOCUS_Distance || (FocusType == FOCUS_Actor && FocusActor))
	{
		FLOAT Distance = FocusDistance;
		if (FocusType == FOCUS_Actor)
			Distance = (FocusActor->Location - Viewport->Actor->Location) | Viewport->Actor->Rotation.Vector();
		const FLOAT Front = Distance - FocusRadius;
		NumLayers = Front > 0.f || FocusType == FOCUS_Actor ? LayersAroundFocus(Layers, Front, Distance + FocusRadius)
			: LayersAroundFocus(Layers, 100.f, Distance + FocusRadius - Front + 100.f);
	}
	else
		return;

	FScreenEffect Effect(SE_Blurred);
	Effect.X = ModulateBlurColor.R / 255.f;
	Effect.Y = ModulateBlurColor.G / 255.f;
	Effect.Z = ModulateBlurColor.B / 255.f;
	Effect.W = Amount / 255.f * Alpha;
	if (Effect.W > 0.f)
		DrawScreenEffect(RI, Effect, bUseStencilMask, Layers, NumLayers);
}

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
