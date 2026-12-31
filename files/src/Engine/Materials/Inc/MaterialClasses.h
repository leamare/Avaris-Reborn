// The material classes with scripts of their own. The variables stand in the order of the scripts.
#pragma once

// Put together from others.

enum EAlphaOperation
{
	AO_Use_Mask,
	AO_Multiply,
	AO_Add,
	AO_Use_Alpha_From_Material1,
	AO_Use_Alpha_From_Material2,
	AO_MAX
};

enum EColorOperation
{
	CO_Use_Color_From_Material1,
	CO_Use_Color_From_Material2,
	CO_Multiply,
	CO_Add,
	CO_Subtract,
	CO_AlphaBlend_With_Mask,
	CO_Add_With_Mask_Modulation,
	CO_Use_Color_From_Mask,
	CO_MAX
};

class ENGINE_API UCombiner : public UMaterial
{
	DECLARE_CLASS(UCombiner,UMaterial,0,Engine)

	BYTE		CombineOperation;		// EColorOperation
	BYTE		AlphaOperation;			// EAlphaOperation
	UMaterial*	Material1 GCC_PACK(4);
	UMaterial*	Material2;
	UMaterial*	Mask;
	BITFIELD	InvertMask:1 GCC_PACK(4);
	BITFIELD	Modulate2X:1;
	BITFIELD	Modulate4X:1;

	virtual void GetParts(TArray<UMaterial*>& Parts);
	virtual void PreSetMaterial(FLOAT TimeSeconds);
	virtual void PostEditChange();
	virtual INT MaterialUSize();
	virtual INT MaterialVSize();
	virtual BYTE RequiredUVStreams();
};

enum EOutputBlending
{
	OB_Normal,
	OB_Masked,
	OB_Modulate,
	OB_Translucent,
	OB_Invisible,
	OB_Brighten,
	OB_Darken,
	OB_MAX
};

class ENGINE_API UShader : public URenderedMaterial
{
	DECLARE_CLASS(UShader,URenderedMaterial,0,Engine)

	UMaterial*	Diffuse;
	UMaterial*	Opacity;
	UMaterial*	Specular;
	UMaterial*	SpecularityMask;
	UMaterial*	Bump;
	UMaterial*	SelfIllumination;
	UMaterial*	SelfIlluminationMask;
	UMaterial*	Detail;
	FLOAT		DetailScale;
	BYTE		OutputBlending;			// EOutputBlending
	BITFIELD	TwoSided:1 GCC_PACK(4);
	BITFIELD	Wireframe:1;
	BITFIELD	ModulateStaticLighting2X:1;
	BITFIELD	PerformLightingOnSpecularPass:1;

	virtual void GetParts(TArray<UMaterial*>& Parts);
	virtual void PreSetMaterial(FLOAT TimeSeconds);
	virtual void PostEditChange();
	virtual INT MaterialUSize();
	virtual INT MaterialVSize();
	virtual UBOOL RequiresSorting();
	virtual UBOOL IsTransparent()		{ return RequiresSorting(); }
	virtual BYTE RequiredUVStreams();
	virtual UBOOL RequiresNormal();
};

struct ENGINE_API FMaterialPassItem
{
	UMaterial*			Material;
	class UFinalBlend*	FinalBlend;
	UMaterial*			Opacity;
	BYTE				ShaderOutputBlending;
};

class ENGINE_API UMultiPassMaterial : public URenderedMaterial
{
	DECLARE_CLASS(UMultiPassMaterial,URenderedMaterial,0,Engine)

	TArrayNoInit<FMaterialPassItem>	MaterialPasses;

	virtual INT MaterialUSize();
	virtual INT MaterialVSize();
	virtual UBOOL RequiresSorting();
};

// Changes one other material.

class ENGINE_API UModifier : public UMaterial
{
	DECLARE_CLASS(UModifier,UMaterial,0,Engine)

	UMaterial*	Material;

	virtual void GetParts(TArray<UMaterial*>& Parts);
	virtual void PreSetMaterial(FLOAT TimeSeconds);
	virtual void PostEditChange();
	virtual INT MaterialUSize()			{ return Material ? Material->MaterialUSize() : 0; }
	virtual INT MaterialVSize()			{ return Material ? Material->MaterialVSize() : 0; }
	virtual UBOOL RequiresSorting()		{ return Material ? Material->RequiresSorting() : 0; }
	virtual UBOOL IsTransparent()		{ return Material ? Material->IsTransparent() : 0; }
	virtual UBOOL IsEmissive()			{ return Material ? Material->IsEmissive() : 0; }
	virtual BYTE RequiredUVStreams()	{ return Material ? Material->RequiredUVStreams() : 1; }
};

enum EColorInterpMode
{
	CIM_None,
	CIM_Cycle,
	CIM_ReverseAtEnd,
	CIM_RandomInRange,
	CIM_Once,
	CIM_MAX
};

class ENGINE_API UColorModifier : public UModifier
{
	DECLARE_CLASS(UColorModifier,UModifier,0,Engine)

	FColor		StartColor;
	FColor		EndColor;
	FLOAT		InterpolationTime;
	FLOAT		ElapsedTime;
	FLOAT		LastTime;
	FLOAT		InterpolateDir;
	BYTE		ColorInterpMode;		// EColorInterpMode
	FColor		Color GCC_PACK(4);
	BITFIELD	RenderTwoSided:1 GCC_PACK(4);
	BITFIELD	AlphaBlend:1;

	virtual void PreSetMaterial(FLOAT TimeSeconds);
};

enum EFrameBufferBlending
{
	FB_Overwrite,
	FB_Modulate,
	FB_AlphaBlend,
	FB_AlphaModulate_MightNotFogCorrectly,
	FB_Translucent,
	FB_Darken,
	FB_Brighten,
	FB_Invisible,
	FB_ShadowBlend,
	FB_MAX
};

class ENGINE_API UFinalBlend : public UModifier
{
	DECLARE_CLASS(UFinalBlend,UModifier,0,Engine)

	BITFIELD	ZWrite:1 GCC_PACK(4);
	BITFIELD	ZTest:1;
	BITFIELD	AlphaTest:1;
	BITFIELD	TwoSided:1;
	BITFIELD	ColorWriteEnable:1;
	BITFIELD	AlphaWriteEnable:1;
	BITFIELD	OverrideAlpha:1;
	BITFIELD	AlphaEnable:1;
	BYTE		AlphaRef GCC_PACK(4);
	BYTE		FrameBufferBlending;	// EFrameBufferBlending

	virtual UBOOL GetValidated()		{ return Material ? Material->GetValidated() : 1; }
	virtual void SetValidated(UBOOL InValidated);
	virtual UBOOL RequiresSorting();
	virtual UBOOL IsTransparent()		{ return RequiresSorting(); }
};

class ENGINE_API UOpacityModifier : public UModifier
{
	DECLARE_CLASS(UOpacityModifier,UModifier,0,Engine)
	NO_DEFAULT_CONSTRUCTOR(UOpacityModifier)

	UMaterial*	Opacity;
	BITFIELD	bOverrideTexModifier:1 GCC_PACK(4);
};

enum EMaterialSequenceTriggerActon
{
	MSTA_Ignore,
	MSTA_Reset,
	MSTA_Pause,
	MSTA_Stop,
	MSTA_MAX
};

enum EMaterialSequenceAction
{
	MSA_ShowMaterial,
	MSA_FadeToMaterial,
	MSA_MAX
};

struct ENGINE_API FMaterialSequenceItem
{
	UMaterial*	Material;
	FLOAT		Time;
	BYTE		Action;					// EMaterialSequenceAction
};

class ENGINE_API UMaterialSequence : public UModifier
{
	DECLARE_CLASS(UMaterialSequence,UModifier,0,Engine)

	TArrayNoInit<FMaterialSequenceItem>	SequenceItems;
	BYTE		TriggerAction;			// EMaterialSequenceTriggerActon
	BITFIELD	Loop:1 GCC_PACK(4);
	BITFIELD	Paused:1;
	FLOAT		CurrentTime GCC_PACK(4);
	FLOAT		LastTime;
	FLOAT		TotalTime;

	virtual void Serialize(FArchive& Ar);
	virtual void GetParts(TArray<UMaterial*>& Parts);
	virtual void PreSetMaterial(FLOAT TimeSeconds);
	virtual void PostEditChange();
};

class ENGINE_API UMaterialSwitch : public UModifier
{
	DECLARE_CLASS(UMaterialSwitch,UModifier,0,Engine)

	INT							Current;
	TArrayNoInit<UMaterial*>	Materials;

	virtual void GetParts(TArray<UMaterial*>& Parts);
	virtual void PostEditChange();
};

// Changes where on the texture a point of the surface lies.

enum ETexCoordCount
{
	TCN_2DCoords,
	TCN_3DCoords,
	TCN_4DCoords,
	TCN_MAX
};

enum ETexCoordSrc
{
	TCS_Stream0,
	TCS_Stream1,
	TCS_Stream2,
	TCS_Stream3,
	TCS_Stream4,
	TCS_Stream5,
	TCS_Stream6,
	TCS_Stream7,
	TCS_WorldCoords,
	TCS_CameraCoords,
	TCS_WorldEnvMapCoords,
	TCS_CameraEnvMapCoords,
	TCS_CameraEnvMapNormals,
	TCS_ProjectorCoords,
	TCS_CameraProjCoords,
	TCS_CameraToActorEnvMapNormals,
	TCS_NoChange,
	TCS_MAX
};

class ENGINE_API UTexModifier : public UModifier
{
	DECLARE_CLASS(UTexModifier,UModifier,0,Engine)

	BYTE		TexCoordSource;			// ETexCoordSrc
	BYTE		TexCoordCount;			// ETexCoordCount
	BITFIELD	TexCoordProjected:1 GCC_PACK(4);
#ifndef _WIN32
	BYTE		_RetailPadding[3];		// The variables of the next class start at a new word, as in the scripts.
#endif

	// NULL if the coordinates stay as they are.
	virtual FMatrix* GetMatrix(FLOAT TimeSeconds)	{ return NULL; }

	virtual UBOOL GetValidated()		{ return Material ? Material->GetValidated() : 1; }
	virtual void SetValidated(UBOOL InValidated);
	virtual BYTE RequiredUVStreams();
};

class ENGINE_API UTexCoordSource : public UTexModifier
{
	DECLARE_CLASS(UTexCoordSource,UTexModifier,0,Engine)

	INT		SourceChannel;

	virtual void PostEditChange();
};

enum ETexEnvMapType
{
	EM_WorldSpace,
	EM_CameraSpace,
	EM_SphereMap,
	EM_ProjectSpace,
	EM_SphereMapOld,
	EM_MAX
};

class ENGINE_API UTexEnvMap : public UTexModifier
{
	DECLARE_CLASS(UTexEnvMap,UTexModifier,0,Engine)

	BYTE	EnvMapType;					// ETexEnvMapType

	virtual FMatrix* GetMatrix(FLOAT TimeSeconds);
};

class ENGINE_API UTexMatrix : public UTexModifier
{
	DECLARE_CLASS(UTexMatrix,UTexModifier,0,Engine)

	FMatrix	Matrix;

	virtual FMatrix* GetMatrix(FLOAT TimeSeconds)	{ return &Matrix; }
};

enum ETexOscillationType
{
	OT_Pan,
	OT_Stretch,
	OT_StretchRepeat,
	OT_Jitter,
	OT_MAX
};

class ENGINE_API UTexOscillator : public UTexModifier
{
	DECLARE_CLASS(UTexOscillator,UTexModifier,0,Engine)

	FLOAT	UOscillationRate, VOscillationRate;
	FLOAT	UOscillationPhase, VOscillationPhase;
	FLOAT	UOscillationAmplitude, VOscillationAmplitude;
	BYTE	UOscillationType, VOscillationType;		// ETexOscillationType
	FLOAT	UOffset GCC_PACK(4), VOffset;
	FMatrix	M;
	FLOAT	LastSu, LastSv;
	FLOAT	CurrentUJitter, CurrentVJitter;

	virtual FMatrix* GetMatrix(FLOAT TimeSeconds);
	virtual void PostEditChange();
};

enum ERetriggerAction
{
	RTA_Reverse,
	RTA_Reset,
	RTA_Ignore,
	RTA_Retrigger,
	RTA_MAX
};

class ENGINE_API UTexOscillatorTriggered : public UTexOscillator
{
	DECLARE_CLASS(UTexOscillatorTriggered,UTexOscillator,0,Engine)

	BYTE		RetriggerAction;		// ERetriggerAction
	FLOAT		StopAfterPeriod GCC_PACK(4);
	FLOAT		TriggeredTime;
	BITFIELD	Reverse:1 GCC_PACK(4);
	BITFIELD	Triggered:1;

	virtual FMatrix* GetMatrix(FLOAT TimeSeconds);
};

class ENGINE_API UTexPanner : public UTexModifier
{
	DECLARE_CLASS(UTexPanner,UTexModifier,0,Engine)

	FRotator	PanDirection;
	FLOAT		PanRate;
	FMatrix		M;

	virtual FMatrix* GetMatrix(FLOAT TimeSeconds);
};

class ENGINE_API UTexPannerTriggered : public UTexPanner
{
	DECLARE_CLASS(UTexPannerTriggered,UTexPanner,0,Engine)

	BYTE		RetriggerAction;		// ERetriggerAction
	FLOAT		StopAfterPeriod GCC_PACK(4);
	FLOAT		TriggeredTime;
	BITFIELD	Reverse:1 GCC_PACK(4);
	BITFIELD	Triggered:1;

	virtual FMatrix* GetMatrix(FLOAT TimeSeconds);
};

enum ETexRotationType
{
	TR_FixedRotation,
	TR_ConstantlyRotating,
	TR_OscillatingRotation,
	TR_MAX
};

class ENGINE_API UTexRotator : public UTexModifier
{
	DECLARE_CLASS(UTexRotator,UTexModifier,0,Engine)

	FMatrix		M;
	BYTE		TexRotationType;		// ETexRotationType
	FRotator	Rotation GCC_PACK(4);
	BITFIELD	ConstantRotation:1 GCC_PACK(4);
	FLOAT		UOffset GCC_PACK(4), VOffset;
	FRotator	OscillationRate;
	FRotator	OscillationAmplitude;
	FRotator	OscillationPhase;

	virtual void PostLoad();
	virtual FMatrix* GetMatrix(FLOAT TimeSeconds);
};

class ENGINE_API UTexScaler : public UTexModifier
{
	DECLARE_CLASS(UTexScaler,UTexModifier,0,Engine)

	FMatrix	M;
	FLOAT	UScale, VScale;
	FLOAT	UOffset, VOffset;

	virtual FMatrix* GetMatrix(FLOAT TimeSeconds);
};

// Pictures that are made while the game runs.

struct UMovieMaterial_eventOnDonePlaying_Parms
{
};

class ENGINE_API UMovieMaterial : public UBitmapMaterial
{
	DECLARE_CLASS(UMovieMaterial,UBitmapMaterial,0,Engine)

	FStringNoInit	MovieFileName;
	INT				MovieDecoder;
	INT				RenderInterface;
	INT				InMemoryDecodingBlock;
	INT				ThreadSynch;
	INT				Thread;
	INT				InMemoryBlockSize;
	FLOAT			LastAdvanceTime;
	INT				LastD3DTexture;
	BITFIELD		bPlayLooping:1 GCC_PACK(4);
	BITFIELD		bEnableAudio:1;
	BITFIELD		bDecodeFromMemory:1;
	BITFIELD		bAdditive:1;
	BITFIELD		bManualFramerateSynch:1;
	BITFIELD		bUpdateWhenPaused:1;
	UMaterial*		Mask GCC_PACK(4);
	UMaterial*		LoadingFallback;
	BITFIELD		bNeedsFrameUpdate:1 GCC_PACK(4);
	BITFIELD		bHasError:1;
	BITFIELD		bReset:1;
	BITFIELD		bDoneBackgroundLoading:1;
	FScriptDelegate	__OnDonePlaying__Delegate GCC_PACK(4);

	DECLARE_FUNCTION(execStopStreaming);
	DECLARE_FUNCTION(execStartStreaming);
	DECLARE_FUNCTION(execDispose);
	void delegateOnDonePlaying()		{ ProcessDelegate(ENGINE_OnDonePlaying, &__OnDonePlaying__Delegate, NULL); }

	virtual FBaseTexture* GetRenderInterface();
	virtual void PreSetMaterial(FLOAT TimeSeconds);
	virtual void Destroy();
	void Dispose();
	UBOOL LoadInMemoryMovie();

	// The sound track plays beside the picture, one movie at a time.
	void StartSound();
	void StopSound();
};

class ENGINE_API UScriptedTexture : public UBitmapMaterial
{
	DECLARE_CLASS(UScriptedTexture,UBitmapMaterial,0,Engine)

	INT					RenderTarget;		// Index of the FRenderTarget.
	class UViewport*	RenderViewport;		// Only while the script draws.
	class AActor*		Client;
	INT					Revision;
	INT					OldRevision;

	DECLARE_FUNCTION(execDrawPortal);
	DECLARE_FUNCTION(execDrawTile);
	DECLARE_FUNCTION(execTextSize);
	DECLARE_FUNCTION(execDrawText);
	DECLARE_FUNCTION(execSetSize);

	virtual UBitmapMaterial* Get(FTime Time, UViewport* Viewport);
	virtual FBaseTexture* GetRenderInterface();
	virtual void Destroy();
	virtual void PostEditChange();
};

class ENGINE_API UShadowBitmapMaterial : public UBitmapMaterial
{
	DECLARE_CLASS(UShadowBitmapMaterial,UBitmapMaterial,0,Engine)

	INT					TextureInterfaces[3];
	class AActor*		ShadowActor;
	FVector				LightDirection;
	FLOAT				LightDistance;
	FLOAT				LightFOV;
	BITFIELD			Dirty:1 GCC_PACK(4);
	BITFIELD			Invalid:1;
	BITFIELD			bBlobShadow:1;
	FLOAT				CullDistance GCC_PACK(4);
	BYTE				ShadowDarkness;
	INT					UScaledSize GCC_PACK(4), VScaledSize;
	UBitmapMaterial*	BlobShadow;

	virtual UBitmapMaterial* Get(FTime Time, UViewport* Viewport);
	virtual FBaseTexture* GetRenderInterface();
	virtual void Destroy();
};

// One color.

class ENGINE_API UConstantMaterial : public URenderedMaterial
{
	DECLARE_CLASS(UConstantMaterial,URenderedMaterial,0,Engine)

	virtual FColor GetColor(FLOAT TimeSeconds)	{ return FColor(0, 0, 0, 0); }
};

class ENGINE_API UConstantColor : public UConstantMaterial
{
	DECLARE_CLASS(UConstantColor,UConstantMaterial,0,Engine)

	FColor	Color;

	virtual FColor GetColor(FLOAT TimeSeconds)	{ return Color; }
};

enum EColorFadeType
{
	FC_Linear,
	FC_Sinusoidal,
	FC_MAX
};

class ENGINE_API UFadeColor : public UConstantMaterial
{
	DECLARE_CLASS(UFadeColor,UConstantMaterial,0,Engine)

	FColor	Color1, Color2;
	FLOAT	FadePeriod;
	FLOAT	FadePhase;
	BYTE	ColorFadeType;				// EColorFadeType

	virtual FColor GetColor(FLOAT TimeSeconds);
};

class ENGINE_API UVertexColor : public URenderedMaterial
{
	DECLARE_CLASS(UVertexColor,URenderedMaterial,0,Engine)
	NO_DEFAULT_CONSTRUCTOR(UVertexColor)
};

// Filled by the parts of the engine that draw with them.

// A picture that is thrown on the particles.
struct FParticleProjectorInfo
{
	UBitmapMaterial*	BitmapMaterial;
	FMatrix				Matrix;
	UBOOL				Projected;
	INT					BlendMode;
};

class ENGINE_API UParticleMaterial : public URenderedMaterial
{
	DECLARE_CLASS(UParticleMaterial,URenderedMaterial,0|CLASS_Transient,Engine)
	NO_DEFAULT_CONSTRUCTOR(UParticleMaterial)

	INT						ParticleBlending;
	INT						BlendBetweenSubdivisions;
	INT						RenderTwoSided;
	INT						UseTFactor;
	UMaterial*				BitmapMaterial;
	INT						AlphaTest;
	INT						AlphaRef;
	INT						ZTest;
	INT						ZWrite;
	INT						Wireframe;
	BITFIELD				AcceptsProjectors:1 GCC_PACK(4);
	INT						NumProjectors GCC_PACK(4);
	FParticleProjectorInfo	Projectors[8];
};

class ENGINE_API UProjectorMaterial : public URenderedMaterial
{
	DECLARE_CLASS(UProjectorMaterial,URenderedMaterial,0,Engine)
	NO_DEFAULT_CONSTRUCTOR(UProjectorMaterial)

	UBitmapMaterial*	Gradient;
	UMaterial*			Projected;
	UMaterial*			BaseMaterial;
	BYTE				BaseMaterialBlending;
	BYTE				FrameBufferBlending;
	FMatrix				Matrix GCC_PACK(4);
	FMatrix				GradientMatrix;
	BITFIELD			bProjected:1 GCC_PACK(4);
	BITFIELD			bProjectOnUnlit:1;
	BITFIELD			bGradient:1;
	BITFIELD			bProjectOnAlpha:1;
	BITFIELD			bProjectOnBackfaces:1;
	BITFIELD			bStaticProjector:1;
	BITFIELD			bTwoSided:1;
};

class ENGINE_API UProjectorMultiMaterial : public URenderedMaterial
{
	DECLARE_CLASS(UProjectorMultiMaterial,URenderedMaterial,0,Engine)

	TArrayNoInit<FProjectorRenderInfoPtr>	RenderEntries;
	UMaterial*		BaseMaterial;
	BYTE			FrameBufferBlending;
	BITFIELD		bFrustumClipPixels:1 GCC_PACK(4);
	UTexture*		DefaultOpacity GCC_PACK(4);
};

struct ENGINE_API FTerrainMaterialLayer
{
	UMaterial*			Texture;
	UBitmapMaterial*	AlphaWeight;
	FMatrix				TextureMatrix;
};

class ENGINE_API UTerrainMaterial : public URenderedMaterial
{
	DECLARE_CLASS(UTerrainMaterial,URenderedMaterial,0,Engine)
	NO_DEFAULT_CONSTRUCTOR(UTerrainMaterial)

	TArrayNoInit<FTerrainMaterialLayer>	Layers;
	BYTE			RenderMethod;
	BITFIELD		FirstPass:1 GCC_PACK(4);
};

// Drawn by a pixel shader of their own.

enum EPixelShader
{
	PS_None,
	PS_Terrain3Layer, PS_Terrain4Layer,
	PS_Blur, PS_DepthOfField, PS_Mask, PS_MotionBlur, PS_Refraction, PS_BloomSelect, PS_EmissiveSelect, PS_EmissiveSelectBlur,
	PS_LuminanceTexIndex, PS_UseTexIndex,
	PS_Distortion, PS_ModulatedDistortion, PS_AdditiveDistortion, PS_SubtractiveDistortion, PS_DistortionAccum,
	PS_SkinShader, PS_SkinShaderSpecLight,
	PS_TeamSkinShader, PS_TeamSkinShaderSpecLight, PS_TeamSkinShaderSpecLightAlpha,
	PS_SkinShaderOpacity, PS_SkinShaderSpecLightOpacity,
	PS_TeamSkinShaderOpacity, PS_TeamSkinShaderSpecLightOpacity,
	PS_TeamShader, PS_TeamShaderSpecLight, PS_TeamShaderNoSpec, PS_TeamBSPShader,

	// Two pictures: no mask, the first or the second one as the mask; added, multiplied or blended; the shine without and
	// with light (NSL, SL); with a mask for the shine (SM).
	PS_DualDiffuse_NM_Add_NSL, PS_DualDiffuse_NM_Add_SL,
	PS_DualDiffuse_NM_Mod_NSL, PS_DualDiffuse_NM_Mod_SL,
	PS_DualDiffuse_M1_Add_NSL, PS_DualDiffuse_M1_Add_SL,
	PS_DualDiffuse_M1_Mod_NSL, PS_DualDiffuse_M1_Mod_SL,
	PS_DualDiffuse_M1_Blend_NSL, PS_DualDiffuse_M1_Blend_SL,
	PS_DualDiffuse_M2_Add_NSL, PS_DualDiffuse_M2_Add_SL,
	PS_DualDiffuse_M2_Mod_NSL, PS_DualDiffuse_M2_Mod_SL,
	PS_DualDiffuse_M2_Blend_NSL, PS_DualDiffuse_M2_Blend_SL,
	PS_DualDiffuse_NM_Add_NSL_SM, PS_DualDiffuse_NM_Add_SL_SM,
	PS_DualDiffuse_NM_Mod_NSL_SM, PS_DualDiffuse_NM_Mod_SL_SM,
	PS_DualDiffuse_M1_Add_NSL_SM, PS_DualDiffuse_M1_Add_SL_SM,
	PS_DualDiffuse_M1_Mod_NSL_SM, PS_DualDiffuse_M1_Mod_SL_SM,
	PS_DualDiffuse_M1_Blend_NSL_SM, PS_DualDiffuse_M1_Blend_SL_SM,
	PS_DualDiffuse_M2_Add_NSL_SM, PS_DualDiffuse_M2_Add_SL_SM,
	PS_DualDiffuse_M2_Mod_NSL_SM, PS_DualDiffuse_M2_Mod_SL_SM,
	PS_DualDiffuse_M2_Blend_NSL_SM, PS_DualDiffuse_M2_Blend_SL_SM,

	PS_DiffuseOpacitySpecularMask, PS_DiffuseOpacitySpecularMaskSpecLight,
	PS_DiffuseOpacitySpecularMask2, PS_DiffuseOpacitySpecularMaskSpecLight2,
	PS_ShenuSkin,
	PS_EmissiveSkinShader, PS_EmissiveSkinShaderSpecLight, PS_EmissiveSkinShaderSpecLightAlpha,
	PS_EmissiveShaderDiffuseOnly, PS_EmissiveShaderSpec, PS_EmissiveShaderSpecLight,
	PS_EmissiveSpecular, PS_EmissiveConstColor,
	PS_Projector_Add_1, PS_Projector_Add_2, PS_Projector_Add_3,
	PS_Projector_AlphaBlend_1, PS_Projector_AlphaBlend_2, PS_Projector_AlphaBlend_3,
	PS_Projector_Modulate_1, PS_Projector_Modulate_2, PS_Projector_Modulate_3,
	PS_Projector_Add_Clip, PS_Projector_AlphaBlend_Clip, PS_Projector_Modulate_Clip,
	PS_MaskedLuminance, PS_ShadowBlur, PS_UseTexIndexMasked,
	PS_PlayerCam, PS_PlayerCamNoise, PS_PlayerCamTwoNoise,
	PS_DiffuseOpacity,
	PS_ColorRemap, PS_ColorRemapMasked, PS_DepthSwizzleColor, PS_ColorRemapGrayScale,
	PS_MAX
};

class ENGINE_API UPixelShaderMaterial : public URenderedMaterial
{
	DECLARE_CLASS(UPixelShaderMaterial,URenderedMaterial,0,Engine)

	UMaterial*	TextureStage0;
	UMaterial*	TextureStage1;
	UMaterial*	TextureStage2;
	UMaterial*	TextureStage3;
	BYTE		PixelShaderType;		// EPixelShader
	INT			VertexShaderType GCC_PACK(4);
	INT			USize, VSize;

	// Chooses the shader and its textures.
	virtual void PreRender(FRenderInterface* RI)	{}

	virtual UBOOL IsXboxOnly()			{ return 1; }
	virtual INT MaterialUSize()			{ return USize; }
	virtual INT MaterialVSize()			{ return VSize; }
};

enum EBBEffect
{
	BBE_Luminance,
	BBE_MAX
};

class ENGINE_API UPSBackBufferEffect : public UPixelShaderMaterial
{
	DECLARE_CLASS(UPSBackBufferEffect,UPixelShaderMaterial,0,Engine)

	UMaterial*	Mask;
	BYTE		BackBufferEffect;		// EBBEffect
	BITFIELD	bIsTwoSided:1 GCC_PACK(4);

	virtual void PreRender(FRenderInterface* RI);
	virtual UBOOL IsXboxOnly()			{ return 0; }
	virtual UBOOL IsTransparent()		{ return Mask != NULL; }
	virtual UBOOL RequiresSorting()		{ return Mask != NULL; }
};

enum EBaseMaskOp
{
	BMO_None,
	BMO_Mask1,
	BMO_Mask2,
	BMO_MAX
};

enum EBaseBlendOp
{
	BBO_Add,
	BBO_Modulate,
	BBO_Blend,
	BBO_MAX
};

class ENGINE_API UPSBaseShader : public UPixelShaderMaterial
{
	DECLARE_CLASS(UPSBaseShader,UPixelShaderMaterial,0,Engine)

	UMaterial*	Diffuse;
	UMaterial*	Specular;
	BITFIELD	bUseLightingForSpecular:1 GCC_PACK(4);
	BITFIELD	bIsTwoSided:1;
	BITFIELD	bRebuild:1;

	virtual void PostLoad();
	virtual void PostEditChange()		{ bRebuild = 1; }
	virtual UBOOL IsXboxOnly()			{ return 0; }
	virtual INT MaterialUSize()			{ return Diffuse ? Diffuse->MaterialUSize() : 0; }
	virtual INT MaterialVSize()			{ return Diffuse ? Diffuse->MaterialVSize() : 0; }
	virtual UBOOL IsTransparent()		{ return Diffuse ? Diffuse->IsTransparent() : 0; }
	virtual UBOOL RequiresSorting()		{ return IsTransparent(); }
};

class ENGINE_API UPSDiffuseOpacitySpecularMask : public UPSBaseShader
{
	DECLARE_CLASS(UPSDiffuseOpacitySpecularMask,UPSBaseShader,0,Engine)

	UMaterial*	SpecMask;

	virtual void PreRender(FRenderInterface* RI);
	virtual UBOOL IsTransparent()		{ return 1; }
};

class ENGINE_API UPSShenuSkin : public UPSDiffuseOpacitySpecularMask
{
	DECLARE_CLASS(UPSShenuSkin,UPSDiffuseOpacitySpecularMask,0,Engine)

	UMaterial*	SelfIlluminationMask;

	virtual void PreRender(FRenderInterface* RI);
};

class ENGINE_API UPSDualDiffuse : public UPSBaseShader
{
	DECLARE_CLASS(UPSDualDiffuse,UPSBaseShader,0,Engine)

	UMaterial*	Diffuse2;
	UMaterial*	SpecularMask;
	BYTE		BlendMode;				// EBaseBlendOp
	BYTE		MaskMode;				// EBaseMaskOp

	virtual void PreRender(FRenderInterface* RI);
	virtual UBOOL IsTransparent();
};

class ENGINE_API UPSTeamShader : public UPSBaseShader
{
	DECLARE_CLASS(UPSTeamShader,UPSBaseShader,0,Engine)

	UMaterial*	SpecularMask;
	UMaterial*	TeamMask;
	FColor		Color;
	BITFIELD	bIsUsedForBSP:1 GCC_PACK(4);
	BITFIELD	bIsTranslucent:1;

	virtual void PreRender(FRenderInterface* RI);
	virtual UBOOL IsTransparent()		{ return bIsTranslucent || Super::IsTransparent(); }
};

class ENGINE_API UPSBloomSelectMaterial : public UPixelShaderMaterial
{
	DECLARE_CLASS(UPSBloomSelectMaterial,UPixelShaderMaterial,0,Engine)

	UTexMatrix*	SourceMaterial;
	FLOAT		FalloffRate;
	FLOAT		LuminosityThreshold;

	virtual void PreRender(FRenderInterface* RI);
};

enum EBlurBlendMode
{
	BLUR_NORMAL,
	BLUR_ADD,
	BLUR_EMISSIVE,
	BLUR_SHADOW,
	BLUR_MAX
};

struct ENGINE_API FColorFloat
{
	FLOAT	R, G, B, A;
};

class ENGINE_API UPSBlurMaterial : public UPixelShaderMaterial
{
	DECLARE_CLASS(UPSBlurMaterial,UPixelShaderMaterial,0,Engine)

	UMaterial*		BlurSourceMaterial;
	UTexModifier*	BlurSourceOffset0;
	UTexModifier*	BlurSourceOffset1;
	UTexModifier*	BlurSourceOffset2;
	UTexModifier*	BlurSourceOffset3;
	FColorFloat		Weights[4];
	BYTE			BlurBlendMode;		// EBlurBlendMode

	virtual void PreRender(FRenderInterface* RI);
	virtual UBOOL IsXboxOnly()			{ return 0; }
	virtual INT MaterialUSize()			{ return BlurSourceMaterial ? BlurSourceMaterial->MaterialUSize() : USize; }
	virtual INT MaterialVSize()			{ return BlurSourceMaterial ? BlurSourceMaterial->MaterialVSize() : VSize; }
};

class ENGINE_API UPSColorRemapMaterial : public UPixelShaderMaterial
{
	DECLARE_CLASS(UPSColorRemapMaterial,UPixelShaderMaterial,0,Engine)

	UMaterial*	RemapTexture;
	UMaterial*	Mask;
	FLOAT		BlendAmount;
	BITFIELD	bUseBlurredCopy:1 GCC_PACK(4);
	BITFIELD	bUseZ:1;
	BITFIELD	bSetBackbufferManually:1;
	BITFIELD	bGrayScaleOnly:1;

	virtual void PreRender(FRenderInterface* RI);
};

class ENGINE_API UPSDepthOfFieldMaterial : public UPixelShaderMaterial
{
	DECLARE_CLASS(UPSDepthOfFieldMaterial,UPixelShaderMaterial,0,Engine)

	FVector		FocusWorldNear;
	FVector		FocusWorldFar;
	FLOAT		FocusNear;
	FLOAT		FocusFar;
	UMaterial*	BlurMaterial;
	UMaterial*	DepthBufferMaterial;
	UTexture*	DynamicRampLookup;
	UMaterial*	BlurMoreMaterial;
	BITFIELD	bUpdateRampLookup:1 GCC_PACK(4);
	BYTE		AlphaRef GCC_PACK(4);

	UPSDepthOfFieldMaterial();
	virtual void PreRender(FRenderInterface* RI);
	virtual void Destroy();
};

class ENGINE_API UPSDiffuseOpacity : public UPixelShaderMaterial
{
	DECLARE_CLASS(UPSDiffuseOpacity,UPixelShaderMaterial,0,Engine)

	UMaterial*	Diffuse;
	UMaterial*	Opacity;
	BITFIELD	bIsTwoSided:1 GCC_PACK(4);

	virtual void PreRender(FRenderInterface* RI);
	virtual UBOOL IsXboxOnly()			{ return 0; }
	virtual UBOOL IsTransparent()		{ return 1; }
};

class ENGINE_API UPSDistortionBaseMaterial : public UPixelShaderMaterial
{
	DECLARE_CLASS(UPSDistortionBaseMaterial,UPixelShaderMaterial,0,Engine)

	UMaterial*	DistortionMaterial;
	FLOAT		DistortionAmount;
	UTexMatrix*	BackBufferMaterial;
	UTexMatrix*	BackBufferMaterial2;
	BITFIELD	bTwoSided:1 GCC_PACK(4);

	virtual void PreRender(FRenderInterface* RI);
	virtual UBOOL RequiresSorting()		{ return 1; }
	virtual INT MaterialUSize()			{ return DistortionMaterial ? DistortionMaterial->MaterialUSize() : USize; }
	virtual INT MaterialVSize()			{ return DistortionMaterial ? DistortionMaterial->MaterialVSize() : VSize; }
};

class ENGINE_API UPSDistortionMaterial : public UPSDistortionBaseMaterial
{
	DECLARE_CLASS(UPSDistortionMaterial,UPSDistortionBaseMaterial,0,Engine)

	UMaterial*	Mask;

	virtual void PreRender(FRenderInterface* RI);
};

enum EDistortionBlendMode
{
	DIST_Add,
	DIST_Modulate,
	DIST_Subtract,
	DIST_MAX
};

class ENGINE_API UPSBlendedDistortionMaterial : public UPSDistortionBaseMaterial
{
	DECLARE_CLASS(UPSBlendedDistortionMaterial,UPSDistortionBaseMaterial,0,Engine)

	UMaterial*	Diffuse;
	FColor		ConstantColor;
	BYTE		DiffuseBlendMode;		// EDistortionBlendMode

	virtual void PreRender(FRenderInterface* RI);
};

class ENGINE_API UPSAdditiveDistortion : public UPSBlendedDistortionMaterial
{
	DECLARE_CLASS(UPSAdditiveDistortion,UPSBlendedDistortionMaterial,0,Engine)
	NO_DEFAULT_CONSTRUCTOR(UPSAdditiveDistortion)
};

class ENGINE_API UPSModulatedDistortionMaterial : public UPSBlendedDistortionMaterial
{
	DECLARE_CLASS(UPSModulatedDistortionMaterial,UPSBlendedDistortionMaterial,0,Engine)
	NO_DEFAULT_CONSTRUCTOR(UPSModulatedDistortionMaterial)
};

class ENGINE_API UPSSubtractiveDistortion : public UPSBlendedDistortionMaterial
{
	DECLARE_CLASS(UPSSubtractiveDistortion,UPSBlendedDistortionMaterial,0,Engine)
	NO_DEFAULT_CONSTRUCTOR(UPSSubtractiveDistortion)
};

class ENGINE_API UPSEmissiveConstColor : public UPixelShaderMaterial
{
	DECLARE_CLASS(UPSEmissiveConstColor,UPixelShaderMaterial,0,Engine)

	FColor	Color;

	virtual UBOOL IsXboxOnly()			{ return 0; }
	virtual UBOOL IsEmissive()			{ return 1; }
};

enum EEmissiveBlendMode
{
	EBM_Normal,
	EBM_Additive,
	EBM_Subtractive,
	EBM_Modulate,
	EBM_MAX
};

class ENGINE_API UPSEmissiveShader : public UPixelShaderMaterial
{
	DECLARE_CLASS(UPSEmissiveShader,UPixelShaderMaterial,0,Engine)

	UMaterial*	Diffuse;
	UMaterial*	Specular;
	UMaterial*	SpecularMask;
	UMaterial*	EmissiveMask;
	BITFIELD	bUseLightingForSpecular:1 GCC_PACK(4);
	BITFIELD	bIsTwoSided:1;
	BITFIELD	bIsTranslucent:1;
	FColor		EmissiveColor GCC_PACK(4);
	BYTE		EmissiveBlendMode;		// EEmissiveBlendMode

	virtual void PreRender(FRenderInterface* RI);
	virtual UBOOL IsXboxOnly()			{ return 0; }
	virtual UBOOL IsEmissive()			{ return 1; }
	virtual INT MaterialUSize()			{ return Diffuse ? Diffuse->MaterialUSize() : 0; }
	virtual INT MaterialVSize()			{ return Diffuse ? Diffuse->MaterialVSize() : 0; }
	virtual UBOOL IsTransparent()		{ return bIsTranslucent; }
	virtual UBOOL RequiresSorting()		{ return bIsTranslucent || Diffuse && Diffuse->RequiresSorting(); }
};

class ENGINE_API UPSEmissiveSpecular : public UPSEmissiveShader
{
	DECLARE_CLASS(UPSEmissiveSpecular,UPSEmissiveShader,0,Engine)

	virtual void PreRender(FRenderInterface* RI);
};

class ENGINE_API UPSLuminanceTexIndexMaterial : public UPixelShaderMaterial
{
	DECLARE_CLASS(UPSLuminanceTexIndexMaterial,UPixelShaderMaterial,0,Engine)

	virtual UBOOL IsXboxOnly()			{ return 0; }
};

class ENGINE_API UPSMotionBlurMaterial : public UPixelShaderMaterial
{
	DECLARE_CLASS(UPSMotionBlurMaterial,UPixelShaderMaterial,0,Engine)

	UTexModifier*	BackBufferModifier;
	UMaterial*		SourceMask;
	UMaterial*		FinalMask;
	FLOAT			FalloffRate;

	virtual void PreRender(FRenderInterface* RI);
};

class ENGINE_API UPSPlayerCamMaterial : public UPixelShaderMaterial
{
	DECLARE_CLASS(UPSPlayerCamMaterial,UPixelShaderMaterial,0,Engine)

	BITFIELD	bUseHOM:1 GCC_PACK(4);
	BITFIELD	bIsTwoSided:1;
	UMaterial*	Noise1 GCC_PACK(4);
	UMaterial*	Noise2;
	UMaterial*	NoiseMask;

	virtual void PreRender(FRenderInterface* RI);
	virtual UBOOL IsXboxOnly()			{ return 0; }
};

class ENGINE_API UPSRefractionMaterial : public UPixelShaderMaterial
{
	DECLARE_CLASS(UPSRefractionMaterial,UPixelShaderMaterial,0,Engine)

	FLOAT		IndexOfRefraction;
	UTexMatrix*	BackBufferMaterial;
	FMatrix		MatTextureSpace;

	UPSRefractionMaterial();
	virtual void PreRender(FRenderInterface* RI);
	virtual void Destroy();
};

class ENGINE_API UPSSkinShader : public UPixelShaderMaterial
{
	DECLARE_CLASS(UPSSkinShader,UPixelShaderMaterial,0,Engine)

	UMaterial*	Diffuse;
	UMaterial*	Specular;
	UMaterial*	RimLight;
	BITFIELD	bUseLightingForSpecular:1 GCC_PACK(4);
	BITFIELD	bIsTwoSided:1;
	FColor		Color GCC_PACK(4);
	BYTE		BaseShaderType;			// EPixelShader

	virtual void PreRender(FRenderInterface* RI);
	virtual UBOOL IsXboxOnly()			{ return 0; }
	virtual INT MaterialUSize()			{ return Diffuse ? Diffuse->MaterialUSize() : 0; }
	virtual INT MaterialVSize()			{ return Diffuse ? Diffuse->MaterialVSize() : 0; }
};

class ENGINE_API UPSEmissiveSkinShader : public UPSSkinShader
{
	DECLARE_CLASS(UPSEmissiveSkinShader,UPSSkinShader,0,Engine)

	UMaterial*	EmissiveMask;

	virtual void PreRender(FRenderInterface* RI);
	virtual UBOOL IsXboxOnly()			{ return 1; }
	virtual UBOOL IsEmissive()			{ return 1; }
};

class ENGINE_API UPSSkinShaderOpacity : public UPSSkinShader
{
	DECLARE_CLASS(UPSSkinShaderOpacity,UPSSkinShader,0,Engine)

	UMaterial*	Opacity;

	virtual void PreRender(FRenderInterface* RI);
	virtual UBOOL IsTransparent()		{ return 1; }
};

class ENGINE_API UPSTeamSkinShaderOpacity : public UPSSkinShaderOpacity
{
	DECLARE_CLASS(UPSTeamSkinShaderOpacity,UPSSkinShaderOpacity,0,Engine)

	UMaterial*	TeamMask;
	UMaterial*	SpecularMask;

	virtual void PostLoad();
	virtual void PreRender(FRenderInterface* RI);
};

class ENGINE_API UPSTeamSkinShader : public UPSSkinShader
{
	DECLARE_CLASS(UPSTeamSkinShader,UPSSkinShader,0,Engine)

	UMaterial*	TeamMask;
	UMaterial*	SpecularMask;

	virtual void PostLoad();
	virtual void PreRender(FRenderInterface* RI);
	virtual UBOOL IsXboxOnly()			{ return 1; }
	virtual UBOOL IsEmissive()			{ return 1; }
};

class ENGINE_API UPSUseTexIndexMaterial : public UPixelShaderMaterial
{
	DECLARE_CLASS(UPSUseTexIndexMaterial,UPixelShaderMaterial,0,Engine)

	UMaterial*	Mask;
	UMaterial*	RemapTexture;

	virtual void PreRender(FRenderInterface* RI);
};

// The shader lists of the Xbox. Only their variables are left, for the packages that have them.

struct ENGINE_API FVertexShader
{
	INT					VSEnumHigh, VSEnumLow;
	TArrayNoInit<BYTE>	VSByteCode;
};

class ENGINE_API UVertexShaderCache : public UObject
{
	DECLARE_CLASS(UVertexShaderCache,UObject,0,Engine)

	TArrayNoInit<FVertexShader>	VertexShaders;
};

class ENGINE_API UVertexShaderConfigs : public UObject
{
	DECLARE_CLASS(UVertexShaderConfigs,UObject,0|CLASS_Config,Engine)

	TArrayNoInit<FString>	VertexShaderEnums;
};

class ENGINE_API UUserVertexShaderConfigs : public UVertexShaderConfigs
{
	DECLARE_CLASS(UUserVertexShaderConfigs,UVertexShaderConfigs,0|CLASS_Config,Engine)
	NO_DEFAULT_CONSTRUCTOR(UUserVertexShaderConfigs)
};
