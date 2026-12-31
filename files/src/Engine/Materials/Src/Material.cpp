// The base classes of materials and those that are put together from others.
//
// OpenUT2k4 by GloriousEggroll and contributors (https://github.com/GloriousEggroll/OpenUT2k4, MIT License)
// was used as closest reference implementation.
#include "Engine.h"
#include "NativeBinding.h"

IMPLEMENT_CLASS(UMaterial);
IMPLEMENT_CLASS(URenderedMaterial);
IMPLEMENT_CLASS(UBitmapMaterial);
IMPLEMENT_CLASS(UProxyBitmapMaterial);
IMPLEMENT_CLASS(UTexCoordMaterial);
IMPLEMENT_CLASS(UCombiner);
IMPLEMENT_CLASS(UShader);
IMPLEMENT_CLASS(UMultiPassMaterial);
IMPLEMENT_CLASS(UModifier);
IMPLEMENT_CLASS(UFinalBlend);
IMPLEMENT_CLASS(UOpacityModifier);
IMPLEMENT_CLASS(UMaterialSwitch);
IMPLEMENT_CLASS(UVertexColor);
IMPLEMENT_CLASS(UVertexShaderCache);
IMPLEMENT_CLASS(UVertexShaderConfigs);
IMPLEMENT_CLASS(UUserVertexShaderConfigs);

SCRIPT_NATIVE(UMaterial, MaterialUSize);
SCRIPT_NATIVE(UMaterial, MaterialVSize);

namespace
{

// The editor asks to save the package after a change.
void MarkPackageDirty(UObject* Object)
{
	UObject* Outermost = Object;
	while (Outermost->GetOuter())
		Outermost = Outermost->GetOuter();
	if (UPackage* Package = Cast<UPackage>(Outermost))
		Package->bDirty = 1;
}

BYTE StreamsOf(UMaterial* Material, BYTE None)
{
	return Material ? Material->RequiredUVStreams() : None;
}

}

UMaterial::UMaterial()
{
}

void UMaterial::Serialize(FArchive& Ar)
{
	// The editor copies the pixels of a texture this way and leaves the rest.
	const UBOOL PixelsOnly = GUglyHackFlags & 8;
	if (!PixelsOnly)
		Super::Serialize(Ar);
}

UBOOL UMaterial::CheckCircularReferences(TArray<UMaterial*>& History)
{
	guard(UMaterial::CheckCircularReferences);

	if (History.FindItemIndex(this) != INDEX_NONE)
		return 0;

	TArray<UMaterial*> Parts;
	GetParts(Parts);

	UBOOL Good = 1;
	History.AddItem(this);
	for (INT i = 0; i < Parts.Num() && Good; ++i)
		Good = !Parts(i) || Parts(i)->CheckCircularReferences(History);
	History.Pop();
	return Good;

	unguard;
}

void UProxyBitmapMaterial::SetTextureInterface(FBaseTexture* Texture)
{
	TextureInterface = Texture;
	Format		= Texture->GetFormat();
	UClampMode	= Texture->GetUClamp();
	VClampMode	= Texture->GetVClamp();
	FilterMode	= TF_BILINEAR;
	USize = UClamp = Texture->GetWidth();
	VSize = VClamp = Texture->GetHeight();
	UBits = appCeilLogTwo(USize);
	VBits = appCeilLogTwo(VSize);
}

/*-----------------------------------------------------------------------------
	UCombiner.
-----------------------------------------------------------------------------*/

void UCombiner::GetParts(TArray<UMaterial*>& Parts)
{
	Parts.AddItem(Material1);
	Parts.AddItem(Material2);
	Parts.AddItem(Mask);
}

void UCombiner::PreSetMaterial(FLOAT TimeSeconds)
{
	guard(UCombiner::PreSetMaterial);

	if (Material1)
		Material1->PreSetMaterial(TimeSeconds);
	if (Material2)
		Material2->PreSetMaterial(TimeSeconds);
	if (Mask && Mask != Material1 && Mask != Material2)
		Mask->PreSetMaterial(TimeSeconds);

	unguard;
}

void UCombiner::PostEditChange()
{
	Super::PostEditChange();
	MarkPackageDirty(this);
}

INT UCombiner::MaterialUSize()
{
	return Max(Material1 ? Material1->MaterialUSize() : 0, Material2 ? Material2->MaterialUSize() : 0);
}

INT UCombiner::MaterialVSize()
{
	return Max(Material1 ? Material1->MaterialVSize() : 0, Material2 ? Material2->MaterialVSize() : 0);
}

BYTE UCombiner::RequiredUVStreams()
{
	return StreamsOf(Material1, 1) | StreamsOf(Material2, 1);
}

/*-----------------------------------------------------------------------------
	UShader.
-----------------------------------------------------------------------------*/

// The renderer knows no bump maps.
void UShader::GetParts(TArray<UMaterial*>& Parts)
{
	UMaterial* const All[] = {Diffuse, Opacity, Specular, SpecularityMask, SelfIllumination, SelfIlluminationMask, Detail};
	for (UMaterial* Part : All)
		Parts.AddItem(Part);
}

void UShader::PreSetMaterial(FLOAT TimeSeconds)
{
	guard(UShader::PreSetMaterial);

	UMaterial* const All[] = {Diffuse, Opacity, Specular, SpecularityMask, SelfIllumination, SelfIlluminationMask, Detail};
	for (UMaterial* Part : All)
		if (Part)
			Part->PreSetMaterial(TimeSeconds);

	unguard;
}

void UShader::PostEditChange()
{
	Super::PostEditChange();
	MarkPackageDirty(this);
}

INT UShader::MaterialUSize()
{
	UMaterial* Picture = Diffuse ? Diffuse : SelfIllumination;
	return Picture ? Picture->MaterialUSize() : 0;
}

INT UShader::MaterialVSize()
{
	UMaterial* Picture = Diffuse ? Diffuse : SelfIllumination;
	return Picture ? Picture->MaterialVSize() : 0;
}

UBOOL UShader::RequiresSorting()
{
	switch (OutputBlending)
	{
		case OB_Normal:
			return Opacity != NULL;
		case OB_Modulate:
		case OB_Translucent:
		case OB_Brighten:
		case OB_Darken:
			return 1;
		default:
			return 0;
	}
}

BYTE UShader::RequiredUVStreams()
{
	return 1 | StreamsOf(Diffuse, 0) | StreamsOf(Opacity, 0) | StreamsOf(Specular, 0) | StreamsOf(SpecularityMask, 0)
		| StreamsOf(SelfIllumination, 0) | StreamsOf(SelfIlluminationMask, 0) | StreamsOf(Detail, 0);
}

UBOOL UShader::RequiresNormal()
{
	UMaterial* const All[] = {Diffuse, Opacity, Specular, SpecularityMask, SelfIllumination, SelfIlluminationMask, Detail};
	for (UMaterial* Part : All)
		if (Part && Part->RequiresNormal())
			return 1;
	return 0;
}

/*-----------------------------------------------------------------------------
	UMultiPassMaterial.
-----------------------------------------------------------------------------*/

INT UMultiPassMaterial::MaterialUSize()
{
	for (INT i = 0; i < MaterialPasses.Num(); ++i)
		if (MaterialPasses(i).Material)
			return MaterialPasses(i).Material->MaterialUSize();
	return 0;
}

INT UMultiPassMaterial::MaterialVSize()
{
	for (INT i = 0; i < MaterialPasses.Num(); ++i)
		if (MaterialPasses(i).Material)
			return MaterialPasses(i).Material->MaterialVSize();
	return 0;
}

UBOOL UMultiPassMaterial::RequiresSorting()
{
	if (!MaterialPasses.Num())
		return 0;
	const FMaterialPassItem& First = MaterialPasses(0);
	return First.Opacity || First.ShaderOutputBlending != OB_Normal
		|| First.FinalBlend && First.FinalBlend->FrameBufferBlending != FB_Overwrite;
}

/*-----------------------------------------------------------------------------
	Modifiers.
-----------------------------------------------------------------------------*/

void UModifier::GetParts(TArray<UMaterial*>& Parts)
{
	Parts.AddItem(Material);
}

void UModifier::PreSetMaterial(FLOAT TimeSeconds)
{
	if (Material)
		Material->PreSetMaterial(TimeSeconds);
}

void UModifier::PostEditChange()
{
	Super::PostEditChange();
	MarkPackageDirty(this);
}

void UFinalBlend::SetValidated(UBOOL InValidated)
{
	if (Material)
		Material->SetValidated(InValidated);
}

UBOOL UFinalBlend::RequiresSorting()
{
	switch (FrameBufferBlending)
	{
		case FB_Modulate:
		case FB_AlphaBlend:
		case FB_AlphaModulate_MightNotFogCorrectly:
		case FB_Translucent:
		case FB_Darken:
		case FB_Brighten:
			return 1;
		default:
			return 0;
	}
}

void UMaterialSwitch::GetParts(TArray<UMaterial*>& Parts)
{
	Super::GetParts(Parts);
	for (INT i = 0; i < Materials.Num(); ++i)
		Parts.AddItem(Materials(i));
}

void UMaterialSwitch::PostEditChange()
{
	Super::PostEditChange();
	Material = Materials.IsValidIndex(Current) ? Materials(Current) : NULL;
}
