// ArenaViewShake.h of OpenUT2k4 by GloriousEggroll and contributors (https://github.com/GloriousEggroll/OpenUT2k4,
// MIT License) was used as closest reference implementation.

// Camera effects that the scripts declare as "noexport": their members follow the scripts by hand. Those without a
// PostRender draw nothing here, but the scripts create them and set their members.
#pragma once

#pragma pack(push, 4)

class UCGAMEPLAY_API UUCScreenDOF : public UCameraEffect
{
public:
	DECLARE_CLASS(UUCScreenDOF, UCameraEffect, 0, UCGameplay);

	enum EFocus { FOCUS_Manual, FOCUS_Actor, FOCUS_Distance, FOCUS_Depth };

	TPointerHandle<FRenderTarget>	BackBufferTarget;
	TArray<FRenderTarget*>			BlurTargets;
	UPSDepthOfFieldMaterial*		PixelShaderDOFMaterial GCC_PACK(4);
	FLOAT		BlurTargetScaleX, BlurTargetScaleY;
	EFocus		FocusType;
	AActor*		FocusActor;
	FLOAT		FocusDistance, FocusRadius;
	BITFIELD	bDebugFocusRange:1 GCC_PACK(4), bUseStencilMask:1;
	FColor		ModulateBlurColor;
	FLOAT		StartZ;
	BYTE		FirstPersonAlpha, ThirdPersonAlpha, AbsoluteBlurAlpha;
	BITFIELD	bNeedsAbsoluteUpdate:1 GCC_PACK(4);
	BYTE		AlwaysOnAlphaRef GCC_PACK(4), DefaultAlphaRef;

	UUCScreenDOF() {}
	void PostRender(UViewport* Viewport, FRenderInterface* RI);
};

class UCGAMEPLAY_API UUCScreenMotionBlur : public UCameraEffect
{
public:
	DECLARE_CLASS(UUCScreenMotionBlur, UCameraEffect, 0, UCGameplay);

	TPointerHandle<FRenderTarget>	BackBufferTarget, AccumulationTarget;
	UPSMotionBlurMaterial*			PixelShaderMotionBlurMaterial GCC_PACK(4);

	UUCScreenMotionBlur() {}
};

class UCGAMEPLAY_API UUCScreenHeatShimmer : public UCameraEffect
{
public:
	DECLARE_CLASS(UUCScreenHeatShimmer, UCameraEffect, 0, UCGameplay);

	TPointerHandle<FRenderTarget>	BackBufferTarget, OffscreenTarget;
	UProxyBitmapMaterial*			BackBufferMaterial;
	UProxyBitmapMaterial*			OffscreenMaterial;
	UPSDistortionMaterial*			PixelShaderDistortionMaterial GCC_PACK(4);

	UUCScreenHeatShimmer() {}
};

class UCGAMEPLAY_API UUCScreenRadialBlur : public UCameraEffect
{
public:
	DECLARE_CLASS(UUCScreenRadialBlur, UCameraEffect, 0, UCGameplay);

	TPointerHandle<FRenderTarget>	BackBufferTarget, AccumulationTarget;
	UPSMotionBlurMaterial*			PixelShaderMotionBlurMaterial;
	FLOAT							RadialBlurDistance;
	INT								NumRadialPolys;

	UUCScreenRadialBlur() {}
	void PostRender(UViewport* Viewport, FRenderInterface* RI);
};

class UCGAMEPLAY_API UUCScreenEmissive : public UCameraEffect
{
public:
	DECLARE_CLASS(UUCScreenEmissive, UCameraEffect, 0, UCGameplay);

	TPointerHandle<FRenderTarget>	BackBufferTarget, SelectTarget;
	TArrayNoInit<FRenderTarget*>	BlurTargets;
	FLOAT							BlurTargetScaleX, BlurTargetScaleY;
	INT								NumBlurTargets;
	FLOAT							FalloffRate;
	BITFIELD						DisplayOutput:1 GCC_PACK(4);
	INT								NumFeedbackPasses;

	UUCScreenEmissive() {}
};

class UCGAMEPLAY_API UUCScreenBloom : public UUCScreenEmissive
{
public:
	DECLARE_CLASS(UUCScreenBloom, UUCScreenEmissive, 0, UCGameplay);

	UPSBloomSelectMaterial*			PixelShaderBloomMaterial;
	TPointerHandle<FRenderTarget>	EmissiveResultTarget;

	UUCScreenBloom() {}
};

class UCGAMEPLAY_API UUCScreenEmissiveWithBloom : public UCameraEffect
{
public:
	DECLARE_CLASS(UUCScreenEmissiveWithBloom, UCameraEffect, 0, UCGameplay);

	UUCScreenEmissive*	EmissiveCamEffect;
	UUCScreenBloom*		BloomCamEffect;

	UUCScreenEmissiveWithBloom();
	void Destroy();
	void PostRender(UViewport* Viewport, FRenderInterface* RI);
};

#pragma pack(pop)
