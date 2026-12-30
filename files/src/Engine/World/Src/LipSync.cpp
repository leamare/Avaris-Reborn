// Mouths that move with a voice, in place of the closed library of LIPSinc. The script functions are the same.
// Started from the lip sync of SurrealEngine (USurrealAudioDevice::UpdateLipSync), zlib License,
// Copyright (c) 2021-2026 Magnus Norddahl, Lupert Everett and contributors. It moves bones in place of the vertices of a face,
// and by the phonemes of the voice (see VoiceShapes.h) in place of its loudness.
//
// The name of an animation is the name of a sound cue, so there is nothing to record. The distance and the pitch
// come from the cue, not from the script. Speech/Mouths.ini says how the bones of a mesh make the shapes of a mouth.
// Without a section there, the first bone with "jaw" in its name turns as the jaw of the Skaarj needs it.

#include "LipSync.h"

// What one bone does for one shape.
struct FMouthPose
{
	INT			Viseme;
	FName		Bone;
	FVector		Move;
	FRotator	Turn;
	UBOOL		ByLoudness;
};

struct FSpeaker
{
	AActor*				Actor;
	FName				Sound;
	FLOAT				TimeLeft;
	FLOAT				Loudness;
	FLOAT				Shapes[VIS_Count];	// How much of each shape the mouth has, from 0 to 1.
	TArray<FMouthPose>	Poses;
};

static const struct { const TCHAR* Name; FLOAT Jaw; } GVisemes[VIS_Count] =
{
	{TEXT("aa"),1.f}, {TEXT("E"),0.6f}, {TEXT("I"),0.35f}, {TEXT("O"),0.75f}, {TEXT("U"),0.35f}, {TEXT("PP"),0.f}, {TEXT("SS"),0.1f}, {TEXT("TH"),0.25f},
	{TEXT("DD"),0.25f}, {TEXT("FF"),0.1f}, {TEXT("kk"),0.3f}, {TEXT("nn"),0.2f}, {TEXT("RR"),0.3f}, {TEXT("CH"),0.2f}, {TEXT("sil"),0.f}
};

// A mouth is ahead of the sound that it makes, and takes a moment for the next shape.
static const FLOAT ShapeAhead = 0.05f;
static const FLOAT ShapeSpeed = 25.f;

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

static FMouthPose ReadPose( INT Viseme, const TCHAR* Text )
{
	FMouthPose Pose = { Viseme, NAME_None, FVector(0,0,0), FRotator(0,0,0), 0 };
	Parse( Text, TEXT("BONE="), Pose.Bone );
	Parse( Text, TEXT("X="), Pose.Move.X );
	Parse( Text, TEXT("Y="), Pose.Move.Y );
	Parse( Text, TEXT("Z="), Pose.Move.Z );
	Parse( Text, TEXT("PITCH="), Pose.Turn.Pitch );
	Parse( Text, TEXT("YAW="), Pose.Turn.Yaw );
	Parse( Text, TEXT("ROLL="), Pose.Turn.Roll );
	return Pose;
}

static void AddJaw( TArray<FMouthPose>& Poses, const FMouthPose& Open )
{
	for( INT Viseme=0; Viseme<VIS_Count; Viseme++ )
	{
		const FLOAT Part = GVisemes[Viseme].Jaw;
		FMouthPose Pose = { Viseme, Open.Bone, Open.Move * Part, FRotator( appRound(Open.Turn.Pitch * Part), appRound(Open.Turn.Yaw * Part), appRound(Open.Turn.Roll * Part) ), 1 };
		if( Part>0.f )
			Poses.AddItem( Pose );
	}
}

static void FindPoses( AActor* Actor, TArray<FMouthPose>& Poses )
{
	guard(FindPoses);

	USkeletalMesh* Mesh = Cast<USkeletalMesh>( Actor->Mesh );
	if( !Mesh )
		return;
	if( TMultiMap<FName,FString>* Section=GConfig->GetSectionPrivate( Mesh->GetName(), 0, 1, TEXT("Speech/Mouths.ini") ) )
	{
		for( TMultiMap<FName,FString>::TIterator It(*Section); It; ++It )
		{
			if( appStricmp( *It.Key(), TEXT("Jaw") )==0 )
				AddJaw( Poses, ReadPose( 0, *It.Value() ) );
			for( INT Viseme=0; Viseme<VIS_Count; Viseme++ )
				if( appStricmp( *It.Key(), GVisemes[Viseme].Name )==0 )
					Poses.AddItem( ReadPose( Viseme, *It.Value() ) );
		}
		return;
	}
	for( INT i=0; i<Mesh->RefSkeleton.Num(); i++ )
	{
		if( appStrfind( *Mesh->RefSkeleton(i).Name, TEXT("jaw") ) )
		{
			const FMouthPose Open = { 0, Mesh->RefSkeleton(i).Name, FVector(0,0,0), FRotator(0,3000,0), 1 };
			AddJaw( Poses, Open );
			return;
		}
	}

	unguard;
}

// Adds up what each bone does for all shapes. At rest the bones are given back to the animations.
static void MoveMouth( FSpeaker& Speaker, UBOOL Rest )
{
	guard(MoveMouth);

	USkeletalMesh* Mesh = Cast<USkeletalMesh>( Speaker.Actor->Mesh );
	if( !Mesh )
		return;
	USkeletalMeshInstance* Instance = (USkeletalMeshInstance*)Mesh->MeshGetInstance( Speaker.Actor );
	for( INT First=0; First<Speaker.Poses.Num(); First++ )
	{
		const FName Bone = Speaker.Poses(First).Bone;
		UBOOL Done = 0;
		for( INT i=0; i<First && !Done; i++ )
			Done = Speaker.Poses(i).Bone==Bone;
		if( Done )
			continue;
		FVector Move(0,0,0), Turn(0,0,0);
		for( INT i=First; i<Speaker.Poses.Num(); i++ )
		{
			const FMouthPose& Pose = Speaker.Poses(i);
			if( Pose.Bone!=Bone )
				continue;
			// A quiet voice opens the mouth less.
			const FLOAT Part = Speaker.Shapes[Pose.Viseme] * (Pose.ByLoudness ? ::Min( 0.3f + Speaker.Loudness, 1.f ) : 1.f);
			Move += Pose.Move * Part;
			Turn += FVector( Pose.Turn.Pitch, Pose.Turn.Yaw, Pose.Turn.Roll ) * Part;
		}
		Instance->SetBoneRotation( Bone, FRotator( appRound(Turn.X), appRound(Turn.Y), appRound(Turn.Z) ), 0, Rest ? 0.f : 1.f );
		Instance->SetBoneLocation( Bone, Move, Rest ? 0.f : 1.f );
	}

	unguard;
}

static void Speak( AActor* Actor, FName Sound, FLOAT Volume )
{
	guard(Speak);

	LipSyncForget( Actor );
	if( Sound==NAME_None )
		return;
	FSpeaker& Speaker = GSpeakers( GSpeakers.AddZeroed() );
	Speaker.Actor = Actor;
	Speaker.Sound = Sound;
	Speaker.Shapes[VIS_sil] = 1.f;
	FindPoses( Actor, Speaker.Poses );
	if( UAudioSubsystem* Audio=AudioOf(Actor) )
	{
		Speaker.TimeLeft = Audio->GetSoundCueDuration( Sound );
		if( Speaker.TimeLeft>0.f )
			Audio->PlaySoundCue( Actor, Sound, 0, Volume );
	}
	// Without sound, as on a dedicated server, it ends at the next tick.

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
	MoveMouth( GSpeakers(Index), 1 );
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
		FLOAT Loudness = 0.f;
		UAudioSubsystem* Audio = AudioOf( Speaker.Actor );
		const INT Heard = Audio ? Audio->GetSoundCueViseme( Speaker.Actor, Speaker.Sound, ShapeAhead, Loudness ) : (INT)VIS_sil;
		const FLOAT Step = ::Min( Seconds * ShapeSpeed, 1.f );
		Speaker.Loudness += (Loudness - Speaker.Loudness) * Step;
		for( INT Viseme=0; Viseme<VIS_Count; Viseme++ )
			Speaker.Shapes[Viseme] += ((Viseme==Heard ? 1.f : 0.f) - Speaker.Shapes[Viseme]) * Step;
		MoveMouth( Speaker, 0 );
	}

	// The scripts may start the next one or destroy an actor here.
	for( INT i=0; i<Finished.Num(); i++ )
	{
		const INT Index = FindSpeaker( Finished(i) );
		if( Index==INDEX_NONE || GSpeakers(Index).TimeLeft>0.f )
			continue;
		MoveMouth( GSpeakers(Index), 1 );
		GSpeakers.Remove( Index );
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
