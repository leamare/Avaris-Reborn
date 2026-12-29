// What the scripts of UnrealGame and the native code have in common: classes with their members in the order of the
// scripts, events that the native code calls, and functions that the scripts call.
#if SUPPORTS_PRAGMA_PACK
#pragma pack(push, 4)
#endif

#ifndef UNREALGAME_API
	#define UNREALGAME_API DLL_IMPORT
#endif

#ifndef NAMES_ONLY
#include "NativeBinding.h"
#define AUTOGENERATE_NAME(name)	extern UNREALGAME_API FName UNREALGAME_##name;
#define AUTOGENERATE_FUNCTION(cls, idx, name)
#endif

#ifndef NAMES_ONLY

class UNREALGAME_API AUnrealPlayer : public APlayerController
{
public:
	BITFIELD	bRising:1 GCC_PACK(4), bLatecomer:1;
	INT	LastTaunt GCC_PACK(4);
	FLOAT	LastTauntAnimTime;
	DECLARE_CLASS(AUnrealPlayer, APlayerController, CLASS_Config, UnrealGame)
	NO_DEFAULT_CONSTRUCTOR(AUnrealPlayer)
};

class UNREALGAME_API AUnrealPawn : public APawn
{
public:
	BITFIELD	bNoDefaultInventory:1 GCC_PACK(4), bSoakDebug:1, bPlayerShadows:1, bBlobShadow:1;
	BYTE	LoadOut GCC_PACK(4);
	TArrayNoInit<FString>	RequiredEquipment GCC_PACK(4);
	FLOAT	AttackSuitability, LastFootStepTime;
	BYTE	CurrentDir;
	FVector	GameObjOffset GCC_PACK(4);
	FRotator	GameObjRot;
	FName	SquadName;
	INT	spree;
	DECLARE_CLASS(AUnrealPawn, APawn, CLASS_Config, UnrealGame)
	NO_DEFAULT_CONSTRUCTOR(AUnrealPawn)
};

#endif


#ifndef NAMES_ONLY
#undef AUTOGENERATE_NAME
#undef AUTOGENERATE_FUNCTION
#endif

#if SUPPORTS_PRAGMA_PACK
#pragma pack(pop)
#endif
