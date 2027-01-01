// The side of the game: stops the script where the editor wants it and tells what the variables are.
#pragma once

// With -DEBUGGER=port on the command line. Waits until the editor has said where to stop.
void StartDebugger();

// How long the game has stood still since the last call, in seconds.
DOUBLE TakeDebuggedTime();
