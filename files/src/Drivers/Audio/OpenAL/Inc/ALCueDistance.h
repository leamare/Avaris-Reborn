#pragma once

#include "XactSoundBank.h"
#include <AL/al.h>

void ApplyCueDistance(ALuint Source, const FXactCue& Cue);
float CueAttenuation(const FXactCue& Cue, float Distance);
