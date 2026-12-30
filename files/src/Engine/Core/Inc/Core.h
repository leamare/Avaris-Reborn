// Everything of Core that the other modules see.
#ifndef AVARIS_CORE_H
#define AVARIS_CORE_H

#ifndef CORE_API
	#define CORE_API DLL_IMPORT
#endif

#include "BuildOptions.h"
#include "Platform.h"

// Headers of the system come before the packing below: a packed std::pair is
// returned in another way than the C++ library returns it.
#include <ctype.h>
#include <math.h>
#include <new>
#include <type_traits>
#include <utility>

#define SUPPORTS_PRAGMA_PACK 1
#pragma pack(push, 4)

#include "BasicTypes.h"
#include "NameNumbers.h"
#include "Interfaces.h"
#include "Globals.h"
#include "FileManager.h"
#include "Functions.h"
#include "Archive.h"
#include "Containers.h"
static_assert(alignof(std::pair<bool, DOUBLE>) == alignof(DOUBLE), "The C++ library must not be packed");
#include "Names.h"

// Objects and script.
#include "PointerNumbers.h"
#include "ScriptMachine.h"
#include "UnObjBas.h"
#include "PackageMap.h"
#include "CoreObjects.h"
#include "ScriptClasses.h"
#include "Properties.h"
#include "NativeFunctions.h"
#include "ImportExport.h"

#include "MemoryCache.h"
#include "CacheIds.h"
#include "MemoryStack.h"
#include "BitStream.h"
#include "Mathematics.h"
#include "MemoryUse.h"
#include "EditorTypes.h"
#include "UnMods.h"

#pragma pack(pop)

#endif
