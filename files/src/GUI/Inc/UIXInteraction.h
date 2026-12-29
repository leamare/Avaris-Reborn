// Starting point: UScriptGUI.h of OpenUT2k4 by GloriousEggroll (https://github.com/GloriousEggroll/OpenUT2k4, MIT License).
// The systems of Unreal Championship 2 were written anew for Avaris Reborn, no code was copied.

// The connection between the menus and the online service of the console. Without the service it only fetches statistics
// and tells the menus that nobody is signed in.
#pragma once

#include "GUI.h"

#if SUPPORTS_PRAGMA_PACK
#pragma pack(push, 4)
#endif

class GUI_API UUIXInteraction : public UAbstractUIXInteraction
{
public:
	// The states that the scripts know.
	enum EState { STATE_None, STATE_Pending, STATE_SignedIn, STATE_Failed };

	// The members of the script. The first ones belonged to the library of the console.
	INT				ConsoleData[10];
	UPlayerStatCache*	StatCache;
	UStatsQuery*	Query;
	INT				InviteIconX, InviteIconY;
	UGUIImage*		GameInviteIcon;
	UGUIImage*		FriendInviteIcon;
	FLOAT			IconDisplaySeconds, IconFadeSeconds, IconFadeMultiplier, IconRepeatSeconds;
	FLOAT			LastNetworkCheck, QueryDelaySeconds;
	FStringNoInit	ConfirmationMessage;
	BYTE			OnlineState GCC_PACK(4), LoginFailureReason;
	BITFIELD		bNetworkActive:1 GCC_PACK(4), bStateChanged:1, bPendingFriendInvite:1, bPendingGameInvite:1;

	DECLARE_CLASS(UUIXInteraction, UAbstractUIXInteraction, CLASS_Transient, GUI)
	NO_DEFAULT_CONSTRUCTOR(UUIXInteraction)

	// UInteraction interface.
	void Initialize();

	// UAbstractUIXInteraction interface.
	void InitUIX();
	void StartSignOut();
	UBOOL SignedIn()							{ return OnlineState == STATE_SignedIn; }
	void GetGamerTag(INT GamepadID, FString& Tag)	{ Tag = TEXT(""); }

	// Functions of the scripts.
	static UAbstractUIXInteraction* GetUIXInteraction()	{ return UIXInteractionSingleton; }
	UGUIController* findGUIController();
	void QueryFullStats(UPlayerStatCache* Stats);
	void KillStatsQuery();
	void DebugIconFade(UBOOL bGameInvite, FLOAT DisplaySeconds, FLOAT FadeSeconds, FLOAT RepeatSeconds, FLOAT Multiplier);

	void EndFeature()							{}
	void RebootXbox(BYTE Reason)				{}
	void StartDownloader()						{}
	UBOOL ActivateFriendsList()					{ return 0; }
	void DeactivateFriendsList()				{}
	UBOOL FriendsListReady()					{ return 0; }
	UBOOL FriendsListChanged()					{ return 0; }
	void RefreshFriendsList()					{}
	UBOOL GetFriendsList(TArray<FLiveUser>& Friends)	{ Friends.Empty(); return 0; }
	UBOOL IsAFriend(FPlayerRungData& Player)	{ Player.Rank = 0; return 0; }

	DECLARE_FUNCTION(execGetUIXInteraction);
	DECLARE_FUNCTION(execfindGUIController);
	DECLARE_FUNCTION(execEndFeature);
	DECLARE_FUNCTION(execRebootXbox);
	DECLARE_FUNCTION(execStartDownloader);
	DECLARE_FUNCTION(execDebugIconFade);
	DECLARE_FUNCTION(execQueryFullStats);
	DECLARE_FUNCTION(execKillStatsQuery);
	DECLARE_FUNCTION(execActivateFriendsList);
	DECLARE_FUNCTION(execDeactivateFriendsList);
	DECLARE_FUNCTION(execFriendsListReady);
	DECLARE_FUNCTION(execFriendsListChanged);
	DECLARE_FUNCTION(execRefreshFriendsList);
	DECLARE_FUNCTION(execGetFriendsList);
	DECLARE_FUNCTION(execIsAFriend);
};

#if SUPPORTS_PRAGMA_PACK
#pragma pack(pop)
#endif
