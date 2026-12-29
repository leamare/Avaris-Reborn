#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

struct FXactMusic
{
	int Channels = 0;
	int SampleRate = 0;
	std::vector<int16_t> Samples;
};

bool DecodeXactMusic(const void* Data, size_t Size, FXactMusic& Output, std::string& Error);
bool DecodeXboxAdpcm(const void* Data, size_t Size, int Channels, int SampleRate, FXactMusic& Output, std::string& Error);
bool LoadXactMusic(const char* Filename, FXactMusic& Output, std::string& Error);
bool DecodeFFmpegAudio(const void* Data, size_t Size, FXactMusic& Output, std::string& Error);
