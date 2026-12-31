// Static meshes of old packages keep flags for each surface. A material that looks the same takes their place.
#include "Engine.h"

namespace
{

// Gives the object of this name if it is there already.
template<class T> T* Prepare(const FString& Name, UObject* Package, UBOOL& IsNew)
{
	T* Object = FindObject<T>(ANY_PACKAGE, *Name);
	IsNew = Object == NULL;
	return IsNew ? ConstructObject<T>(T::StaticClass(), Package, FName(*Name), RF_Public | RF_Standalone) : Object;
}

UMaterial* Shiny(UTexture* Texture, UBOOL SeeThrough)
{
	UTexture* Surroundings = Texture->OLDEnvironmentMap;
	UBOOL IsNew;
	UTexEnvMap* Mirror = Prepare<UTexEnvMap>(FString(Surroundings->GetName()) + TEXT("_EnvMapCoords"), Surroundings->GetOuter(), IsNew);
	if (IsNew)
	{
		Mirror->Material = Surroundings;
		if (Texture->OLDEnvMapTransformType == EMTT_ViewSpace)
			Mirror->EnvMapType = EM_CameraSpace;
		else if (Texture->OLDEnvMapTransformType == EMTT_WorldSpace)
			Mirror->EnvMapType = EM_WorldSpace;
	}

	UShader* Shader = Prepare<UShader>(FString(Texture->GetName()) + (SeeThrough ? TEXT("_ConstShiny") : TEXT("_Shiny")), Texture->GetOuter(), IsNew);
	if (IsNew)
	{
		Shader->Diffuse = Texture;
		Shader->Specular = Mirror;
		(SeeThrough ? Shader->Opacity : Shader->SpecularityMask) = Texture;
	}
	return Shader;
}

}

UMaterial* UMaterial::ConvertPolyFlagsToMaterial(UMaterial* Source, DWORD PolyFlags)
{
	guard(UMaterial::ConvertPolyFlagsToMaterial);

	// The first flag that is set decides.
	static const struct
	{
		DWORD			Flag;
		const TCHAR*	Name;
		UBOOL			IsLight, HasOpacity;
		BYTE			Blending;
	}
	Kinds[] =
	{
		{PF_Unlit,			TEXT("_Unlit"),			1,	0,	OB_Normal},
		{PF_AlphaTexture,	TEXT("_Alpha"),			0,	1,	OB_Normal},
		{PF_Masked,			TEXT("_Masked"),		0,	1,	OB_Masked},
		{PF_Modulated,		TEXT("_Modulated"),		0,	0,	OB_Modulate},
		{PF_Translucent,	TEXT("_Translucent"),	0,	0,	OB_Translucent},
		{PF_TwoSided,		TEXT("_Two"),			0,	0,	OB_Normal},
	};

	UTexture* Texture = Cast<UTexture>(Source);
	if (Texture && Texture->OLDEnvironmentMap)
		return Shiny(Texture, (PolyFlags & PF_AlphaTexture) != 0);

	const UBOOL TwoSided = (PolyFlags & PF_TwoSided) != 0;
	for (const auto& Kind : Kinds)
	{
		if (!(PolyFlags & Kind.Flag))
			continue;

		UBOOL IsNew;
		UShader* Shader = Prepare<UShader>(FString(Source->GetName()) + Kind.Name + (TwoSided ? TEXT("TwoSided") : TEXT("")), Source->GetOuter(), IsNew);
		if (IsNew)
		{
			(Kind.IsLight ? Shader->SelfIllumination : Shader->Diffuse) = Source;
			if (Kind.HasOpacity)
				Shader->Opacity = Source;
			Shader->OutputBlending = Kind.Blending;
			Shader->TwoSided = TwoSided;
		}
		return Shader;
	}
	return Source;

	unguard;
}
