// Sounds of actors and music, as scripts start them.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"
#include "UnNet.h"
#include "NativeBinding.h"
#include "RemoteCall.h"

// NULL without sound, for example on a server.
static UAudioSubsystem* AudioOf(const AActor* Actor)
{
	return Actor->XLevel->Engine->Audio;
}

static UBOOL IsSilenced(const AActor* Actor)
{
	return Actor->bDisableActorSounds
		|| (Actor->Owner && Actor->Owner->bDisableActorSounds)
		|| (Actor->Instigator && Actor->Instigator->bDisableActorSounds);
}

static void PlaySound(AActor* Actor, FName Cue, UBOOL bAmbient, FLOAT Volume)
{
	if (IsSilenced(Actor))
	{
		if (bAmbient)
			Actor->AmbientSoundCue = Cue;		// For the time when it may be heard again.
	}
	else if (bAmbient)
		Actor->PlayAmbientSoundCue(Cue);
	else if (Cue != NAME_None && AudioOf(Actor))
		AudioOf(Actor)->PlaySoundCue(Actor, Cue, 0, Volume);
}

void AActor::PlayAmbientSoundCue(FName Cue)
{
	if (Cue == AmbientSoundCue)
		return;
	if (AudioOf(this))
	{
		debugf(NAME_DevSound, TEXT("%s has the ambient sound %s instead of %s"), GetName(), *Cue, *AmbientSoundCue);
		AudioOf(this)->PlaySoundCue(this, Cue, 1);
	}
	AmbientSoundCue = Cue;
}

// Calls PlaySoundCue for the players on other machines who are near enough or who are, or own, the actor.
static void SendSound(AActor* Actor, FName Cue, FLOAT Radius)
{
	UFunction* const Function = Actor->FindFunctionChecked(FName(TEXT("PlaySoundCue")));
	struct { FName Cue; UBOOL bAmbient; FLOAT Volume; } Parms = { Cue, 0, 0.f };		// As the script declares them.
	FCallArguments Arguments(Function, &Parms, NULL);

	for (AController* Controller = Actor->Level->ControllerList; Controller; Controller = Controller->nextController)
	{
		APlayerController* const Player = Controller->IsAPlayerController() ? (APlayerController*)Controller : NULL;
		UNetConnection* const Connection = Player ? Cast<UNetConnection>(Player->Player) : NULL;
		if (!Connection)
			continue;
		const AActor* const Listener = Player->ViewTarget ? Player->ViewTarget : Player;
		if (Actor->IsOwnedBy(Listener) || (Listener->Location - Actor->Location).SizeSquared() <= Square(Radius))
			SendCall(Actor, Connection, Arguments, 1);
	}
}

static UAudioSubsystem::EVolumeCategory FindCategory(FName Name)
{
	if (Name == FName(TEXT("FX")))
		return UAudioSubsystem::VOLUME_FX;
	if (Name == FName(TEXT("Voice")))
		return UAudioSubsystem::VOLUME_Voice;
	if (Name == FName(TEXT("VoiceChat")))
		return UAudioSubsystem::VOLUME_VoiceChat;
	return UAudioSubsystem::VOLUME_Music;
}

namespace Natives
{

static void PlaySoundCue(AActor* Actor, FName Cue, UBOOL bAmbient, FLOAT Volume)
{
	PlaySound(Actor, Cue, bAmbient, Volume);
}

// The same without the network.
static void LocalPlaySoundCue(AActor* Actor, FName Cue, UBOOL bAmbient, FLOAT Volume)
{
	PlaySound(Actor, Cue, bAmbient, Volume);
}

// The game never stopped a single sound.
static void LocalStopSoundCue(AActor* Actor, FName Cue)
{}

// For everybody near the actor.
static void RadiusPlaySoundCue(AActor* Actor, FName Cue, FFrame& Stack)
{
	if (IsSilenced(Actor) || Actor->Role != ROLE_Authority || Cue == NAME_None)
		return;
	FLOAT Radius = 0.f;
	if (UAudioSubsystem* const Audio = AudioOf(Actor))
	{
		Radius = Audio->GetSoundCueRadius(Cue);
		Audio->PlaySoundCue(Actor, Cue);
	}
	const BYTE NetMode = Actor->Level->NetMode;
	if (NetMode == NM_DedicatedServer)
		Radius = 2500.f;		// It has no bank of sounds that it could ask.
	else if (NetMode != NM_ListenServer)
		return;
	if (Actor->bDeleteMe)
		debugf(NAME_Warning, TEXT("%s: the destroyed actor %s can not send the sound %s"), Stack.Node->GetFullName(), Actor->GetName(), *Cue);
	else if (Radius > 0.f)
		SendSound(Actor, Cue, Radius);
}

static FLOAT GetSoundCueDuration(AActor* Actor, FName Cue)
{
	return Cue != NAME_None && AudioOf(Actor) ? AudioOf(Actor)->GetSoundCueDuration(Cue) : 0.f;
}

static FLOAT GetSoundCueRadius(AActor* Actor, FName Cue)
{
	return Cue != NAME_None && AudioOf(Actor) ? AudioOf(Actor)->GetSoundCueRadius(Cue) : 0.f;
}

static void SetCategoryVolume(AActor* Actor, FName Category, FLOAT Volume)
{
	if (AudioOf(Actor))
		AudioOf(Actor)->SetCategoryVolume(FindCategory(Category), Volume);
}

static FLOAT GetCategoryVolume(AActor* Actor, FName Category)
{
	return AudioOf(Actor) ? AudioOf(Actor)->GetCategoryVolume(FindCategory(Category)) : 0.f;
}

// Silences an actor with all that belongs to it, or ends that. Meanwhile AmbientSoundCue remembers what is to be heard.
static void SetActorSounds(AActor* Self, UBOOL bEnable, AActor* Except)
{
	if (!bEnable != !Self->bDisableActorSounds)
		return;		// It is so already.
	UAudioSubsystem* const Audio = AudioOf(Self);
	const TArray<AActor*>& Actors = Self->XLevel->Actors;
	for (INT Index = Self->XLevel->iFirstDynamicActor; Audio && Index < Actors.Num(); ++Index)
	{
		AActor* const Actor = Actors(Index);
		if (!Actor || Actor == Except || Actor->AmbientSoundCue == NAME_None)
			continue;
		if (Actor != Self && Actor->Owner != Self && Actor->Instigator != Self)
			continue;
		const FName Cue = Actor->AmbientSoundCue;
		if (bEnable)
			Actor->AmbientSoundCue = NAME_None;		// Or the driver believes that it is playing.
		Audio->PlaySoundCue(Actor, bEnable ? Cue : FName(NAME_None), 1);
		Actor->AmbientSoundCue = Cue;
	}
	Self->bDisableActorSounds = !bEnable;
}

static INT PlayMusic(AActor* Actor, FString Song, FLOAT FadeInTime)
{
	return AudioOf(Actor) ? AudioOf(Actor)->PlayMusic(Song, FadeInTime) : 0;
}

static void StopMusic(AActor* Actor, INT Song, FLOAT FadeOutTime)
{
	if (AudioOf(Actor))
		AudioOf(Actor)->StopMusic(Song, FadeOutTime);
}

static void StopAllMusic(AActor* Actor, FLOAT FadeOutTime)
{
	if (AudioOf(Actor))
		AudioOf(Actor)->StopAllMusic(FadeOutTime);
}

static void StopAmbientSounds(AActor* Self)
{
	Self->XLevel->StopAmbientSounds();
}

} // namespace Natives

SCRIPT_CODE(AActor, PlaySoundCue)
SCRIPT_CODE(AActor, LocalPlaySoundCue)
SCRIPT_CODE(AActor, LocalStopSoundCue)
SCRIPT_CODE(AActor, RadiusPlaySoundCue)
SCRIPT_CODE(AActor, GetSoundCueDuration)
SCRIPT_CODE(AActor, GetSoundCueRadius)
SCRIPT_CODE(AActor, SetCategoryVolume)
SCRIPT_CODE(AActor, GetCategoryVolume)
SCRIPT_CODE(AActor, SetActorSounds)
SCRIPT_CODE(AActor, PlayMusic)
SCRIPT_CODE(AActor, StopMusic)
SCRIPT_CODE(AActor, StopAllMusic)
SCRIPT_CODE(AActor, StopAmbientSounds)

// Of all actors, for good.
void ULevel::StopAmbientSounds()
{
	for (INT Index = 0; Index < Actors.Num(); ++Index)
	{
		AActor* const Actor = Actors(Index);
		if (!Actor || Actor->AmbientSoundCue == NAME_None)
			continue;
		if (Engine->Audio)
			Engine->Audio->PlaySoundCue(Actor, NAME_None, 1);
		Actor->AmbientSoundCue = NAME_None;
	}
}
