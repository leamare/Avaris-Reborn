// Vibrations of a controller, made by scripts.
#pragma once

// How strong a motor is during a sample.
enum EWaveformFunction
{
	WF_Constant,
	WF_LinearIncreasing,
	WF_LinearDecreasing,
	WF_Sin0to90,
	WF_Sin90to180,
	WF_Sin0to180,
	WF_Noise
};

struct ENGINE_API FWaveformSample
{
	BYTE	LeftAmplitude, RightAmplitude;		// Percent
	BYTE	LeftFunction, RightFunction;		// EWaveformFunction
	FLOAT	Duration GCC_PACK(4);

	friend FArchive& operator<<(FArchive& Ar, FWaveformSample& Sample)
	{
		return Ar << Sample.LeftAmplitude << Sample.RightAmplitude << Sample.LeftFunction << Sample.RightFunction << Sample.Duration;
	}
};

class ENGINE_API UForceFeedbackWaveform : public UObject
{
	DECLARE_CLASS(UForceFeedbackWaveform, UObject, CLASS_SafeReplace, Engine)

	UBOOL							bIsLooping;
	TArrayNoInit<FWaveformSample>	Samples GCC_PACK(4);

	UForceFeedbackWaveform() {}
	void Serialize(FArchive& Ar)
	{
		Super::Serialize(Ar);
		Ar << bIsLooping << Samples;
	}
};
