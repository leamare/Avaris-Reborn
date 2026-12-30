// What the files of the script machine share.
#pragma once

enum { MaxJumps = 1000000, MaxCallDepth = 100 };	// In a frame of the game. More never ends.

extern CORE_API INT GLineNumber;

extern INT GJumps;						// In this frame.
void StopEndlessScript(FFrame& Stack);
UObject* DelegateTarget(FScriptDelegate& Delegate);		// Whose function is called, or NULL. An object that is gone is forgotten.

FORCEINLINE void CountJump(FFrame& Stack)
{
#if DO_GUARD
	if (++GJumps > MaxJumps)
		StopEndlessScript(Stack);
#endif
}
