// PocketSphinx (https://github.com/cmusphinx/pocketsphinx, BSD License) hears the phonemes.
// Rhubarb Lip Sync by Daniel S. Wolf (https://github.com/DanielSWolf/rhubarb-lip-sync, MIT License) was used as
// closest reference implementation.

#include "VoiceShapes.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#ifdef WITH_POCKETSPHINX
#include <fstream>
#include <memory>
#include <mutex>
#include <pocketsphinx.h>
#endif

namespace
{

constexpr int FramesPerSecond = 100;

// How loud each frame is, compared with the loudest one.
std::vector<float> Measure(const FXactMusic& Sound)
{
	std::vector<float> Result;
	if (Sound.Channels < 1 || Sound.SampleRate < FramesPerSecond)
		return Result;
	const size_t Count = Sound.Samples.size() / Sound.Channels;
	const size_t Step = Sound.SampleRate / FramesPerSecond, Window = Step * 3;
	Result.resize(size_t(double(Count) * FramesPerSecond / Sound.SampleRate));
	float Loudest = 0.f;
	for (size_t Frame = 0; Frame < Result.size(); ++Frame)
	{
		const size_t Middle = size_t((Frame + 0.5) * Sound.SampleRate / FramesPerSecond);
		const size_t First = Middle - (std::min)(Middle, Window / 2), End = (std::min)(Middle + Window / 2, Count);
		double Energy = 0.;
		for (size_t Index = First * Sound.Channels; Index < End * Sound.Channels; ++Index)
			Energy += double(Sound.Samples[Index]) * Sound.Samples[Index];
		Result[Frame] = float(std::sqrt(Energy / ((End - First) * Sound.Channels)));
		Loudest = (std::max)(Loudest, Result[Frame]);
	}
	for (float& Value : Result)
		Value = Loudest > 0.f ? Value / Loudest : 0.f;
	return Result;
}

#ifdef WITH_POCKETSPHINX

constexpr int ModelRate = 16000;

EViseme VisemeOf(const char* Phoneme)
{
	static const struct { const char* Phonemes; EViseme Viseme; } Table[] =
	{
		{" AA AE AH AY AW ", VIS_aa}, {" EH EY ER ", VIS_E}, {" IH IY Y ", VIS_I}, {" AO OW OY ", VIS_O}, {" UH UW W ", VIS_U},
		{" P B M ", VIS_PP}, {" S Z SH ZH ", VIS_SS}, {" TH DH ", VIS_TH}, {" T D ", VIS_DD}, {" F V ", VIS_FF},
		{" K G HH ", VIS_kk}, {" N NG ", VIS_nn}, {" R L ", VIS_RR}, {" CH JH ", VIS_CH},
	};
	const std::string Name = " " + std::string(Phoneme) + " ";
	for (const auto& Row : Table)
		if (std::strstr(Row.Phonemes, Name.c_str()))
			return Row.Viseme;
	return VIS_sil;
}

// One channel at the rate that the model knows. Tones that this rate cannot carry are filtered out.
std::vector<int16_t> Resample(const FXactMusic& Sound)
{
	constexpr double Pi = 3.14159265358979323846;
	const ptrdiff_t Count = ptrdiff_t(Sound.Samples.size() / Sound.Channels);
	const double Step = double(Sound.SampleRate) / ModelRate;
	const double Cutoff = 0.95 * (std::min)(1., 1. / Step);
	const double Reach = 12. / Cutoff;
	std::vector<float> Mixed(Count);
	for (ptrdiff_t Index = 0; Index < Count; ++Index)
	{
		for (int Channel = 0; Channel < Sound.Channels; ++Channel)
			Mixed[Index] += Sound.Samples[Index * Sound.Channels + Channel];
		Mixed[Index] /= Sound.Channels;
	}
	std::vector<int16_t> Result(size_t(Count / Step));
	for (size_t Index = 0; Index < Result.size(); ++Index)
	{
		const double Place = Index * Step;
		double Sum = 0.;
		for (ptrdiff_t Other = (std::max)(ptrdiff_t(std::ceil(Place - Reach)), ptrdiff_t(0)); Other < Count && Other <= Place + Reach; ++Other)
		{
			const double X = Other - Place;
			const double Sinc = X == 0. ? Cutoff : std::sin(Pi * Cutoff * X) / (Pi * X);
			Sum += Mixed[Other] * Sinc * (0.5 + 0.5 * std::cos(Pi * X / Reach));
		}
		Result[Index] = int16_t((std::min)((std::max)(std::lround(Sum), -32768L), 32767L));
	}
	return Result;
}

std::vector<uint8_t> Listen(const FXactMusic& Sound, const std::string& Model)
{
	// The library ends the program when a file of the model is missing.
	for (const char* Name : {"feat.params", "mdef", "means", "noisedict", "phones.lm.bin", "sendump", "transition_matrices", "variances"})
		if (!std::ifstream(Model + "/" + Name))
			return {};

	const std::vector<int16_t> Voice = Resample(Sound);
	static std::mutex OneAtATime;
	const std::lock_guard<std::mutex> Lock(OneAtATime);
	err_set_loglevel(ERR_FATAL);
	const std::unique_ptr<ps_config_t, decltype(&ps_config_free)> Config(ps_config_init(nullptr), ps_config_free);
	ps_config_set_str(Config.get(), "hmm", Model.c_str());
	ps_config_set_str(Config.get(), "allphone", (Model + "/phones.lm.bin").c_str());
	// Phonemes without regard to their neighbours, and few guesses followed: a little less exact, but six times faster.
	ps_config_set_bool(Config.get(), "allphone_ci", 1);
	ps_config_set_float(Config.get(), "beam", 1e-20);
	ps_config_set_float(Config.get(), "pbeam", 1e-20);
	ps_config_set_float(Config.get(), "lw", 2.);
	const std::unique_ptr<ps_decoder_t, decltype(&ps_free)> Decoder(ps_init(Config.get()), ps_free);
	if (!Decoder || ps_start_utt(Decoder.get()) < 0)
		return {};
	ps_process_raw(Decoder.get(), Voice.data(), Voice.size(), 0, 1);
	ps_end_utt(Decoder.get());

	std::vector<uint8_t> Result(Voice.size() * FramesPerSecond / ModelRate, VIS_sil);
	for (ps_seg_t* Segment = ps_seg_iter(Decoder.get()); Segment; Segment = ps_seg_next(Segment))
	{
		int First, Last;
		ps_seg_frames(Segment, &First, &Last);
		for (int Frame = First; Frame <= Last && Frame < int(Result.size()); ++Frame)
			Result[Frame] = uint8_t(VisemeOf(ps_seg_word(Segment)));
	}
	return Result;
}

#endif

}

FVoiceShapes::FVoiceShapes(FXactMusic Sound, const std::string& Model)
	: Loudness(Measure(Sound))
{
#ifdef WITH_POCKETSPHINX
	if (!Loudness.empty())
		Listening = std::async(std::launch::async, [Sound = std::move(Sound), Model] { return Listen(Sound, Model); });
#endif
}

void FVoiceShapes::Wait()
{
	if (Listening.valid())
		Visemes = Listening.get();
}

FVoiceShapes::FFrame FVoiceShapes::At(float Seconds)
{
	if (Listening.valid() && Listening.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
		Wait();
	FFrame Result;
	const float Index = Seconds * FramesPerSecond;
	if (!(Index >= 0.f && Index < float(Loudness.size())))
		return Result;
	Result.Loudness = Loudness[size_t(Index)];
	if (Visemes.empty())
		Result.Viseme = VIS_aa;
	else if (size_t(Index) < Visemes.size())
		Result.Viseme = Visemes[size_t(Index)];
	return Result;
}
