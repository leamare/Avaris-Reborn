// Textures, their palettes and the fonts made of them.
#pragma once

enum { NUM_PAL_COLORS = 256 };

// The color of a light: hue, saturation and brightness of a byte each.
ENGINE_API FPlane FGetHSV(BYTE H, BYTE S, BYTE V);

class ENGINE_API UPalette : public UObject
{
	DECLARE_CLASS(UPalette,UObject,CLASS_SafeReplace,Engine)

	TArray<FColor>	Colors;

	UPalette();
	void Serialize(FArchive& Ar);

	// The number of the most similar color, not less than First.
	BYTE BestMatch(FColor Color, INT First);

	// Gives an equal palette of the same package and deletes this one, or gives this one.
	UPalette* ReplaceWithExisting();
};

// The groups of textures for which the settings choose the detail.
enum ELODSet
{
	LODSET_None, LODSET_World, LODSET_PlayerSkin, LODSET_WeaponSkin, LODSET_Terrain, LODSET_Interface, LODSET_RenderMap, LODSET_Lightmap,
	LODSET_MAX
};

struct ENGINE_API FMipmapBase
{
	BYTE*	DataPtr;
	INT		USize, VSize;
	BYTE	UBits, VBits;

	FMipmapBase() {}
	FMipmapBase(BYTE InUBits, BYTE InVBits) : DataPtr(NULL), USize(1 << InUBits), VSize(1 << InVBits), UBits(InUBits), VBits(InVBits) {}
};

// One size of a texture. The pixels stay in the file until they are needed.
struct ENGINE_API FMipmap : FMipmapBase
{
	TLazyArray<BYTE>	DataArray;

	FMipmap() {}
	FMipmap(BYTE InUBits, BYTE InVBits) : FMipmapBase(InUBits, InVBits), DataArray(USize * VSize) {}
	FMipmap(BYTE InUBits, BYTE InVBits, INT Bytes) : FMipmapBase(InUBits, InVBits), DataArray(Bytes) {}

	void Clear()	{ appMemzero(&DataArray(0), DataArray.Num()); }

	friend FArchive& operator<<(FArchive& Ar, FMipmap& Mip)
	{
		return Ar << Mip.DataArray << Mip.USize << Mip.VSize << Mip.UBits << Mip.VBits;
	}
};

enum ETextureClear
{
	TCLEAR_Temporal	= 1,
	TCLEAR_Bitmap	= 2
};

enum EEnvMapTransformType
{
	EMTT_ViewSpace,
	EMTT_WorldSpace,
	EMTT_LightSpace
};

// UTexture::ArithOp: how the other texture goes into this one. L stands for the brightness, kept in red.
enum ETextureArithOp
{
	TAO_AssignAlpha,
	TAO_MultiplyOneMinusAlpha,
	TAO_AssignLtoR,
	TAO_AssignLtoG,
	TAO_AssignLtoB,
	TAO_AssignLtoA
};

// Compress(): the smaller sizes are mixed with a color, by the same part (in percent) from each size to the next.
struct ENGINE_API FDXTCompressionOptions
{
	UBOOL	Fade;
	FColor	FadeToColor;
	INT		FadeAmount;
};

class ENGINE_API UTexture : public UBitmapMaterial
{
	DECLARE_CLASS(UTexture,UBitmapMaterial,CLASS_SafeReplace|CLASS_AutoPrecache,Engine)

	UPalette*	Palette;
	UMaterial*	Detail;						// A finer picture for the view from near.
	FLOAT		DetailScale;
	FColor		MipZero;					// The average color.
	FColor		MaxColor;
	DOUBLE		LastUpdateTime GCC_PACK(4);

	// Only read from old packages.
	UTexture*	OLDDetailTexture;
	UTexture*	OLDEnvironmentMap;
	BYTE		OLDEnvMapTransformType;		// EEnvMapTransformType
	FLOAT		OLDSpecular;

	BITFIELD	bMasked:1 GCC_PACK(4);
	BITFIELD	bAlphaTexture:1;
	BITFIELD	bTwoSided:1;
	BITFIELD	bHighColorQuality:1;
	BITFIELD	bHighTextureQuality:1;
	BITFIELD	bRealtime:1;				// The pixels change all the time.
	BITFIELD	bParametric:1;				// The pixels are computed and not saved.
	BITFIELD	bRealtimeChanged:1;			// The pixels have to go to the video card again.
	BITFIELD	OLDbHasComp:1;

	BYTE		LODSet GCC_PACK(4);			// ELODSet
	INT			NormalLOD, MinLOD, MaxLOD;	// The first size in use and its limits.

	// A ring of textures that take turns.
	UTexture*	AnimNext;
	UTexture*	AnimCur;
	BYTE		PrimeCount, PrimeCurrent;	// Steps to be done before the first picture.
	FLOAT		MinFrameRate, MaxFrameRate;
	FLOAT		Accumulator;

	TArray<FMipmap>	Mips;
	BYTE		OLDCompFormat;

	INT			RenderInterface;			// Index of the FBaseTexture.
	DOUBLE		__LastUpdateTime GCC_PACK(4);
	INT			MemUsage;

	static class UClient*	__Client;

	UTexture();
	void Serialize(FArchive& Ar);
	void PostLoad();
	void Destroy();
	void PostEditChange();

	INT GetNumMips()							{ return Mips.Num(); }
	FMipmapBase* GetMip(INT Index)				{ return &Mips(Index); }
	FColor* GetColors()							{ return Palette ? &Palette->Colors(0) : NULL; }
	DOUBLE GetLastUpdateTime()					{ return __LastUpdateTime; }
	void SetLastUpdateTime(DOUBLE Time)			{ __LastUpdateTime = Time; }

	// The number of sizes until the shorter side ends; all of a square texture.
	DWORD GetMinNumMips();

	static FString GetFormatDesc(ETextureFormat InFormat);
	FString GetFormatDesc()						{ return GetFormatDesc((ETextureFormat)Format); }

	// The first size in use by the settings.
	INT DefaultLOD();

	virtual void Init(INT InUSize, INT InVSize);
	virtual void Clear(DWORD ClearFlags);
	virtual void Clear(FColor Color);
	virtual void ArithOp(UTexture* Operand, ETextureArithOp Operation);
	void CreateMips(UBOOL FullMips, UBOOL Downsample);
	void CreateColorRange();

	virtual void Update(FTime Time);
	virtual void Tick(FLOAT DeltaSeconds);
	virtual void Prime();
	virtual void ConstantTimeTick();

	// Block compressed textures, in TextureBlocks.cpp.
	UBOOL Compress(ETextureFormat InFormat, UBOOL Mipmaps = 1, FDXTCompressionOptions* Options = NULL);
	UBOOL Decompress(ETextureFormat InFormat);
	ETextureFormat ConvertDXT();
	void GenerateBumpmap(INT FormatToUse = TEXF_V8U8);
	void GenerateDistortionMap(INT FormatToUse = TEXF_RGBA8);
	UBOOL ConvertFormat(INT FormatToUse = TEXF_RGBA8);

	virtual FBaseTexture* GetRenderInterface()	{ return (FBaseTexture*)appPointerFromIndex(RenderInterface); }
	virtual UBitmapMaterial* Get(FTime Time, UViewport* Viewport);
	virtual UBOOL RequiresSorting()				{ return bAlphaTexture; }
	virtual UBOOL IsTransparent()				{ return bAlphaTexture || bMasked; }
};

// The colors of a texture of a package. Returns false if they can not be read.
ENGINE_API UBOOL ReadTexturePicture(UTexture* Texture, INT& Width, INT& Height, TArray<FColor>& Colors);

class ENGINE_API UCubemap : public UTexture
{
	DECLARE_CLASS(UCubemap,UTexture,CLASS_SafeReplace,Engine)

	UTexture*	Faces[6];
	INT			CubemapRenderInterface;		// Index of the FBaseTexture.

	UCubemap();
	void PostLoad();
	void Destroy();
	virtual FBaseTexture* GetRenderInterface()	{ return (FBaseTexture*)appPointerFromIndex(CubemapRenderInterface); }
};

// Decodes the blocks of a DXT1, DXT3 or DXT5 mip.
void DecodeTextureBlocks(const TArray<BYTE>& Source, INT Format, INT Width, INT Height, TArray<FColor>& Colors);

// The place of a character in the pictures of a font.
struct ENGINE_API FFontCharacter
{
	INT		StartU, StartV;
	INT		USize, VSize;
	BYTE	TextureIndex;

	friend FArchive& operator<<(FArchive& Ar, FFontCharacter& Cell)
	{
		return Ar << Cell.StartU << Cell.StartV << Cell.USize << Cell.VSize << Cell.TextureIndex;
	}
};

// The empty square for characters that a font does not have.
#define NULLCHARACTER 127

class ENGINE_API UFont : public UObject
{
	DECLARE_CLASS(UFont,UObject,CLASS_AutoPrecache,Engine)

	TArray<FFontCharacter>	Characters;
	TArray<UTexture*>		Textures;
	TMap<_WORD,_WORD>		CharRemap;			// Unicode to the number in Characters, if IsRemapped.
	UBOOL					IsRemapped;
	INT						Kerning;

	UFont();
	void Serialize(FArchive& Ar);

	// The number in Characters. To be read as TCHARU.
	TCHAR RemapChar(TCHAR Character);

	void GetCharSize(TCHAR Character, FLOAT& Width, FLOAT& Height);
	void StrLen(const TCHAR* Text, FLOAT& Width, FLOAT& Height, FLOAT ScaleX = 1.f, FLOAT ScaleY = 1.f, INT SpaceX = 0);
};
