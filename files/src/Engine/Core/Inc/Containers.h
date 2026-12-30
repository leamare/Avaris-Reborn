// The containers of the engine. Their names, their functions and the way they lie in memory are those that the rest of
// the engine and the compiled scripts expect.
//
// btAlignedObjectArray.h and btHashMap.h of Bullet Physics by Erwin Coumans and contributors
// (https://github.com/bulletphysics/bullet3, zlib License) were used as closest reference implementation.
#pragma once

#include <new>
#include <string.h>
#include <type_traits>
#include <utility>

#include "Values.h"
#include "DynamicArray.h"
#include "TrackedArray.h"
#include "TextString.h"
#include "MemoryArchives.h"
#include "HashMap.h"
#include "Sorting.h"
#include "Lists.h"
