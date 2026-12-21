#include "XactAudio.h"

#include <algorithm>
#include <cstdio>

namespace
{
	uint16_t Read16(const uint8_t* Data)
	{
		return uint16_t(Data[0]) | uint16_t(Data[1]) << 8;
	}

	uint32_t Read32(const uint8_t* Data)
	{
		return uint32_t(Data[0]) | uint32_t(Data[1]) << 8 | uint32_t(Data[2]) << 16 | uint32_t(Data[3]) << 24;
	}

	bool Range(size_t Offset, size_t Length, size_t Size)
	{
		return Offset <= Size && Length <= Size - Offset;
	}

	bool Fail(FXactMusic& Output, std::string& Error, const char* Message)
	{
		Output = FXactMusic();
		Error = Message;
		return false;
	}
}

bool DecodeXboxAdpcm(const void* Data, size_t Size, int Channels, int SampleRate, FXactMusic& Output, std::string& Error)
{
	Output = FXactMusic();
	Error.clear();
	if (!Data || Channels < 1 || Channels > 2 || SampleRate <= 0)
		return Fail(Output, Error, "Invalid Xbox ADPCM stream parameters");
	const uint8_t* Bytes = static_cast<const uint8_t*>(Data);
	const size_t BlockBytes = 36 * size_t(Channels);
	const size_t ChannelSamples = 64;
	const size_t WaveSize = Size - Size % BlockBytes;
	if (!WaveSize)
		return Fail(Output, Error, "Invalid Xbox ADPCM wave size");
	const size_t Blocks = WaveSize / BlockBytes;
	if (Blocks > SIZE_MAX / (ChannelSamples * size_t(Channels)))
		return Fail(Output, Error, "XACT sample count overflow");

	static const int StepTable[89] = {
		7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45,
		50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230,
		253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963,
		1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327,
		3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442,
		11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767
	};
	static const int IndexTable[16] = {-1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8};

	Output.Channels = Channels;
	Output.SampleRate = SampleRate;
	Output.Samples.resize(Blocks * ChannelSamples * size_t(Channels));
	size_t OutputOffset = 0;
	for (size_t Block = 0; Block < WaveSize; Block += BlockBytes)
	{
		const uint8_t* Input = Bytes + Block;
		for (int Channel = 0; Channel < Channels; ++Channel)
		{
			const uint8_t* Header = Input + Channel * 4;
			int Predictor = int16_t(Read16(Header));
			int StepIndex = Read16(Header + 2);
			if (StepIndex >= 89)
				return Fail(Output, Error, "Invalid Xbox ADPCM step index");
			Output.Samples[OutputOffset + Channel] = int16_t(Predictor);
			for (int Group = 0; Group < 8; ++Group)
			{
				const uint8_t* Nibbles = Input + Channels * 4 + Group * Channels * 4 + Channel * 4;
				for (int Sample = 1; Sample <= 8; ++Sample)
				{
					if (Group == 7 && Sample == 8)
						continue;
					const int Packed = Nibbles[(Sample - 1) / 2];
					const int Delta = (Sample - 1) & 1 ? Packed >> 4 : Packed & 15;
					const int Step = StepTable[StepIndex];
					const int Difference = ((2 * (Delta & 7) + 1) * Step) >> 3;
					Predictor = std::clamp(Predictor + (Delta & 8 ? -Difference : Difference), -32768, 32767);
					StepIndex = std::clamp(StepIndex + IndexTable[Delta], 0, 88);
					Output.Samples[OutputOffset + (Group * 8 + Sample) * Channels + Channel] = int16_t(Predictor);
				}
			}
		}
		OutputOffset += ChannelSamples * Channels;
	}
	return true;
}

bool DecodeXactMusic(const void* Data, size_t Size, FXactMusic& Output, std::string& Error)
{
	Output = FXactMusic();
	Error.clear();
	const uint8_t* Bytes = static_cast<const uint8_t*>(Data);
	if (!Bytes || !Range(0, 84, Size) || Read32(Bytes) != 0x444e4257 || Read32(Bytes + 4) != 3)
		return Fail(Output, Error, "Not an Xbox XACT1 wave bank");
	if (Read32(Bytes + 8) != 40 || Read32(Bytes + 16) != 80 ||
		(Read32(Bytes + 40) & 0x00020001) != 0x00020001 || Read32(Bytes + 44) != 1 || Read32(Bytes + 64) != 4)
		return Fail(Output, Error, "Unsupported XACT music bank layout");
	const uint32_t Alignment = Read32(Bytes + 72);
	const uint32_t DataOffset = Read32(Bytes + 32);
	const uint32_t DataSize = Read32(Bytes + 36);
	const uint32_t Entry = Read32(Bytes + 80);
	if (!Alignment || !Range(DataOffset, DataSize, Size))
		return Fail(Output, Error, "Invalid XACT wave-data bounds");
	const uint64_t RelativeOffset = uint64_t(Entry & 0x1fffff) * Alignment;
	const uint64_t Padding = (Entry >> 21) & 0x7ff;
	if (RelativeOffset > DataSize || Padding > DataSize - RelativeOffset)
		return Fail(Output, Error, "Invalid compact XACT wave entry");
	const uint64_t WaveSize64 = DataSize - RelativeOffset - Padding;
	if (WaveSize64 > SIZE_MAX)
		return Fail(Output, Error, "XACT wave is too large");
	const size_t WaveOffset = DataOffset + size_t(RelativeOffset);
	size_t WaveSize = size_t(WaveSize64);
	if (Range(WaveOffset, 4, Size) && Bytes[WaveOffset] == 0x30 && Bytes[WaveOffset + 1] == 0x26 && Bytes[WaveOffset + 2] == 0xb2 && Bytes[WaveOffset + 3] == 0x75)
		return DecodeFFmpegAudio(Bytes + WaveOffset, WaveSize, Output, Error);
	return DecodeXboxAdpcm(Bytes + WaveOffset, WaveSize, 2, 44100, Output, Error);
}

bool LoadXactMusic(const char* Filename, FXactMusic& Output, std::string& Error)
{
	Output = FXactMusic();
	Error.clear();
	if (!Filename)
		return Fail(Output, Error, "Missing XACT filename");
	FILE* File = fopen(Filename, "rb");
	if (!File)
		return Fail(Output, Error, "Unable to open XACT wave bank");
	if (fseek(File, 0, SEEK_END) != 0)
	{
		fclose(File);
		return Fail(Output, Error, "Unable to seek XACT wave bank");
	}
	const long Length = ftell(File);
	if (Length < 0 || fseek(File, 0, SEEK_SET) != 0)
	{
		fclose(File);
		return Fail(Output, Error, "Invalid XACT wave bank size");
	}
	const size_t ByteCount = size_t(Length);
	std::vector<uint8_t> Data(ByteCount);
	const bool Read = Data.empty() || fread(Data.data(), 1, Data.size(), File) == Data.size();
	fclose(File);
	if (!Read)
		return Fail(Output, Error, "Unable to read XACT wave bank");
	return DecodeXactMusic(Data.data(), Data.size(), Output, Error);
}
