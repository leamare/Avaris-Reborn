// What the engine is built with, and the numbers of its versions.
#pragma once

#define DO_GUARD 1			// Look for script that never ends.
#ifdef _DEBUG
	#define DO_GUARD_SLOW 1	// Checks in the places that run most.
#else
	#define DO_GUARD_SLOW 0
#endif

#define ENGINE_VERSION				2226
#define ENGINE_MIN_NET_VERSION		2000	// The oldest game that may join.
#define ENGINE_NEGOTIATION_VERSION	2000	// What both sides speak until they know more.

// Packages.
#define PACKAGE_FILE_TAG			0x9E2A83C1
#define PACKAGE_FILE_VERSION		151
#define PACKAGE_MIN_VERSION			60		// The oldest that can still be read.
#define XBOX_PACKAGE_FORMAT			1		// The second number of packages with data in the form of the console.
#ifdef XBOX_ASSET_FORMAT
	#define PACKAGE_FILE_VERSION_LICENSEE XBOX_PACKAGE_FORMAT
#else
	#define PACKAGE_FILE_VERSION_LICENSEE 0
#endif
