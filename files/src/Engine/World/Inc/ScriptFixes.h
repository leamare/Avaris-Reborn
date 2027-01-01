// Mistakes in functions of the game's packages that are put right in memory. The packages stay as they are.

#pragma once

#include "Engine.h"

struct FScriptFix
{
	const TCHAR*	Path;			// Of the function.
	Native			Handler;		// Runs instead of it, and may let the old code run with ProcessInternal.
	UBOOL			IsNew;			// The class only inherits this function until now, or nobody has it.
};

// Gives 0 as long as the class or function is not loaded. A second time changes nothing.
UBOOL ApplyScriptFix(const FScriptFix& Fix);

// All that the game needs. Packages that come later need another call.
void ApplyScriptFixes();

// Paints a picture of one of the added fighters, unless that is done: AddedPortraits.Large_NAME, Tall_NAME or Gray_NAME.
UBOOL PaintAddedPortrait(const TCHAR* Name);
UObject* FitTallPortrait(UObject* Picture);
