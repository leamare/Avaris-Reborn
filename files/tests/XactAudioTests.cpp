#include "XactAudio.h"
#include "XactSoundBank.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

static void Put16(std::vector<uint8_t>& Data, size_t Offset, uint16_t Value)
{
	Data[Offset] = uint8_t(Value);
	Data[Offset + 1] = uint8_t(Value >> 8);
}

static void Put32(std::vector<uint8_t>& Data, size_t Offset, uint32_t Value)
{
	for (int Index = 0; Index < 4; ++Index)
		Data[Offset + Index] = uint8_t(Value >> (Index * 8));
}

static std::vector<uint8_t> MusicFixture()
{
	std::vector<uint8_t> Data(2048 + 144, 0);
	Data[0] = 'W'; Data[1] = 'B'; Data[2] = 'N'; Data[3] = 'D';
	Put32(Data, 4, 3);
	Put32(Data, 8, 40);
	Put32(Data, 16, 80);
	Put32(Data, 32, 2048);
	Put32(Data, 36, 144);
	Put32(Data, 40, 0x00020001);
	Put32(Data, 44, 1);
	Put32(Data, 64, 4);
	Put32(Data, 68, 64);
	Put32(Data, 72, 0x800);
	for (int Block = 0; Block < 2; ++Block)
	{
		const size_t Offset = 2048 + Block * 72;
		Data[Offset] = 4;
		Put16(Data, Offset, uint16_t(100 + Block));
		Put16(Data, Offset + 4, uint16_t(-100 - Block));
	}
	return Data;
}

static bool CheckWaveTableFixture(const char* Filename)
{
	constexpr size_t Record = 0x4c, Names = 0x60, Banks = 0x74, Table = Banks + 32;
	std::vector<uint8_t> Data(Table + 20, 0);
	std::memcpy(Data.data(), "SDBK", 4);
	Put16(Data, 4, 11);
	Put32(Data, 8, Banks);
	Put16(Data, 0x1c, 1);
	Put16(Data, 0x1e, 1);
	Put16(Data, 0x22, 2);
	Put32(Data, 0x38 + 4, Names);
	Put32(Data, Record, Table);
	Put16(Data, Record + 4, uint16_t(-512));
	Data[Record + 11] = 0x10;
	Data[Table] = 2;
	Data[Table + 1] = 0x80;
	Put16(Data, Table + 2, 4);
	Put16(Data, Table + 4, 29);
	Put16(Data, Table + 10, 6999);
	Put16(Data, Table + 12, 174);
	Put16(Data, Table + 14, 1);
	Put16(Data, Table + 16, 7000);
	Put16(Data, Table + 18, 10000);
	std::memcpy(Data.data() + Names, "A_Probe\\Playlist", 17);
	std::memcpy(Data.data() + Banks, "A_Probe", 7);
	std::memcpy(Data.data() + Banks + 16, "A_Other", 7);
	for (int Case = 0; Case < 4; ++Case)
	{
		auto Fixture = Data;
		if (Case == 1) Fixture.resize(Table + 13);
		if (Case == 2) Put16(Fixture, Table + 16, 6999);
		if (Case == 3) Put16(Fixture, Table + 14, 2);
		FILE* File = std::fopen(Filename, "wb");
		if (!File)
			return false;
		const bool Written = std::fwrite(Fixture.data(), 1, Fixture.size(), File) == Fixture.size();
		const bool Closed = std::fclose(File) == 0;
		std::vector<FXactCue> Cues;
		std::string Error;
		const bool Loaded = Written && Closed && LoadXactSoundCues(Filename, Cues, Error);
		std::remove(Filename);
		if (!Written || !Closed || Loaded != (Case == 0))
		{
			std::fprintf(stderr, "FAIL: wave-table fixture case %d loaded=%d: %s\n", Case, Loaded, Error.c_str());
			return false;
		}
		if (Loaded && (Cues.size() != 1 || Cues.front().PlaylistMode != 4 ||
			Cues.front().Wave != 29 || Cues.front().WaveBankName != "A_Probe" || Cues.front().WaveChoices.size() != 2 ||
			Cues.front().WaveChoices[0].First != 0 || Cues.front().WaveChoices[0].Last != 6999 ||
			Cues.front().WaveChoices[1].Wave != 174 || Cues.front().WaveChoices[1].WaveBank != 1 ||
			Cues.front().WaveChoices[1].First != 7000 || Cues.front().WaveChoices[1].Last != 10000))
		{
			std::fprintf(stderr, "FAIL: valid wave table did not retain its mode, ordered ranges and cross-bank choice\n");
			return false;
		}
		if (Loaded && (SelectXactWaveChoice(Cues.front(), 0) != 0 || SelectXactWaveChoice(Cues.front(), 6999) != 0 ||
			SelectXactWaveChoice(Cues.front(), 7000) != 1 || SelectXactWaveChoice(Cues.front(), 10000) != 1 ||
			SelectXactWaveChoice(Cues.front(), 10001) != -1))
		{
			std::fprintf(stderr, "FAIL: synthetic wave-table selector boundaries do not match inclusive authored ranges\n");
			return false;
		}
	}
	return true;
}

// Two sound tracks, told apart by their rates. A movie without the wanted one gives the first.
static int CheckSoundTracks(const char* Filename)
{
	std::vector<uint8_t> File;
	if (FILE* Input = std::fopen(Filename, "rb"))
	{
		for (int Byte; (Byte = std::fgetc(Input)) != EOF;)
			File.push_back(uint8_t(Byte));
		std::fclose(Input);
	}
	const int Rates[] = {8000, 16000, 8000};
	for (int Track = 0; Track < 3; ++Track)
	{
		FXactMusic Music;
		std::string Error;
		if (!DecodeFFmpegAudio(File.data(), File.size(), Music, Error, Track) || Music.SampleRate != Rates[Track] || Music.Samples.empty())
		{
			std::fprintf(stderr, "FAIL: sound track %d: %s, rate %d\n", Track, Error.c_str(), Music.SampleRate);
			return 1;
		}
	}
	return 0;
}

int main(int argc, char** argv)
{
	if (argc == 3 && !std::strcmp(argv[1], "--sound-tracks"))
		return CheckSoundTracks(argv[2]);
	if (argc == 3 && !std::strcmp(argv[1], "--cue-fixture") && !CheckWaveTableFixture(argv[2]))
		return 1;
	FXactMusic Music;
	std::string Error;
	const std::vector<uint8_t> Fixture = MusicFixture();
	if (!DecodeXactMusic(Fixture.data(), Fixture.size(), Music, Error) ||
		Music.Channels != 2 || Music.SampleRate != 44100 || Music.Samples.size() != 256 ||
		Music.Samples[0] != 100 || Music.Samples[1] != -100 ||
		Music.Samples[128] != 101 || Music.Samples[129] != -101)
	{
		fprintf(stderr, "XACT music fixture failed: %s samples=%llu channels=%d rate=%d values=%d,%d\n",
			Error.c_str(), (unsigned long long)Music.Samples.size(), Music.Channels, Music.SampleRate,
			Music.Samples.size() > 1 ? Music.Samples[0] : 0, Music.Samples.size() > 1 ? Music.Samples[1] : 0);
		return 1;
	}
	for (size_t Size : {size_t(0), size_t(40), size_t(80), size_t(2048)})
		if (DecodeXactMusic(Fixture.data(), Size, Music, Error))
		{
			fprintf(stderr, "Truncated XACT bank was accepted at %llu bytes\n", (unsigned long long)Size);
			return 1;
		}
	std::vector<uint8_t> Invalid = Fixture;
	Invalid[2050] = 89;
	if (DecodeXactMusic(Invalid.data(), Invalid.size(), Music, Error))
	{
		fprintf(stderr, "Invalid ADPCM step index was accepted\n");
		return 1;
	}
	Invalid = Fixture;
	Invalid.back() = 1;
	Put32(Invalid, 36, 143);
	if (!DecodeXactMusic(Invalid.data(), Invalid.size(), Music, Error) || Music.Samples.size() != 128)
	{
		fprintf(stderr, "Incomplete trailing ADPCM block was not discarded safely: %s samples=%llu\n", Error.c_str(), (unsigned long long)Music.Samples.size());
		return 1;
	}
	if (argc >= 2 && strstr(argv[1], ".xwb"))
	{
		const char* Basename = strrchr(argv[1], '/');
		Basename = Basename ? Basename + 1 : argv[1];
		if (!strncmp(Basename, "M_", 2))
		{
			FXactMusic Retail;
			if (!LoadXactMusic(argv[1], Retail, Error) || Retail.Samples.empty())
			{
				fprintf(stderr, "Real XACT music failed: %s\n", Error.c_str());
				return 1;
			}
			printf("Real XACT music: %d channels, %d Hz, %llu samples\n", Retail.Channels, Retail.SampleRate,
				(unsigned long long)(Retail.Samples.size() / Retail.Channels));
			if (strstr(argv[1], "Adoratrice") && (Retail.Channels != 2 || Retail.SampleRate != 44100 || Retail.Samples.size() / Retail.Channels < 5000000))
			{
				fprintf(stderr, "Unexpected WMA music format or duration\n");
				return 1;
			}
			if (argc == 3)
			{
				FILE* Output = fopen(argv[2], "wb");
				if (!Output || fwrite(Retail.Samples.data(), sizeof(int16_t), Retail.Samples.size(), Output) != Retail.Samples.size())
				{
					fprintf(stderr, "Unable to write decoded PCM comparison\n");
					return 1;
				}
				fclose(Output);
			}
		}
		else
		{
			FXactWaveBank Bank;
			FXactMusic Effect;
			if (!LoadXactWaveBank(argv[1], Bank, Error) || Bank.Waves.empty() ||
				!DecodeXactEffect(Bank, 0, Effect, Error) || Effect.Samples.empty())
			{
				fprintf(stderr, "Real XACT effect bank failed: %s\n", Error.c_str());
				return 1;
			}
			for (size_t Wave = 1; Wave < Bank.Waves.size(); ++Wave)
			{
				FXactMusic Additional;
				if (!DecodeXactEffect(Bank, int(Wave), Additional, Error) || Additional.Samples.empty())
				{
					fprintf(stderr, "Real XACT effect wave %llu failed: %s\n", (unsigned long long)Wave, Error.c_str());
					return 1;
				}
			}
			if (!strcmp(Basename, "A_Weapon.xwb") &&
				(Effect.Channels != 1 || Effect.SampleRate != 22050 || Effect.Samples.size() != 22208))
			{
				fprintf(stderr, "Full Xbox ADPCM weapon wave decoded incorrectly: channels=%d rate=%d samples=%llu; expected 1/22050/22208\n",
					Effect.Channels, Effect.SampleRate, (unsigned long long)Effect.Samples.size());
				return 1;
			}
			if (argc == 3)
			{
				FILE* Output = fopen(argv[2], "wb");
				if (!Output || fwrite(Effect.Samples.data(), sizeof(int16_t), Effect.Samples.size(), Output) != Effect.Samples.size())
				{
					fprintf(stderr, "Unable to write decoded effect PCM comparison\n");
					return 1;
				}
				fclose(Output);
			}
			printf("Real XACT effect wave: %d channels, %d Hz, %llu samples\n", Effect.Channels, Effect.SampleRate,
				(unsigned long long)(Effect.Samples.size() / Effect.Channels));
		}
	}
	if (argc >= 2 && strstr(argv[1], "A_Gameplay.xsb"))
	{
		std::vector<FXactCue> Cues;
		if (!LoadXactSoundCues(argv[1], Cues, Error))
		{
			fprintf(stderr, "Legacy cue parsing failed: %s\n", Error.c_str());
			return 1;
		}
		const auto LockOff = std::find_if(Cues.begin(), Cues.end(), [](const FXactCue& Cue) { return Cue.Name == "A_Gameplay\\LockOff"; });
		const auto Compound = std::find_if(Cues.begin(), Cues.end(), [](const FXactCue& Cue) { return Cue.Name == "A_Gameplay\\Gameplay_JumpPad_NK_Ambient"; });
		if (Cues.size() < 41 || Compound == Cues.end())
		{
			fprintf(stderr, "Compound legacy cues were not resolved: count=%llu\n", (unsigned long long)Cues.size());
			return 1;
		}
		std::string WaveFilename = argv[1];
		WaveFilename.replace(WaveFilename.size() - 4, 4, ".xwb");
		FXactWaveBank Bank;
		FXactMusic Effect;
		if (LockOff == Cues.end() || !LoadXactWaveBank(WaveFilename.c_str(), Bank, Error) ||
			!DecodeXactEffect(Bank, LockOff->Wave, Effect, Error) || Effect.Channels != 1 || Effect.SampleRate != 22050 || Effect.Samples.empty() ||
			LockOff->MinDistance != 100.f || LockOff->Rolloff != 1.f ||
			std::fabs(LockOff->AuthoredGain - 0.1995262314968880f) > 0.000001f)
		{
			fprintf(stderr, "Real LockOff cue failed: %s min=%f rolloff=%f wave=%d gain=%f expected=%f channels=%d rate=%d samples=%llu\n", Error.c_str(),
				LockOff == Cues.end() ? -1.f : LockOff->MinDistance, LockOff == Cues.end() ? -1.f : LockOff->Rolloff,
				LockOff == Cues.end() ? -1 : LockOff->Wave, LockOff == Cues.end() ? -1.f : LockOff->AuthoredGain, 0.1995262314968880, Effect.Channels, Effect.SampleRate, (unsigned long long)Effect.Samples.size());
			return 1;
		}
		if ((Bank.Waves[LockOff->Wave].Format & 3) != 1 || Effect.Samples.size() != 4672)
		{
			fprintf(stderr, "LockOff did not use its encoded Xbox ADPCM format: format=%08x samples=%llu; expected tag 1 and 4672\n",
				Bank.Waves[LockOff->Wave].Format, (unsigned long long)Effect.Samples.size());
			return 1;
		}
		const int16_t Predictor = int16_t(uint16_t(Bank.Data[Bank.Waves[LockOff->Wave].Offset]) |
			uint16_t(Bank.Data[Bank.Waves[LockOff->Wave].Offset + 1]) << 8);
		if (Effect.Samples[0] != Predictor)
		{
			fprintf(stderr, "Xbox ADPCM predictor mismatch: got %d expected %d\n", Effect.Samples[0], Predictor);
			return 1;
		}
		printf("Real LockOff cue: wave %d, %llu PCM samples\n", LockOff->Wave, (unsigned long long)Effect.Samples.size());
	}
	if (argc >= 2 && strstr(argv[1], "A_Weapon.xsb"))
	{
		std::vector<FXactCue> Cues;
		if (!LoadXactSoundCues(argv[1], Cues, Error))
		{
			fprintf(stderr, "Weapon cue parsing failed: %s\n", Error.c_str());
			return 1;
		}
		const float ExpectedGain = std::pow(10.f, -1096.f / 2000.f);
		for (const char* Name : {"A_Weapon\\ST_FireLoop", "A_Weapon\\SR_Fire"})
		{
			const auto Cue = std::find_if(Cues.begin(), Cues.end(), [Name](const FXactCue& Candidate) { return Candidate.Name == Name; });
			if (Cue == Cues.end() || std::fabs(Cue->AuthoredGain - ExpectedGain) > 0.000001f)
			{
				fprintf(stderr, "Weapon cue %s ignored authored gain: got %f expected %f\n", Name,
					Cue == Cues.end() ? -1.f : Cue->AuthoredGain, ExpectedGain);
				return 1;
			}
		}
		const auto Shrapnel = std::find_if(Cues.begin(), Cues.end(), [](const FXactCue& Cue) { return Cue.Name == "A_Weapon\\FC_ShrapnelImpact"; });
		if (Shrapnel == Cues.end() || Shrapnel->PlaylistMode != 0 || Shrapnel->Wave != 101 || Shrapnel->WaveChoices.size() != 10)
		{
			fprintf(stderr, "FAIL: retail shrapnel cue did not retain all ten wave choices and its first-wave fallback\n");
			return 1;
		}
		for (size_t Index = 0; Index < Shrapnel->WaveChoices.size(); ++Index)
		{
			const auto& Choice = Shrapnel->WaveChoices[Index];
			if (Choice.Wave != int(101 + Index) || Choice.WaveBank != 0 || Choice.First != Index * 1000 ||
				Choice.Last != (Index == 9 ? 10000 : Index * 1000 + 999))
			{
				fprintf(stderr, "FAIL: retail shrapnel choice %zu has unexpected wave or range\n", Index);
				return 1;
			}
		}
		if (SelectXactWaveChoice(*Shrapnel, 0) != 0 || SelectXactWaveChoice(*Shrapnel, 999) != 0 ||
			SelectXactWaveChoice(*Shrapnel, 1000) != 1 || SelectXactWaveChoice(*Shrapnel, 9000) != 9 ||
			SelectXactWaveChoice(*Shrapnel, 10000) != 9)
		{
			fprintf(stderr, "FAIL: retail shrapnel weighted selector missed inclusive choice boundaries\n");
			return 1;
		}
		FXactCue Weighted = *Shrapnel;
		Weighted.WaveChoices = {{10, 0, 0, 6999}, {11, 0, 7000, 8499}, {12, 0, 8500, 10000}};
		const std::pair<uint16_t, int> WeightBoundaries[] = {{0, 0}, {6999, 0}, {7000, 1}, {8499, 1}, {8500, 2}, {10000, 2}};
		for (const auto& Boundary : WeightBoundaries)
			if (SelectXactWaveChoice(Weighted, Boundary.first) != Boundary.second)
			{
				fprintf(stderr, "FAIL: weighted selector returned the wrong range for roll %u\n", Boundary.first);
				return 1;
			}
		if (SelectXactWaveChoice(Weighted, 10001) != -1 || SelectXactWaveChoice(FXactCue(), 0) != -1)
		{
			fprintf(stderr, "FAIL: weighted selector accepted a roll with no authored choice\n");
			return 1;
		}
		printf("Real weapon cues retain -496 centibel authored gain %.9f\n", ExpectedGain);
	}
	puts("XactAudioTests: parsing, decoding, and bounds checks passed");
	return 0;
}
