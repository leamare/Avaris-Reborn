// Textures: loading, saving and the ones that take turns.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "Engine.h"
#include "TextureResource.h"

IMPLEMENT_CLASS(UTexture);
IMPLEMENT_CLASS(UCubemap);

UClient* UTexture::__Client = NULL;

UTexture::UTexture()
{
	guard(UTexture::UTexture);

	RenderInterface = appPointerIndex(NewTextureResource(this));

	// The editor fills copies itself.
	if (!(GUglyHackFlags & 8))
	{
		Format		= TEXF_P8;
		Palette		= NULL;
		UBits		= VBits = 0;
		USize		= VSize = 0;
		MipZero		= FColor(64, 128, 64, 0);
		MaxColor	= FColor(255, 255, 255, 255);
	}
	LastUpdateTime	= appSeconds();
	OLDSpecular		= 1.f;

	unguardobj;
}

void UTexture::Destroy()
{
	guard(UTexture::Destroy);
	delete (FTexture*)appPointerFromIndex(RenderInterface);
	appPointerClear(RenderInterface);
	RenderInterface = 0;
	Super::Destroy();
	unguard;
}

namespace
{

void SerializeMips(FArchive& Ar, UTexture* Texture, TArray<FMipmap>& Mips)
{
	guard(SerializeMips);

	Ar.CountBytes(Texture->MemUsage, Texture->MemUsage);

	INT Num = Mips.Num();
	Ar << AR_INDEX(Num);
	if (Ar.IsLoading())
	{
		// The pixels come from the file when the video card needs them. Only copies of the editor want them now.
		const UBOOL Before = GLazyLoad;
		GLazyLoad = !(GUglyHackFlags & 8);
		Mips.Empty(Num);
		for (INT i = 0; i < Num; ++i)
			Ar << *new(Mips) FMipmap;
		GLazyLoad = Before;
	}
	else
	{
		for (INT i = 0; i < Num; ++i)
			Ar << Mips(i);
	}

	unguard;
}

}

void UTexture::Serialize(FArchive& Ar)
{
	guard(UTexture::Serialize);

	Super::Serialize(Ar);

	// Computed pixels do not go into the file.
	const UBOOL WithoutPixels = bParametric && (Ar.IsSaving() || Ar.IsLoading());
	if (WithoutPixels)
		for (INT i = 0; i < Mips.Num(); ++i)
			Mips(i).DataArray.Empty();

	if (OLDbHasComp)
	{
		// The first of the two is the one without compression.
		check(Ar.Ver() < 84);
		TArray<FMipmap> Plain;
		SerializeMips(Ar, this, Plain);
		Format = OLDCompFormat;
		OLDbHasComp = 0;
	}
	SerializeMips(Ar, this, Mips);

	// The packages of the disc have their pixels elsewhere.
	if (!Mips.Num() && IsXboxPackage(Ar))
		LoadXboxTexture(this);

	if (WithoutPixels)
	{
		for (INT i = 0; i < Mips.Num(); ++i)
		{
			const INT Pixels = Mips(i).USize * Mips(i).VSize;
			Mips(i).DataArray.Empty(Pixels);
			Mips(i).DataArray.AddZeroed(Pixels);
		}
	}

	unguard;
}

void UTexture::PostLoad()
{
	guard(UTexture::PostLoad);

	Super::PostLoad();

	if (Format != TEXF_P8)
		Palette = NULL;
	else if (!Palette)
	{
		Palette = new(GetOuter()) UPalette;
		for (INT i = 0; i < NUM_PAL_COLORS; ++i)
			Palette->Colors.AddItem(FColor(i, i, i, 0));
	}

	UClamp = Clamp(UClamp, 0, USize);
	VClamp = Clamp(VClamp, 0, VSize);

	// The settings do not go below the first small size.
	for (MaxLOD = 0; MaxLOD < Mips.Num() - 1; ++MaxLOD)
	{
		const FMipmap& Mip = Mips(MaxLOD);
		if (Mip.USize < 64 || Mip.VSize < 64 && Mip.USize < 256)
			break;
	}
	if (!Mips.Num())
		MaxLOD = -1;

	Accumulator = 0.f;
	SetLastUpdateTime(appSeconds());

	unguardobj;
}

void UTexture::PostEditChange()
{
	Super::PostEditChange();
	bRealtimeChanged = 1;
}

INT UTexture::DefaultLOD()
{
	const INT Bias = __Client ? __Client->GetTextureLODBias((ELODSet)LODSet) : 0;
	return Clamp(NormalLOD + Bias, MinLOD, MaxLOD);
}

DWORD UTexture::GetMinNumMips()
{
	INT Num = Mips.Num();
	if (USize != VSize && Num > 1)
	{
		INT Sizes = 0;
		for (INT Side = Min(USize, VSize); Side > 0; Side >>= 1)
			++Sizes;
		Num = Min(Num, Sizes);
	}
	return Num;
}

FString UTexture::GetFormatDesc(ETextureFormat InFormat)
{
	static const struct
	{
		ETextureFormat	Format;
		const TCHAR*	Name;
	}
	Names[] =
	{
		{TEXF_P8, TEXT("P8")}, {TEXF_RGBA7, TEXT("RGBA7")}, {TEXF_RGB16, TEXT("RGB16")}, {TEXF_DXT1, TEXT("DXT1")},
		{TEXF_RGB8, TEXT("RGB8")}, {TEXF_RGBA8, TEXT("RGBA8")}, {TEXF_DXT3, TEXT("DXT3")}, {TEXF_DXT5, TEXT("DXT5")},
		{TEXF_G16, TEXT("G16")}, {TEXF_RRRGGGBBB, TEXT("RRRGGGBBB")}, {TEXF_L8, TEXT("L8")}, {TEXF_V8U8, TEXT("V8U8")},
		{TEXF_L6V5U5, TEXT("L6V5U5")}, {TEXF_V16U16, TEXT("V16U16")}, {TEXF_A8, TEXT("A8")},
	};
	for (const auto& Entry : Names)
		if (Entry.Format == InFormat)
			return Entry.Name;
	return TEXT("?");
}

/*-----------------------------------------------------------------------------
	Textures that take turns.
-----------------------------------------------------------------------------*/

UBitmapMaterial* UTexture::Get(FTime Time, UViewport* Viewport)
{
	Update(Time);
	return AnimCur ? AnimCur : this;
}

void UTexture::Update(FTime Time)
{
	guard(UTexture::Update);

	const FLOAT Passed = Time - GetLastUpdateTime();
	if (Time > GetLastUpdateTime())
	{
		if (bRealtime)
			bRealtimeChanged = 1;
		Tick(Passed);
	}
	SetLastUpdateTime(Time);

	unguard;
}

void UTexture::Tick(FLOAT DeltaSeconds)
{
	guard(UTexture::Tick);

	Prime();

	// Without a limit there is one step for each picture on the screen.
	if (MaxFrameRate == 0.f)
	{
		ConstantTimeTick();
		return;
	}

	const FLOAT Shortest = 1.f / Clamp(MaxFrameRate, 0.1f, 100.f), Longest = 1.f / Clamp(MinFrameRate, 0.1f, 100.f);
	Accumulator += DeltaSeconds;
	if (Accumulator < Shortest)
		return;
	ConstantTimeTick();
	// What is left makes the next steps come sooner, but not more than one of them.
	Accumulator = Accumulator < Longest ? 0.f : Min(Accumulator - Longest, Longest);

	unguardobj;
}

void UTexture::Prime()
{
	for (; PrimeCurrent < PrimeCount; ++PrimeCurrent)
		ConstantTimeTick();
}

void UTexture::ConstantTimeTick()
{
	UTexture* Next = (AnimCur ? AnimCur : this)->AnimNext;
	AnimCur = Next ? Next : this;
}

/*-----------------------------------------------------------------------------
	UCubemap.
-----------------------------------------------------------------------------*/

UCubemap::UCubemap()
{
	CubemapRenderInterface = appPointerIndex(NewCubemapResource(this));
}

void UCubemap::Destroy()
{
	guard(UCubemap::Destroy);
	delete (FCubemap*)appPointerFromIndex(CubemapRenderInterface);
	appPointerClear(CubemapRenderInterface);
	CubemapRenderInterface = 0;
	Super::Destroy();
	unguard;
}

void UCubemap::PostLoad()
{
	guard(UCubemap::PostLoad);

	Super::PostLoad();

	// The pixels are in the sides, and so is their format.
	Palette = NULL;
	if (Format == TEXF_P8)
	{
		for (UTexture* Face : Faces)
		{
			if (Face)
			{
				Format = Face->Format;
				break;
			}
		}
	}

	unguard;
}
