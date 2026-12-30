// Makes the finished light map textures, in the formats DXT1 and DXT3.
#include "Engine.h"
#include "LightView.h"

namespace
{

struct FBlockColor
{
	FLOAT Channel[3] = {0.f, 0.f, 0.f};

	FBlockColor() {}
	FBlockColor(FColor Color) : Channel{(FLOAT)Color.R, (FLOAT)Color.G, (FLOAT)Color.B} {}
	explicit FBlockColor(_WORD Packed)
	:	Channel{(Packed >> 11) * 255.f / 31.f, (Packed >> 5 & 63) * 255.f / 63.f, (Packed & 31) * 255.f / 31.f}
	{}

	FLOAT operator|(const FBlockColor& O) const
	{
		return Channel[0] * O.Channel[0] + Channel[1] * O.Channel[1] + Channel[2] * O.Channel[2];
	}
	// This and a part of another one.
	FBlockColor Plus(const FBlockColor& O, FLOAT Part) const
	{
		FBlockColor Sum;
		for (INT Index = 0; Index < 3; ++Index)
			Sum.Channel[Index] = Channel[Index] + O.Channel[Index] * Part;
		return Sum;
	}
	_WORD Pack() const
	{
		const auto Level = [this](INT Index, INT Highest) { return Clamp<INT>(appRound(Channel[Index] * Highest / 255.f), 0, Highest); };
		return Level(0, 31) << 11 | Level(1, 63) << 5 | Level(2, 31);
	}
};

// The direction in which the colours of a block differ most.
FBlockColor FindMainAxis(const FBlockColor* Differences)
{
	FBlockColor Spread[3];
	for (INT Texel = 0; Texel < 16; ++Texel)
		for (INT Row = 0; Row < 3; ++Row)
			Spread[Row] = Spread[Row].Plus(Differences[Texel], Differences[Texel].Channel[Row]);

	// The channel that differs most always has a part in it.
	INT Widest = Spread[0].Channel[0] > Spread[1].Channel[1] ? 0 : 1;
	if (Spread[2].Channel[2] > Spread[Widest].Channel[Widest])
		Widest = 2;
	FBlockColor Axis;
	Axis.Channel[Widest] = 1.f;

	for (INT Round = 0; Round < 8; ++Round)
	{
		FBlockColor Next;
		FLOAT Largest = 0.f;
		for (INT Row = 0; Row < 3; ++Row)
		{
			Next.Channel[Row] = Spread[Row] | Axis;
			Largest = Max(Largest, Abs(Next.Channel[Row]));
		}
		if (Largest < 0.0001f)
			break;
		Axis = FBlockColor().Plus(Next, 1.f / Largest);
	}
	return Axis;
}

// Always with four colours and without transparent texels.
void CompressColors(const FColor* Texels, BYTE* Dest)
{
	FBlockColor Mean;
	for (INT Texel = 0; Texel < 16; ++Texel)
		Mean = Mean.Plus(Texels[Texel], 1.f / 16.f);
	FBlockColor Differences[16];
	for (INT Texel = 0; Texel < 16; ++Texel)
		Differences[Texel] = FBlockColor(Texels[Texel]).Plus(Mean, -1.f);

	const FBlockColor Axis = FindMainAxis(Differences);
	FLOAT Lowest = 0.f, Highest = 0.f;
	for (const FBlockColor& Difference : Differences)
	{
		const FLOAT Place = (Difference | Axis) / (Axis | Axis);
		Lowest = Min(Lowest, Place);
		Highest = Max(Highest, Place);
	}
	_WORD Ends[2] = {Mean.Plus(Axis, Highest).Pack(), Mean.Plus(Axis, Lowest).Pack()};
	if (Ends[0] < Ends[1])
		Exchange(Ends[0], Ends[1]);

	DWORD Choices = 0;
	if (Ends[0] != Ends[1])
	{
		const FBlockColor First(Ends[0]), Second(Ends[1]), Way = Second.Plus(First, -1.f);
		const FBlockColor Palette[4] = {First, Second, First.Plus(Way, 1.f / 3.f), First.Plus(Way, 2.f / 3.f)};
		for (INT Texel = 0; Texel < 16; ++Texel)
		{
			INT Nearest = 0;
			FLOAT Least = 1.e30f;
			for (INT Choice = 0; Choice < 4; ++Choice)
			{
				const FBlockColor Error = Palette[Choice].Plus(Texels[Texel], -1.f);
				if ((Error | Error) < Least)
				{
					Least = Error | Error;
					Nearest = Choice;
				}
			}
			Choices |= (DWORD)Nearest << (2 * Texel);
		}
	}
	appMemcpy(Dest, Ends, 4);
	appMemcpy(Dest + 4, &Choices, 4);
}

void Compress(const TArray<FColor>& Texels, INT Width, INT Height, UBOOL WithAlpha, TArray<BYTE>& Data)
{
	const INT BlockSize = WithAlpha ? 16 : 8;
	Data.Empty();
	Data.Add(Width / 4 * (Height / 4) * BlockSize);

	BYTE* Dest = &Data(0);
	for (INT Y = 0; Y < Height; Y += 4)
	{
		for (INT X = 0; X < Width; X += 4, Dest += BlockSize)
		{
			FColor Block[16];
			for (INT Texel = 0; Texel < 16; ++Texel)
				Block[Texel] = Texels((Y + Texel / 4) * Width + X + Texel % 4);
			for (INT Texel = 0; WithAlpha && Texel < 16; Texel += 2)
				Dest[Texel / 2] = Block[Texel].A >> 4 | (Block[Texel + 1].A & 0xf0);
			CompressColors(Block, Dest + BlockSize - 8);
		}
	}
}

// For walls that are far away. Each texel is the mean of four.
TArray<FColor> Halve(const TArray<FColor>& Texels, INT Width, INT Height)
{
	TArray<FColor> Result;
	for (INT Y = 0; Y < Height; Y += 2)
	{
		for (INT X = 0; X < Width; X += 2)
		{
			const FColor* Upper = &Texels(Y * Width + X);
			const FColor* Lower = Upper + Width;
			const auto Mean = [&](BYTE FColor::*Channel)
			{
				return (BYTE)((Upper[0].*Channel + Upper[1].*Channel + Lower[0].*Channel + Lower[1].*Channel + 2) / 4);
			};
			FColor Texel;
			Texel.R = Mean(&FColor::R);
			Texel.G = Mean(&FColor::G);
			Texel.B = Mean(&FColor::B);
			Texel.A = Mean(&FColor::A);
			Result.AddItem(Texel);
		}
	}
	return Result;
}

}

void UModel::CompressLightmaps()
{
	guard(UModel::CompressLightmaps);

	const FRebuildOptions* Options = GRebuildTools.GetCurrent();
	const INT Width = LIGHTMAP_TEXTURE_WIDTH, Height = LIGHTMAP_TEXTURE_HEIGHT;

	GWarn->BeginSlowTask(TEXT("Compressing lightmaps..."), 1);
	for (INT Index = 0; Index < LightMapTextures.Num(); ++Index)
	{
		FLightMapTexture& Texture = LightMapTextures(Index);
		FStaticLightMapTexture& Finished = Texture.StaticTexture;
		GWarn->StatusUpdatef(Index, LightMapTextures.Num(), TEXT("Compressing lightmaps..."));
		if (Finished.Revision == Texture.Revision)
			continue;

		if (Options->LightmapFormat == TEXF_RGBA8)		// The light is put together while drawing.
		{
			Finished.Data[0].Empty();
			Finished.Data[1].Empty();
			continue;
		}

		TArray<FColor> Texels;
		Texels.AddZeroed(Width * Height);
		for (INT Which : Texture.LightMaps)
		{
			FLightMap& LightMap = LightMaps(Which);
			LightMap.Level = Texture.Level;
			LightMap.GetTextureData(0, &Texels(LightMap.OffsetX + LightMap.OffsetY * Width), Width * sizeof(FColor), TEXF_RGBA8, 0);
		}
		if (Options->SaveOutLightmaps)
			appCreateBitmap(TEXT("LM-"), Width, Height, (DWORD*)&Texels(0));

		const UBOOL WithAlpha = Options->LightmapFormat == TEXF_DXT3;
		Compress(Texels, Width, Height, WithAlpha, Finished.Data[0]);
		Compress(Halve(Texels, Width, Height), Width / 2, Height / 2, WithAlpha, Finished.Data[1]);
		Finished.Width = Width;
		Finished.Height = Height;
		Finished.Format = WithAlpha ? TEXF_DXT3 : TEXF_DXT1;
		Finished.Revision = Texture.Revision;
		Finished.bSingleMip = 0;
	}
	GWarn->EndSlowTask();

	unguard;
}
