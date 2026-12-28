// The package has no native functions: the module only makes its two native classes known.
#include "UnrealGame.h"

#define NATIVE_PACKAGE		UnrealGame
#define NATIVE_CLASSES		"UnrealGameClasses.h"
#define NATIVE_NAME(name)	UNREALGAME_##name
#include "NativePackage.h"

IMPLEMENT_CLASS(AUnrealPlayer);
IMPLEMENT_CLASS(AUnrealPawn);
