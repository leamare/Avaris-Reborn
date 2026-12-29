// Starting point: UScriptNativesXGame.cpp of OpenUT2k4 by GloriousEggroll (https://github.com/GloriousEggroll/OpenUT2k4, MIT License).
// The systems of Unreal Championship 2 were written anew for Avaris Reborn, no code was copied.

// Makes the module known to the scripts. Holds the native functions of the small classes.
#include "UCGameplay.h"

#define NATIVE_PACKAGE		UCGameplay
#define NATIVE_CLASSES		"UCGameplayClasses.h"
#define NATIVE_NAME(name)	UCGAMEPLAY_##name
#include "NativePackage.h"

IMPLEMENT_CLASS(APickupNotifier);
IMPLEMENT_CLASS(AUCAIController);
IMPLEMENT_CLASS(AUCAmbient_Creature);
IMPLEMENT_CLASS(AUCBot);
IMPLEMENT_CLASS(AUCHead);
IMPLEMENT_CLASS(AUCShield);
IMPLEMENT_CLASS(UCharacterMemoryUsageCommandlet);
IMPLEMENT_CLASS(UContactEffectsModifier);

// The owner of the head does not see it when the camera is inside the pawn; everybody else does.
UBOOL AUCHead::IsNoRender(const UPlayer* Viewport) const
{
	const APawn* Body = Cast<APawn>(Owner);
	return Body && Viewport && Viewport->Actor == Body->Controller && bNoRender;
}

// A creature that does not copy the animation of another one has to play its own, seen or not.
void AUCAmbient_Creature::TickSpecial(FLOAT DeltaSeconds)
{
	if (!AnimationInstance && Mesh && MeshInstance)
		((USkeletalMeshInstance*)MeshInstance)->ForceUpdate();
	Super::TickSpecial(DeltaSeconds);
}

// The size of the texture files of the console.
INT UCharacterMemoryUsageCommandlet::GetXPRSize(TArray<FString>& GroupNames)
{
	static const TCHAR* const Endings[] = { TEXT(""), TEXT("_uma"), TEXT("_pb") };

	INT Bytes = 0;
	for (INT Group = 0; Group < GroupNames.Num(); ++Group)
		for (const TCHAR* Ending : Endings)
			Bytes += GFileManager->FileSize(*FString::Printf(TEXT("..\\XboxTextures\\%s%s.xpr"), *GroupNames(Group), Ending));
	return Bytes;
}
SCRIPT_BODY(UCharacterMemoryUsageCommandlet, GetXPRSize)
