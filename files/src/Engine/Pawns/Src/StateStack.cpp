// States of bots that lie on top of each other: when one is over the bot goes on where it was before.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"
#include "DebugCodes.h"
#include "NativeBinding.h"

// The scripts have 4 bytes for each of the pointers.
static FStateInfo Remember(const FStateFrame& Frame)
{
	FStateInfo Info;
	Info.StateName = Frame.StateNode ? Frame.StateNode->GetFName() : FName(NAME_None);
	Info.Node = appPointerIndex(Frame.Node);
	Info.StateNode = appPointerIndex(Frame.StateNode);
	Info.Code = appPointerIndex(Frame.Code);
	return Info;
}

static void Restore(FStateFrame& Frame, const FStateInfo& Info, const UClass* Class)
{
	Frame.Node = (UStruct*)appPointerFromIndex(Info.Node);
	Frame.StateNode = (UState*)appPointerFromIndex(Info.StateNode);
	Frame.Code = (BYTE*)appPointerFromIndex(Info.Code);
	if (Frame.StateNode)
		Frame.ProbeMask = (Frame.StateNode->ProbeMask | Class->ProbeMask) & Frame.StateNode->IgnoreMask;
}

static UBOOL IsOrExtends(const UState* State, FName Name)
{
	for (; State; State = State->GetSuperState())
		if (State->GetFName() == Name)
			return 1;
	return 0;
}

namespace Natives
{

static void PushState(AAIController* Bot, FName NewState, FName Label)
{
	FStateFrame* const Frame = Bot->GetStateFrame();
	if (NewState == NAME_None || !Frame || Bot->bDeleteMe)
		return;
	const FStateInfo Present = Remember(*Frame);
	if (Bot->GotoState(NewState, 0, 1) != GOTOSTATE_Success)
	{
		Restore(*Frame, Present, Bot->GetClass());
		return;
	}
	Bot->GotoLabel(Label == NAME_None ? FName(NAME_Begin) : Label);
	Bot->StateStack.AddItem(Present);
	Bot->eventPushed();
}

// Back to the state before, or to the first one of all.
static void PopState(AAIController* Bot, UBOOL bPopAll)
{
	FStateFrame* const Frame = Bot->GetStateFrame();
	if (!Frame || Bot->bDeleteMe || !Bot->StateStack.Num())
		return;
	Bot->eventPopped();
	if (!Bot->StateStack.Num())
		return;		// The event has gone to another state.

	if (GDebugger)
		for (INT Count = bPopAll ? Bot->StateStack.Num() : 1; Count > 0; --Count)
			GDebugger->DebugInfo(Bot, Frame, DI_PrevStackState, 0, 0);
	const FStateInfo Info = bPopAll ? Bot->StateStack(0) : Bot->StateStack.Last();
	if (bPopAll)
		Bot->StateStack.Empty();
	else
		Bot->StateStack.Pop();
	Restore(*Frame, Info, Bot->GetClass());
	Frame->LatentAction = 0;

	if (Frame->StateNode != Bot->GetClass())
	{
		Bot->eventContinueState();
		if (GDebugger)
			GDebugger->DebugInfo(Bot, Frame, DI_NewStackState, 0, 0);
	}
}

// Also whether it will come back to such a state.
static UBOOL IsInState(AAIController* Bot, FName Name)
{
	for (INT Index = 0; Index < Bot->StateStack.Num(); ++Index)
		if (IsOrExtends((UState*)appPointerFromIndex(Bot->StateStack(Index).StateNode), Name))
			return 1;
	return Bot->GetStateFrame() && IsOrExtends(Bot->GetStateFrame()->StateNode, Name);
}

} // namespace Natives

SCRIPT_CODE(AAIController, PushState)
SCRIPT_CODE(AAIController, PopState)
SCRIPT_CODE(AAIController, IsInState)

// Going to another state forgets the stack. Without a state it only goes to another label.
void AAIController::execGotoState(FFrame& Stack, RESULT_DECL)
{
	if (*Stack.Code != EX_Nothing && StateStack.Num())
	{
		eventPopped();
		StateStack.Empty();
	}
	UObject::execGotoState(Stack, Result);
}
