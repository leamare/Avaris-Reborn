#include "EnginePrivate.h"
#include "ALAudio.h"
#include "SDLDrv.h"
#include "FMallocAnsi.h"
#include "FConfigCacheIni.h"
#include "FFileManagerLinux.h"

#include <AL/al.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <new>
#include <vector>

static FMallocAnsi Malloc;
static FFileManagerLinux FileManager;

static void Put16(std::vector<uint8_t>& Data, size_t Offset, uint16_t Value)
{
	Data[Offset] = uint8_t(Value);
	Data[Offset + 1] = uint8_t(Value >> 8);
}

static void Put32(std::vector<uint8_t>& Data, size_t Offset, uint32_t Value)
{
	for (int Index = 0; Index < 4; ++Index)
		Data[Offset + Index] = uint8_t(Value >> (Index * 8));
}

static bool WriteMusicFixture(const std::filesystem::path& Filename)
{
	std::vector<uint8_t> Data(2048 + 144, 0);
	Data[0] = 'W'; Data[1] = 'B'; Data[2] = 'N'; Data[3] = 'D';
	Put32(Data, 4, 3);
	Put32(Data, 8, 40);
	Put32(Data, 16, 80);
	Put32(Data, 32, 2048);
	Put32(Data, 36, 144);
	Put32(Data, 40, 0x00020001);
	Put32(Data, 44, 1);
	Put32(Data, 64, 4);
	Put32(Data, 68, 64);
	Put32(Data, 72, 0x800);
	for (int Block = 0; Block < 2; ++Block)
	{
		const size_t Offset = 2048 + Block * 72;
		Put16(Data, Offset, uint16_t(100 + Block));
		Put16(Data, Offset + 4, uint16_t(-100 - Block));
	}
	FILE* File = std::fopen(Filename.string().c_str(), "wb");
	const bool Written = File && std::fwrite(Data.data(), 1, Data.size(), File) == Data.size();
	if (File)
		std::fclose(File);
	return Written;
}

static bool WriteSoundFixtures(const std::filesystem::path& Root)
{
	const char* CueNames[] = {"A_Probe\\Ping", "A_Probe\\Pong", "A_Probe\\Neutral"};
	const int16_t Pitches[] = {-4096, 4096, 0};
	const size_t RecordStart = 0x38 + 3 * 20;
	const size_t NamesStart = RecordStart + 3 * 20;
	const size_t BankNameOffset = NamesStart + 3 * 16;
	const size_t Track = BankNameOffset + 16;
	const size_t Event = Track + 5;
	std::vector<uint8_t> Sound(Event + 8 + 16, 0);
	Sound[0] = 'S'; Sound[1] = 'D'; Sound[2] = 'B'; Sound[3] = 'K';
	Put16(Sound, 4, 11);
	Put32(Sound, 8, BankNameOffset);
	Put16(Sound, 0x1c, 3);
	Put16(Sound, 0x1e, 3);
	Put16(Sound, 0x22, 1);
	const char* BankName = "A_Probe";
	std::memcpy(Sound.data() + BankNameOffset, BankName, std::strlen(BankName) + 1);
	for (size_t Index = 0; Index < 3; ++Index)
	{
		const size_t NameOffset = NamesStart + Index * 16;
		const size_t Record = RecordStart + Index * 20;
		Put16(Sound, 0x38 + Index * 20 + 2, Index);
		Put32(Sound, 0x38 + Index * 20 + 4, NameOffset);
		std::memcpy(Sound.data() + NameOffset, CueNames[Index], std::strlen(CueNames[Index]) + 1);
		Put16(Sound, Record + 4, uint16_t(-512));
		Put16(Sound, Record + 6, uint16_t(Pitches[Index]));
		Sound[Record + 10] = 1;
		Sound[Record + 11] = 0x08;
		Sound[Record + 14] = 100;
		Sound[Record + 15] = 1;
	}
	Put32(Sound, RecordStart + 20, Track);
	Sound[RecordStart + 20 + 11] = 0;
	Sound[Track] = 1;
	Put32(Sound, Track + 1, Event);
	Sound[Event] = 1;
	Sound[Event + 4] = 16;
	Put16(Sound, Event + 12, 2048);
	Put16(Sound, Event + 14, 4096);
	Put16(Sound, Event + 16, uint16_t(-400));
	Put16(Sound, Event + 18, uint16_t(-200));
	std::vector<uint8_t> Waves(2048 + 256, 0);
	Waves[0] = 'W'; Waves[1] = 'B'; Waves[2] = 'N'; Waves[3] = 'D';
	Put32(Waves, 4, 3);
	Put32(Waves, 8, 40);
	Put32(Waves, 16, 80);
	Put32(Waves, 32, 2048);
	Put32(Waves, 36, 256);
	Put32(Waves, 40, 1);
	Put32(Waves, 44, 1);
	Put32(Waves, 64, 24);
	Put32(Waves, 72, 512);
	Put32(Waves, 80 + 4, 0x80000000u | (22050u << 5) | 4u);
	Put32(Waves, 80 + 8, 0);
	Put32(Waves, 80 + 12, 256);
	bool Written = false;
	FILE* SoundFile = std::fopen((Root / "Sounds" / "A_Probe.xsb").string().c_str(), "wb");
	FILE* WaveFile = std::fopen((Root / "Sounds" / "A_Probe.xwb").string().c_str(), "wb");
	Written = SoundFile && WaveFile &&
		std::fwrite(Sound.data(), 1, Sound.size(), SoundFile) == Sound.size() &&
		std::fwrite(Waves.data(), 1, Waves.size(), WaveFile) == Waves.size();
	if (SoundFile)
		std::fclose(SoundFile);
	if (WaveFile)
		std::fclose(WaveFile);
	return Written;
}

static bool WriteSequenceFixtures(const std::filesystem::path& Root)
{
	const size_t IndexStart = 0x38;
	const size_t ComplexRecordStart = IndexStart + 20;
	const size_t NameStart = ComplexRecordStart + 20;
	const size_t BankNameOffset = NameStart + 16;
	const size_t SoundStart = BankNameOffset + 64;
	const size_t SequenceRecord = SoundStart + 20;
	const size_t SequenceEvent = SequenceRecord + 20;
	const size_t VariationTable = SequenceEvent + 8 + 20;
	std::vector<uint8_t> Sound(VariationTable + 20, 0);
	Sound[0] = 'S'; Sound[1] = 'D'; Sound[2] = 'B'; Sound[3] = 'K';
	Put16(Sound, 4, 11);
	Put32(Sound, 8, BankNameOffset);
	Put16(Sound, 0x1c, 1);
	Put16(Sound, 0x1e, 1);
	Put16(Sound, 0x22, 1);
	std::memcpy(Sound.data() + BankNameOffset, "A_Sequence", 11);
	const size_t CueIndex = IndexStart;
	const size_t CueNameOffset = NameStart;
	Put16(Sound, CueIndex + 2, 0);
	Put32(Sound, CueIndex + 4, CueNameOffset);
	std::memcpy(Sound.data() + CueNameOffset, "A_Sequence\\Order", 18);
	Put32(Sound, CueIndex + 8, 0);
	Put32(Sound, ComplexRecordStart, SoundStart);
	Put32(Sound, SequenceRecord, SoundStart);
	Sound[SoundStart] = 1;
	Put32(Sound, SoundStart + 1, SequenceEvent);
	Sound[SequenceEvent] = 1;
	Sound[SequenceEvent + 4] = 20;
	Sound[SequenceEvent + 5] = 4;
	Put32(Sound, SequenceEvent + 8, VariationTable);
	Sound[SequenceRecord + 10] = 1;
	Sound[SequenceRecord + 11] = 0x10;
	Sound[SoundStart + 14] = 100;
	Sound[SoundStart + 15] = 1;
	Sound[VariationTable] = 2;
	Sound[VariationTable + 1] = 0;
	Put16(Sound, VariationTable + 2, 4);
	Put16(Sound, VariationTable + 4, 0);
	Put16(Sound, VariationTable + 10, 4999);
	Put16(Sound, VariationTable + 12, 1);
	Put16(Sound, VariationTable + 14, 0);
	Put16(Sound, VariationTable + 16, 5000);
	Put16(Sound, VariationTable + 18, 10000);

	std::vector<uint8_t> Waves(2048 + 512, 0);
	Waves[0] = 'W'; Waves[1] = 'B'; Waves[2] = 'N'; Waves[3] = 'D';
	Put32(Waves, 4, 3);
	Put32(Waves, 8, 40);
	Put32(Waves, 16, 80);
	Put32(Waves, 32, 2048);
	Put32(Waves, 36, 512);
	Put32(Waves, 40, 1);
	Put32(Waves, 44, 2);
	Put32(Waves, 64, 24);
	Put32(Waves, 72, 512);
	for (int Index = 0; Index < 2; ++Index)
	{
		const size_t Entry = 80 + size_t(Index) * 24;
		Put32(Waves, Entry + 4, 0x80000000u | (22050u << 5) | 4u);
		Put32(Waves, Entry + 8, Index * 256);
		Put32(Waves, Entry + 12, 256);
		std::fill(Waves.begin() + 2048 + Index * 256, Waves.begin() + 2048 + (Index + 1) * 256, Index ? 0x30 : 0x10);
	}
	FILE* SoundFile = std::fopen((Root / "Sounds" / "A_Sequence.xsb").string().c_str(), "wb");
	FILE* WaveFile = std::fopen((Root / "Sounds" / "A_Sequence.xwb").string().c_str(), "wb");
	bool Written = SoundFile && WaveFile &&
		std::fwrite(Sound.data(), 1, Sound.size(), SoundFile) == Sound.size() &&
		std::fwrite(Waves.data(), 1, Waves.size(), WaveFile) == Waves.size();
	if (SoundFile)
		std::fclose(SoundFile);
	if (WaveFile)
		std::fclose(WaveFile);
	if (Written)
	{
		std::vector<FXactCue> Cues;
		std::string Error;
		Written = LoadXactSoundCues((Root / "Sounds" / "A_Sequence.xsb").string().c_str(), Cues, Error) &&
			Cues.size() == 1 && Cues.front().PlaylistMode == 0 && Cues.front().WaveChoices.size() == 2;
	}
	return Written;
}

int main(int argc, char** argv)
{
	GMalloc = &Malloc;
	GMalloc->Init();
	GFileManager = &FileManager;
	GLog = GNull;
	FName::StaticInit();
	GConfig = new FConfigCacheIni;
	GConfig->Init(TEXT("Default.ini"), TEXT("User.ini"), 0);
	GConfig->SetString(TEXT("Engine.Engine"), TEXT("Canvas"), TEXT("Engine.Canvas"));
	GConfig->SetString(TEXT("Engine.Engine"), TEXT("Input"), TEXT("Engine.Input"));
	UObject::StaticInit();
	GSys = new USystem;
	GSys->AddToRoot();
	GEngineStats.Init();
	void* OpenAL = appGetDllHandle(TEXT("libopenal.so.1"));
	void* Module = argc >= 2 ? appGetDllHandle(appFromAnsi(argv[1])) : nullptr;
	if (Module)
		UObject::ProcessRegistrants();
	UClass* AudioClass = Module ? FindObject<UClass>(ANY_PACKAGE, TEXT("ALAudioSubsystem")) : nullptr;
	UAudioSubsystem* Base = AudioClass ? (UAudioSubsystem*)UObject::StaticConstructObject(AudioClass) : nullptr;
	UALAudioSubsystem* Audio = (UALAudioSubsystem*)Base;
	auto BufferData = OpenAL ? (decltype(&alBufferData))appGetDllExport(OpenAL, TEXT("alBufferData")) : nullptr;
	auto Sourcei = OpenAL ? (decltype(&alSourcei))appGetDllExport(OpenAL, TEXT("alSourcei")) : nullptr;
	auto SourcePlay = OpenAL ? (decltype(&alSourcePlay))appGetDllExport(OpenAL, TEXT("alSourcePlay")) : nullptr;
	auto SourceStop = OpenAL ? (decltype(&alSourceStop))appGetDllExport(OpenAL, TEXT("alSourceStop")) : nullptr;
	auto GenSources = OpenAL ? (decltype(&alGenSources))appGetDllExport(OpenAL, TEXT("alGenSources")) : nullptr;
	auto GetSourcei = OpenAL ? (decltype(&alGetSourcei))appGetDllExport(OpenAL, TEXT("alGetSourcei")) : nullptr;
	auto GetSourcef = OpenAL ? (decltype(&alGetSourcef))appGetDllExport(OpenAL, TEXT("alGetSourcef")) : nullptr;
	auto GetSource3f = OpenAL ? (decltype(&alGetSource3f))appGetDllExport(OpenAL, TEXT("alGetSource3f")) : nullptr;
	auto GetListener3f = OpenAL ? (decltype(&alGetListener3f))appGetDllExport(OpenAL, TEXT("alGetListener3f")) : nullptr;
	auto GetListenerfv = OpenAL ? (decltype(&alGetListenerfv))appGetDllExport(OpenAL, TEXT("alGetListenerfv")) : nullptr;
	if (!Audio || !BufferData || !Sourcei || !SourcePlay || !SourceStop || !GenSources || !GetSourcei || !GetSourcef || !GetSource3f || !GetListener3f || !GetListenerfv || !Base->Init())
	{
		std::fprintf(stderr, "FAIL: deferred OpenAL subsystem initialization failed: module=%p class=%p audio=%p\n", Module, AudioClass, Audio);
		UObject::StaticExit();
		FName::StaticExit();
		return 1;
	}
	for (INT Category = 0; Category < UAudioSubsystem::VOLUME_Max; ++Category)
		Base->SetCategoryVolume(UAudioSubsystem::EVolumeCategory(Category), 1.f);
	ALshort Wave[64] = {};
	BufferData(Audio->MusicBuffer, AL_FORMAT_MONO16, Wave, sizeof(Wave), 22050);
	Sourcei(Audio->MusicSource, AL_BUFFER, Audio->MusicBuffer);
	SourcePlay(Audio->MusicSource);
	const UBOOL Stopped = Base->StopMusic(999, 0.f);
	ALint State = AL_INITIAL;
	GetSourcei(Audio->MusicSource, AL_SOURCE_STATE, &State);
	const bool StalePreserved = !Stopped && State == AL_PLAYING;
	if (!StalePreserved)
		std::fprintf(stderr, "FAIL: stale music handle stopped unrelated playback: returned=%d state=%d expected=%d\n", Stopped, State, AL_PLAYING);
	Audio->CurrentMusicHandle = 1;
	Audio->CurrentMusicSong = TEXT("Probe");
	const INT RepeatedHandle = Base->PlayMusic(TEXT("Probe"), 0.f);
	GetSourcei(Audio->MusicSource, AL_SOURCE_STATE, &State);
	const bool RepeatedPreserved = RepeatedHandle == 1 && State == AL_PLAYING;
	if (!RepeatedPreserved)
		std::fprintf(stderr, "FAIL: repeated song restarted playback: handle=%d state=%d\n", RepeatedHandle, State);
	const UBOOL ValidStopped = Base->StopMusic(1, 0.f);
	GetSourcei(Audio->MusicSource, AL_SOURCE_STATE, &State);
	Base->Update();
	ALint UpdatedState = AL_INITIAL;
	GetSourcei(Audio->MusicSource, AL_SOURCE_STATE, &UpdatedState);
	const bool StopPersisted = ValidStopped && State == AL_STOPPED && UpdatedState == AL_STOPPED && Audio->CurrentMusicHandle == 0;
	if (!StopPersisted)
		std::fprintf(stderr, "FAIL: valid stop did not persist: returned=%d state=%d updated=%d handle=%d\n", ValidStopped, State, UpdatedState, Audio->CurrentMusicHandle);
	USDLClient* Client = new USDLClient;
	Client->Engine = (UEngine*)UObject::StaticConstructObject(UGameEngine::StaticClass());
	const UBOOL WasEditor = GIsEditor;
	GIsEditor = 1;
	USDLViewport* View = new(Client) USDLViewport;
	GIsEditor = WasEditor;
	APlayerController* Controller = ConstructObject<APlayerController>(APlayerController::StaticClass());
	AActor* Listener = ConstructObject<AActor>(AActor::StaticClass());
	AActor* Emitter = ConstructObject<AActor>(AActor::StaticClass());
	Listener->Location = FVector(10.f, 20.f, 30.f);
	Emitter->Location = FVector(40.f, 50.f, 60.f);
	Controller->ViewTarget = Listener;
	View->Actor = Controller;
	Base->SetViewport(View);
	UALAudioSubsystem::FEffect Effect;
	GenSources(1, &Effect.Source);
	Sourcei(Effect.Source, AL_BUFFER, Audio->MusicBuffer);
	Effect.Actor = Emitter;
	Effect.Positional = 1;
	Audio->Effects.push_back(Effect);
	Base->Update();
	float Position[3] = {}, ListenerPosition[3] = {}, Orientation[6] = {};
	GetSource3f(Effect.Source, AL_POSITION, &Position[0], &Position[1], &Position[2]);
	GetListener3f(AL_POSITION, &ListenerPosition[0], &ListenerPosition[1], &ListenerPosition[2]);
	GetListenerfv(AL_ORIENTATION, Orientation);
	const bool SpatialMatches = Position[0] == 50.f && Position[1] == 60.f && Position[2] == -40.f &&
		ListenerPosition[0] == 20.f && ListenerPosition[1] == 30.f && ListenerPosition[2] == -10.f &&
		Orientation[0] == 0.f && Orientation[1] == 0.f && Orientation[2] == -1.f;
	if (!SpatialMatches)
		std::fprintf(stderr, "FAIL: Unreal/OpenAL coordinates differ: source=%f,%f,%f listener=%f,%f,%f forward=%f,%f,%f\n",
			Position[0], Position[1], Position[2], ListenerPosition[0], ListenerPosition[1], ListenerPosition[2], Orientation[0], Orientation[1], Orientation[2]);
	SourcePlay(Effect.Source);
	SourceStop(Effect.Source);
	Base->NotifyPauseChange(1);
	Base->NotifyPauseChange(0);
	GetSourcei(Effect.Source, AL_SOURCE_STATE, &State);
	const bool PausePreserved = State == AL_STOPPED;
	if (!PausePreserved)
		std::fprintf(stderr, "FAIL: unpausing restarted an already-stopped effect: state=%d\n", State);
	const std::filesystem::path OriginalDirectory = std::filesystem::current_path();
	const std::filesystem::path FixtureRoot = argc >= 3 ? std::filesystem::path(argv[2]) : std::filesystem::path();
	const bool FixtureReady = !FixtureRoot.empty() && (std::filesystem::create_directories(FixtureRoot / "Sounds"),
		std::filesystem::create_directories(FixtureRoot / "System"),
		WriteMusicFixture(FixtureRoot / "Sounds" / "M_Probe.xwb") && WriteSoundFixtures(FixtureRoot) && WriteSequenceFixtures(FixtureRoot));
	if (FixtureReady)
		std::filesystem::current_path(FixtureRoot / "System");
	Base->CleanUp();
	const FName ExistingCue(TEXT("Existing"));
	std::vector<ALuint> OriginalSources;
	for (INT Index = 0; Index < INT(UALAudioSubsystem::MaxEffects); ++Index)
	{
		UALAudioSubsystem::FEffect Active;
		GenSources(1, &Active.Source);
		Sourcei(Active.Source, AL_BUFFER, Audio->MusicBuffer);
		SourcePlay(Active.Source);
		Active.Cue = ExistingCue;
		Audio->Effects.push_back(Active);
		OriginalSources.push_back(Active.Source);
	}
	const FName ProbeCue(TEXT("A_Probe.Ping"));
	Base->PlaySoundCue(nullptr, ProbeCue, 0, 0.f);
	float LowPitch = 0.f;
	GetSourcef(Audio->Effects.back().Source, AL_PITCH, &LowPitch);
	const bool VictimReplaced = Audio->Effects.size() == UALAudioSubsystem::MaxEffects && Audio->Effects.back().Cue == ProbeCue &&
		Audio->Effects.back().Source == OriginalSources[0] && Audio->Effects.front().Source == OriginalSources[1];
	bool SequentialReplacement = true;
	for (INT Index = 1; Index < 4; ++Index)
	{
		Base->PlaySoundCue(nullptr, ProbeCue, 0, 0.f);
		SequentialReplacement = SequentialReplacement && Audio->Effects.size() == UALAudioSubsystem::MaxEffects &&
			Audio->Effects.back().Cue == ProbeCue && Audio->Effects.back().Source == OriginalSources[Index];
	}
	const bool ConcurrencyMatches = VictimReplaced && SequentialReplacement;
	if (!ConcurrencyMatches)
		std::fprintf(stderr, "FAIL: overflow cues did not take the sources of the oldest effects in order: count=%llu first=%d sequential=%d\n",
			(unsigned long long)Audio->Effects.size(), VictimReplaced, SequentialReplacement);
	const FName SequenceCue(TEXT("A_Sequence.Order"));
	bool SequencePlayed = true;
	bool SawFirstWave = false;
	bool SawSecondWave = false;
	for (INT Index = 0; Index < 64; ++Index)
	{
		Base->PlaySoundCue(nullptr, SequenceCue, 0, 0.f);
		const auto Effect = std::find_if(Audio->Effects.rbegin(), Audio->Effects.rend(),
			[&](const UALAudioSubsystem::FEffect& Candidate) { return Candidate.Cue == SequenceCue; });
		if (Effect == Audio->Effects.rend())
		{
			SequencePlayed = false;
			break;
		}
		ALint Buffer = 0;
		GetSourcei(Effect->Source, AL_BUFFER, &Buffer);
		const auto CueBank = Audio->Banks.find("A_Sequence");
		if (CueBank != Audio->Banks.end())
		{
			const auto Wave0 = CueBank->second.Buffers.find(0);
			const auto Wave1 = CueBank->second.Buffers.find(1);
			SawFirstWave |= Wave0 != CueBank->second.Buffers.end() && ALint(Wave0->second) == Buffer;
			SawSecondWave |= Wave1 != CueBank->second.Buffers.end() && ALint(Wave1->second) == Buffer;
		}
	}
	const bool SequenceMatches = SequencePlayed && SawFirstWave && SawSecondWave;
	if (!SequenceMatches)
		std::fprintf(stderr, "FAIL: weighted cue did not play both authored wave buffers: played=%d first=%d second=%d\n",
			SequencePlayed, SawFirstWave, SawSecondWave);
	const FName HighCue(TEXT("A_Probe.Pong"));
	const FName NeutralCue(TEXT("A_Probe.Neutral"));
	Base->PlaySoundCue(nullptr, HighCue, 0, 0.f);
	Base->PlaySoundCue(nullptr, NeutralCue, 0, 0.f);
	float HighPitch = 0.f, NeutralPitch = 0.f;
	ALuint HighSource = 0;
	for (const auto& Active : Audio->Effects)
	{
		if (Active.Cue == HighCue)
		{
			HighSource = Active.Source;
			GetSourcef(Active.Source, AL_PITCH, &HighPitch);
		}
		else if (Active.Cue == NeutralCue)
			GetSourcef(Active.Source, AL_PITCH, &NeutralPitch);
	}
	const bool PitchMatches = LowPitch == 0.5f && HighPitch >= 2.f * std::sqrt(2.f) && HighPitch <= 4.f && NeutralPitch == 1.f;
	if (!PitchMatches)
		std::fprintf(stderr, "FAIL: authored pitch ratios %.6f, %.6f, %.6f; expected 0.5, [2.828427, 4], 1\n", LowPitch, HighPitch, NeutralPitch);
	float VariableGain = 0.f, UpdatedGain = 0.f;
	if (HighSource)
	{
		GetSourcef(HighSource, AL_GAIN, &VariableGain);
		Base->SetCategoryVolume(UAudioSubsystem::VOLUME_FX, Base->GetCategoryVolume(UAudioSubsystem::VOLUME_FX) * 0.5f);
		GetSourcef(HighSource, AL_GAIN, &UpdatedGain);
	}
	const bool GainMatches = VariableGain >= 0.316227f && VariableGain <= 0.398108f && std::fabs(UpdatedGain - VariableGain * std::sqrt(0.5f)) < 0.00001f;
	if (!GainMatches)
		std::fprintf(stderr, "FAIL: authored track gain %.6f / %.6f after FX volume change\n", VariableGain, UpdatedGain);
	Base->NotifyLevelChange();
	const bool LevelCleaned = Audio->Effects.empty() && Audio->Viewport == nullptr;
	if (!LevelCleaned)
		std::fprintf(stderr, "FAIL: level change retained %llu effects and viewport=%p\n", (unsigned long long)Audio->Effects.size(), Audio->Viewport);
	const INT FadeHandle = FixtureReady ? Base->PlayMusic(TEXT("Probe"), 2.f) : 0;
	float FadeGain = -1.f;
	if (FadeHandle)
		GetSourcef(Audio->MusicSource, AL_GAIN, &FadeGain);
	const float UnlistedSongGain = 0.178f;
	const bool FadeMatches = FadeHandle > 0 && std::fabs(FadeGain - UnlistedSongGain) < 0.0001f;
	if (!FadeMatches)
		std::fprintf(stderr, "FAIL: original ignored fade-in did not retain category gain: handle=%d gain=%f expected=%f\n",
			FadeHandle, FadeGain, UnlistedSongGain);
	Base->StopAllMusic(0.f);
	if (FixtureReady)
		std::filesystem::current_path(OriginalDirectory);
	UObject::StaticExit();
	FName::StaticExit();
	if (FixtureReady)
		std::filesystem::remove_all(FixtureRoot);
	const bool Passed = StalePreserved && RepeatedPreserved && StopPersisted && SpatialMatches && PausePreserved && ConcurrencyMatches && SequenceMatches && PitchMatches && GainMatches && LevelCleaned && FadeMatches;
	if (Passed)
		std::puts("ALAudioTests: reference lifecycle, spatial, fade and concurrency checks passed");
	return Passed ? 0 : 1;
}
