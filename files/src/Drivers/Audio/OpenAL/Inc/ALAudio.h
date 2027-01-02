#pragma once

#include "Engine.h"
#include "XactSoundBank.h"
#include "ALCueDistance.h"
#include "ALRoom.h"
#include "VoiceShapes.h"
#include <AL/al.h>
#include <AL/alc.h>
#include <AL/alext.h>
#include <map>
#include <random>
#include <set>
#include <vector>

#ifndef ALAUDIO_API
#define ALAUDIO_API DLL_IMPORT
#endif

class ALAUDIO_API UALAudioSubsystem : public UAudioSubsystem
{
	DECLARE_CLASS(UALAudioSubsystem,UAudioSubsystem,CLASS_Config,ALAudio)

	ALCdevice* Device = nullptr;
	ALCcontext* Context = nullptr;
	LPALCDEVICERESUMESOFT ResumeDevice = nullptr;
	UViewport* Viewport = nullptr;
	ALuint MusicBuffer = 0;
	ALuint MusicSource = 0;
	INT NextMusicHandle = 1;
	INT CurrentMusicHandle = 0;
	FString CurrentMusicSong;
	FLOAT CategoryVolumes[VOLUME_Max] = {1.f, 1.f, 1.f, 1.f};
	UBOOL MusicPaused = 0;
	UBOOL GamePaused = 0;
	std::vector<ALshort> MusicPCM;
	std::vector<FXactCue> MusicCues;
	ALuint MovieBuffer = 0;
	ALuint MovieSource = 0;
	FLOAT MusicGain = 1.f;
	FLOAT GetMusicGain(const FString& Song);
	struct FCueBank
	{
		std::vector<FXactCue> Cues;
		FXactWaveBank Waves;
		std::map<int, ALuint> Buffers;
		std::map<int, FVoiceShapes> Voices;	// Of the waves that a mouth has moved with.
		bool Spoken = false;				// There are other languages of it.
	};
	struct FEffect
	{
		ALuint Source = 0;
		FCueBank* Bank = nullptr;
		int Wave = 0;
		AActor* Actor = nullptr;
		FName Cue = NAME_None;
		UBOOL Positional = 0;
		UBOOL Ambient = 0;
		UBOOL ResumeOnUnpause = 0;
		FLOAT Gain = 1.f;
		FLOAT Volume = 1.f;
		FXactCue Distance;
		FVector Location = FVector(0.f, 0.f, 0.f);
	};
	enum { MaxEffects = 96 };
	std::map<std::string, FCueBank> Banks;
	std::set<std::string> MissingBanks;
	std::vector<FEffect> Effects;
	std::vector<AActor*> StaticAmbients;
	UBOOL StaticAmbientsListed = 0;
	FLOAT LastAmbientUpdate = -1.f;
	// How loud the sounds that belong to places of a map are, 1 is as in the sound banks.
	FLOAT AmbientVolume;
	// The same for the songs.
	FLOAT MusicLoudness;
	// The echo of the zones, and sound for headphones: 0 leaves it to the system, 1 is on, 2 off.
	UBOOL Reverb;
	INT Hrtf;
	INT UsedHrtf = 0;
	// Of the voices and the movies, "int" for English. Empty: that of the texts.
	FString VoiceLanguage;
	FString UsedLanguage;
	FString GetVoiceLanguage() const;
	void ForgetVoices();
	FRoomSound Room;
	INT LastRoom = ROOM_NoReverb;
	DOUBLE LastUpdate = 0.0;
	std::vector<ALCint> GetAttributes() const;
	void UpdateRoom();
	FLOAT CategoryGain(INT Category) const;
	FLOAT ListenerDistance(const FVector& Location) const;
	void PlaceEffect(FEffect& Effect);
	void UpdateStaticAmbients();
	std::minstd_rand CueRandom;
	FCueBank* GetBank(const std::string& Name);

	UALAudioSubsystem() = default;
	void StaticConstructor();
	void Destroy();
	UBOOL Init();
	void SetViewport(UViewport* InViewport) { Viewport = InViewport; }
	UViewport* GetViewport() { return Viewport; }
	UBOOL Exec(const TCHAR* Cmd, FOutputDevice& Ar=*GLog);
	void Update();
	INT PlayMusic(FString Song, FLOAT FadeInTime);
	UBOOL StopMusic(INT SongHandle, FLOAT FadeOutTime);
	INT StopAllMusic(FLOAT FadeOutTime);
	void NoteDestroy(AActor* Actor);
	void CleanUp();
	void NotifyLevelChange();
	void PlaySoundCue(AActor* SrcActor, FName SoundCue, UBOOL bAmbient = 0, FLOAT Volume = 0.f);
	void StopSoundCue(AActor* SrcActor, FName SoundCue);
	void StopSoundCues(AActor* SrcActor);
	TArray<FString> GetSoundCues(const TCHAR* Bank);
	UBOOL DecodeCue(FName SoundCue, struct FXactMusic& Sound);
	FLOAT GetSoundCueDuration(FName SoundCue);
	UBOOL SaveSoundCue(FName SoundCue, const TCHAR* Path);
	FLOAT GetSoundCueRadius(FName SoundCue);
	INT GetSoundCueViseme(AActor* SrcActor, FName SoundCue, FLOAT Ahead, FLOAT& Loudness);
	void NotifyPauseChange(UBOOL bNowPaused);
	void PlayMovieSound(const TCHAR* Filename, UBOOL bLoop);
	void StopMovieSound();
	void ResumeAfterStart();
	FLOAT GetCategoryVolume(EVolumeCategory Category);
	void SetCategoryVolume(EVolumeCategory Category, FLOAT NewVolume);
};
