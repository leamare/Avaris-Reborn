// Mouths that move with a voice, in place of the closed library of LIPSinc. The script functions are the same.
// Started from the lip sync of SurrealEngine (USurrealAudioDevice::UpdateLipSync), zlib License,
// Copyright (c) 2021-2026 Magnus Norddahl, Lupert Everett and contributors. It moves a bone in place of the vertices of a face.
//
// The name of an animation is the name of a sound cue. The mouth opens by how loud the sound is at the moment,
// so there is nothing to record. The distance and the pitch come from the cue, not from the script.
// The jaw is the first bone with "jaw" in its name. It turns as the jaw of the Skaarj needs it. For other skeletons
// the section LipSync of the configuration can have the turn of the open jaw, by the name of the mesh:
//   TalkingSkaarj_Head=(Pitch=0,Yaw=3000,Roll=0)

#include "LipSync.h"

struct FSpeaker
{
	AActor*		Actor;
	FName		Sound;
	FLOAT		TimeLeft;
	FLOAT		Open;		// 0 is a closed mouth, 1 an open one.
};

static TArray<FSpeaker> GSpeakers;

static UAudioSubsystem* AudioOf( AActor* Actor )
{
	ULevel* Level = Actor->GetLevel();
	return Level && Level->Engine ? Level->Engine->Audio : NULL;
}

static INT FindSpeaker( AActor* Actor )
{
	for( INT i=0; i<GSpeakers.Num(); i++ )
		if( GSpeakers(i).Actor==Actor )
			return i;
	return INDEX_NONE;
}

static void OpenMouth( AActor* Actor, FLOAT Open )
{
	guard(OpenMouth);

	USkeletalMesh* Mesh = Cast<USkeletalMesh>( Actor->Mesh );
	if( !Mesh )
		return;
	for( INT i=0; i<Mesh->RefSkeleton.Num(); i++ )
	{
		if( !appStrfind( *Mesh->RefSkeleton(i).Name, TEXT("jaw") ) )
			continue;
		FString Text;
		FRotator Turn( 0, 3000, 0 );
		if( GConfig->GetString( TEXT("LipSync"), Mesh->GetName(), Text ) )
		{
			Turn = FRotator( 0, 0, 0 );
			Parse( *Text, TEXT("PITCH="), Turn.Pitch );
			Parse( *Text, TEXT("YAW="), Turn.Yaw );
			Parse( *Text, TEXT("ROLL="), Turn.Roll );
		}
		Turn = FRotator( appRound(Turn.Pitch * Open), appRound(Turn.Yaw * Open), appRound(Turn.Roll * Open) );
		((USkeletalMeshInstance*)Mesh->MeshGetInstance( Actor ))->SetBoneRotation( Mesh->RefSkeleton(i).Name, Turn, 0, Open>0.f ? 1.f : 0.f );
		return;
	}

	unguard;
}

static void Speak( AActor* Actor, FName Sound, FLOAT Volume )
{
	guard(Speak);

	LipSyncForget( Actor );
	if( Sound==NAME_None )
		return;
	FSpeaker Speaker = { Actor, Sound, 0.f, 0.f };
	if( UAudioSubsystem* Audio=AudioOf(Actor) )
	{
		Speaker.TimeLeft = Audio->GetSoundCueDuration( Sound );
		if( Speaker.TimeLeft>0.f )
			Audio->PlaySoundCue( Actor, Sound, 0, Volume );
	}
	// Without sound, as on a dedicated server, it ends at the next tick.
	GSpeakers.AddItem( Speaker );

	unguard;
}

static void Silence( AActor* Actor )
{
	guard(Silence);

	const INT Index = FindSpeaker( Actor );
	if( Index==INDEX_NONE )
		return;
	if( UAudioSubsystem* Audio=AudioOf(Actor) )
		Audio->StopSoundCue( Actor, GSpeakers(Index).Sound );
	OpenMouth( Actor, 0.f );
	GSpeakers.Remove( Index );

	unguard;
}

void LipSyncTick( ULevel* Level, FLOAT DeltaSeconds )
{
	guard(LipSyncTick);

	// Sounds do not slow down with the game.
	const FLOAT Seconds = DeltaSeconds / ::Max( Level->GetLevelInfo()->TimeDilation, 0.01f );
	TArray<AActor*> Finished;
	for( INT i=0; i<GSpeakers.Num(); i++ )
	{
		FSpeaker& Speaker = GSpeakers(i);
		if( Speaker.Actor->GetLevel()!=Level )
			continue;
		Speaker.TimeLeft -= Seconds;
		if( Speaker.TimeLeft<=0.f )
		{
			Finished.AddItem( Speaker.Actor );
			continue;
		}
		// Opens at once and closes a little slower, a jaw does not flutter.
		UAudioSubsystem* Audio = AudioOf( Speaker.Actor );
		const FLOAT Loudness = Audio ? Audio->GetSoundCueLoudness( Speaker.Actor, Speaker.Sound ) : 0.f;
		Speaker.Open += (Loudness - Speaker.Open) * ::Min( Seconds * (Loudness>Speaker.Open ? 30.f : 15.f), 1.f );
		OpenMouth( Speaker.Actor, Speaker.Open );
	}

	// The scripts may start the next one or destroy an actor here.
	for( INT i=0; i<Finished.Num(); i++ )
	{
		const INT Index = FindSpeaker( Finished(i) );
		if( Index==INDEX_NONE || GSpeakers(Index).TimeLeft>0.f )
			continue;
		GSpeakers.Remove( Index );
		OpenMouth( Finished(i), 0.f );
		Finished(i)->eventLIPSincAnimEnd();
	}

	unguard;
}

void LipSyncForget( AActor* Actor )
{
	const INT Index = FindSpeaker( Actor );
	if( Index!=INDEX_NONE )
		GSpeakers.Remove( Index );
}

/*-----------------------------------------------------------------------------
	Script functions.
-----------------------------------------------------------------------------*/

void AActor::execPlayLIPSincAnim( FFrame& Stack, RESULT_DECL )
{
	guard(AActor::execPlayLIPSincAnim);

	P_GET_NAME(Sound);
	P_GET_FLOAT_OPTX(Volume,0.f);
	P_GET_FLOAT_OPTX(Radius,0.f);
	P_GET_FLOAT_OPTX(Pitch,1.f);
	P_FINISH;

	Silence( this );
	Speak( this, Sound, Volume );

	unguardexec;
}

void AActor::execStopLIPSincAnim( FFrame& Stack, RESULT_DECL )
{
	guard(AActor::execStopLIPSincAnim);

	P_FINISH;
	Silence( this );

	unguardexec;
}

void AActor::execHasLIPSincAnim( FFrame& Stack, RESULT_DECL )
{
	guard(AActor::execHasLIPSincAnim);

	P_GET_NAME(Sound);
	P_FINISH;
	UAudioSubsystem* Audio = AudioOf( this );
	*(DWORD*)Result = Audio && Audio->GetSoundCueDuration( Sound )>0.f;

	unguardexec;
}

void AActor::execIsPlayingLIPSincAnim( FFrame& Stack, RESULT_DECL )
{
	guard(AActor::execIsPlayingLIPSincAnim);

	P_FINISH;
	*(DWORD*)Result = FindSpeaker( this )!=INDEX_NONE;

	unguardexec;
}

void AActor::execCurrentLIPSincAnim( FFrame& Stack, RESULT_DECL )
{
	guard(AActor::execCurrentLIPSincAnim);

	P_FINISH;
	const INT Index = FindSpeaker( this );
	*(FString*)Result = Index==INDEX_NONE ? TEXT("") : *GSpeakers(Index).Sound;

	unguardexec;
}

void UAnimNotify_LIPSinc::Notify( UMeshInstance* Instance, AActor* Owner )
{
	guard(UAnimNotify_LIPSinc::Notify);

	if( Owner && LIPSincAnimName!=NAME_None )
	{
		Silence( Owner );
		Speak( Owner, LIPSincAnimName, 0.f );
	}

	unguard;
}
IMPLEMENT_CLASS(UAnimNotify_LIPSinc);
