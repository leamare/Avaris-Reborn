// Starting point: UScriptGUI.cpp of OpenUT2k4 by GloriousEggroll (https://github.com/GloriousEggroll/OpenUT2k4, MIT License).
// The systems of Unreal Championship 2 were written anew for Avaris Reborn, no code was copied.

// What is left of the connection to the online service of the console.
#include "UnIpDrv.h"		// first: the sockets of Windows have to come before its other headers
#include "UIXInteraction.h"

IMPLEMENT_CLASS(UUIXInteraction);

void UUIXInteraction::Initialize()
{
	Super::Initialize();
	SetFlags(RF_TagPersist);
	UIXInteractionSingleton = this;
}

UGUIController* UUIXInteraction::findGUIController()
{
	for (INT Index = 0; Master && Index < Master->GlobalInteractions.Num(); ++Index)
		if (UGUIController* Menus = Cast<UGUIController>(Master->GlobalInteractions(Index)))
			return Menus;
	return NULL;
}

void UUIXInteraction::InitUIX()
{
	guard(UUIXInteraction::InitUIX);
	UGUIController* Menus = findGUIController();
	GameInviteIcon->eventInitComponent(Menus, NULL);
	FriendInviteIcon->eventInitComponent(Menus, NULL);
	unguard;
}

void UUIXInteraction::StartSignOut()
{
	guard(UUIXInteraction::StartSignOut);
	const UBOOL bChanged = OnlineState != STATE_None;
	OnlineState = STATE_None;
	LoginFailureReason = 0;
	UGUIController* Menus = bChanged ? findGUIController() : NULL;
	if (Menus)
		Menus->eventNotifyOnlineStateChanged(OnlineState);
	unguard;
}

void UUIXInteraction::QueryFullStats(UPlayerStatCache* Stats)
{
	guard(UUIXInteraction::QueryFullStats);
	const FLOAT SecondsBetweenQueries = 1.5f;
	if (!Stats || !Stats->eventBeginFullQuery(Query))
		return;

	Stats->bRefreshCache = 0;
	if (!Query || QueryDelaySeconds > 0.f)
		return;
	Query->Submit();
	if (Query->HasPendingData())
		QueryDelaySeconds = SecondsBetweenQueries;
	unguard;
}

void UUIXInteraction::KillStatsQuery()
{
	delete Query;
	Query = NULL;
}

// Shows the sign for an invitation with other times than usual.
void UUIXInteraction::DebugIconFade(UBOOL bGameInvite, FLOAT DisplaySeconds, FLOAT FadeSeconds, FLOAT RepeatSeconds,
	FLOAT Multiplier)
{
	guard(UUIXInteraction::DebugIconFade);
	IconDisplaySeconds = DisplaySeconds;
	IconFadeSeconds = FadeSeconds;
	IconRepeatSeconds = RepeatSeconds;
	IconFadeMultiplier = Multiplier;
	if (bGameInvite)
		bPendingGameInvite = 1;
	else
		bPendingFriendInvite = 1;

	UGUIImage* Icon = bGameInvite ? GameInviteIcon : FriendInviteIcon;
	if (!Icon)
		return;
	Icon->eventKillAnimation(0, 0);
	Icon->eventClearAnimationLoop(0);
	Icon->ComponentColor.A = 255;
	Icon->eventPulse(Icon->ComponentColor, IconDisplaySeconds, 0, 1.f);
	Icon->eventPulseB(255, 255, 255, 0, IconFadeSeconds, 0, IconFadeMultiplier);
	Icon->TimerCountdown = IconRepeatSeconds;
	unguard;
}

SCRIPT_NATIVE(UUIXInteraction, GetUIXInteraction)
SCRIPT_NATIVE(UUIXInteraction, findGUIController)
SCRIPT_NATIVE(UUIXInteraction, EndFeature)
SCRIPT_NATIVE(UUIXInteraction, RebootXbox)
SCRIPT_NATIVE(UUIXInteraction, StartDownloader)
SCRIPT_NATIVE(UUIXInteraction, DebugIconFade)
SCRIPT_NATIVE(UUIXInteraction, QueryFullStats)
SCRIPT_NATIVE(UUIXInteraction, KillStatsQuery)
SCRIPT_NATIVE(UUIXInteraction, ActivateFriendsList)
SCRIPT_NATIVE(UUIXInteraction, DeactivateFriendsList)
SCRIPT_NATIVE(UUIXInteraction, FriendsListReady)
SCRIPT_NATIVE(UUIXInteraction, FriendsListChanged)
SCRIPT_NATIVE(UUIXInteraction, RefreshFriendsList)
SCRIPT_NATIVE(UUIXInteraction, GetFriendsList)
SCRIPT_NATIVE(UUIXInteraction, IsAFriend)
