#include "ALCueDistance.h"
#include "VoiceLoudness.h"

#define AL_ALEXT_PROTOTYPES
#include <AL/alext.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

static double RenderRms(ALCdevice* Device, ALuint Source, const FXactCue& Cue, float X)
{
	alSource3f(Source, AL_POSITION, 0.f, 0.f, 0.f);
	alSourcef(Source, AL_GAIN, CueAttenuation(Cue, std::fabs(X)));
	alSourcePlay(Source);
	short Samples[512];
	for (int Chunk = 0; Chunk < 8; ++Chunk)
		alcRenderSamplesSOFT(Device, Samples, 256);
	alcRenderSamplesSOFT(Device, Samples, 256);
	double Energy = 0.0;
	for (short Sample : Samples)
		Energy += double(Sample) * Sample;
	return std::sqrt(Energy / 512.0);
}

// A mouth opens with the loud part of a voice and stays closed in a pause and after the end.
static bool TestVoiceLoudness()
{
	FXactMusic Voice;
	Voice.Channels = 1;
	Voice.SampleRate = 24000;
	for (int Index = 0; Index < 72000; ++Index)
	{
		const int Level = Index < 24000 ? 16000 : Index < 48000 ? 100 : 4000;
		Voice.Samples.push_back(int16_t(Index % 100 < 50 ? Level : -Level));
	}
	const FVoiceLoudness Loudness(Voice);
	const bool Good = std::fabs(Loudness.At(0.5f) - 1.f) < 0.01f && Loudness.At(1.5f) == 0.f &&
		std::fabs(Loudness.At(2.5f) - 0.25f) < 0.01f && Loudness.At(3.5f) == 0.f && Loudness.At(-1.f) == 0.f &&
		FVoiceLoudness(FXactMusic()).At(0.f) == 0.f;
	if (!Good)
		printf("VOICE loud=%f pause=%f quiet=%f\n", Loudness.At(0.5f), Loudness.At(1.5f), Loudness.At(2.5f));
	return Good;
}

int main(int argc, char** argv)
{
	if (!TestVoiceLoudness())
		return 1;
	ALCdevice* Device = alcLoopbackOpenDeviceSOFT(nullptr);
	const ALCenum Format = ALC_SHORT_SOFT;
	if (!Device || !alcIsRenderFormatSupportedSOFT(Device, 22050, ALC_STEREO_SOFT, Format))
	{
		fprintf(stderr, "OpenAL loopback is unavailable: device=%p supported=%d\n", Device, Device ? alcIsRenderFormatSupportedSOFT(Device, 22050, ALC_STEREO_SOFT, Format) : -1);
		return 1;
	}
	const ALCint Attributes[] = {ALC_FREQUENCY, 22050, ALC_FORMAT_CHANNELS_SOFT, ALC_STEREO_SOFT, ALC_FORMAT_TYPE_SOFT, ALC_SHORT_SOFT, 0};
	ALCcontext* Context = alcCreateContext(Device, Attributes);
	alcMakeContextCurrent(Context);
	FXactCue Cue;
	if (argc == 2)
	{
		std::vector<FXactCue> Cues;
		std::string Error;
		if (!LoadXactSoundCues(argv[1], Cues, Error))
		{
			fprintf(stderr, "Unable to load real cue: %s\n", Error.c_str());
			return 1;
		}
		const auto Found = std::find_if(Cues.begin(), Cues.end(), [](const FXactCue& Candidate) { return Candidate.Name == "A_Gameplay\\LockOff"; });
		if (Found == Cues.end())
			return 1;
		Cue = *Found;
	}
	short Wave[256];
	for (int Index = 0; Index < 256; ++Index)
		Wave[Index] = Index % 32 < 16 ? 12000 : -12000;
	ALuint Buffer = 0, Source = 0;
	alGenBuffers(1, &Buffer);
	alGenSources(1, &Source);
	if (!Buffer || !Source)
	{
		fprintf(stderr, "Unable to create loopback source: error=%d\n", alGetError());
		return 1;
	}
	alBufferData(Buffer, AL_FORMAT_MONO16, Wave, sizeof(Wave), 22050);
	alSourcei(Source, AL_BUFFER, Buffer);
	alSourcei(Source, AL_SOURCE_RELATIVE, AL_FALSE);
	alSourcei(Source, AL_LOOPING, AL_TRUE);
	ApplyCueDistance(Source, Cue);
	alListener3f(AL_POSITION, 0.f, 0.f, 0.f);
	const double Near = RenderRms(Device, Source, Cue, 0.f);
	const double Far = RenderRms(Device, Source, Cue, Cue.MinDistance * 2.f);
	const double Ratio = Near > 0.0 ? Far / Near : 0.0;
	float Position[3]{};
	alGetSource3f(Source, AL_POSITION, &Position[0], &Position[1], &Position[2]);
	ALint Model = alGetInteger(AL_DISTANCE_MODEL);
	float Reference = 0.f, Rolloff = 0.f;
	alGetSourcef(Source, AL_REFERENCE_DISTANCE, &Reference);
	alGetSourcef(Source, AL_ROLLOFF_FACTOR, &Rolloff);
	printf("ATTENUATION near=%f far=%f ratio=%f expected=0.500000 min=%f rolloff=%f position=%f,%f,%f model=%d reference=%f factor=%f\n", Near, Far, Ratio, Cue.MinDistance, Cue.Rolloff, Position[0], Position[1], Position[2], Model, Reference, Rolloff);
	alSourceStop(Source);
	alDeleteSources(1, &Source);
	alDeleteBuffers(1, &Buffer);
	alcMakeContextCurrent(nullptr);
	alcDestroyContext(Context);
	alcCloseDevice(Device);
	return Ratio > 0.47 && Ratio < 0.53 ? 0 : 1;
}
