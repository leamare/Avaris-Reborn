// Finds the sounds of speech in a recorded voice, for mouths that move with it.
// PocketSphinx (https://github.com/cmusphinx/pocketsphinx, BSD License) hears the phonemes.
// Rhubarb Lip Sync by Daniel S. Wolf (https://github.com/DanielSWolf/rhubarb-lip-sync, MIT License) was used as
// closest reference implementation.

#pragma once

#include "Visemes.h"
#include "XactAudio.h"
#include <cstdint>
#include <future>
#include <string>
#include <vector>

class FVoiceShapes
{
public:
	struct FFrame
	{
		uint8_t	Viseme = VIS_sil;
		float	Loudness = 0.f;		// From 0 to 1, which is the loudest part of the recording.
	};

	// Listens in the background with the model in that directory, about 40 ms for each second of a voice.
	// Until then, and without a model, the mouth only opens by how loud the voice is.
	FVoiceShapes(FXactMusic Sound, const std::string& Model);

	FFrame At(float Seconds);
	void Wait();

private:
	std::vector<float>					Loudness;
	std::vector<uint8_t>				Visemes;
	std::shared_future<std::vector<uint8_t>>	Listening;	// Shared: the map of voices has to be copyable for an exported class.
};
