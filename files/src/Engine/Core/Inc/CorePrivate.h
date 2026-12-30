// What only Core itself needs, and programs that start it without the engine.
#pragma once

#include "Core.h"
#include "PackageFiles.h"

// The two parts of the start that belong to the platform, before and after the settings are there.
void appPlatformPreInit();
void appPlatformInit();

extern UBOOL GNoGC;				// Nothing is collected.
extern UBOOL GCheckConflicts;
extern UBOOL GExitPurge;		// All objects are being destroyed at the end.
