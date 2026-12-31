// Effects over the view of a player: flashes, fades and motion blur.

#include "Engine.h"

IMPLEMENT_CLASS(UCameraEffect);
IMPLEMENT_CLASS(UScreenFlash);
IMPLEMENT_CLASS(UScreenFade);
IMPLEMENT_CLASS(UMotionBlur);
IMPLEMENT_CLASS(USubActionCameraEffect);

static void CoverView(UViewport* Viewport, FRenderInterface* RI, FColor Color)
{
	static FSolidColorTexture White(FColor(255, 255, 255, 255));
	DECLARE_STATIC_UOBJECT(UProxyBitmapMaterial, WhiteMaterial, { WhiteMaterial->SetTextureInterface(&White); });
	DECLARE_STATIC_UOBJECT(UFinalBlend, Blend,
	{
		Blend->FrameBufferBlending = FB_AlphaBlend;
		Blend->Material = WhiteMaterial;
		Blend->ZWrite = 0;
	});
	FCanvasUtil(&Viewport->RenderTarget, RI).DrawTile(0, 0, Viewport->SizeX, Viewport->SizeY, 0, 0, 0, 0, 0, Blend, Color);
}

static FVector ClampToOne(const FVector& Value)
{
	return FVector(Clamp(Value.X, 0.f, 1.f), Clamp(Value.Y, 0.f, 1.f), Clamp(Value.Z, 0.f, 1.f));
}

// FlashFog is the color, and FlashScale how much of the scene is still to be seen.
void UScreenFlash::PostRender(UViewport* Viewport, FRenderInterface* RI)
{
	guard(UScreenFlash::PostRender);
	if (bIsThirdPerson && !bAllowThirdPersonFlash)
		return;
	FlashScale = ClampToOne(FlashScale);
	FlashFog = ClampToOne(FlashFog);
	if (FlashScale.X < 1.f)
		CoverView(Viewport, RI, FColor(FPlane(FlashFog.X, FlashFog.Y, FlashFog.Z, 1.f - FlashScale.X)));
	unguard;
}

// The color comes, or goes with bFadeOut. After it has come it stays, unless bDisableOnComplete says otherwise.
void UScreenFade::PostRender(UViewport* Viewport, FRenderInterface* RI)
{
	guard(UScreenFade::PostRender);
	const FLOAT Now = Viewport->Actor->Level->TimeSeconds;
	const UBOOL bWasComplete = ElapsedFadeTime > FadeTime;
	if (LastFadeTime != 0.f)
		ElapsedFadeTime += Now - LastFadeTime;
	LastFadeTime = Now;

	// The full color is to be seen once before it goes.
	const UBOOL bComplete = ElapsedFadeTime > FadeTime;
	if (bFadeOut ? bComplete : bWasComplete && bDisableOnComplete)
	{
		Enabled = 0;
		return;
	}
	const FLOAT Part = bComplete || FadeTime <= 0.f ? 1.f : Clamp(ElapsedFadeTime / FadeTime, 0.f, 1.f);
	FadeColor.A = appTrunc(255.f * (bFadeOut ? 1.f - Part : Part));
	CoverView(Viewport, RI, FadeColor);
	unguard;
}

// =====================================================================================================================
//  Motion blur
// =====================================================================================================================

void UMotionBlur::Destroy()
{
	guard(UMotionBlur::Destroy);
	Super::Destroy();
	for (INT Index = 0; Index < ARRAY_COUNT(RenderTargets); ++Index)
		if (RenderTargets[Index])
		{
			delete GetTarget(Index);
			appPointerClear(RenderTargets[Index]);
			RenderTargets[Index] = 0;
		}
	unguard;
}

// The scene is drawn into the first target.
void UMotionBlur::PreRender(UViewport* Viewport, FRenderInterface* RI)
{
	guard(UMotionBlur::PreRender);
	for (INT Index = 0; Index < ARRAY_COUNT(RenderTargets); ++Index)
	{
		FAuxRenderTarget* Target = RenderTargets[Index] ? GetTarget(Index) : NULL;
		if (Target && Target->Width == Viewport->SizeX && Target->Height == Viewport->SizeY)
			continue;
		if (!Target)
		{
			Target = new FAuxRenderTarget(Viewport->SizeX, Viewport->SizeY, TEXF_RGBA8);
			RenderTargets[Index] = appPointerIndex(Target);
		}
		else
		{
			Target->Width = Viewport->SizeX;
			Target->Height = Viewport->SizeY;
			++Target->Revision;
		}
		RI->PushState();
		RI->SetRenderTarget(Target);
		RI->Clear();
		RI->ResetRenderTarget();
		RI->PopState();
	}
	RI->PushState();
	RI->SetRenderTarget(GetTarget(0));
	RI->SetViewport(0, 0, Viewport->SizeX, Viewport->SizeY);
	RI->Clear(1, FColor(0, 0, 0), 1, 1.f, 1, ~DEPTH_COMPLEXITY_MASK(Viewport));
	unguard;
}

// Mixes it into the second one, which then goes to the window. The longer a picture takes, the less remains of the old
// ones.
void UMotionBlur::PostRender(UViewport* Viewport, FRenderInterface* RI)
{
	guard(UMotionBlur::PostRender);
	RI->ResetViewport();
	RI->ResetRenderTarget();

	const FLOAT LongestFrame = 0.1f;
	const FLOAT Now = Viewport->Actor->Level->TimeSeconds;
	const FLOAT Old = Clamp(Alpha * (1.f - (Now - LastFrameTime) / LongestFrame), 0.f, 1.f);
	LastFrameTime = Now;

	DECLARE_STATIC_UOBJECT(UProxyBitmapMaterial, Picture, {});
	DECLARE_STATIC_UOBJECT(UVertexColor, Strength, {});
	DECLARE_STATIC_UOBJECT(UShader, Mix,
	{
		Mix->Diffuse = Picture;
		Mix->Opacity = Strength;
	});
	Picture->SetTextureInterface(GetTarget(0));
	RI->SetRenderTarget(GetTarget(1));
	RI->SetViewport(0, 0, Viewport->SizeX, Viewport->SizeY);
	FCanvasUtil(&Viewport->RenderTarget, RI).DrawTile(0, 0, Viewport->SizeX, Viewport->SizeY, 0, 0, 1, 1, 0, Mix,
		FColor(255, 255, 255, appTrunc(Lerp(255.f, (FLOAT)BlurAlpha, Old))));
	RI->ResetViewport();
	RI->ResetRenderTarget();
	RI->PopState();

	DECLARE_STATIC_UOBJECT(UProxyBitmapMaterial, Mixed, {});
	Mixed->SetTextureInterface(GetTarget(1));
	FCanvasUtil(&Viewport->RenderTarget, RI).DrawTile(0, 0, Viewport->SizeX, Viewport->SizeY, 0, 0, 1, 1, 1, Mixed, FColor(255, 255, 255, 255));
	unguard;
}

// =====================================================================================================================
//  In a Matinee scene
// =====================================================================================================================

UBOOL USubActionCameraEffect::Update(FLOAT Percent, ASceneManager* SceneManager)
{
	guard(USubActionCameraEffect::Update);
	if (!UMatSubAction::Update(Percent, SceneManager))
		return 0;
	APlayerController* const Player = IsRunning() ? Cast<APlayerController>(SceneManager->Viewer) : NULL;
	if (!Player || !CameraEffect)
		return 1;
	CameraEffect->Alpha = PctDuration > 0.f ? Lerp(StartAlpha, EndAlpha, (Percent - PctStarting) / PctDuration) : EndAlpha;
	if (CameraEffect->Alpha <= 0.f || (Status == SASTATUS_Ending && DisableAfterDuration))
		Player->eventRemoveCameraEffect(CameraEffect);
	else
		Player->eventAddCameraEffect(CameraEffect, !AllowDuplicate);
	return 1;
	unguard;
}

FString USubActionCameraEffect::GetStatString()
{
	return FString::Printf(TEXT("Camera Effect %s"), CameraEffect ? CameraEffect->GetName() : TEXT("None"));
}
