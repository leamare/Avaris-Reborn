// What Engine wants from a sound driver, and sounds that lie in packages.
#pragma once

#include "Visemes.h"

// The banks of the disc have a name for each sound ("cue"). Scripts only know these names.
class ENGINE_API UAudioSubsystem : public USubsystem
{
	DECLARE_ABSTRACT_CLASS(UAudioSubsystem, USubsystem, CLASS_Config, Engine)
	NO_DEFAULT_CONSTRUCTOR(UAudioSubsystem)

	enum EVolumeCategory { VOLUME_Music, VOLUME_FX, VOLUME_Voice, VOLUME_VoiceChat, VOLUME_Max };

	virtual UBOOL Init() = 0;
	virtual UBOOL Exec(const TCHAR* Cmd, FOutputDevice& Ar = *GLog) = 0;
	virtual void Update() = 0;							// Each frame.
	virtual void CleanUp()								{}
	virtual void SetViewport(UViewport* Viewport) = 0;	// Who listens.
	virtual UViewport* GetViewport() = 0;

	// An actor has any number of sounds and one ambient sound, which NAME_None ends. Volume 0: as in the bank.
	virtual void PlaySoundCue(AActor* Actor, FName Cue, UBOOL IsAmbient = 0, FLOAT Volume = 0.f)	{}
	virtual void StopSoundCue(AActor* Actor, FName Cue)												{}
	virtual void StopSoundCues(AActor* Actor)														{}
	virtual FLOAT GetSoundCueDuration(FName Cue)		{ return 1.5f; }
	virtual TArray<FString> GetSoundCues(const TCHAR* Bank)	{ return TArray<FString>(); }	// All that the bank has, without its name.
	virtual UBOOL SaveSoundCue(FName Cue, const TCHAR* Path)	{ return 0; }			// As a WAV file.
	virtual FLOAT GetSoundCueRadius(FName Cue)			{ return 2500.f; }		// A server without sound sends it this far.

	// The shape of the mouth (EViseme) for a voice that the actor plays, some seconds ahead, and how loud it is, from 0 to 1.
	virtual INT GetSoundCueViseme(AActor* Actor, FName Cue, FLOAT Ahead, FLOAT& Loudness)			{ Loudness = 0.f; return VIS_sil; }

	virtual INT PlayMusic(FString Song, FLOAT FadeInTime) = 0;					// A handle, 0 if there is no such song.
	virtual UBOOL StopMusic(INT Song, FLOAT FadeOutTime) = 0;
	virtual INT StopAllMusic(FLOAT FadeOutTime) = 0;

	// Sound of a movie, one at a time. It goes on while the game is paused.
	virtual void PlayMovieSound(const TCHAR* Filename, UBOOL IsLooping)			{}
	virtual void StopMovieSound()												{}

	virtual FLOAT GetCategoryVolume(EVolumeCategory Category)					{ return 0.f; }
	virtual void SetCategoryVolume(EVolumeCategory Category, FLOAT Volume)		{}

	virtual void NoteDestroy(AActor* Actor) = 0;
	virtual void NotifyLevelChange()					{}
	virtual void NotifyZoneChange(AZoneInfo* Zone)		{}						// Of the listener.
	virtual void NotifyPauseChange(UBOOL IsPaused)		{}
};

// Voices of players, a module of the Xbox. Only Engine.u still names the class, for a variable that stays empty.
class ENGINE_API UVoiceSubsystem : public USubsystem
{
	DECLARE_ABSTRACT_CLASS(UVoiceSubsystem, USubsystem, 0, Engine)
	NO_DEFAULT_CONSTRUCTOR(UVoiceSubsystem)
};

// Silence, for -nosound.
class ENGINE_API UNullAudioDevice : public UAudioSubsystem
{
	DECLARE_CLASS(UNullAudioDevice, UAudioSubsystem, CLASS_Config, Engine)
	NO_DEFAULT_CONSTRUCTOR(UNullAudioDevice)

	UBOOL Init()										{ return 1; }
	UBOOL Exec(const TCHAR* Cmd, FOutputDevice& Ar)		{ return 0; }
	void Update()										{}
	void SetViewport(UViewport* Viewport)				{}
	UViewport* GetViewport()							{ return NULL; }
	INT PlayMusic(FString Song, FLOAT FadeInTime)		{ return 0; }
	UBOOL StopMusic(INT Song, FLOAT FadeOutTime)		{ return 0; }
	INT StopAllMusic(FLOAT FadeOutTime)					{ return 0; }
	void NoteDestroy(AActor* Actor)						{}
};

// A file with a sound inside a package. The game does not play these, the editor can import and export them.
class ENGINE_API USound : public UObject
{
	DECLARE_CLASS(USound, UObject, CLASS_SafeReplace, Engine)

	TLazyArray<BYTE>	Data;
	FName				FileType;

	USound() {}
	void Serialize(FArchive& Ar);
};
