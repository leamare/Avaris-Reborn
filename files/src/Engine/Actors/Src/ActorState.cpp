// The code of states, which goes on over many frames, and the functions in which it waits.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"
#include "NativeBinding.h"

void AActor::InitExecution()
{
	guard(AActor::InitExecution);
	UObject::InitExecution();
	check(GetStateFrame() && GetStateFrame()->Object == this);
	check(Level && XLevel && XLevel->Actors(0) == Level);
	unguardobj;
}

void AActor::ProcessState(FLOAT DeltaSeconds)
{
	FStateFrame* const Frame = GetStateFrame();
	if (!Frame || !Frame->Code || bDeleteMe)
		return;
	if (Role < ROLE_Authority && !(Frame->StateNode->StateFlags & STATE_Simulated))
		return;

	guard(AActor::ProcessState);
	if (++GScriptEntryTag == 1)
		GScriptCycles -= appCycles();

	// The function that waits looks whether it is over.
	const UState* State = Frame->StateNode;
	if (Frame->LatentAction)
		(this->*GNatives[Frame->LatentAction])(*Frame, (BYTE*)&DeltaSeconds);

	// States that lead to each other without waiting go on in the next frame.
	INT Changes = 0;
	BYTE Unused[MAX_CONST_SIZE];
	appMemzero(Unused, sizeof(FString));
	if (GDebugger)
		GDebugger->Enter(*Frame);
	while (!bDeleteMe && Frame->Code && !Frame->LatentAction)
	{
		if (GDebugger)
			GDebugger->Statement(*Frame);
		Frame->Step(this, Unused);
		if (Frame->StateNode != State)
		{
			State = Frame->StateNode;
			if (++Changes > 4)
				break;
		}
	}
	if (GDebugger)
		GDebugger->Leave();

	if (--GScriptEntryTag == 0)
		GScriptCycles += appCycles();
	unguardf((TEXT("(%s, %s)"), GetFullName(), Frame->StateNode ? Frame->StateNode->GetFullName() : TEXT("no state")));
}

/*-----------------------------------------------------------------------------
	Waiting for the end of an animation.
-----------------------------------------------------------------------------*/

// The instance of the mesh, if the actor has a mesh.
static UMeshInstance* InstanceOf(AActor* Actor)
{
	return Actor && Actor->Mesh ? Actor->Mesh->MeshGetInstance(Actor) : NULL;
}

static UBOOL IsAnimationOver(AActor* Actor, INT Channel)
{
	UMeshInstance* const Instance = InstanceOf(Actor);
	return !Instance || !Actor->IsAnimating(Channel) || Instance->IsAnimPastLastFrame(Channel);
}

// LatentFloat of the one who waits is the channel. An animation that repeats itself plays to its end for the last time.
static void WaitForAnimation(AActor* Waiting, AActor* Animated)
{
	const INT Channel = (INT)Waiting->LatentFloat;
	UMeshInstance* const Instance = InstanceOf(Animated);
	if (!Instance)
		return;
	if (Instance->IsAnimLooping(Channel))
		Instance->AnimStopLooping(Channel);
	if (!IsAnimationOver(Animated, Channel))
		Waiting->GetStateFrame()->LatentAction = EPOLL_FinishAnim;
}

void AActor::StartAnimPoll()
{
	WaitForAnimation(this, this);
}

UBOOL AActor::CheckAnimFinished(INT Channel)
{
	return IsAnimationOver(this, Channel);
}

// Controllers have no mesh, they wait for their pawn.
void AController::StartAnimPoll()
{
	WaitForAnimation(this, Pawn);
}

UBOOL AController::CheckAnimFinished(INT Channel)
{
	return IsAnimationOver(Pawn, Channel);
}

/*-----------------------------------------------------------------------------
	Functions of the scripts.
-----------------------------------------------------------------------------*/

namespace Natives
{

static void Sleep(AActor* Actor, FLOAT Seconds)
{
	Actor->LatentFloat = Seconds;
	Actor->GetStateFrame()->LatentAction = EPOLL_Sleep;
}

static void FinishAnim(AActor* Actor, INT Channel)
{
	Actor->LatentFloat = Channel;
	Actor->StartAnimPoll();
}

static void FinishInterpolation(AActor* Actor)
{
	Actor->GetStateFrame()->LatentAction = EPOLL_FinishInterpolation;
}

// The name of the function in which the code of the state waits. For messages.
static FString GetLatentAction(AActor* Actor)
{
	static const struct { INT Number; const TCHAR* Name; } Names[] =
	{
		{ EPOLL_Sleep, TEXT("Sleep") }, { EPOLL_FinishAnim, TEXT("FinishAnim") }, { EPOLL_FinishInterpolation, TEXT("FinishInterpolation") },
		{ 501, TEXT("MoveTo") }, { 503, TEXT("MoveToward") }, { 509, TEXT("FinishRotation") }, { 511, TEXT("WaitToSeeEnemy") }, { 528, TEXT("WaitForLanding") },
	};
	const FStateFrame* const Frame = Actor->GetStateFrame();
	if (!Frame || !Frame->Code || !Frame->LatentAction)
		return TEXT("None");
	for (const auto& Entry : Names)
		if (Entry.Number == Frame->LatentAction)
			return Entry.Name;
	return FString::Printf(TEXT("%i"), (INT)Frame->LatentAction);
}

} // namespace Natives

SCRIPT_CODE(AActor, Sleep)
SCRIPT_CODE(AActor, FinishAnim)
SCRIPT_CODE(AActor, FinishInterpolation)
SCRIPT_CODE(AActor, GetLatentAction)

// They get the length of the frame as their result. Half a frame early is nearer than half a frame late.
void AActor::execPollSleep(FFrame& Stack, RESULT_DECL)
{
	const FLOAT DeltaSeconds = *(FLOAT*)Result;
	LatentFloat -= DeltaSeconds;
	if (LatentFloat < 0.5 * DeltaSeconds)
		GetStateFrame()->LatentAction = 0;
}
IMPLEMENT_FUNCTION(AActor, EPOLL_Sleep, execPollSleep);

void AActor::execPollFinishAnim(FFrame& Stack, RESULT_DECL)
{
	if (CheckAnimFinished((INT)LatentFloat))
		GetStateFrame()->LatentAction = 0;
}
IMPLEMENT_FUNCTION(AActor, EPOLL_FinishAnim, execPollFinishAnim);

void AActor::execPollFinishInterpolation(FFrame& Stack, RESULT_DECL)
{
	if (!bInterpolating)
		GetStateFrame()->LatentAction = 0;
}
IMPLEMENT_FUNCTION(AActor, EPOLL_FinishInterpolation, execPollFinishInterpolation);
