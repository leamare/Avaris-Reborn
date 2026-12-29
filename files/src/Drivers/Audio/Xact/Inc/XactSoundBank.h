#pragma once

#include "XactAudio.h"

struct FXactWaveChoice
{
	int Wave = 0;
	int WaveBank = 0;
	uint16_t First = 0;
	uint16_t Last = 0;
	std::string WaveBankName;
};

struct FXactCue
{
	std::string Name;
	int WaveBank = 0;
	int Wave = 0;
	int Category = 1;		// Music, effects, voices.
	bool Positional = true;	// Others are heard the same everywhere.
	float MinDistance = 100.f;
	float Rolloff = 1.f;
	float AuthoredGain = 1.f;
	std::string WaveBankName;
	float AuthoredPitch = 1.f;
	int16_t PitchLow = 0;
	int16_t PitchHigh = 0;
	int16_t VolumeLow = 0;
	int16_t VolumeHigh = 0;
	uint8_t PlaylistMode = 0;
	std::vector<FXactWaveChoice> WaveChoices;
};

struct FXactWave
{
	size_t Offset = 0;
	size_t Size = 0;
	uint32_t Format = 0;
	uint32_t LoopStart = 0;
	uint32_t LoopLength = 0;
	uint32_t Flags = 0;
};

struct FXactWaveBank
{
	std::vector<FXactWave> Waves;
	std::vector<uint8_t> Data;
	uint32_t Format = 0;
};

int SelectXactWaveChoice(const FXactCue& Cue, uint16_t Roll);
bool LoadXactSoundCues(const char* Filename, std::vector<FXactCue>& Output, std::string& Error);
bool LoadXactWaveBank(const char* Filename, FXactWaveBank& Output, std::string& Error);
bool DecodeXactEffect(const FXactWaveBank& Bank, int Wave, FXactMusic& Output, std::string& Error);
