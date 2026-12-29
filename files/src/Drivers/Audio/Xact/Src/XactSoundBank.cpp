#include "XactSoundBank.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace
{
	uint16_t Read16(const uint8_t* Data) { return uint16_t(Data[0]) | uint16_t(Data[1]) << 8; }
	int16_t ReadS16(const uint8_t* Data) { return int16_t(Read16(Data)); }
	uint32_t Read32(const uint8_t* Data) { return uint32_t(Data[0]) | uint32_t(Data[1]) << 8 | uint32_t(Data[2]) << 16 | uint32_t(Data[3]) << 24; }
	bool Range(size_t Offset, size_t Length, size_t Size) { return Offset <= Size && Length <= Size - Offset; }
	bool Fail(std::string& Error, const char* Message) { Error = Message; return false; }

	bool LoadFile(const char* Filename, std::vector<uint8_t>& Data, std::string& Error)
	{
		Data.clear();
		FILE* File = Filename ? fopen(Filename, "rb") : nullptr;
		if (!File)
			return Fail(Error, "Unable to open XACT bank");
		fseek(File, 0, SEEK_END);
		const long Length = ftell(File);
		fseek(File, 0, SEEK_SET);
		if (Length < 0)
		{
			fclose(File);
			return Fail(Error, "Invalid XACT bank size");
		}
		Data.resize(size_t(Length));
		const bool Success = Data.empty() || fread(Data.data(), 1, Data.size(), File) == Data.size();
		fclose(File);
		return Success || Fail(Error, "Unable to read XACT bank");
	}

	std::string ReadName(const std::vector<uint8_t>& Data, size_t Offset)
	{
		if (Offset >= Data.size())
			return std::string();
		const char* Name = reinterpret_cast<const char*>(Data.data() + Offset);
		return std::string(Name, strnlen(Name, Data.size() - Offset));
	}

	bool ReadWave(const std::vector<uint8_t>& Data, size_t Offset, FXactCue& Cue)
	{
		if (!Range(Offset, 4, Data.size()))
			return false;
		const int Wave = ReadS16(Data.data() + Offset);
		const int WaveBank = ReadS16(Data.data() + Offset + 2);
		if (Wave < 0 || WaveBank < 0)
			return false;
		Cue.Wave = Wave;
		Cue.WaveBank = WaveBank;
		return true;
	}

	bool ReadWaveTable(const std::vector<uint8_t>& Data, size_t Offset, FXactCue& Cue)
	{
		if (!Range(Offset, 4, Data.size()))
			return false;
		const size_t Count = Data[Offset];
		const size_t BankCount = Read16(Data.data() + 0x22);
		if (!Count || Read16(Data.data() + Offset + 2) != Count * 2 || !Range(Offset + 4, Count * 8, Data.size()))
			return false;
		std::vector<FXactWaveChoice> Choices;
		Choices.reserve(Count);
		unsigned Next = 0;
		for (size_t Index = 0; Index < Count; ++Index)
		{
			const uint8_t* Entry = Data.data() + Offset + 4 + Index * 8;
			const FXactWaveChoice Choice{ReadS16(Entry), ReadS16(Entry + 2), Read16(Entry + 4), Read16(Entry + 6)};
			if (Choice.Wave < 0 || Choice.WaveBank < 0 || size_t(Choice.WaveBank) >= BankCount ||
				Choice.First != Next || Choice.Last < Choice.First || Choice.Last > 10000)
				return false;
			Choices.push_back(Choice);
			Next = unsigned(Choice.Last) + 1;
		}
		if (Next != 10001)
			return false;
		Cue.Wave = Choices.front().Wave;
		Cue.WaveBank = Choices.front().WaveBank;
		Cue.PlaylistMode = Data[Offset + 1] >> 5;
		Cue.WaveChoices = std::move(Choices);
		return true;
	}

	// The sound chip of the Xbox leaves 6 dB below full scale for the sum of all voices.
	const float Headroom = 0.5011872f;

	float ReadFloat(const uint8_t* Data)
	{
		const uint32_t Bits = Read32(Data);
		float Value;
		std::memcpy(&Value, &Bits, sizeof(Value));
		return Value;
	}

	bool ResolveCueEntry(const std::vector<uint8_t>& Data, int Entry, FXactCue& Cue)
	{
		const int SimpleCount = Read16(Data.data() + 0x1e);
		if (Entry < 0 || !Range(0x38 + size_t(SimpleCount) * 20 + Entry * 20, 20, Data.size()))
			return false;
		const size_t Offset = 0x38 + size_t(SimpleCount) * 20 + Entry * 20;
		const uint8_t Flags = Data[Offset + 11];
		// Nine bits are the attenuation in steps of 0.16 dB, the others the send to the subwoofer.
		Cue.AuthoredGain = std::pow(10.f, -float(Read16(Data.data() + Offset + 4) & 0x1ff) * (16.f / 2000.f));
		Cue.AuthoredPitch = std::exp2(ReadS16(Data.data() + Offset + 6) / 4096.f);
		if (!(Flags & 0x02))
			Cue.AuthoredGain *= Headroom;
		Cue.Category = Data[Offset + 10] <= 2 ? Data[Offset + 10] : 1;
		Cue.Positional = false;
		// Distance and rolloff are in a table that sounds share, records of 40 bytes.
		const size_t Place = size_t(Read32(Data.data() + 0x10)) + size_t(Read16(Data.data() + Offset + 12)) * 40;
		if ((Flags & 0x01) && Range(Place, 40, Data.size()))
		{
			const float MinDistance = ReadFloat(Data.data() + Place + 8);
			const float Rolloff = ReadFloat(Data.data() + Place + 20);
			if (MinDistance >= 1.f && MinDistance <= 100000.f && Rolloff > 0.f && Rolloff <= 1000.f)
			{
				Cue.Positional = true;
				Cue.MinDistance = MinDistance;
				Cue.Rolloff = Rolloff;
			}
		}
		if (Flags & 0x10)
			return ReadWaveTable(Data, Read32(Data.data() + Offset), Cue);
		if (Flags & 0x08)
			return ReadWave(Data, Offset, Cue);
		const size_t Jump = Read32(Data.data() + Offset);
		if (!Range(Jump, 5, Data.size()))
			return false;
		const int SoundCount = Data[Jump];
		size_t SoundOffset = Read32(Data.data() + Jump + 1) & 0x00ffffff;
		for (int Index = 0; Index < SoundCount; ++Index)
		{
			if (!Range(SoundOffset, 8, Data.size()))
				return false;
			const uint8_t Type = Data[SoundOffset];
			const size_t EventSize = Data[SoundOffset + 4];
			const uint8_t Subflags = Data[SoundOffset + 5];
			const size_t Payload = SoundOffset + 8;
			if (!Range(Payload, EventSize, Data.size()))
				return false;
			if ((Type == 0 || Type == 1) && EventSize >= 4)
			{
				if ((Subflags == 0 || Subflags == 0x40) && ReadWave(Data, Payload, Cue))
				{
					if (Type == 1 && EventSize == 16)
					{
						Cue.PitchLow = ReadS16(Data.data() + Payload + 4);
						Cue.PitchHigh = ReadS16(Data.data() + Payload + 6);
						Cue.VolumeLow = ReadS16(Data.data() + Payload + 8);
						Cue.VolumeHigh = ReadS16(Data.data() + Payload + 10);
					}
					return true;
				}
				if ((Subflags == 4 || Subflags == 0x44) && ReadWaveTable(Data, Read32(Data.data() + Payload), Cue))
					return true;
			}
			SoundOffset = Payload + EventSize;
		}
		return false;
	}
}

int SelectXactWaveChoice(const FXactCue& Cue, uint16_t Roll)
{
	for (size_t Index = 0; Index < Cue.WaveChoices.size(); ++Index)
		if (Roll >= Cue.WaveChoices[Index].First && Roll <= Cue.WaveChoices[Index].Last)
			return int(Index);
	return -1;
}

bool LoadXactSoundCues(const char* Filename, std::vector<FXactCue>& Output, std::string& Error)
{
	Output.clear();
	Error.clear();
	std::vector<uint8_t> Data;
	if (!LoadFile(Filename, Data, Error))
		return false;
	if (!Range(0, 0x38, Data.size()) || Read32(Data.data()) != 0x4b424453 || Read16(Data.data() + 4) != 11)
		return Fail(Error, "Unsupported legacy XACT sound bank");
	const int ComplexCount = Read16(Data.data() + 0x1c);
	const int SimpleCount = Read16(Data.data() + 0x1e);
	const size_t IndexBytes = size_t(SimpleCount) * 20;
	if (!Range(0x38, IndexBytes + size_t(ComplexCount) * 20, Data.size()))
		return Fail(Error, "Invalid XACT cue-table bounds");
	for (int Index = 0; Index < SimpleCount; ++Index)
	{
		const size_t IndexOffset = 0x38 + Index * 20;
		int Entry = ReadS16(Data.data() + IndexOffset + 2);
		const uint32_t NameOffset = Read32(Data.data() + IndexOffset + 4);
		if (Entry >= ComplexCount || NameOffset >= Data.size())
			continue;
		if (Entry < 0)
		{
			const size_t Jump = Read32(Data.data() + IndexOffset + 8);
			if (!Range(Jump, 12, Data.size()) || Data[Jump] == 0)
				continue;
			Entry = ReadS16(Data.data() + Jump + 4);
		}
		FXactCue Cue{ReadName(Data, NameOffset), 0, 0};
		if (ResolveCueEntry(Data, Entry, Cue))
		{
			const size_t BanksOffset = Read32(Data.data() + 8);
			const int BankCount = Read16(Data.data() + 0x22);
			if (Cue.WaveBank < BankCount)
				Cue.WaveBankName = ReadName(Data, BanksOffset + Cue.WaveBank * 16);
			for (FXactWaveChoice& Choice : Cue.WaveChoices)
				if (Choice.WaveBank < BankCount)
					Choice.WaveBankName = ReadName(Data, BanksOffset + Choice.WaveBank * 16);
			Output.push_back(Cue);
		}
	}
	if (Output.empty())
		return Fail(Error, "No direct legacy XACT cues found");
	return true;
}

bool LoadXactWaveBank(const char* Filename, FXactWaveBank& Output, std::string& Error)
{
	Output = FXactWaveBank();
	Error.clear();
	if (!LoadFile(Filename, Output.Data, Error))
		return false;
	const uint8_t* Data = Output.Data.data();
	const size_t Size = Output.Data.size();
	if (!Range(0, 84, Size) || Read32(Data) != 0x444e4257 || Read32(Data + 4) != 3 ||
		Read32(Data + 8) != 40 || Read32(Data + 16) != 80 || !(Read32(Data + 40) & 1))
		return Fail(Error, "Unsupported legacy XACT wave bank");
	const uint32_t Flags = Read32(Data + 40);
	const uint32_t Count = Read32(Data + 44);
	const uint32_t EntrySize = Read32(Data + 64);
	const uint32_t Alignment = Read32(Data + 72);
	const uint32_t DataOffset = Read32(Data + 32);
	const uint32_t DataSize = Read32(Data + 36);
	if (!Alignment || Count > 65535 || !Range(DataOffset, DataSize, Size))
		return Fail(Error, "Invalid XACT wave-bank bounds");
	if ((Flags & 0x00020000) && EntrySize == 4)
	{
		if (!Range(80, size_t(Count) * 4, Size))
			return Fail(Error, "Invalid XACT compact-wave bounds");
		Output.Format = Read32(Data + 76);
		for (uint32_t Index = 0; Index < Count; ++Index)
		{
			const uint32_t Entry = Read32(Data + 80 + Index * 4);
			const uint64_t Relative = uint64_t(Entry & 0x1fffff) * Alignment;
			if (Relative > DataSize)
				return Fail(Error, "Invalid XACT compact-wave offset");
			uint64_t Next = DataSize;
			if (Index + 1 < Count)
				Next = uint64_t(Read32(Data + 80 + (Index + 1) * 4) & 0x1fffff) * Alignment;
			if (Next < Relative || Next > DataSize)
				return Fail(Error, "Invalid XACT compact-wave order");
			const uint64_t WaveSize = Next - Relative;
			const uint64_t Padding = (Entry >> 21) & 0x7ff;
			if (Padding > WaveSize)
				return Fail(Error, "Invalid XACT compact-wave length");
			FXactWave Wave;
			Wave.Offset = DataOffset + size_t(Relative);
			Wave.Size = size_t(WaveSize - Padding);
			Wave.Format = Output.Format;
			Output.Waves.push_back(Wave);
		}
	}
	else if (!(Flags & 0x00020000) && EntrySize == 24)
	{
		if (!Range(80, size_t(Count) * 24, Size))
			return Fail(Error, "Invalid XACT full-wave bounds");
		for (uint32_t Index = 0; Index < Count; ++Index)
		{
			const size_t Entry = 80 + size_t(Index) * 24;
			const uint32_t Relative = Read32(Data + Entry + 8);
			const uint32_t WaveSize = Read32(Data + Entry + 12);
			if (Relative > DataSize || WaveSize > DataSize - Relative)
				return Fail(Error, "Invalid XACT full-wave range");
			FXactWave Wave;
			Wave.Offset = DataOffset + Relative;
			Wave.Size = WaveSize;
			Wave.Format = Read32(Data + Entry + 4);
			Wave.LoopStart = Read32(Data + Entry + 16);
			Wave.LoopLength = Read32(Data + Entry + 20);
			Wave.Flags = Read32(Data + Entry);
			Output.Waves.push_back(Wave);
		}
	}
	else
		return Fail(Error, "Unsupported XACT wave-entry layout");
	return !Output.Waves.empty() || Fail(Error, "XACT wave bank is empty");
}

bool DecodeXactEffect(const FXactWaveBank& Bank, int Wave, FXactMusic& Output, std::string& Error)
{
	Output = FXactMusic();
	Error.clear();
	if (Wave < 0 || Wave >= int(Bank.Waves.size()))
		return Fail(Error, "Invalid XACT effect wave index");
	const FXactWave& Source = Bank.Waves[Wave];
	if (!Range(Source.Offset, Source.Size, Bank.Data.size()) || !Source.Size)
		return Fail(Error, "Invalid XACT effect wave bounds");
	const uint32_t Format = Source.Format ? Source.Format : Bank.Format;
	const int Tag = Format & 3;
	const int Channels = (Format >> 2) & 7;
	const int SampleRate = (Format >> 5) & 0x3ffffff;
	if (Channels < 1 || Channels > 2 || SampleRate <= 0)
		return Fail(Error, "Unsupported XACT effect format");
	if (Tag == 1)
		return DecodeXboxAdpcm(Bank.Data.data() + Source.Offset, Source.Size, Channels, SampleRate, Output, Error);
	if (Tag == 2)
		return DecodeFFmpegAudio(Bank.Data.data() + Source.Offset, Source.Size, Output, Error);
	if (Tag != 0)
		return Fail(Error, "Unsupported XACT effect codec");
	Output.Channels = Channels;
	Output.SampleRate = SampleRate;
	if (Format & 0x80000000)
	{
		const size_t BytesPerFrame = 2 * size_t(Channels);
		const size_t Frames = Source.Size / BytesPerFrame;
		Output.Samples.resize(Frames * Channels);
		for (size_t Index = 0; Index < Output.Samples.size(); ++Index)
			Output.Samples[Index] = ReadS16(Bank.Data.data() + Source.Offset + Index * 2);
	}
	else
	{
		const size_t Frames = Source.Size / size_t(Channels);
		Output.Samples.resize(Frames * Channels);
		for (size_t Index = 0; Index < Output.Samples.size(); ++Index)
			Output.Samples[Index] = int16_t((int(Bank.Data[Source.Offset + Index]) - 128) << 8);
	}
	return !Output.Samples.empty() || Fail(Error, "Empty XACT PCM effect");
}
