#include "VoiceShapes.h"
#include "XactSoundBank.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

static const char* const Names[VIS_Count] = {"aa", "E", "I", "O", "U", "PP", "SS", "TH", "DD", "FF", "kk", "nn", "RR", "CH", "sil"};

static int Failures = 0;

static void Check(bool Good, const char* What)
{
	if (!Good)
	{
		printf("FAIL: %s\n", What);
		++Failures;
	}
}

// Adds to a voice what a throat of these resonances makes of a falling buzz, or of a hiss when there is no pitch.
static void Speak(FXactMusic& Voice, float Seconds, float Pitch, std::vector<std::pair<float, float>> Resonances, float Volume)
{
	const double Pi = 3.14159265358979323846;
	const int Count = int(Seconds * Voice.SampleRate);
	std::vector<double> Sound(Count);
	uint32_t Noise = 1;
	double Phase = 0.;
	for (double& Sample : Sound)
	{
		Noise = Noise * 1664525 + 1013904223;
		Phase += Pitch * (1. - 0.3 * (&Sample - Sound.data()) / Count) / Voice.SampleRate;
		Sample = Pitch > 0.f ? (Phase >= 1. ? 1. : 0.) : double(Noise >> 16) / 32768. - 1.;
		Phase -= std::floor(Phase);
	}
	for (const auto& [Hertz, Width] : Resonances)
	{
		const double Radius = std::exp(-Pi * Width / Voice.SampleRate), Turn = 2. * Radius * std::cos(2. * Pi * Hertz / Voice.SampleRate);
		double Last = 0., Before = 0.;
		for (double& Sample : Sound)
		{
			const double Now = Sample + Turn * Last - Radius * Radius * Before;
			Before = Last;
			Last = Sample = Now;
		}
	}
	double Highest = 1e-9;
	for (double Sample : Sound)
		Highest = (std::max)(Highest, std::fabs(Sample));
	for (int Index = 0; Index < Count; ++Index)
	{
		const double Edge = (std::min)(1., (std::min)(Index, Count - Index) / (0.02 * Voice.SampleRate));
		for (int Channel = 0; Channel < Voice.Channels; ++Channel)
			Voice.Samples.push_back(int16_t(Sound[Index] / Highest * Volume * Edge * 32000.));
	}
}

static float Part(FVoiceShapes& Shapes, float From, float To, std::vector<int> Wanted)
{
	int Found = 0, All = 0;
	for (float Seconds = From + 0.005f; Seconds < To; Seconds += 0.01f, ++All)
		Found += std::count(Wanted.begin(), Wanted.end(), int(Shapes.At(Seconds).Viseme));
	return float(Found) / All;
}

static void TestLoudness()
{
	FXactMusic Voice;
	Voice.Channels = 2;
	Voice.SampleRate = 24000;
	for (int Index = 0; Index < 72000 * 2; ++Index)
	{
		const int Level = Index < 48000 ? 16000 : Index < 96000 ? 0 : 4000;
		Voice.Samples.push_back(int16_t(Index % 200 < 100 ? Level : -Level));
	}
	FVoiceShapes Shapes(Voice, "no such directory");
	Shapes.Wait();
	Check(std::fabs(Shapes.At(0.5f).Loudness - 1.f) < 0.01f && Shapes.At(1.5f).Loudness == 0.f && std::fabs(Shapes.At(2.5f).Loudness - 0.25f) < 0.01f, "loudness");
	Check(Shapes.At(0.5f).Viseme == VIS_aa, "without a model the mouth opens by loudness");
	for (float Seconds : {-1.f, 3.5f, 1e30f, NAN})
		Check(Shapes.At(Seconds).Viseme == VIS_sil && Shapes.At(Seconds).Loudness == 0.f, "silence outside of the recording");
	FVoiceShapes Empty(FXactMusic(), "");
	Empty.Wait();
	Check(Empty.At(0.f).Viseme == VIS_sil && Empty.At(0.f).Loudness == 0.f, "an empty recording");
}

static void TestPhonemes(const char* Model)
{
	for (int Rate : {16000, 22050, 44100})
	{
		FXactMusic Voice;
		Voice.Channels = 1 + (Rate == 44100);
		Voice.SampleRate = Rate;
		Speak(Voice, 0.4f, 0.f, {}, 0.0005f);
		Speak(Voice, 0.3f, 110.f, {{730.f, 80.f}, {1090.f, 90.f}, {2440.f, 120.f}, {3500.f, 200.f}, {4500.f, 250.f}}, 1.f);
		Speak(Voice, 0.2f, 0.f, {{5500.f, 900.f}}, 0.3f);
		Speak(Voice, 0.3f, 130.f, {{270.f, 60.f}, {2290.f, 100.f}, {3010.f, 120.f}, {3700.f, 200.f}, {4500.f, 250.f}}, 1.f);
		Speak(Voice, 0.4f, 0.f, {}, 0.0005f);
		FVoiceShapes Shapes(Voice, Model);
		Shapes.Wait();
		const float Pause = Part(Shapes, 0.f, 0.3f, {VIS_sil}), Father = Part(Shapes, 0.45f, 0.65f, {VIS_aa, VIS_O}),
			Hiss = Part(Shapes, 0.73f, 0.87f, {VIS_SS, VIS_CH}), See = Part(Shapes, 0.95f, 1.15f, {VIS_I}), End = Part(Shapes, 1.3f, 1.6f, {VIS_sil});
		printf("%d Hz: pause %.2f, father %.2f, s %.2f, see %.2f, end %.2f\n", Rate, Pause, Father, Hiss, See, End);
		Check(Pause > 0.8f && Father > 0.7f && Hiss > 0.7f && See > 0.7f && End > 0.8f, "the shapes of a spoken word");
	}
}

// Prints the shapes of a sound cue: VoiceShapesTests MODEL BANK.xsb CUE
static int Print(const char* Model, const std::string& Bank, const char* Name)
{
	std::vector<FXactCue> Cues;
	FXactWaveBank Waves;
	FXactMusic Sound;
	std::string Error;
	const bool Loaded = LoadXactSoundCues(Bank.c_str(), Cues, Error) && LoadXactWaveBank((Bank.substr(0, Bank.size() - 3) + "xwb").c_str(), Waves, Error);
	for (const FXactCue& Cue : Cues)
	{
		if (!Loaded || !std::strstr(Cue.Name.c_str(), Name))
			continue;
		if (!DecodeXactEffect(Waves, Cue.WaveChoices.empty() ? Cue.Wave : Cue.WaveChoices.front().Wave, Sound, Error))
			break;
		const float Length = float(Sound.Samples.size() / Sound.Channels) / Sound.SampleRate;
		FVoiceShapes Shapes(Sound, Model);
		Shapes.Wait();
		printf("%s (%.2f s):", Cue.Name.c_str(), Length);
		int Last = -1;
		for (float Seconds = 0.f; Seconds < Length; Seconds += 0.01f)
		{
			const int Viseme = Shapes.At(Seconds).Viseme;
			if (Viseme != Last)
				printf(" %.2f %s", Seconds, Names[Viseme]);
			Last = Viseme;
		}
		printf("\n");
	}
	if (!Error.empty())
		printf("%s\n", Error.c_str());
	return !Error.empty();
}

int main(int argc, char** argv)
{
	if (argc == 4)
		return Print(argv[1], argv[2], argv[3]);
	TestLoudness();
	if (argc > 1 && argv[1][0])
		TestPhonemes(argv[1]);
	return Failures != 0;
}
