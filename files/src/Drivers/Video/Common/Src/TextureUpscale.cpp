// Original source: AMD FidelityFX Super Resolution 1, Copyright (c) 2021 Advanced Micro Devices, Inc., MIT license, see NOTICE.md.
// The filter is its edge adaptive upsampling (EASU).
#include "TextureUpscale.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace
{
typedef float FColor4 __attribute__((vector_size(16)));

struct FImage
{
	int Width;
	int Height;
	std::vector<FColor4> Pixels;
	FImage(int InWidth, int InHeight) : Width(InWidth), Height(InHeight), Pixels(size_t(InWidth) * InHeight) {}
	FColor4& At(int X, int Y) { return Pixels[size_t(Y) * Width + X]; }
	const FColor4& At(int X, int Y) const { return Pixels[size_t(Y) * Width + X]; }
};

FColor4 Splat(float Value) { return FColor4{Value, Value, Value, Value}; }
FColor4 Min4(FColor4 A, FColor4 B) { return A < B ? A : B; }
FColor4 Max4(FColor4 A, FColor4 B) { return A > B ? A : B; }
float Dot4(FColor4 A, FColor4 B) { return A[0] * B[0] + A[1] * B[1] + A[2] * B[2] + A[3] * B[3]; }
int StrongestLane(FColor4 A)
{
	int Best = 0;
	for (int Lane = 1; Lane < 4; ++Lane)
		if (A[Lane] > A[Best])
			Best = Lane;
	return Best;
}

FColor4 From565(int Value)
{
	const int R = Value >> 11 & 31, G = Value >> 5 & 63, B = Value & 31;
	return FColor4{float(R << 3 | R >> 2), float(G << 2 | G >> 4), float(B << 3 | B >> 2), 255.f};
}

void GetPalette(int First, int Second, bool FourColors, FColor4 Palette[4])
{
	Palette[0] = From565(First);
	Palette[1] = From565(Second);
	if (FourColors)
	{
		Palette[2] = (Palette[0] * 2.f + Palette[1]) / 3.f;
		Palette[3] = (Palette[0] + Palette[1] * 2.f) / 3.f;
	}
	else
	{
		Palette[2] = (Palette[0] + Palette[1]) / 2.f;
		Palette[3] = Splat(0.f);
	}
}

void DecodeColors(const uint8_t* Block, bool AllowThree, bool Transparent, FColor4 Pixels[16])
{
	const int First = Block[0] | Block[1] << 8, Second = Block[2] | Block[3] << 8;
	const uint32_t Indices = Block[4] | Block[5] << 8 | Block[6] << 16 | uint32_t(Block[7]) << 24;
	FColor4 Palette[4];
	GetPalette(First, Second, !AllowThree || First > Second, Palette);
	if (!Transparent)
		Palette[3][3] = 255.f;
	for (int Index = 0; Index < 16; ++Index)
		Pixels[Index] = Palette[Indices >> Index * 2 & 3];
}

void GetAlphaPalette(int First, int Second, int Palette[8])
{
	Palette[0] = First;
	Palette[1] = Second;
	const int Steps = First > Second ? 7 : 5;
	for (int Index = 1; Index < Steps; ++Index)
		Palette[Index + 1] = (First * (Steps - Index) + Second * Index + Steps / 2) / Steps;
	if (Steps == 5)
	{
		Palette[6] = 0;
		Palette[7] = 255;
	}
}

void DecodeBlock(const uint8_t* Block, ETextureEncoding Encoding, FColor4 Pixels[16])
{
	if (Encoding == ETextureEncoding::BC1 || Encoding == ETextureEncoding::BC1Alpha)
	{
		DecodeColors(Block, true, Encoding == ETextureEncoding::BC1Alpha, Pixels);
		return;
	}
	DecodeColors(Block + 8, false, false, Pixels);
	if (Encoding == ETextureEncoding::BC2)
	{
		for (int Index = 0; Index < 16; ++Index)
			Pixels[Index][3] = float((Block[Index / 2] >> (Index & 1) * 4 & 15) * 17);
		return;
	}
	int Palette[8];
	GetAlphaPalette(Block[0], Block[1], Palette);
	uint64_t Indices = 0;
	for (int Byte = 0; Byte < 6; ++Byte)
		Indices |= uint64_t(Block[2 + Byte]) << Byte * 8;
	for (int Index = 0; Index < 16; ++Index)
		Pixels[Index][3] = float(Palette[Indices >> Index * 3 & 7]);
}

int ToByte(float Value) { return int(std::min(std::max(Value, 0.f), 255.f) + 0.5f); }

struct FBitWriter
{
	uint8_t* Data;
	int Position = 0;
	void Add(uint32_t Value, int Bits)
	{
		for (int Bit = 0; Bit < Bits; ++Bit, ++Position)
			Data[Position / 8] |= uint8_t((Value >> Bit & 1) << Position % 8);
	}
};

// The end points of the line through the colors along which they differ most. Lanes that Use leaves out are ignored.
void FindLine(const FColor4 Pixels[16], FColor4 Use, FColor4& Start, FColor4& End)
{
	FColor4 Low = Pixels[0], High = Pixels[0], Mean = Splat(0.f);
	for (int Index = 0; Index < 16; ++Index)
	{
		Low = Min4(Low, Pixels[Index]);
		High = Max4(High, Pixels[Index]);
		Mean += Pixels[Index] / 16.f;
	}
	FColor4 Axis = (High - Low) * Use;
	for (int Step = 0; Step < 4; ++Step)
	{
		FColor4 Next = Splat(0.f);
		for (int Index = 0; Index < 16; ++Index)
		{
			const FColor4 Difference = (Pixels[Index] - Mean) * Use;
			// The first step has no signs yet, the strongest lane gives them.
			const float Along = Step ? Dot4(Difference, Axis) : Difference[StrongestLane(Axis)];
			Next += Difference * Along;
		}
		const float Length = std::sqrt(Dot4(Next, Next));
		if (Length < 1e-4f)
			break;
		Axis = Next / Length;
	}
	Axis /= std::max(std::sqrt(Dot4(Axis, Axis)), 1e-6f);
	float First = 0.f, Last = 0.f;
	for (int Index = 0; Index < 16; ++Index)
	{
		const float Along = Dot4((Pixels[Index] - Mean) * Use, Axis);
		First = std::min(First, Along);
		Last = std::max(Last, Along);
	}
	Start = Min4(Max4(Mean + Axis * First, Splat(0.f)), Splat(255.f));
	End = Min4(Max4(Mean + Axis * Last, Splat(0.f)), Splat(255.f));
}

// Picks the step between the end points for every pixel and returns the squared error.
float FindSteps(const FColor4 Pixels[16], FColor4 Use, FColor4 Start, FColor4 End, const int* Weights, int Count, int Steps[16])
{
	FColor4 Palette[16];
	for (int Step = 0; Step < Count; ++Step)
		for (int Lane = 0; Lane < 4; ++Lane)
			Palette[Step][Lane] = float((int(Start[Lane]) * (64 - Weights[Step]) + int(End[Lane]) * Weights[Step] + 32) >> 6);
	const FColor4 Line = (End - Start) * Use;
	const float Scale = float(Count - 1) / std::max(Dot4(Line, Line), 1e-6f);
	float Error = 0.f;
	for (int Index = 0; Index < 16; ++Index)
	{
		const int Near = int(std::min(std::max(Dot4(Pixels[Index] - Start, Line) * Scale, 0.f), float(Count - 1)));
		float Best = 1e30f;
		for (int Step = std::max(Near - 1, 0); Step <= std::min(Near + 2, Count - 1); ++Step)
		{
			const FColor4 Difference = (Pixels[Index] - Palette[Step]) * Use;
			const float Distance = Dot4(Difference, Difference);
			if (Distance < Best)
			{
				Best = Distance;
				Steps[Index] = Step;
			}
		}
		Error += Best;
	}
	return Error;
}

// The first index of a block is stored without its highest bit, which has to be zero.
template <class T> void OrderEnds(T& Start, T& End, int Count, int Steps[16])
{
	if (Steps[0] < Count / 2)
		return;
	std::swap(Start, End);
	for (int Index = 0; Index < 16; ++Index)
		Steps[Index] = Count - 1 - Steps[Index];
}

// BC7 with one line through the colors (mode 6), or with alpha apart from the color (mode 5) where that is closer.
void EncodeBlock(const FColor4 Pixels[16], uint8_t Block[16])
{
	static const int Weights4[16] = {0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64};
	static const int Weights2[4] = {0, 21, 43, 64};
	const FColor4 All = Splat(1.f), Color = {1.f, 1.f, 1.f, 0.f}, Alpha = {0.f, 0.f, 0.f, 1.f};
	memset(Block, 0, 16);
	FBitWriter Bits{Block};
	FColor4 Start, End;
	FindLine(Pixels, All, Start, End);
	const auto Quantize = [](FColor4 Value)
	{
		// Seven bits a lane and a lowest bit that all lanes share.
		FColor4 Best = Splat(0.f);
		float BestError = 1e30f;
		for (int Low = 0; Low < 2; ++Low)
		{
			FColor4 Result;
			for (int Lane = 0; Lane < 4; ++Lane)
				Result[Lane] = float(std::min(std::max(int((Value[Lane] - Low) / 2.f + 0.5f), 0), 127) * 2 + Low);
			// Opaque has to stay opaque.
			const float Error = Dot4(Value - Result, Value - Result) + (Value[3] >= 254.5f && Result[3] < 255.f ? 1e6f : 0.f);
			if (Error < BestError)
			{
				BestError = Error;
				Best = Result;
			}
		}
		return Best;
	};
	FColor4 Ends[2] = {Quantize(Start), Quantize(End)};
	int Steps[16];
	const float Error = FindSteps(Pixels, All, Ends[0], Ends[1], Weights4, 16, Steps);
	float LowAlpha = 255.f, HighAlpha = 0.f;
	for (int Index = 0; Index < 16; ++Index)
	{
		LowAlpha = std::min(LowAlpha, Pixels[Index][3]);
		HighAlpha = std::max(HighAlpha, Pixels[Index][3]);
	}
	if (HighAlpha - LowAlpha >= 1.f && Error > 16.f)
	{
		FindLine(Pixels, Color, Start, End);
		FColor4 ColorEnds[2] = {Start, End}, AlphaEnds[2] = {Splat(float(ToByte(LowAlpha))), Splat(float(ToByte(HighAlpha)))};
		for (FColor4& Value : ColorEnds)
			for (int Lane = 0; Lane < 3; ++Lane)
			{
				const int Short = int(Value[Lane] * 127.f / 255.f + 0.5f);
				Value[Lane] = float(Short << 1 | Short >> 6);
			}
		int ColorSteps[16], AlphaSteps[16];
		if (FindSteps(Pixels, Color, ColorEnds[0], ColorEnds[1], Weights2, 4, ColorSteps) +
			FindSteps(Pixels, Alpha, AlphaEnds[0], AlphaEnds[1], Weights2, 4, AlphaSteps) < Error)
		{
			OrderEnds(ColorEnds[0], ColorEnds[1], 4, ColorSteps);
			OrderEnds(AlphaEnds[0], AlphaEnds[1], 4, AlphaSteps);
			Bits.Add(1 << 5, 8);
			for (int Lane = 0; Lane < 3; ++Lane)
				for (const FColor4& Value : ColorEnds)
					Bits.Add(uint32_t(Value[Lane]) >> 1, 7);
			for (const FColor4& Value : AlphaEnds)
				Bits.Add(uint32_t(Value[3]), 8);
			for (int Index = 0; Index < 16; ++Index)
				Bits.Add(ColorSteps[Index], Index ? 2 : 1);
			for (int Index = 0; Index < 16; ++Index)
				Bits.Add(AlphaSteps[Index], Index ? 2 : 1);
			return;
		}
	}
	OrderEnds(Ends[0], Ends[1], 16, Steps);
	Bits.Add(1 << 6, 7);
	for (int Lane = 0; Lane < 4; ++Lane)
		for (const FColor4& Value : Ends)
			Bits.Add(uint32_t(Value[Lane]) >> 1, 7);
	for (const FColor4& Value : Ends)
		Bits.Add(uint32_t(Value[0]) & 1, 1);
	for (int Index = 0; Index < 16; ++Index)
		Bits.Add(Steps[Index], Index ? 4 : 3);
}

size_t BlockBytes(ETextureEncoding Encoding)
{
	return Encoding == ETextureEncoding::BC1 || Encoding == ETextureEncoding::BC1Alpha ? 8 : 16;
}

FImage Decode(const std::vector<uint8_t>& Data, int Width, int Height, ETextureEncoding Encoding)
{
	FImage Image(Width, Height);
	if (Encoding == ETextureEncoding::RGBA8)
	{
		// The engine has blue first.
		for (size_t Index = 0; Index < Image.Pixels.size(); ++Index)
			Image.Pixels[Index] = FColor4{float(Data[Index * 4 + 2]), float(Data[Index * 4 + 1]), float(Data[Index * 4]), float(Data[Index * 4 + 3])};
		return Image;
	}
	const uint8_t* Block = Data.data();
	for (int Y = 0; Y < Height; Y += 4)
		for (int X = 0; X < Width; X += 4, Block += BlockBytes(Encoding))
		{
			FColor4 Pixels[16];
			DecodeBlock(Block, Encoding, Pixels);
			for (int Index = 0; Index < 16; ++Index)
				if (X + (Index & 3) < Width && Y + Index / 4 < Height)
					Image.At(X + (Index & 3), Y + Index / 4) = Pixels[Index];
		}
	return Image;
}

std::vector<uint8_t> Encode(const FImage& Image, ETextureEncoding Encoding)
{
	if (Encoding == ETextureEncoding::RGBA8)
	{
		std::vector<uint8_t> Data(Image.Pixels.size() * 4);
		for (size_t Index = 0; Index < Image.Pixels.size(); ++Index)
			for (int Channel = 0; Channel < 4; ++Channel)
				Data[Index * 4 + Channel] = uint8_t(ToByte(Image.Pixels[Index][Channel == 3 ? 3 : 2 - Channel]));
		return Data;
	}
	std::vector<uint8_t> Data(size_t((Image.Width + 3) / 4) * ((Image.Height + 3) / 4) * 16);
	uint8_t* Block = Data.data();
	for (int Y = 0; Y < Image.Height; Y += 4)
		for (int X = 0; X < Image.Width; X += 4, Block += 16)
		{
			FColor4 Pixels[16];
			for (int Index = 0; Index < 16; ++Index)
				Pixels[Index] = Image.At(std::min(X + (Index & 3), Image.Width - 1), std::min(Y + Index / 4, Image.Height - 1));
			EncodeBlock(Pixels, Block);
		}
	return Data;
}

int Address(int Value, int Size, bool Wrap)
{
	return Wrap ? (Value % Size + Size) % Size : std::min(std::max(Value, 0), Size - 1);
}

// The texels that are cut out are black. Around the shape they get its color, so that it has no dark edge. Least is the
// opacity of those that belong to the shape.
void SpreadColor(FImage& Image, bool WrapU, bool WrapV, float Least)
{
	const FImage Source = Image;
	for (int Y = 0; Y < Image.Height; ++Y)
		for (int X = 0; X < Image.Width; ++X)
		{
			if (Source.At(X, Y)[3] >= Least)
				continue;
			FColor4 Sum = Splat(0.f);
			for (int DY = -1; DY <= 1; ++DY)
				for (int DX = -1; DX <= 1; ++DX)
				{
					const FColor4 Near = Source.At(Address(X + DX, Image.Width, WrapU), Address(Y + DY, Image.Height, WrapV));
					if (Near[3] >= Least)
						Sum += FColor4{Near[0], Near[1], Near[2], 255.f};
				}
			if (Sum[3] > 0.f)
			{
				Sum *= 255.f / Sum[3];
				Sum[3] = 0.f;
				Image.At(X, Y) = Sum;
			}
		}
}

float Luma(FColor4 Color)
{
	return (Color[0] * 0.5f + Color[1] + Color[2] * 0.5f + Color[3] * 2.f) / 255.f;
}

// The texels around the position, in the order of EASU:
//   b c        0 1
// e f g h    2 3 4 5
// i j k l    6 7 8 9
//   n o       10 11
const int TapX[12] = {0, 1, -1, 0, 1, 2, -1, 0, 1, 2, 0, 1};
const int TapY[12] = {-1, -1, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2};

FColor4 FilterEdgeAdaptive(const FColor4 Texels[12], const float Lumas[12], float PX, float PY)
{
	static const int Crosses[4][5] = {{0, 2, 3, 4, 7}, {1, 3, 4, 5, 8}, {3, 6, 7, 8, 10}, {4, 7, 8, 9, 11}}; // up, left, middle, right, down
	const float Weights[4] = {(1.f - PX) * (1.f - PY), PX * (1.f - PY), (1.f - PX) * PY, PX * PY};
	float DirectionX = 0.f, DirectionY = 0.f, Length = 0.f;
	for (int Index = 0; Index < 4; ++Index)
	{
		const float Up = Lumas[Crosses[Index][0]], Left = Lumas[Crosses[Index][1]], Middle = Lumas[Crosses[Index][2]];
		const float Right = Lumas[Crosses[Index][3]], Down = Lumas[Crosses[Index][4]];
		const float SlopeX = Right - Left, SlopeY = Down - Up;
		const float PeakX = std::max(std::abs(Right - Middle), std::abs(Middle - Left));
		const float PeakY = std::max(std::abs(Down - Middle), std::abs(Middle - Up));
		const float StraightX = std::min(std::abs(SlopeX) / std::max(PeakX, 1.f / 32768.f), 1.f);
		const float StraightY = std::min(std::abs(SlopeY) / std::max(PeakY, 1.f / 32768.f), 1.f);
		DirectionX += SlopeX * Weights[Index];
		DirectionY += SlopeY * Weights[Index];
		Length += (StraightX * StraightX + StraightY * StraightY) * Weights[Index];
	}
	const float Square = DirectionX * DirectionX + DirectionY * DirectionY;
	if (Square < 1.f / 32768.f)
	{
		DirectionX = 1.f;
		DirectionY = 0.f;
	}
	else
	{
		const float Scale = 1.f / std::sqrt(Square);
		DirectionX *= Scale;
		DirectionY *= Scale;
	}
	Length *= 0.5f;
	Length *= Length;
	const float Diagonal = 1.f / std::max(std::abs(DirectionX), std::abs(DirectionY));
	const float StretchX = 1.f + (Diagonal - 1.f) * Length, StretchY = 1.f - 0.5f * Length;
	const float Lobe = 0.5f - 0.29f * Length, Limit = 1.f / Lobe;
	FColor4 Color = Splat(0.f);
	float Total = 0.f;
	for (int Tap = 0; Tap < 12; ++Tap)
	{
		const float X = TapX[Tap] - PX, Y = TapY[Tap] - PY;
		const float TurnedX = (X * DirectionX + Y * DirectionY) * StretchX, TurnedY = (Y * DirectionX - X * DirectionY) * StretchY;
		const float Distance = std::min(TurnedX * TurnedX + TurnedY * TurnedY, Limit);
		const float Base = 0.4f * Distance - 1.f, Window = Lobe * Distance - 1.f;
		const float Weight = (1.5625f * Base * Base - 0.5625f) * Window * Window;
		Color += Texels[Tap] * Weight;
		Total += Weight;
	}
	const FColor4 Low = Min4(Min4(Texels[3], Texels[4]), Min4(Texels[7], Texels[8]));
	const FColor4 High = Max4(Max4(Texels[3], Texels[4]), Max4(Texels[7], Texels[8]));
	// Sharpened as in the shader.
	const FColor4 Plain = (Texels[3] * (1.f - PX) + Texels[4] * PX) * (1.f - PY) + (Texels[7] * (1.f - PX) + Texels[8] * PX) * PY;
	const float Sharpen = std::min(std::max(Luma(High - Low) * 6.f, 0.4f), 2.f);
	return Min4(Max4(Plain + (Color / Total - Plain) * Sharpen, Low), High);
}

FImage Upscale(const FImage& Source, bool WrapU, bool WrapV)
{
	FImage Result(Source.Width * 2, Source.Height * 2);
	std::vector<float> Lumas(Source.Pixels.size());
	for (size_t Index = 0; Index < Lumas.size(); ++Index)
		Lumas[Index] = Luma(Source.Pixels[Index]);
	// Four pixels share the texels around the corner of a texel.
	for (int Y = -1; Y < Source.Height; ++Y)
		for (int X = -1; X < Source.Width; ++X)
		{
			FColor4 Texels[12];
			float TexelLumas[12];
			for (int Tap = 0; Tap < 12; ++Tap)
			{
				const size_t Index = size_t(Address(Y + TapY[Tap], Source.Height, WrapV)) * Source.Width + Address(X + TapX[Tap], Source.Width, WrapU);
				Texels[Tap] = Source.Pixels[Index];
				TexelLumas[Tap] = Lumas[Index];
			}
			for (int Quarter = 0; Quarter < 4; ++Quarter)
			{
				const int OutX = X * 2 + 1 + (Quarter & 1), OutY = Y * 2 + 1 + Quarter / 2;
				if (OutX >= 0 && OutY >= 0 && OutX < Result.Width && OutY < Result.Height)
					Result.At(OutX, OutY) = FilterEdgeAdaptive(Texels, TexelLumas, Quarter & 1 ? 0.75f : 0.25f, Quarter / 2 ? 0.75f : 0.25f);
			}
		}
	return Result;
}
}

void UpscaleTexture(FTextureUpscaleJob& Job)
{
	// All levels have to be in the same format.
	std::vector<std::vector<uint8_t>> Mips;
	for (size_t Level = 0; Level < Job.Mips.size(); ++Level)
	{
		FImage Source = Decode(Job.Mips[Level], std::max(Job.Width >> Level, 1), std::max(Job.Height >> Level, 1), Job.Encoding);
		if (!Level)
		{
			FImage Larger = Source;
			if (Job.Encoding == ETextureEncoding::BC1Alpha)
				SpreadColor(Larger, Job.WrapU, Job.WrapV, 128.f);
			else if (Job.Encoding == ETextureEncoding::BC2 && Job.Passes > 1)
				SpreadColor(Larger, Job.WrapU, Job.WrapV, 1.f);
			for (int Pass = 0; Pass < Job.Passes; ++Pass)
			{
				Larger = Upscale(Larger, Job.WrapU, Job.WrapV);
				Mips.insert(Mips.begin(), Encode(Larger, Job.Result));
			}
		}
		Mips.push_back(Encode(Source, Job.Result));
		Job.Mips[Level] = std::vector<uint8_t>();
	}
	Job.Mips = std::move(Mips);
	Job.Width <<= Job.Passes;
	Job.Height <<= Job.Passes;
}

namespace
{
struct FUpscaledHeader
{
	uint32_t Magic, Checksum;
	int32_t Width, Height, Result, Encoding, WrapU, WrapV, Levels;
};

// Changes with the way pictures are upscaled.
const uint32_t UpscaledMagic = 0x31505541;

size_t LevelBytes(ETextureEncoding Encoding, int Width, int Height)
{
	return Encoding == ETextureEncoding::RGBA8 ? size_t(Width) * Height * 4 : size_t((Width + 3) / 4) * ((Height + 3) / 4) * BlockBytes(Encoding);
}
}

std::vector<uint8_t> PackUpscaled(const FTextureUpscaleJob& Job)
{
	const FUpscaledHeader Header = {UpscaledMagic, Job.Checksum, Job.Width, Job.Height, int(Job.Result), int(Job.Encoding), Job.WrapU, Job.WrapV, int(Job.Mips.size())};
	std::vector<uint8_t> Data((const uint8_t*)&Header, (const uint8_t*)(&Header + 1));
	for (const std::vector<uint8_t>& Level : Job.Mips)
		Data.insert(Data.end(), Level.begin(), Level.end());
	return Data;
}

bool UnpackUpscaled(FTextureUpscaleJob& Job, const uint8_t* Data, size_t Size)
{
	const FUpscaledHeader Wanted = {UpscaledMagic, Job.Checksum, Job.Width << Job.Passes, Job.Height << Job.Passes, int(Job.Result), int(Job.Encoding),
		Job.WrapU, Job.WrapV, int(Job.Mips.size()) + Job.Passes};
	if (Size < sizeof(Wanted) || memcmp(Data, &Wanted, sizeof(Wanted)))
		return false;
	std::vector<std::vector<uint8_t>> Mips;
	size_t Place = sizeof(Wanted);
	for (int Level = 0; Level < Wanted.Levels; ++Level)
	{
		const size_t Bytes = LevelBytes(Job.Result, std::max(Wanted.Width >> Level, 1), std::max(Wanted.Height >> Level, 1));
		if (Size - Place < Bytes)
			return false;
		Mips.emplace_back(Data + Place, Data + Place + Bytes);
		Place += Bytes;
	}
	if (Place != Size)
		return false;
	Job.Mips = std::move(Mips);
	Job.Width = Wanted.Width;
	Job.Height = Wanted.Height;
	Job.Loaded = true;
	return true;
}

std::vector<uint8_t> DecodeTexture(const std::vector<uint8_t>& Data, int Width, int Height, ETextureEncoding Encoding)
{
	return Encode(Decode(Data, Width, Height, Encoding), ETextureEncoding::RGBA8);
}

FTextureUpscaler::~FTextureUpscaler()
{
	{
		std::lock_guard<std::mutex> Lock(Mutex);
		Stopping = true;
	}
	Wake.notify_all();
	for (std::thread& Worker : Workers)
		Worker.join();
}

void FTextureUpscaler::Add(FTextureUpscaleJob&& Job)
{
	if (Job.Loaded)
	{
		std::lock_guard<std::mutex> Lock(Mutex);
		FinishedBytes += Job.Mips[0].size();
		Finished.push_back(std::move(Job));
		return;
	}
	if (Workers.empty())
		for (unsigned Count = std::clamp(std::thread::hardware_concurrency() / 2, 1u, 8u); Count; --Count)
			Workers.emplace_back([this] { Work(); });
	{
		std::lock_guard<std::mutex> Lock(Mutex);
		Waiting.push_back(std::move(Job));
	}
	Wake.notify_one();
}

bool FTextureUpscaler::Take(FTextureUpscaleJob& Job)
{
	{
		std::lock_guard<std::mutex> Lock(Mutex);
		if (Finished.empty())
			return false;
		Job = std::move(Finished.front());
		Finished.pop_front();
		FinishedBytes -= Job.Mips[0].size();
	}
	Wake.notify_all();
	return true;
}

void FTextureUpscaler::Clear()
{
	{
		std::lock_guard<std::mutex> Lock(Mutex);
		Waiting.clear();
		Finished.clear();
		FinishedBytes = 0;
		++Generation;
	}
	Wake.notify_all();
}

void FTextureUpscaler::Work()
{
	// Results nobody has taken yet must not fill the memory.
	const size_t MaxFinishedBytes = 64 << 20;
	std::unique_lock<std::mutex> Lock(Mutex);
	while (true)
	{
		Wake.wait(Lock, [&] { return Stopping || (!Waiting.empty() && FinishedBytes < MaxFinishedBytes); });
		if (Stopping)
			return;
		FTextureUpscaleJob Job = std::move(Waiting.front());
		Waiting.pop_front();
		const unsigned Started = Generation;
		Lock.unlock();
		UpscaleTexture(Job);
		Lock.lock();
		if (Started != Generation)
			continue;
		FinishedBytes += Job.Mips[0].size();
		Finished.push_back(std::move(Job));
	}
}
