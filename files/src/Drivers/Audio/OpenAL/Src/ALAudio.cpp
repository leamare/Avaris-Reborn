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
	AmbientVolume = 0.25f;
	new(GetClass(), TEXT("AmbientVolume"), RF_Public) UFloatProperty(CPP_PROPERTY(AmbientVolume), TEXT("Audio"), CPF_Config);
	MusicLoudness = 2.5f;
	new(GetClass(), TEXT("MusicLoudness"), RF_Public) UFloatProperty(CPP_PROPERTY(MusicLoudness), TEXT("Audio"), CPF_Config);
	Reverb = 1;
	new(GetClass(), TEXT("Reverb"), RF_Public) UBoolProperty(CPP_PROPERTY(Reverb), TEXT("Audio"), CPF_Config);
	Hrtf = 0;
	new(GetClass(), TEXT("Hrtf"), RF_Public) UIntProperty(CPP_PROPERTY(Hrtf), TEXT("Audio"), CPF_Config);
	new(GetClass(), TEXT("VoiceLanguage"), RF_Public) UStrProperty(CPP_PROPERTY(VoiceLanguage), TEXT("Audio"), CPF_Config);
}

std::vector<ALCint> UALAudioSubsystem::GetAttributes() const
{
	std::vector<ALCint> Attributes;
	// Without the limiter many sounds at once go far beyond full scale on devices with float output.
	if (alcIsExtensionPresent(Device, "ALC_SOFT_output_limiter"))
		Attributes.insert(Attributes.end(), {ALC_OUTPUT_LIMITER_SOFT, ALC_TRUE});
	if (Hrtf && alcIsExtensionPresent(Device, "ALC_SOFT_HRTF"))
		Attributes.insert(Attributes.end(), {ALC_HRTF_SOFT, Hrtf == 1 ? ALC_TRUE : ALC_FALSE});
	Attributes.push_back(0);
	return Attributes;
}

UBOOL UALAudioSubsystem::Init()
{
	Device = alcOpenDevice(nullptr);
	if (!Device)
	{
		GLog->Logf(TEXT("OpenAL could not open the default audio device"));
		return 0;
	}
	Context = alcCreateContext(Device, GetAttributes().data());
	UsedHrtf = Hrtf;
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
	if (!Room.Init(Device))
		GLog->Logf(TEXT("OpenAL has no effects, the rooms have no echo"));
	CueRandom.seed(appCycles());
	const UPlayerProfile* Profile = UPlayerProfile::StaticClass()->GetDefaultObject<UPlayerProfile>();
	SetCategoryVolume(VOLUME_Music, Profile->MusicVolume);
	SetCategoryVolume(VOLUME_FX, Profile->SoundFXVolume);
	SetCategoryVolume(VOLUME_Voice, Profile->VoiceVolume);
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
	StopMovieSound();
	if (Context)
		Room.Destroy();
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

void UALAudioSubsystem::ResumeAfterStart()
{
	if (ResumeDevice)
		ResumeDevice(Device);
	ResumeDevice = nullptr;
}

// The settings can change in the menu. The zone is that of the camera, as the ears are there.
void UALAudioSubsystem::UpdateRoom()
{
	if (UsedHrtf != Hrtf)
	{
		UsedHrtf = Hrtf;
		if (auto Reset = alcIsExtensionPresent(Device, "ALC_SOFT_HRTF") ? (LPALCRESETDEVICESOFT)alcGetProcAddress(Device, "alcResetDeviceSOFT") : nullptr)
		{
			Reset(Device, GetAttributes().data());
			ALCint On = ALC_FALSE;
			alcGetIntegerv(Device, ALC_HRTF_SOFT, 1, &On);
			GLog->Logf(TEXT("OpenAL sound for headphones: %s"), On ? TEXT("on") : TEXT("off"));
		}
	}
	INT Kind = ROOM_NoReverb;
	if (Reverb && Viewport && Viewport->Actor)
	{
		const AActor* const Listener = Viewport->Actor->ViewTarget ? Viewport->Actor->ViewTarget : Viewport->Actor;
		if (const AZoneInfo* const Zone = Listener->Region.Zone)
			Kind = Zone->ZoneAudioEffect;
	}
	if (Kind != LastRoom)
		debugf(NAME_DevSound, TEXT("Echo of room %i"), LastRoom = Kind);
	const DOUBLE Now = appSeconds();
	Room.Update(Kind, Clamp<FLOAT>(FLOAT(Now - LastUpdate), 0.f, 0.1f));
	LastUpdate = Now;
}

void UALAudioSubsystem::Update()
{
	ResumeAfterStart();
	if (UsedLanguage != GetVoiceLanguage())
	{
		ForgetVoices();
		UsedLanguage = GetVoiceLanguage();
	}
	UpdateRoom();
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
		PlaceEffect(Effects[Index]);
		++Index;
	}
	if (Viewport && Viewport->Actor)
	{
		AActor* Listener = Viewport->Actor->ViewTarget ? Viewport->Actor->ViewTarget : Viewport->Actor;
		const FVector& Location = Listener->Location;
		const FVector ALPosition = UnrealToOpenAL(Location);
		// Seen from the target of the view, but in the direction of the player.
		const FCoords Axes = GMath.UnitCoords / Viewport->Actor->Rotation;
		const FVector Forward = UnrealToOpenAL(Axes.XAxis);
		const FVector Up = UnrealToOpenAL(Axes.ZAxis);
		const ALfloat Orientation[] = {Forward.X, Forward.Y, Forward.Z, Up.X, Up.Y, Up.Z};
		alListener3f(AL_POSITION, ALPosition.X, ALPosition.Y, ALPosition.Z);
		alListenerfv(AL_ORIENTATION, Orientation);
		const ALevelInfo* const Level = Viewport->Actor->Level;
		const FLOAT Now = Level ? Level->TimeSeconds : LastAmbientUpdate;
		if (Abs(Now - LastAmbientUpdate) > 1.f)
		{
			LastAmbientUpdate = Now;
			UpdateStaticAmbients();
		}
	}
}

// How far the player is from it. Too far for everything while the player has no view yet.
FLOAT UALAudioSubsystem::ListenerDistance(const FVector& Location) const
{
	const AActor* Listener = Viewport && Viewport->Actor ? Viewport->Actor->ViewTarget : nullptr;
	return Listener ? (Location - Listener->Location).Size() : 1000000.f;
}

// Follows the actor. The sound of an actor that is gone ends where it was.
void UALAudioSubsystem::PlaceEffect(FEffect& Effect)
{
	if (!Effect.Positional)
	{
		alSource3f(Effect.Source, AL_POSITION, 0.f, 0.f, 0.f);
		alSourcef(Effect.Source, AL_GAIN, Effect.Gain);
		return;
	}
	if (Effect.Actor)
		Effect.Location = Effect.Actor->Location;
	const FVector ALPosition = UnrealToOpenAL(Effect.Location);
	alSource3f(Effect.Source, AL_POSITION, ALPosition.X, ALPosition.Y, ALPosition.Z);
	alSourcef(Effect.Source, AL_GAIN, Effect.Gain * Room.Place(Effect.Source, CueAttenuation(Effect.Distance, ListenerDistance(Effect.Location))));
}

// The sounds that belong to places of the map: the nearest ones that can be heard.
void UALAudioSubsystem::UpdateStaticAmbients()
{
	static const size_t MaxStaticAmbients = 5;
	if (!StaticAmbientsListed)
	{
		StaticAmbientsListed = 1;
		const TTransArray<AActor*>& Actors = Viewport->Actor->GetLevel()->Actors;
		for (INT Index = 0; Index < Actors.Num(); ++Index)
			if (AAmbientSound* Ambient = Actors(Index) && Actors(Index)->bStatic ? Cast<AAmbientSound>(Actors(Index)) : nullptr)
				if (Ambient->AmbientSoundCue != NAME_None)
					StaticAmbients.push_back(Ambient);
	}
	const AActor* Listener = Viewport->Actor->Pawn ? static_cast<AActor*>(Viewport->Actor->Pawn) : Viewport->Actor;
	std::vector<std::pair<FLOAT, AActor*>> Nearest;
	for (AActor* Ambient : StaticAmbients)
	{
		const FLOAT Share = (Ambient->Location - Listener->Location).Size() / GetSoundCueRadius(Ambient->AmbientSoundCue);
		if (Share <= 1.f)
			Nearest.emplace_back(Share, Ambient);
	}
	std::sort(Nearest.begin(), Nearest.end());
	if (Nearest.size() > MaxStaticAmbients)
		Nearest.resize(MaxStaticAmbients);
	auto Wanted = [&Nearest](const AActor* Actor)
	{
		return std::any_of(Nearest.begin(), Nearest.end(), [Actor](const std::pair<FLOAT, AActor*>& Entry) { return Entry.second == Actor; });
	};
	for (AActor* Ambient : StaticAmbients)
	{
		const UBOOL Playing = std::any_of(Effects.begin(), Effects.end(), [Ambient](const FEffect& Effect) { return Effect.Actor == Ambient && Effect.Ambient; });
		if (Playing != UBOOL(Wanted(Ambient)))
			PlaySoundCue(Ambient, Playing ? FName(NAME_None) : Ambient->AmbientSoundCue, 1);
	}
}

// The bank of the songs says how loud each one is, about 15 dB below its waves. That drowns in a fight, so they are turned up.
FLOAT UALAudioSubsystem::GetMusicGain(const FString& Song)
{
	const FLOAT Loudness = Clamp(MusicLoudness, 0.f, 5.f);
	if (MusicCues.empty())
	{
		std::string Error;
		const FString Filename = GFileManager->ResolvePath(TEXT("../Sounds/A_Music.xsb"));
		if (!LoadXactSoundCues(TCHAR_TO_ANSI(*Filename), MusicCues, Error))
			GLog->Logf(TEXT("Unable to load %s: %s"), *Filename, appFromAnsi(Error.c_str()));
	}
	for (const FXactCue& Cue : MusicCues)
		if (appStricmp(appFromAnsi(Cue.Name.c_str()), *Song) == 0)
			return Cue.AuthoredGain * Loudness;
	return 0.178f * Loudness;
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
	MusicGain = GetMusicGain(Song);
	alSourcef(MusicSource, AL_GAIN, CategoryGain(VOLUME_Music) * MusicGain);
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

void UALAudioSubsystem::PlayMovieSound(const TCHAR* Filename, UBOOL bLoop)
{
	StopMovieSound();
	if (!Context)
		return;
	TArray<BYTE> File;
	FXactMusic Sound;
	std::string Error;
	// The order of the sound tracks in the movies of the game.
	static const TCHAR* const Languages[] = { TEXT("int"), TEXT("deu"), TEXT("fra"), TEXT("ita"), TEXT("spa") };
	INT Track = 0;
	for (INT i = 0; i < ARRAY_COUNT(Languages); ++i)
		if (!appStricmp(*GetVoiceLanguage(), Languages[i]))
			Track = i;
	if (!appLoadFileToArray(File, Filename) || !DecodeFFmpegAudio(File.GetData(), File.Num(), Sound, Error, Track))
	{
		GLog->Logf(TEXT("Movie %s has no sound: %s"), Filename, appFromAnsi(Error.c_str()));
		return;
	}
	debugf(NAME_DevSound, TEXT("Sound track %i of %s"), Track, Filename);
	if (Sound.Channels != 1 && Sound.Channels != 2)
		return;
	alGenSources(1, &MovieSource);
	alGenBuffers(1, &MovieBuffer);
	alBufferData(MovieBuffer, Sound.Channels == 1 ? AL_FORMAT_MONO16 : AL_FORMAT_STEREO16, Sound.Samples.data(),
		ALsizei(Sound.Samples.size() * sizeof(Sound.Samples[0])), Sound.SampleRate);
	alSourcei(MovieSource, AL_SOURCE_RELATIVE, AL_TRUE);
	alSourcei(MovieSource, AL_BUFFER, MovieBuffer);
	alSourcei(MovieSource, AL_LOOPING, bLoop ? AL_TRUE : AL_FALSE);
	alSourcef(MovieSource, AL_GAIN, CategoryGain(VOLUME_FX));
	ResumeAfterStart();
	alSourcePlay(MovieSource);
	if (alGetError() != AL_NO_ERROR)
		StopMovieSound();
}

void UALAudioSubsystem::StopMovieSound()
{
	if (MovieSource)
	{
		alSourceStop(MovieSource);
		alDeleteSources(1, &MovieSource);
	}
	if (MovieBuffer)
		alDeleteBuffers(1, &MovieBuffer);
	MovieSource = 0;
	MovieBuffer = 0;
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

// The Xbox takes 10 dB off for a tenth of the volume, and nothing is left at the end of the slider.
FLOAT UALAudioSubsystem::CategoryGain(INT Category) const
{
	const FLOAT Volume = CategoryVolumes[Category];
	return Volume < KINDA_SMALL_NUMBER ? 0.f : appSqrt(Max(Volume, 0.1f));
}

void UALAudioSubsystem::SetCategoryVolume(EVolumeCategory Category, FLOAT NewVolume)
{
	if (Category < 0 || Category >= VOLUME_Max)
		return;
	CategoryVolumes[Category] = Clamp<FLOAT>(NewVolume, 0.f, 1.f);
	if (Category == VOLUME_Music && MusicSource)
		alSourcef(MusicSource, AL_GAIN, CategoryGain(Category) * MusicGain);
	if (Category == VOLUME_FX && MovieSource)
		alSourcef(MovieSource, AL_GAIN, CategoryGain(Category));
	for (FEffect& Effect : Effects)
		if (Effect.Distance.Category == Category)
		{
			Effect.Gain = CategoryGain(Category) * Effect.Volume * Effect.Distance.AuthoredGain;
			PlaceEffect(Effect);
		}
}

FString UALAudioSubsystem::GetVoiceLanguage() const
{
	return VoiceLanguage.Len() ? VoiceLanguage : FString(UObject::GetLanguage());
}

// The next time they come from the banks of the new language.
void UALAudioSubsystem::ForgetVoices()
{
	for (size_t Index = 0; Index < Effects.size();)
	{
		if (Effects[Index].Bank && Effects[Index].Bank->Spoken)
		{
			alSourceStop(Effects[Index].Source);
			alDeleteSources(1, &Effects[Index].Source);
			Effects.erase(Effects.begin() + Index);
		}
		else
			++Index;
	}
	for (auto Bank = Banks.begin(); Bank != Banks.end();)
	{
		if (Bank->second.Spoken)
		{
			for (auto& Buffer : Bank->second.Buffers)
				alDeleteBuffers(1, &Buffer.second);
			Bank = Banks.erase(Bank);
		}
		else
			++Bank;
	}
}

UALAudioSubsystem::FCueBank* UALAudioSubsystem::GetBank(const std::string& Name)
{
	auto Existing = Banks.find(Name);
	if (Existing != Banks.end())
		return &Existing->second;
	if (MissingBanks.count(Name))
		return nullptr;
	FCueBank Bank;
	std::string Error;
	const FString BankName = appFromAnsi(Name.c_str());
	FString SoundFilename = GFileManager->ResolvePath(*FString::Printf(TEXT("../Sounds/%s.xsb"), *BankName));
	FString WaveFilename = GFileManager->ResolvePath(*FString::Printf(TEXT("../Sounds/%s.xwb"), *BankName));
	// A_Announcer_deu.xwb has the same waves in German.
	Bank.Spoken = GFileManager->FindFiles(*FString::Printf(TEXT("../Sounds/%s_???.xwb"), *BankName), 1, 0).Num() > 0;
	const FString Spoken = FString::Printf(TEXT("../Sounds/%s_%s.xwb"), *BankName, *GetVoiceLanguage());
	if (Bank.Spoken && GFileManager->FileSize(*Spoken) > 0)
	{
		WaveFilename = GFileManager->ResolvePath(*Spoken);
		debugf(NAME_DevSound, TEXT("Voices of %s"), *Spoken);
	}
	if (!LoadXactSoundCues(TCHAR_TO_ANSI(*SoundFilename), Bank.Cues, Error) ||
		!LoadXactWaveBank(TCHAR_TO_ANSI(*WaveFilename), Bank.Waves, Error))
	{
		GLog->Logf(TEXT("Unable to load sound bank %s: %s"), *BankName, appFromAnsi(Error.c_str()));
		MissingBanks.insert(Name);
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
	// Silent while a map is loading, as on the Xbox: nobody has a place to hear from.
	if (SoundCue == NAME_None || !Viewport || (SrcActor && SrcActor->bDeleteMe))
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
	Effect.Bank = WaveBank;
	Effect.Wave = WaveIndex;
	Effect.Actor = SrcActor;
	Effect.Cue = SoundCue;
	Effect.Positional = Cue->Positional && SrcActor && !(Viewport->Actor &&
		(SrcActor == Viewport->Actor || SrcActor->IsOwnedBy(Viewport->Actor->ViewTarget)));
	Effect.Ambient = bAmbient;
	Effect.Distance.Category = Cue->Category;
	Effect.Distance.MinDistance = Cue->MinDistance;
	Effect.Distance.Rolloff = Cue->Rolloff;
	Effect.Distance.AuthoredGain = Cue->AuthoredGain;
	auto SampleVariation = [this](int Low, int High)
	{
		return Low == High ? Low : std::uniform_int_distribution<int>(Min(Low, High), Max(Low, High))(CueRandom);
	};
	const int PitchOffset = SampleVariation(Cue->PitchLow, Cue->PitchHigh);
	const int VolumeOffset = SampleVariation(Cue->VolumeLow, Cue->VolumeHigh);
	Effect.Volume = std::pow(10.f, VolumeOffset / 2000.f);
	// The banks have the machines and winds of the maps far above the music, so they are turned down.
	const bool PartOfMap = bAmbient && std::find(StaticAmbients.begin(), StaticAmbients.end(), SrcActor) != StaticAmbients.end();
	if (PartOfMap)
		Effect.Volume *= Clamp(AmbientVolume, 0.f, 1.f);
	Effect.Gain = CategoryGain(Cue->Category) * Effect.Volume * Cue->AuthoredGain;
	// The more is playing, the nearer a sound has to be.
	if (Effect.Positional && !bAmbient && Volume <= 0.f &&
		ListenerDistance(SrcActor->Location) * (1.f + Effects.size() / 15.f) > Cue->MinDistance * (2.f + 2.f / Cue->Rolloff))
		return;
	ALuint ReusedSource = 0;
	if (Effects.size() >= MaxEffects)
	{
		// The oldest one that would end by itself.
		size_t ReplaceIndex = 0;
		while (ReplaceIndex + 1 < Effects.size() && Effects[ReplaceIndex].Ambient)
			++ReplaceIndex;
		ReusedSource = Effects[ReplaceIndex].Source;
		alSourceStop(ReusedSource);
		Effects.erase(Effects.begin() + ReplaceIndex);
	}
	if (ReusedSource)
		alDeleteSources(1, &ReusedSource);
	alGenSources(1, &Effect.Source);
	// What the player does has an echo too, even without a direction.
	if (Cue->Positional && SrcActor)
		Room.Connect(Effect.Source);
	alSourcei(Effect.Source, AL_BUFFER, Buffer);
	alSourcei(Effect.Source, AL_LOOPING, bAmbient ? AL_TRUE : AL_FALSE);
	alSourcei(Effect.Source, AL_SOURCE_RELATIVE, Effect.Positional ? AL_FALSE : AL_TRUE);
	ApplyCueDistance(Effect.Source, *Cue);
	alSourcef(Effect.Source, AL_PITCH, Cue->AuthoredPitch * std::exp2(PitchOffset / 4096.f));
	if (PartOfMap)
	{
		// Several of the same kind must not swing together, that would add up to one roar.
		ALint Bytes = 0, Bits = 0, Channels = 0;
		alGetBufferi(Buffer, AL_SIZE, &Bytes);
		alGetBufferi(Buffer, AL_BITS, &Bits);
		alGetBufferi(Buffer, AL_CHANNELS, &Channels);
		const ALint Frames = Bits && Channels ? Bytes / (Bits / 8 * Channels) : 0;
		if (Frames > 1)
			alSourcei(Effect.Source, AL_SAMPLE_OFFSET, std::uniform_int_distribution<int>(0, Frames - 1)(CueRandom));
	}
	PlaceEffect(Effect);
	alSourcePlay(Effect.Source);
	if (alGetError() == AL_NO_ERROR)
		Effects.push_back(Effect);
	else
		alDeleteSources(1, &Effect.Source);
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

// What the actor started last, such as an explosion, may end. Only its loop stops.
void UALAudioSubsystem::NoteDestroy(AActor* Actor)
{
	PlaySoundCue(Actor, NAME_None, 1);
	for (FEffect& Effect : Effects)
		if (Effect.Actor == Actor)
			Effect.Actor = nullptr;
	StaticAmbients.erase(std::remove(StaticAmbients.begin(), StaticAmbients.end(), Actor), StaticAmbients.end());
}

void UALAudioSubsystem::CleanUp()
{
	for (FEffect& Effect : Effects)
	{
		alSourceStop(Effect.Source);
		alDeleteSources(1, &Effect.Source);
	}
	Effects.clear();
	StaticAmbients.clear();
	StaticAmbientsListed = 0;
	LastAmbientUpdate = -1.f;
}

void UALAudioSubsystem::NotifyLevelChange()
{
	CleanUp();
	StopAllMusic(0.f);
	GamePaused = 0;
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

INT UALAudioSubsystem::GetSoundCueViseme(AActor* SrcActor, FName SoundCue, FLOAT Ahead, FLOAT& Loudness)
{
	Loudness = 0.f;
	for (const FEffect& Effect : Effects)
	{
		if (Effect.Actor != SrcActor || Effect.Cue != SoundCue)
			continue;
		auto Voice = Effect.Bank->Voices.find(Effect.Wave);
		if (Voice == Effect.Bank->Voices.end())
		{
			FXactMusic Sound;
			std::string Error;
			DecodeXactEffect(Effect.Bank->Waves, Effect.Wave, Sound, Error);
			Voice = Effect.Bank->Voices.emplace(Effect.Wave, FVoiceShapes(std::move(Sound), std::string(TCHAR_TO_ANSI(appBaseDir())) + "Speech")).first;
		}
		ALfloat Seconds = 0.f;
		alGetSourcef(Effect.Source, AL_SEC_OFFSET, &Seconds);
		const FVoiceShapes::FFrame Frame = Voice->second.At(Seconds + Ahead);
		Loudness = Frame.Loudness;
		return Frame.Viseme;
	}
	return VIS_sil;
}

TArray<FString> UALAudioSubsystem::GetSoundCues(const TCHAR* Bank)
{
	TArray<FString> Names;
	if (const FCueBank* const CueBank = GetBank(TCHAR_TO_ANSI(Bank)))
		for (const FXactCue& Cue : CueBank->Cues)
			Names.AddItem(appFromAnsi(Cue.Name.substr(Cue.Name.find('\\') + 1).c_str()));
	return Names;
}

// If a sound has several voices, this is the first one.
UBOOL UALAudioSubsystem::DecodeCue(FName SoundCue, FXactMusic& Effect)
{
	FString BankName;
	FString CueName;
	FString Requested = *SoundCue;
	if (SoundCue == NAME_None || !Requested.Split(TEXT("."), &BankName, NULL))
		return 0;
	Requested.Split(TEXT("."), NULL, &CueName, 1);
	FCueBank* CueBank = GetBank(TCHAR_TO_ANSI(*BankName));
	if (!CueBank)
		return 0;
	const std::string Friendly = TCHAR_TO_ANSI(*(BankName + TEXT("\\") + CueName));
	const auto Cue = std::find_if(CueBank->Cues.begin(), CueBank->Cues.end(), [&](const FXactCue& Candidate) { return Candidate.Name == Friendly; });
	if (Cue == CueBank->Cues.end())
		return 0;
	const int WaveIndex = Cue->WaveChoices.empty() ? Cue->Wave : Cue->WaveChoices.front().Wave;
	const std::string& WaveBankName = Cue->WaveChoices.empty() ? Cue->WaveBankName : Cue->WaveChoices.front().WaveBankName;
	FCueBank* WaveBank = WaveBankName.empty() || WaveBankName == TCHAR_TO_ANSI(*BankName)
		? CueBank
		: GetBank(WaveBankName);
	if (!WaveBank || WaveIndex < 0 || WaveIndex >= int(WaveBank->Waves.Waves.size()))
		return 0;
	std::string Error;
	return DecodeXactEffect(WaveBank->Waves, WaveIndex, Effect, Error) && Effect.Channels > 0 && Effect.SampleRate > 0;
}

FLOAT UALAudioSubsystem::GetSoundCueDuration(FName SoundCue)
{
	FXactMusic Effect;
	return DecodeCue(SoundCue, Effect) ? FLOAT(Effect.Samples.size() / Effect.Channels) / Effect.SampleRate : 0.f;
}

UBOOL UALAudioSubsystem::SaveSoundCue(FName SoundCue, const TCHAR* Path)
{
	FXactMusic Effect;
	if (!DecodeCue(SoundCue, Effect))
		return 0;
	const DWORD Bytes = DWORD(Effect.Samples.size() * sizeof(int16_t)), Frame = Effect.Channels * sizeof(int16_t);
	const DWORD Header[] = { 0x46464952, 36 + Bytes, 0x45564157, 0x20746d66, 16, 1u | Effect.Channels << 16, (DWORD)Effect.SampleRate,
		Effect.SampleRate * Frame, Frame | 16u << 16, 0x61746164, Bytes };		// "RIFF", "WAVE", "fmt ", "data".
	TArray<BYTE> File(sizeof(Header) + Bytes);
	appMemcpy(&File(0), Header, sizeof(Header));
	appMemcpy(&File(sizeof(Header)), Effect.Samples.data(), Bytes);
	return appSaveArrayToFile(File, Path);
}
