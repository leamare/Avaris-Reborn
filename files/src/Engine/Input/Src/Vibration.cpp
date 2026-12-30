// Vibrations of a controller.
#include "Engine.h"

IMPLEMENT_CLASS(UForceFeedbackWaveform)
IMPLEMENT_CLASS(UWaveformManager)

void UWaveformManager::GetRumbleState(FLOAT DeltaSeconds, _WORD& Left, _WORD& Right)
{
	guard(UWaveformManager::GetRumbleState);
	Left = Right = 0;
	if (!FFWaveform || bIsPaused)
		return;
	Advance(DeltaSeconds);
	if (!FFWaveform)
		return;
	const FWaveformSample& Sample = FFWaveform->Samples(CurrentSample);
	Left = GetStrength(Sample.LeftFunction, Sample.LeftAmplitude, DeltaSeconds, Sample.Duration) * ScaleAllWaveformsBy;
	Right = GetStrength(Sample.RightFunction, Sample.RightAmplitude, DeltaSeconds, Sample.Duration) * ScaleAllWaveformsBy;
	unguard;
}

// At most one sample per frame, so each one is felt.
void UWaveformManager::Advance(FLOAT DeltaSeconds)
{
	const TArray<FWaveformSample>& Samples = FFWaveform->Samples;
	if (!Samples.IsValidIndex(CurrentSample))
	{
		FFWaveform = NULL;
		return;
	}
	ElapsedTime += DeltaSeconds;
	if (ElapsedTime < Samples(CurrentSample).Duration)
		return;
	ElapsedTime -= Samples(CurrentSample).Duration;
	if (++CurrentSample < Samples.Num())
		return;
	if (FFWaveform->bIsLooping)
	{
		CurrentSample = 0;
		ElapsedTime = 0.f;
	}
	else
		FFWaveform = NULL;
}

_WORD UWaveformManager::GetStrength(BYTE Shape, BYTE Percent, FLOAT DeltaSeconds, FLOAT Duration) const
{
	const FLOAT Progress = Duration > 0.f ? ElapsedTime / Duration : 0.f;
	// On the Xbox the sine shapes go by the length of a frame, so they hardly change. The game feels like that.
	const FLOAT Frame = Duration > 0.f ? DeltaSeconds / Duration : 0.f;
	FLOAT Share = 0.f;
	switch (Shape)
	{
		case WF_Constant:			Share = 1.f; break;
		case WF_LinearIncreasing:	Share = Progress; break;
		case WF_LinearDecreasing:	Share = 1.f - Progress; break;
		case WF_Sin0to90:			Share = appSin(PI / 2 * Frame); break;
		case WF_Sin90to180:			Share = appSin(PI / 2 + PI / 2 * Frame); break;
		case WF_Sin0to180:			Share = appSin(PI * Frame); break;
		case WF_Noise:				Share = appFrand(); break;
	}
	return (_WORD)Clamp(Percent * Share * (65535 / 100), 0.f, 65535.f);
}
