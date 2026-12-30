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

CORE_API extern INT GNativeDuplicate;	// The number of a function that two wanted. 0 is good.
CORE_API extern INT GCastDuplicate;

void appForgetRegistry();		// What GetRegistryObjects and GetPreferences have read.

// The state of loading: which packages are open, and what is not finished yet.
struct FPackageLoading
{
	INT						Depth;			// How often BeginLoad was called without EndLoad.
	INT						ImportCount;	// Objects of other packages that the tables point to.
	TArray<ULinkerLoad*>	Linkers;		// The open packages.
	TArray<UObject*>		Unfinished;		// Objects whose data EndLoad has to read.
};
extern FPackageLoading GLoading;
