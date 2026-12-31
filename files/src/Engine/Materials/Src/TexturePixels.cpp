// Changes the pixels of textures: new ones, smaller sizes and what the terrain does with its layers.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "Engine.h"

namespace
{

INT BytesPerTexel(INT Format)
{
	switch (Format)
	{
		case TEXF_RGBA8:
		case TEXF_V16U16:
			return 4;
		case TEXF_G16:
		case TEXF_V8U8:
		case TEXF_L6V5U5:
			return 2;
		default:
			return 1;
	}
}

FColor* ColorsOf(FMipmap& Mip)
{
	return (FColor*)&Mip.DataArray(0);
}

void ReadPixels(UTexture* Texture, TArray<FColor>& Pixels)
{
	FMipmap& Mip = Texture->Mips(0);
	if (!Mip.DataArray.Num())
		Mip.DataArray.Load();
	const INT Num = Mip.USize * Mip.VSize;
	Pixels.Empty(Num);
	Pixels.Add(Num);
	for (INT i = 0; i < Num; ++i)
	{
		if (Texture->Format == TEXF_RGBA8)
			Pixels(i) = ColorsOf(Mip)[i];
		else
		{
			const BYTE Value = Mip.DataArray(i);
			Pixels(i) = Texture->Format == TEXF_P8 ? Texture->Palette->Colors(Value) : FColor(Value, Value, Value, Value);
		}
	}
}

FColor Average(const TArray<FColor>& Pixels)
{
	FPlane Sum(0, 0, 0, 0);
	for (INT i = 0; i < Pixels.Num(); ++i)
		Sum += Pixels(i).Plane();
	return FColor(Sum / Max(Pixels.Num(), 1));
}

// Four pixels of the larger size become one. The index 0 of a masked texture is a hole: it stays one if most of the four
// are holes, and it does not count for the color.
void HalvePixels(UTexture* Texture, FMipmap& Large, FMipmap& Small, TArray<FColor>& Pixels)
{
	const INT RightStep = Large.USize > 1 ? 1 : 0, DownStep = Large.VSize > 1 ? Large.USize : 0;
	TArray<FColor> Result(Small.USize * Small.VSize);

	for (INT V = 0; V < Small.VSize; ++V)
	{
		for (INT U = 0; U < Small.USize; ++U)
		{
			const INT Corner = 2 * V * Large.USize + 2 * U, To = V * Small.USize + U;
			const INT Four[] = {Corner, Corner + RightStep, Corner + DownStep, Corner + RightStep + DownStep};

			FPlane Sum(0, 0, 0, 0);
			INT Solid = 0;
			for (INT From : Four)
			{
				if (!Texture->bMasked || Large.DataArray(From))
				{
					Sum += Pixels(From).Plane();
					++Solid;
				}
			}
			const UBOOL Hole = Solid < 2;
			const FColor Color = Hole ? FColor(0, 0, 0) : FColor(Sum / Solid);

			Result(To) = Color;
			if (Texture->Format == TEXF_RGBA8)
				ColorsOf(Small)[To] = Color;
			else if (Texture->Format == TEXF_P8)
				Small.DataArray(To) = Hole ? 0 : Texture->Palette->BestMatch(Color, Texture->bMasked ? 1 : 0);
			else
				Small.DataArray(To) = Color.R;
		}
	}
	Pixels = Result;
}

}

void UTexture::Init(INT InUSize, INT InVSize)
{
	guard(UTexture::Init);

	check(!(InUSize & InUSize - 1));
	check(!(InVSize & InVSize - 1));

	USize = UClamp = InUSize;
	VSize = VClamp = InVSize;
	UBits = appCeilLogTwo(USize);
	VBits = appCeilLogTwo(VSize);

	Mips.Empty();
	(new(Mips) FMipmap(UBits, VBits, USize * VSize * BytesPerTexel(Format)))->Clear();

	unguardobj;
}

// Each size is made from the exact colors of the one before, not from those that the palette has for them.
void UTexture::CreateMips(UBOOL FullMips, UBOOL Downsample)
{
	guard(UTexture::CreateMips);

	switch (Format)
	{
		case TEXF_P8:
		case TEXF_L8:
		case TEXF_A8:
		case TEXF_RGBA8:
			break;
		case TEXF_DXT1:
		case TEXF_DXT3:
		case TEXF_DXT5:
		case TEXF_G16:
			return;
		default:
			debugf(TEXT("Can't make smaller sizes of a texture with the format %s"), *GetFormatDesc());
			return;
	}

	TArray<FColor> Pixels;
	ReadPixels(this, Pixels);
	MipZero = Average(Pixels);
	if (Format != TEXF_P8)
		bMasked = 0;

	if (Mips.Num() > 1)
		Mips.Remove(1, Mips.Num() - 1);
	if (!FullMips)
		return;

	for (INT i = 1; i <= Max(UBits, VBits); ++i)
	{
		const INT SmallUBits = Max(UBits - i, 0), SmallVBits = Max(VBits - i, 0);
		new(Mips) FMipmap(SmallUBits, SmallVBits, (1 << SmallUBits + SmallVBits) * BytesPerTexel(Format));
		if (Downsample)
			HalvePixels(this, Mips(i - 1), Mips(i), Pixels);
	}

	unguardobj;
}

// The highest value of each channel.
void UTexture::CreateColorRange()
{
	guard(UTexture::CreateColorRange);

	MaxColor = FColor(255, 255, 255, 255);
	if (!Palette)
		return;

	MaxColor = FColor(0, 0, 0, 0);
	for (INT i = 0; i < Mips.Num(); ++i)
	{
		for (INT j = 0; j < Mips(i).DataArray.Num(); ++j)
		{
			const FColor& Color = Palette->Colors(Mips(i).DataArray(j));
			MaxColor.R = Max(MaxColor.R, Color.R);
			MaxColor.G = Max(MaxColor.G, Color.G);
			MaxColor.B = Max(MaxColor.B, Color.B);
			MaxColor.A = Max(MaxColor.A, Color.A);
		}
	}

	unguardobj;
}

void UTexture::Clear(DWORD ClearFlags)
{
	guard(UTexture::Clear);

	if (ClearFlags & TCLEAR_Bitmap)
		for (INT i = 0; i < Mips.Num(); ++i)
			Mips(i).Clear();

	unguardobj;
}

void UTexture::Clear(FColor Color)
{
	guard(UTexture::Clear);

	if (Format == TEXF_RGBA8)
		for (INT i = 0; i < USize * VSize; ++i)
			ColorsOf(Mips(0))[i] = Color;

	unguard;
}

void UTexture::ArithOp(UTexture* Operand, ETextureArithOp Operation)
{
	guard(UTexture::ArithOp);

	if (Format != TEXF_RGBA8)
		return;
	Operand->Mips(0).DataArray.Load();

	// Another size is stretched, another format counts as black.
	const FLOAT UScale = (FLOAT)Operand->USize / USize, VScale = (FLOAT)Operand->VSize / VSize;
	const FColor* Source = Operand->Format == TEXF_RGBA8 ? ColorsOf(Operand->Mips(0)) : NULL;
	FColor* Pixel = ColorsOf(Mips(0));
	for (INT V = 0; V < VSize; ++V)
	{
		const INT Row = (INT)(VScale * V) * Operand->USize;
		for (INT U = 0; U < USize; ++U, ++Pixel)
		{
			const FColor Other = Source ? Source[Row + (INT)(UScale * U)] : FColor(0, 0, 0, 0);
			switch (Operation)
			{
				case TAO_AssignAlpha:
					*Pixel = FColor(Other.A, Other.A, Other.A);
					break;
				case TAO_MultiplyOneMinusAlpha:
				{
					const INT Rest = 255 - Other.A;
					*Pixel = FColor(Pixel->R * Rest / 255, Pixel->G * Rest / 255, Pixel->B * Rest / 255);
					break;
				}
				case TAO_AssignLtoR:	Pixel->R = Other.R; break;
				case TAO_AssignLtoG:	Pixel->G = Other.R; break;
				case TAO_AssignLtoB:	Pixel->B = Other.R; break;
				case TAO_AssignLtoA:	Pixel->A = Other.R; break;
			}
		}
	}

	unguard;
}
