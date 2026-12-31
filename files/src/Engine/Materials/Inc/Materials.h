// Materials: what a surface can be drawn with. The base classes that the scripts leave to C++.
#pragma once

class UMaterial;
class URenderedMaterial;
class UBitmapMaterial;
class UTexture;
class UModifier;
class FTexture;
class FCubemap;

// What a surface is made of: the debris, sounds and marks depend on it.
enum EMaterialType
{
	MT_None,
	MT_Flesh_Nakhti, MT_Flesh_Skaarj, MT_Flesh_Liandri, MT_Flesh_Necris, MT_Flesh_Jugg, MT_Flesh_Izarian, MT_Flesh_Nali,
	MT_Dirt, MT_Stone, MT_Metal, MT_Wood, MT_Snow, MT_Water, MT_Lava, MT_Electric, MT_Energy, MT_Explosive, MT_Glass,
	MT_Cloth, MT_Tile, MT_Gravel, MT_Plastic, MT_Paper, MT_Slime, MT_Foliage, MT_Plaster, MT_Mud, MT_Sand, MT_ShallowWater,
	MT_Max
};

// UMaterial::RenderHint: a bit for each class that the renderer asks for. The scripts set it with plain numbers.
enum EMaterialRenderHint
{
	MRH_Material					= 0x000001,
	MRH_Modifier					= 0x000002,
	MRH_Combiner					= 0x000004,
	MRH_Shader						= 0x000008,
	MRH_Texture						= 0x000010,
	MRH_ColorModifier				= 0x000020,
	MRH_FinalBlend					= 0x000040,
	MRH_OpacityModifier				= 0x000080,
	MRH_BitmapMaterial				= 0x000100,
	MRH_ProjectorMaterial			= 0x000200,
	MRH_TerrainMaterial				= 0x000400,
	MRH_ParticleMaterial			= 0x000800,
	MRH_ConstantMaterial			= 0x001000,
	MRH_VertexColor					= 0x002000,
	MRH_TexModifier					= 0x004000,
	MRH_PixelShaderMaterial			= 0x010000,
	MRH_MultiPassMaterial			= 0x020000,
	MRH_MovieMaterial				= 0x040000,
	MRH_DistortionBaseMaterial		= 0x080000,
	MRH_BlendedDistortionMaterial	= 0x100000,
	MRH_SkinShader					= 0x200000,
	MRH_TeamEvironShader			= 0x400000,
	MRH_ProjectorMultiMaterial		= 0x800000
};

// How a material uses the picture that is already on the screen.
enum EPostProcessMaterialType
{
	POSTPROCESS_NONE,
	POSTPROCESS_NOBLEND,
	POSTPROCESS_BLEND,
	POSTPROCESS_BACKBUFFER
};

class ENGINE_API UMaterial : public UObject
{
	DECLARE_ABSTRACT_CLASS(UMaterial,UObject,CLASS_AutoPrecache|CLASS_FullDefaults,Engine)

	BYTE		MaterialType GCC_PACK(4);
	UMaterial*	DefaultMaterial;
	BITFIELD	Validated:1 GCC_PACK(4);		// The render device can draw it.
	INT			RenderHint;

	UMaterial();
	void Serialize(FArchive& Ar);

	// The materials that this one is put together from; entries may be NULL.
	virtual void GetParts(TArray<UMaterial*>& Parts) {}

	// False if a material contains itself. History is the way to this one.
	UBOOL CheckCircularReferences(TArray<UMaterial*>& History);

	virtual UBOOL GetValidated()						{ return Validated; }
	virtual void SetValidated(UBOOL InValidated)		{ Validated = InValidated; }

	// Before drawing: the animated ones move on.
	virtual void PreSetMaterial(FLOAT TimeSeconds)		{}

	virtual INT MaterialUSize()							{ return 0; }
	virtual INT MaterialVSize()							{ return 0; }
	virtual UBOOL RequiresSorting()						{ return 0; }
	virtual UBOOL IsTransparent()						{ return 0; }
	virtual BYTE RequiredUVStreams()					{ return 1; }		// A bit for each stream.
	virtual UBOOL RequiresNormal()						{ return 0; }
	virtual UBOOL IsEmissive()							{ return 0; }
	virtual EPostProcessMaterialType IsPostProcess()	{ return POSTPROCESS_NONE; }

	// Surfaces of old packages have flags in place of a material.
	static UMaterial* ConvertPolyFlagsToMaterial(UMaterial* Source, DWORD PolyFlags);

	DECLARE_FUNCTION(execMaterialUSize)
	DECLARE_FUNCTION(execMaterialVSize)
};

class ENGINE_API URenderedMaterial : public UMaterial
{
	DECLARE_ABSTRACT_CLASS(URenderedMaterial,UMaterial,0,Engine)
};

// A material that is one picture.
class ENGINE_API UBitmapMaterial : public URenderedMaterial
{
	DECLARE_ABSTRACT_CLASS(UBitmapMaterial,URenderedMaterial,0,Engine)

	BYTE	Format;						// ETextureFormat
	BYTE	UClampMode, VClampMode;		// ETexClampMode
	BYTE	FilterMode;					// ETexFilterMode
	BYTE	UBits, VBits;				// The size as a power of two.
	INT		USize, VSize;
	INT		UClamp, VClamp;				// The part in use.

	virtual FBaseTexture* GetRenderInterface() = 0;

	// The picture to be shown at this time.
	virtual UBitmapMaterial* Get(FTime Time, UViewport* Viewport)	{ return this; }

	virtual INT MaterialUSize()		{ return USize; }
	virtual INT MaterialVSize()		{ return VSize; }
};

// Any texture of the renderer as a material.
class ENGINE_API UProxyBitmapMaterial : public UBitmapMaterial
{
	DECLARE_CLASS(UProxyBitmapMaterial,UBitmapMaterial,0,Engine)

	void SetTextureInterface(FBaseTexture* Texture);
	virtual FBaseTexture* GetRenderInterface()	{ return TextureInterface; }

private:
	FBaseTexture*	TextureInterface;
};

class ENGINE_API UTexCoordMaterial : public URenderedMaterial
{
	DECLARE_CLASS(UTexCoordMaterial,URenderedMaterial,0,Engine)

	UBitmapMaterial*	Texture;
	class UTexCoordGen*	TextureCoords;

	virtual INT MaterialUSize()		{ return Texture ? Texture->MaterialUSize() : 0; }
	virtual INT MaterialVSize()		{ return Texture ? Texture->MaterialVSize() : 0; }
};

// Cast<> by the bits of RenderHint. Classes without bits are looked up by their name as usual.
template<class T, DWORD Hint> inline T* MaterialCast(UMaterial* Material)
{
	if (!Material)
		return NULL;
	if (!Material->RenderHint)
		return Cast<T>(Material);
	return Material->RenderHint & Hint ? static_cast<T*>(Material) : NULL;
}
