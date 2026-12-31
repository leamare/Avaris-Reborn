// The base of viewports and connections.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"
#include "NativeBinding.h"

IMPLEMENT_CLASS(UPlayer);

// The controller goes with the player.
void UPlayer::Destroy()
{
	guard(UPlayer::Destroy);
	APlayerController* const Controller = Actor;
	Actor = NULL;
	if (GIsRunning && Controller)
	{
		Controller->Player = NULL;
		// Those of the editor's prefab windows belong to a level of their own.
		if (Controller->RendMap != REN_Prefab && Controller->RendMap != REN_PrefabCompiled)
			Controller->GetLevel()->DestroyActor(Controller, 1);
	}
	Console = NULL;
	Super::Destroy();
	unguard;
}

UBOOL UPlayer::Exec(const TCHAR* Cmd, FOutputDevice& Ar)
{
	guard(UPlayer::Exec);
	if (!Actor)
		return 0;
	if (Actor->GetLevel()->Exec(Cmd, Ar))
		return 1;

	// A command may destroy any of them, so each one is looked up when it is its turn.
	const auto Ask = [&](UObject* Object) { return Object && Object->ScriptConsoleExec(Cmd, Ar, Actor->Pawn); };
	if (Ask(Actor->Level ? Actor->Level->Game : NULL) || Ask(Actor->myHUD) || Ask(Actor->CheatManager) || Ask(Actor) || Ask(Actor->PlayerInput)
		|| Ask(GUIController) || Ask(Actor->Pawn) || Ask(Actor->Pawn ? Actor->Pawn->Weapon : NULL))
		return 1;
	return Actor->GetLevel()->Engine->Exec(Cmd, Ar);
	unguard;
}

namespace Natives
{

static BYTE GetAnalogButtonAmount(UPlayer* Player, INT ButtonIndex)
{
	return Player->GetAnalogButtonAmount(ButtonIndex);
}

static BYTE GetGamepadID(UPlayer* Player)
{
	return Player->GetGamepadID();
}

}

SCRIPT_CODE(UPlayer, GetAnalogButtonAmount)
SCRIPT_CODE(UPlayer, GetGamepadID)
IMPLEMENT_FUNCTION(UPlayer, INDEX_NONE, execGetAnalogButtonAmount);
IMPLEMENT_FUNCTION(UPlayer, INDEX_NONE, execGetGamepadID);
