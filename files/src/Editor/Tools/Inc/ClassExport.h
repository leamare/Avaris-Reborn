// Scripts of classes that are made from things in the map.
#pragma once

#include "EditorTools.h"

// Writes ../<Package>/Classes/<Class>.uc with the variables of an actor as its defaults, and gives the path. Further ones
// are variables that no property window shows and that are needed as well. Empty if it went wrong. Problem can tell
// something in both cases.
UNREALED_API FString WriteAsClass(AActor* Actor, const TCHAR* Parent, const TCHAR* Package, const TCHAR* Class, const TArray<FString>& Further, FString& Problem);
