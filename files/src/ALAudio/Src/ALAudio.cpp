#include "ALAudio.h"
#include "XactAudio.h"
#include <algorithm>
#include <cmath>

IMPLEMENT_PACKAGE(ALAudio);
IMPLEMENT_CLASS(UALAudioSubsystem);

static FVector UnrealToOpenAL(const FVector& Value)
{
	return FVector(Value.Y, Value.Z, -Value.X);
}

void UALAudioSubsystem::StaticConstructor()
{
}

UBOOL UALAudioSubsystem::Init()
{
	Device = alcOpenDevice(nullptr);
	if (!Device)
	{
		GLog->Logf(TEXT("OpenAL could not open the default audio device"));
		return 0;
	}
	Context = alcCreateContext(Device, nullptr);
	if (!Context || !alcMakeContextCurrent(Context))
	{
		GLog->Logf(TEXT("OpenAL could not create an audio context"));
		if (Context)
			alcDestroyContext(Context);
		Context = nullptr;
		alcCloseDevice(Device);
		Device = nullptr;
		return 0;
	}
	alGenSources(1, &MusicSource);
	alGenBuffers(1, &MusicBuffer);
	alSourcei(MusicSource, AL_SOURCE_RELATIVE, AL_TRUE);
	alSource3f(MusicSource, AL_POSITION, 0.f, 0.f, 0.f);
	if (!MusicSource || !MusicBuffer || alGetError() != AL_NO_ERROR)
	{
		GLog->Logf(TEXT("OpenAL could not allocate music playback objects"));
		return 0;
	}
	CueRandom.seed(appCycles());
	// The level of the menu starts its music while the startup screens are still to come, it waits for the first update.
	if (alcIsExtensionPresent(Device, "ALC_SOFT_pause_device"))
	{
		ResumeDevice = (LPALCDEVICERESUMESOFT)alcGetProcAddress(Device, "alcDeviceResumeSOFT");
		if (LPALCDEVICEPAUSESOFT PauseDevice = (LPALCDEVICEPAUSESOFT)alcGetProcAddress(Device, "alcDevicePauseSOFT"))
			PauseDevice(Device);
	}
	GLog->Logf(TEXT("OpenAL audio initialized: %s"), appFromAnsi(alcGetString(Device, ALC_DEVICE_SPECIFIER)));
	return 1;
}

void UALAudioSubsystem::Destroy()
{
	for (FEffect& Effect : Effects)
		alDeleteSources(1, &Effect.Source);
	Effects.clear();
	for (auto& Bank : Banks)
		for (auto& Buffer : Bank.second.Buffers)
			alDeleteBuffers(1, &Buffer.second);
	Banks.clear();
	StopAllMusic(0.f);
	if (MusicSource)
		alDeleteSources(1, &MusicSource);
	if (MusicBuffer)
		alDeleteBuffers(1, &MusicBuffer);
	MusicSource = 0;
	MusicBuffer = 0;
	if (Context)
	{
		alcMakeContextCurrent(nullptr);
		alcDestroyContext(Context);
	}
	if (Device)
		alcCloseDevice(Device);
	Context = nullptr;
	Device = nullptr;
	Super::Destroy();
}

UBOOL UALAudioSubsystem::Exec(const TCHAR* Cmd, FOutputDevice& Ar)
{
	if (ParseCommand(&Cmd, TEXT("MUSIC")))
	{
		FString Song;
		if (Parse(Cmd, TEXT("SONG="), Song))
			PlayMusic(Song, 0.f);
		return 1;
	}
	if (ParseCommand(&Cmd, TEXT("SOUNDTEST")))
	{
		if (Viewport && Viewport->Actor)
			PlaySoundCue(Viewport->Actor, FName(*FString(Cmd)), 1);
		return 1;
	}
	return 0;
}

void UALAudioSubsystem::Update()
{
	if (ResumeDevice)
	{
		ResumeDevice(Device);
		ResumeDevice = nullptr;
	}
	for (size_t Index = 0; Index < Effects.size();)
	{
		ALint State = AL_INITIAL;
		alGetSourcei(Effects[Index].Source, AL_SOURCE_STATE, &State);
		if (State == AL_STOPPED)
		{
			alDeleteSources(1, &Effects[Index].Source);
			Effects.erase(Effects.begin() + Index);
			continue;
		}
		if (Effects[Index].Positional && Effects[Index].Actor)
		{
			const FVector& Location = Effects[Index].Actor->Location;
			const FVector ALPosition = UnrealToOpenAL(Location);
			alSource3f(Effects[Index].Source, AL_POSITION, ALPosition.X, ALPosition.Y, ALPosition.Z);
			if (Viewport && Viewport->Actor && Viewport->Actor->ViewTarget)
				alSourcef(Effects[Index].Source, AL_GAIN, Effects[Index].Gain * CueAttenuation(Effects[Index].Distance, (Location - Viewport->Actor->ViewTarget->Location).Size()));
		}
		++Index;
	}
	if (Viewport && Viewport->Actor)
	{
		AActor* Listener = Viewport->Actor->ViewTarget ? Viewport->Actor->ViewTarget : Viewport->Actor;
		const FVector& Location = Listener->Location;
		const FVector ALPosition = UnrealToOpenAL(Location);
		const FVector Forward = UnrealToOpenAL(Listener->Rotation.Vector());
		const ALfloat Orientation[] = {Forward.X, Forward.Y, Forward.Z, 0.f, 1.f, 0.f};
		alListener3f(AL_POSITION, ALPosition.X, ALPosition.Y, ALPosition.Z);
		alListenerfv(AL_ORIENTATION, Orientation);
	}
}

INT UALAudioSubsystem::PlayMusic(FString Song, FLOAT FadeInTime)
{
	if (!Context)
		return 0;
	if (Song.Len() == 0 || Song == TEXT("None"))
	{
		StopAllMusic(0.f);
		return 0;
	}
	if (CurrentMusicHandle && CurrentMusicSong == Song)
		return CurrentMusicHandle;
	StopAllMusic(0.f);
	FString Filename = FString::Printf(TEXT("../Sounds/M_%s.xwb"), *Song);
	Filename = GFileManager->ResolvePath(*Filename);
	FXactMusic Music;
	std::string Error;
	if (!LoadXactMusic(TCHAR_TO_ANSI(*Filename), Music, Error))
	{
		GLog->Logf(TEXT("Unable to decode music %s: %s"), *Filename, appFromAnsi(Error.c_str()));
		return 0;
	}
	const ALenum Format = Music.Channels == 1 ? AL_FORMAT_MONO16 : Music.Channels == 2 ? AL_FORMAT_STEREO16 : AL_NONE;
	if (Format == AL_NONE)
		return 0;
	MusicPCM.assign(Music.Samples.begin(), Music.Samples.end());
	alBufferData(MusicBuffer, Format, MusicPCM.data(), ALsizei(MusicPCM.size() * sizeof(ALshort)), Music.SampleRate);
	alSourcei(MusicSource, AL_BUFFER, MusicBuffer);
	alSourcei(MusicSource, AL_LOOPING, AL_TRUE);
	alSourcef(MusicSource, AL_GAIN, CategoryVolumes[VOLUME_Music]);
	alSourcePlay(MusicSource);
	MusicPaused = 0;
	if (alGetError() != AL_NO_ERROR)
	{
		MusicPCM.clear();
		return 0;
	}
	CurrentMusicHandle = NextMusicHandle;
	NextMusicHandle = NextMusicHandle == MAXINT ? 1 : NextMusicHandle + 1;
	CurrentMusicSong = Song;
	GLog->Logf(TEXT("Playing music %s (%d Hz, %.2f seconds)"), *Song, Music.SampleRate,
		FLOAT(Music.Samples.size() / Music.Channels) / Music.SampleRate);
	return CurrentMusicHandle;
}

UBOOL UALAudioSubsystem::StopMusic(INT SongHandle, FLOAT FadeOutTime)
{
	if (SongHandle == 0 || SongHandle != CurrentMusicHandle)
		return 0;
	if (MusicSource)
	{
		alSourceStop(MusicSource);
		alSourcei(MusicSource, AL_BUFFER, 0);
	}
	MusicPCM.clear();
	MusicPaused = 0;
	CurrentMusicHandle = 0;
	CurrentMusicSong = TEXT("");
	return 1;
}

INT UALAudioSubsystem::StopAllMusic(FLOAT FadeOutTime)
{
	return StopMusic(CurrentMusicHandle, FadeOutTime) ? 1 : 0;
}

void UALAudioSubsystem::NotifyPauseChange(UBOOL bNowPaused)
{
	if (GamePaused == bNowPaused)
		return;
	GamePaused = bNowPaused;
	for (FEffect& Effect : Effects)
	{
		if (bNowPaused)
		{
			ALint State = AL_INITIAL;
			alGetSourcei(Effect.Source, AL_SOURCE_STATE, &State);
			Effect.ResumeOnUnpause = State == AL_PLAYING;
			if (Effect.ResumeOnUnpause)
				alSourcePause(Effect.Source);
		}
		else if (Effect.ResumeOnUnpause)
		{
			alSourcePlay(Effect.Source);
			Effect.ResumeOnUnpause = 0;
		}
	}
}

FLOAT UALAudioSubsystem::GetCategoryVolume(EVolumeCategory Category)
{
	return Category >= 0 && Category < VOLUME_Max ? CategoryVolumes[Category] : 0.f;
}

void UALAudioSubsystem::SetCategoryVolume(EVolumeCategory Category, FLOAT NewVolume)
{
	if (Category < 0 || Category >= VOLUME_Max)
		return;
	CategoryVolumes[Category] = Clamp<FLOAT>(NewVolume, 0.f, 1.f);
	if (Category == VOLUME_Music && MusicSource)
		alSourcef(MusicSource, AL_GAIN, CategoryVolumes[Category]);
	if (Category == VOLUME_FX)
		for (FEffect& Effect : Effects)
		{
			Effect.Gain = CategoryVolumes[VOLUME_FX] * Effect.Volume * Effect.Distance.AuthoredGain;
			alSourcef(Effect.Source, AL_GAIN, Effect.Gain);
		}
}

UALAudioSubsystem::FCueBank* UALAudioSubsystem::GetBank(const std::string& Name)
{
	auto Existing = Banks.find(Name);
	if (Existing != Banks.end())
		return &Existing->second;
	FCueBank Bank;
	std::string Error;
	const FString BankName = appFromAnsi(Name.c_str());
	FString SoundFilename = GFileManager->ResolvePath(*FString::Printf(TEXT("../Sounds/%s.xsb"), *BankName));
	FString WaveFilename = GFileManager->ResolvePath(*FString::Printf(TEXT("../Sounds/%s.xwb"), *BankName));
	if (!LoadXactSoundCues(TCHAR_TO_ANSI(*SoundFilename), Bank.Cues, Error) ||
		!LoadXactWaveBank(TCHAR_TO_ANSI(*WaveFilename), Bank.Waves, Error))
	{
		GLog->Logf(TEXT("Unable to load sound bank %s: %s"), *BankName, appFromAnsi(Error.c_str()));
		return nullptr;
	}
	return &Banks.emplace(Name, std::move(Bank)).first->second;
}

void UALAudioSubsystem::PlaySoundCue(AActor* SrcActor, FName SoundCue, UBOOL bAmbient, FLOAT Volume)
{
	if (!Context)
		return;
	if (bAmbient)
		for (size_t Index = 0; Index < Effects.size();)
		{
			if (Effects[Index].Actor == SrcActor && Effects[Index].Ambient)
			{
				alSourceStop(Effects[Index].Source);
				alDeleteSources(1, &Effects[Index].Source);
				Effects.erase(Effects.begin() + Index);
			}
			else
				++Index;
		}
	if (SoundCue == NAME_None || (SrcActor && SrcActor->bDeleteMe))
		return;
	FString BankName;
	FString CueName;
	FString Requested = *SoundCue;
	if (!Requested.Split(TEXT("."), &BankName, NULL))
		return;
	Requested.Split(TEXT("."), NULL, &CueName, 1);
	const std::string Friendly = TCHAR_TO_ANSI(*(BankName + TEXT("\\") + CueName));
	FCueBank* CueBank = GetBank(TCHAR_TO_ANSI(*BankName));
	if (!CueBank)
		return;
	const auto Cue = std::find_if(CueBank->Cues.begin(), CueBank->Cues.end(), [&](const FXactCue& Candidate) { return Candidate.Name == Friendly; });
	if (Cue == CueBank->Cues.end())
		return;
	int WaveIndex = Cue->Wave;
	std::string WaveBankName = Cue->WaveBankName;
	if (!Cue->WaveChoices.empty())
	{
		const uint16_t Roll = uint16_t(std::uniform_int_distribution<int>(0, 10000)(CueRandom));
		const int ChoiceIndex = SelectXactWaveChoice(*Cue, Roll);
		if (ChoiceIndex >= 0)
		{
			WaveIndex = Cue->WaveChoices[ChoiceIndex].Wave;
			WaveBankName = Cue->WaveChoices[ChoiceIndex].WaveBankName;
		}
	}
	FCueBank* WaveBank = WaveBankName.empty() || WaveBankName == TCHAR_TO_ANSI(*BankName)
		? CueBank
		: GetBank(WaveBankName);
	if (!WaveBank || WaveIndex < 0 || WaveIndex >= int(WaveBank->Waves.Waves.size()))
		return;
	FCueBank& Bank = *WaveBank;
	ALuint Buffer = 0;
	auto ExistingBuffer = Bank.Buffers.find(WaveIndex);
	if (ExistingBuffer != Bank.Buffers.end())
		Buffer = ExistingBuffer->second;
	else
	{
		FXactMusic Effect;
		std::string Error;
		if (!DecodeXactEffect(Bank.Waves, WaveIndex, Effect, Error))
			return;
		alGenBuffers(1, &Buffer);
		alBufferData(Buffer, Effect.Channels == 2 ? AL_FORMAT_STEREO16 : AL_FORMAT_MONO16, Effect.Samples.data(), ALsizei(Effect.Samples.size() * sizeof(int16_t)), Effect.SampleRate);
		Bank.Buffers.emplace(WaveIndex, Buffer);
	}
	FEffect Effect;
	Effect.Actor = SrcActor;
	Effect.Cue = SoundCue;
	Effect.Positional = SrcActor && Viewport && Viewport->Actor && SrcActor != Viewport->Actor &&
		!SrcActor->IsOwnedBy(Viewport->Actor->ViewTarget);
	Effect.Ambient = bAmbient;
	Effect.Distance.MinDistance = Cue->MinDistance;
	Effect.Distance.Rolloff = Cue->Rolloff;
	Effect.Distance.AuthoredGain = Cue->AuthoredGain;
	auto SampleVariation = [this](int Low, int High)
	{
		return Low == High ? Low : std::uniform_int_distribution<int>(Min(Low, High), Max(Low, High))(CueRandom);
	};
	const int PitchOffset = SampleVariation(Cue->PitchLow, Cue->PitchHigh);
	const int VolumeOffset = SampleVariation(Cue->VolumeLow, Cue->VolumeHigh);
	Effect.Volume = (Volume > 0.f ? Volume : 1.f) * std::pow(10.f, VolumeOffset / 2000.f);
	Effect.Gain = CategoryVolumes[VOLUME_FX] * Effect.Volume * Cue->AuthoredGain;
	if (Effect.Positional && Viewport && Viewport->Actor && Viewport->Actor->ViewTarget && Volume <= 0.f &&
		(SrcActor->Location - Viewport->Actor->ViewTarget->Location).Size() > Cue->MinDistance * (2.f + 2.f / Cue->Rolloff))
		return;
	ALuint ReusedSource = 0;
	size_t ReplaceIndex = Effects.size();
	if (Effects.size() >= 32)
	{
		ReplaceIndex = NextEffectEviction % Effects.size();
		NextEffectEviction = (NextEffectEviction + 1) % 32;
		ReusedSource = Effects[ReplaceIndex].Source;
		alSourceStop(ReusedSource);
	}
	if (ReusedSource)
		Effect.Source = ReusedSource;
	else
		alGenSources(1, &Effect.Source);
	alSourcei(Effect.Source, AL_BUFFER, Buffer);
	alSourcei(Effect.Source, AL_LOOPING, bAmbient ? AL_TRUE : AL_FALSE);
	alSourcei(Effect.Source, AL_SOURCE_RELATIVE, Effect.Positional ? AL_FALSE : AL_TRUE);
	ApplyCueDistance(Effect.Source, *Cue);
	alSourcef(Effect.Source, AL_GAIN, Effect.Gain);
	alSourcef(Effect.Source, AL_PITCH, Cue->AuthoredPitch * std::exp2(PitchOffset / 4096.f));
	if (Effect.Positional)
	{
		const FVector ALPosition = UnrealToOpenAL(SrcActor->Location);
		alSource3f(Effect.Source, AL_POSITION, ALPosition.X, ALPosition.Y, ALPosition.Z);
	}
	else
		alSource3f(Effect.Source, AL_POSITION, 0.f, 0.f, 0.f);
	alSourcePlay(Effect.Source);
	if (alGetError() == AL_NO_ERROR)
	{
		if (ReplaceIndex < Effects.size())
			Effects[ReplaceIndex] = Effect;
		else
			Effects.push_back(Effect);
	}
	else
	{
		alDeleteSources(1, &Effect.Source);
		if (ReplaceIndex < Effects.size())
			Effects.erase(Effects.begin() + ReplaceIndex);
	}
}

void UALAudioSubsystem::StopSoundCue(AActor* SrcActor, FName SoundCue)
{
	for (size_t Index = 0; Index < Effects.size();)
	{
		if (Effects[Index].Actor == SrcActor && Effects[Index].Cue == SoundCue)
		{
			alSourceStop(Effects[Index].Source);
			alDeleteSources(1, &Effects[Index].Source);
			Effects.erase(Effects.begin() + Index);
		}
		else
			++Index;
	}
}

void UALAudioSubsystem::StopSoundCues(AActor* SrcActor)
{
	for (size_t Index = 0; Index < Effects.size();)
	{
		if (Effects[Index].Actor == SrcActor)
		{
			alSourceStop(Effects[Index].Source);
			alDeleteSources(1, &Effects[Index].Source);
			Effects.erase(Effects.begin() + Index);
		}
		else
			++Index;
	}
}

void UALAudioSubsystem::NoteDestroy(AActor* Actor)
{
	StopSoundCues(Actor);
}

void UALAudioSubsystem::CleanUp()
{
	for (FEffect& Effect : Effects)
	{
		alSourceStop(Effect.Source);
		alDeleteSources(1, &Effect.Source);
	}
	Effects.clear();
}

void UALAudioSubsystem::NotifyLevelChange()
{
	CleanUp();
	StopAllMusic(0.f);
	Viewport = nullptr;
}

FLOAT UALAudioSubsystem::GetSoundCueRadius(FName SoundCue)
{
	FString BankName;
	FString CueName;
	FString Requested = *SoundCue;
	if (SoundCue == NAME_None || !Requested.Split(TEXT("."), &BankName, NULL))
		return 2500.f;
	Requested.Split(TEXT("."), NULL, &CueName, 1);
	FCueBank* Bank = GetBank(TCHAR_TO_ANSI(*BankName));
	if (!Bank)
		return 2500.f;
	const std::string Friendly = TCHAR_TO_ANSI(*(BankName + TEXT("\\") + CueName));
	const auto Cue = std::find_if(Bank->Cues.begin(), Bank->Cues.end(), [&](const FXactCue& Candidate) { return Candidate.Name == Friendly; });
	return Cue == Bank->Cues.end() ? 2500.f : Cue->MinDistance * (2.f + 2.f / Cue->Rolloff);
}

FLOAT UALAudioSubsystem::GetSoundCueDuration(FName SoundCue)
{
	FString BankName;
	FString CueName;
	FString Requested = *SoundCue;
	if (SoundCue == NAME_None || !Requested.Split(TEXT("."), &BankName, NULL))
		return 0.f;
	Requested.Split(TEXT("."), NULL, &CueName, 1);
	FCueBank* CueBank = GetBank(TCHAR_TO_ANSI(*BankName));
	if (!CueBank)
		return 0.f;
	const std::string Friendly = TCHAR_TO_ANSI(*(BankName + TEXT("\\") + CueName));
	const auto Cue = std::find_if(CueBank->Cues.begin(), CueBank->Cues.end(), [&](const FXactCue& Candidate) { return Candidate.Name == Friendly; });
	if (Cue == CueBank->Cues.end())
		return 0.f;
	const int WaveIndex = Cue->WaveChoices.empty() ? Cue->Wave : Cue->WaveChoices.front().Wave;
	const std::string& WaveBankName = Cue->WaveChoices.empty() ? Cue->WaveBankName : Cue->WaveChoices.front().WaveBankName;
	FCueBank* WaveBank = WaveBankName.empty() || WaveBankName == TCHAR_TO_ANSI(*BankName)
		? CueBank
		: GetBank(WaveBankName);
	if (!WaveBank || WaveIndex < 0 || WaveIndex >= int(WaveBank->Waves.Waves.size()))
		return 0.f;
	FXactMusic Effect;
	std::string Error;
	if (!DecodeXactEffect(WaveBank->Waves, WaveIndex, Effect, Error) || Effect.Channels <= 0 || Effect.SampleRate <= 0)
		return 0.f;
	return FLOAT(Effect.Samples.size() / Effect.Channels) / Effect.SampleRate;
}
