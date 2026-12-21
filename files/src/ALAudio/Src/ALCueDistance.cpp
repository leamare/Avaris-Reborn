#include "ALCueDistance.h"

void ApplyCueDistance(ALuint Source, const FXactCue& Cue)
{
	alDistanceModel(AL_NONE);
	alSourcef(Source, AL_REFERENCE_DISTANCE, Cue.MinDistance);
	alSourcef(Source, AL_MAX_DISTANCE, Cue.MinDistance * (2.f + 2.f / Cue.Rolloff));
	alSourcef(Source, AL_ROLLOFF_FACTOR, Cue.Rolloff);
}

float CueAttenuation(const FXactCue& Cue, float Distance)
{
	const float Delta = Distance > Cue.MinDistance ? Distance - Cue.MinDistance : 0.f;
	return 1.f / (1.f + Delta * Cue.Rolloff / Cue.MinDistance);
}
