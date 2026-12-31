// The materials of the Xbox with pixel shaders of their own: which shader draws them and what its textures are.
#include "Engine.h"

IMPLEMENT_CLASS(UPixelShaderMaterial);
IMPLEMENT_CLASS(UPSAdditiveDistortion);
IMPLEMENT_CLASS(UPSBackBufferEffect);
IMPLEMENT_CLASS(UPSBaseShader);
IMPLEMENT_CLASS(UPSBlendedDistortionMaterial);
IMPLEMENT_CLASS(UPSBloomSelectMaterial);
IMPLEMENT_CLASS(UPSBlurMaterial);
IMPLEMENT_CLASS(UPSColorRemapMaterial);
IMPLEMENT_CLASS(UPSDepthOfFieldMaterial);
IMPLEMENT_CLASS(UPSDiffuseOpacity);
IMPLEMENT_CLASS(UPSDiffuseOpacitySpecularMask);
IMPLEMENT_CLASS(UPSDistortionBaseMaterial);
IMPLEMENT_CLASS(UPSDistortionMaterial);
IMPLEMENT_CLASS(UPSDualDiffuse);
IMPLEMENT_CLASS(UPSEmissiveConstColor);
IMPLEMENT_CLASS(UPSEmissiveShader);
IMPLEMENT_CLASS(UPSEmissiveSkinShader);
IMPLEMENT_CLASS(UPSEmissiveSpecular);
IMPLEMENT_CLASS(UPSLuminanceTexIndexMaterial);
IMPLEMENT_CLASS(UPSModulatedDistortionMaterial);
IMPLEMENT_CLASS(UPSMotionBlurMaterial);
IMPLEMENT_CLASS(UPSPlayerCamMaterial);
IMPLEMENT_CLASS(UPSRefractionMaterial);
IMPLEMENT_CLASS(UPSShenuSkin);
IMPLEMENT_CLASS(UPSSkinShader);
IMPLEMENT_CLASS(UPSSkinShaderOpacity);
IMPLEMENT_CLASS(UPSSubtractiveDistortion);
IMPLEMENT_CLASS(UPSTeamShader);
IMPLEMENT_CLASS(UPSTeamSkinShader);
IMPLEMENT_CLASS(UPSTeamSkinShaderOpacity);
IMPLEMENT_CLASS(UPSUseTexIndexMaterial);

namespace
{

// The stages without a new texture keep what they have: some are filled by the renderer.
void SetStages(UPixelShaderMaterial* To, UMaterial* First, UMaterial* Second)
{
	To->TextureStage0 = First;
	To->TextureStage1 = Second;
}

void SetStages(UPixelShaderMaterial* To, UMaterial* First, UMaterial* Second, UMaterial* Third)
{
	SetStages(To, First, Second);
	To->TextureStage2 = Third;
}

void SetStages(UPixelShaderMaterial* To, UMaterial* First, UMaterial* Second, UMaterial* Third, UMaterial* Fourth)
{
	SetStages(To, First, Second, Third);
	To->TextureStage3 = Fourth;
}

// Older packages keep the mask for the shine under another name.
void MoveMask(UMaterial*& From, UMaterial*& To)
{
	if (From)
		To = From;
	From = NULL;
}

}

/*-----------------------------------------------------------------------------
	Surfaces.
-----------------------------------------------------------------------------*/

void UPSBaseShader::PostLoad()
{
	Super::PostLoad();
	bRebuild = 1;
}

UBOOL UPSDualDiffuse::IsTransparent()
{
	UMaterial* Picture = Diffuse ? Diffuse : Diffuse2;
	return Picture && Picture->IsTransparent();
}

void UPSDualDiffuse::PreRender(FRenderInterface* RI)
{
	if (!bRebuild)
		return;
	bRebuild = 0;
	SetStages(this, Diffuse, Diffuse2, Specular, SpecularMask);

	// By mask, then by blending. Without a mask there is nothing to blend with.
	static const BYTE Shaders[][3] =
	{
		{PS_DualDiffuse_NM_Add_NSL, PS_DualDiffuse_NM_Mod_NSL, PS_DualDiffuse_NM_Mod_NSL},
		{PS_DualDiffuse_M1_Add_NSL, PS_DualDiffuse_M1_Mod_NSL, PS_DualDiffuse_M1_Blend_NSL},
		{PS_DualDiffuse_M2_Add_NSL, PS_DualDiffuse_M2_Mod_NSL, PS_DualDiffuse_M2_Blend_NSL},
	};
	if (MaskMode < BMO_MAX)
	{
		PixelShaderType = Shaders[MaskMode][Min<INT>(BlendMode, BBO_Blend)];
		if (SpecularMask)
			PixelShaderType += PS_DualDiffuse_NM_Add_NSL_SM - PS_DualDiffuse_NM_Add_NSL;
	}
	// Each shader with light on the shine comes right after the one without.
	PixelShaderType += bUseLightingForSpecular;
}

void UPSDiffuseOpacitySpecularMask::PreRender(FRenderInterface* RI)
{
	SetStages(this, Diffuse, Specular, SpecMask);
	PixelShaderType = (SpecMask ? PS_DiffuseOpacitySpecularMask2 : PS_DiffuseOpacitySpecularMask) + bUseLightingForSpecular;
}

void UPSShenuSkin::PreRender(FRenderInterface* RI)
{
	SetStages(this, Diffuse, Specular, SelfIlluminationMask);
}

void UPSTeamShader::PreRender(FRenderInterface* RI)
{
	if (bIsUsedForBSP)
	{
		// The renderer puts the light map into the third stage. Nothing is left for the shine.
		Specular = SpecularMask = NULL;
		SetStages(this, Diffuse, TeamMask, NULL, NULL);
		PixelShaderType = PS_TeamBSPShader;
	}
	else if (Specular)
	{
		SetStages(this, Diffuse, Specular, SpecularMask, TeamMask);
		PixelShaderType = PS_TeamShader + bUseLightingForSpecular;
	}
	else
	{
		SetStages(this, Diffuse, TeamMask);
		PixelShaderType = PS_TeamShaderNoSpec;
	}
}

void UPSEmissiveShader::PreRender(FRenderInterface* RI)
{
	SetStages(this, Diffuse, Specular, SpecularMask, EmissiveMask);
	PixelShaderType = Specular ? PS_EmissiveShaderSpec + bUseLightingForSpecular : PS_EmissiveShaderDiffuseOnly;
}

void UPSEmissiveSpecular::PreRender(FRenderInterface* RI)
{
	SetStages(this, Diffuse, Specular, EmissiveMask);
}

void UPSDiffuseOpacity::PreRender(FRenderInterface* RI)
{
	SetStages(this, Diffuse, Opacity);
}

/*-----------------------------------------------------------------------------
	Skins.
-----------------------------------------------------------------------------*/

void UPSSkinShader::PreRender(FRenderInterface* RI)
{
	SetStages(this, Diffuse, Specular, RimLight);
}

void UPSEmissiveSkinShader::PreRender(FRenderInterface* RI)
{
	SetStages(this, Diffuse, Specular, RimLight, EmissiveMask);
	if (bUseLightingForSpecular)
		PixelShaderType = PS_EmissiveSkinShaderSpecLight;
}

void UPSSkinShaderOpacity::PreRender(FRenderInterface* RI)
{
	SetStages(this, Diffuse, Specular, Opacity, RimLight);
}

void UPSTeamSkinShader::PostLoad()
{
	Super::PostLoad();
	MoveMask(TeamMask, SpecularMask);
}

void UPSTeamSkinShader::PreRender(FRenderInterface* RI)
{
	SetStages(this, Diffuse, Specular, RimLight, SpecularMask);
}

void UPSTeamSkinShaderOpacity::PostLoad()
{
	Super::PostLoad();
	MoveMask(TeamMask, SpecularMask);
}

void UPSTeamSkinShaderOpacity::PreRender(FRenderInterface* RI)
{
	SetStages(this, Diffuse, Specular, Opacity, SpecularMask);
}

/*-----------------------------------------------------------------------------
	Effects with the picture that is on the screen.
-----------------------------------------------------------------------------*/

void UPSBackBufferEffect::PreRender(FRenderInterface* RI)
{
	SetStages(this, DefaultMaterial, Mask);
	PixelShaderType = Mask ? PS_MaskedLuminance : PS_LuminanceTexIndex;
}

void UPSPlayerCamMaterial::PreRender(FRenderInterface* RI)
{
	TextureStage0 = DefaultMaterial;
}

void UPSUseTexIndexMaterial::PreRender(FRenderInterface* RI)
{
	if (Mask)
	{
		TextureStage1 = Mask;
		TextureStage2 = RemapTexture;
		PixelShaderType = PS_UseTexIndexMasked;
	}
	else
		TextureStage1 = RemapTexture;
}

void UPSColorRemapMaterial::PreRender(FRenderInterface* RI)
{
	TextureStage0 = DefaultMaterial;
	if (bGrayScaleOnly)
	{
		PixelShaderType = PS_ColorRemapGrayScale;
		return;
	}

	// The look-up of the shader reads two stages.
	TextureStage1 = TextureStage2 = RemapTexture;
	if (Mask)
	{
		TextureStage3 = Mask;
		PixelShaderType = PS_ColorRemapMasked;
	}
}

void UPSBloomSelectMaterial::PreRender(FRenderInterface* RI)
{
	TextureStage0 = SourceMaterial;
}

void UPSMotionBlurMaterial::PreRender(FRenderInterface* RI)
{
	SetStages(this, BackBufferModifier, SourceMask);
}

// The same picture four times, each a little to the side.
void UPSBlurMaterial::PreRender(FRenderInterface* RI)
{
	UTexModifier* const Offsets[] = {BlurSourceOffset0, BlurSourceOffset1, BlurSourceOffset2, BlurSourceOffset3};
	UMaterial** const Stages[] = {&TextureStage0, &TextureStage1, &TextureStage2, &TextureStage3};
	for (INT i = 0; i < 4; ++i)
	{
		if (Offsets[i])
		{
			Offsets[i]->Material = BlurSourceMaterial;
			*Stages[i] = Offsets[i];
		}
	}
}

void UPSDistortionBaseMaterial::PreRender(FRenderInterface* RI)
{
	TextureStage0 = DistortionMaterial;
}

void UPSDistortionMaterial::PreRender(FRenderInterface* RI)
{
	TextureStage1 = Mask;
}

void UPSBlendedDistortionMaterial::PreRender(FRenderInterface* RI)
{
	SetStages(this, DistortionMaterial, Diffuse);
}

UPSDepthOfFieldMaterial::UPSDepthOfFieldMaterial()
{
	// How blurred each distance is. Computed while the game runs, so there is nothing to load.
	DynamicRampLookup = ConstructObject<UTexture>(UTexture::StaticClass());
	DynamicRampLookup->Format = TEXF_A8;
	DynamicRampLookup->Init(64, 512);
	DynamicRampLookup->bParametric = 1;
}

void UPSDepthOfFieldMaterial::Destroy()
{
	guard(UPSDepthOfFieldMaterial::Destroy);
	delete DynamicRampLookup;
	DynamicRampLookup = NULL;
	Super::Destroy();
	unguard;
}

void UPSDepthOfFieldMaterial::PreRender(FRenderInterface* RI)
{
	SetStages(this, BlurMaterial, DepthBufferMaterial, DynamicRampLookup);
}

UPSRefractionMaterial::UPSRefractionMaterial()
{
	if (!GIsEditor)
		BackBufferMaterial = ConstructObject<UTexMatrix>(UTexMatrix::StaticClass());

	// From -1..1 with y up to 0..1 with v down.
	MatTextureSpace.SetIdentity();
	MatTextureSpace.M[0][0] = 0.5f;
	MatTextureSpace.M[1][1] = -0.5f;
	MatTextureSpace.M[3][0] = MatTextureSpace.M[3][1] = 0.5f;
}

void UPSRefractionMaterial::Destroy()
{
	guard(UPSRefractionMaterial::Destroy);
	Super::Destroy();
	delete BackBufferMaterial;
	BackBufferMaterial = NULL;
	unguard;
}

// The screen behind the object, moved by the refraction in pixels.
void UPSRefractionMaterial::PreRender(FRenderInterface* RI)
{
	guard(UPSRefractionMaterial::PreRender);

	if (!BackBufferMaterial)
		return;
	BackBufferMaterial->Material = RI->GetBackBufferCopyMaterial();

	const FLOAT HalfWidth = 0.5f * BackBufferMaterial->MaterialUSize(), HalfHeight = 0.5f * BackBufferMaterial->MaterialVSize();
	MatTextureSpace.M[0][0] = HalfWidth;
	MatTextureSpace.M[1][1] = -HalfHeight;
	MatTextureSpace.M[3][0] = HalfWidth + IndexOfRefraction;
	MatTextureSpace.M[3][1] = HalfHeight + IndexOfRefraction;

	BackBufferMaterial->Matrix = MatTextureSpace;
	BackBufferMaterial->TexCoordSource = TCS_CameraProjCoords;
	TextureStage0 = BackBufferMaterial;

	unguard;
}
