// How loud a sound is over its time, for mouths that move with a voice.
// Started from the lip sync of SurrealEngine (USound::GetLipsyncLetters), zlib License,
// Copyright (c) 2021-2026 Magnus Norddahl, Lupert Everett and contributors. It has a level in place of a letter.

#pragma once

#include "XactAudio.h"
#include <algorithm>
#include <cmath>

struct FVoiceLoudness
{
	static constexpr float BlocksPerSecond = 30.f;
	static constexpr float Silence = 0.02f;

	std::vector<float> Blocks;	// From 0 to 1, which is the loudest block of the sound.

	FVoiceLoudness() = default;
	explicit FVoiceLoudness(const FXactMusic& Sound)
	{
		const size_t Block = Sound.Channels > 0 ? size_t(Sound.SampleRate / BlocksPerSecond) * Sound.Channels : 0;
		if (!Block)
			return;
		float Loudest = Silence;
		for (size_t First = 0; First < Sound.Samples.size(); First += Block)
		{
			const size_t End = (std::min)(First + Block, Sound.Samples.size());
			double Sum = 0.;
			for (size_t Index = First; Index < End; ++Index)
				Sum += double(Sound.Samples[Index]) * Sound.Samples[Index];
			Blocks.push_back(float(std::sqrt(Sum / (End - First)) / 32768.));
			Loudest = (std::max)(Loudest, Blocks.back());
		}
		for (float& Level : Blocks)
			Level = Level < Silence ? 0.f : Level / Loudest;
	}

	float At(float Seconds) const
	{
		const float Index = Seconds * BlocksPerSecond;
		return Index >= 0.f && Index < float(Blocks.size()) ? Blocks[size_t(Index)] : 0.f;
	}
};
