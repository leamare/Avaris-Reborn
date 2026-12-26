//==============================================================================
// Opens this package's pages where the game asks for the original ones, so that
// every way to a menu, such as the pause menu's, finds them.
//==============================================================================
class RevivedGUIController extends GUIController;

struct PageReplacement
{
	var string Original, Replacement;
};

var array<PageReplacement> Replacements;

final function string GetReplacement( string MenuName )
{
	local int i;

	for ( i = 0; i < Replacements.Length; i++ )
		if ( Replacements[i].Original ~= MenuName )
			return Replacements[i].Replacement;

	return MenuName;
}

event bool OpenMenu( string NewMenuName, optional string Param1, optional string Param2 )
{
	// Every page tells that nobody is signed in to Xbox Live, which has no use here.
	if ( class'Localizer'.default.sOffline != "" )
		ConsoleCommand("set Localizer sOffline");

	if ( !Super.OpenMenu(GetReplacement(NewMenuName), Param1, Param2) )
		return false;

	PageOpened(ActivePage);
	return true;
}

event bool ReplaceMenu( string NewMenuName, optional string Param1, optional string Param2, optional bool bCancelled )
{
	if ( !Super.ReplaceMenu(GetReplacement(NewMenuName), Param1, Param2, bCancelled) )
		return false;

	PageOpened(ActivePage);
	return true;
}

final function PageOpened( GUIPage Page )
{
	if ( UC2Keyboard(Page) != None )
		Page.OnKeyType = TypeCharacter;

	// These ask for the page they have opened by its original name, and do not find it.
	else if ( UC2Settings_Main(Page) != None )
	{
		if ( UC2Profile(Page.ParentPage) != None )
			Page.ParentPage.OnReopen = UC2Profile(Page.ParentPage).FinishedEditingProfile;
		else if ( UC2OverlayProfile(Page.ParentPage) != None )
			Page.OnClose = UC2OverlayProfile(Page.ParentPage).EditProfileClosed;
	}
}

// Writes what is typed on the real keyboard into the on-screen one, which decides what a text can have.
final function bool TypeCharacter( out byte Key, optional string Character )
{
	local UC2KeyboardPanel Keys;
	local int i;
	local bool bKnown;

	if ( UC2Keyboard(ActivePage) == None || UC2Keyboard(ActivePage).bBlockingAnimation )
		return true;

	Keys = UC2Keyboard(ActivePage).pnl_Keys;
	bKnown = Character == " ";
	for ( i = 0; i < Keys.KeyTops.Length && !bKnown; i++ )
		bKnown = InStr(Keys.KeyTops[i], Character) != -1;

	// Texts begin with a letter or digit, so the space key is disabled until there is one.
	if ( !bKnown || (InStr(" _-()", Character) != -1 && Keys.ShiftButtons[4].MenuState == MSAT_Disabled) )
	{
		Keys.PlayAction(CS_Error);
		return true;
	}

	Keys.ed_Text.InternalOnKeyType(Key, Character);
	Keys.UpdateNonAlphaNumericStatus();
	Keys.PlayAction(CS_KeyType);

	// Enter finishes the text wherever the selection was.
	if ( Keys.GetFocusedControl() != Keys.ShiftButtons[0] )
		Keys.SetFocus(None);

	return true;
}

// The counterpart of NextWeapon that a mouse wheel needs. PrevWeapon does nothing in this game.
exec final function CycleWeaponBack()
{
	local UCPlayerController PC;
	local Pawn P;
	local Weapon Current;

	PC = UCPlayerController(GetPlayerController());
	if ( PC == None || PC.IsInState('RoundIntermission') || PC.IsInState('GameEnded') )
		return;

	P = PC.Pawn;
	if ( P == None || P != PC.ViewTarget || P.Weapon == None || P.Weapon.bMeleeWeapon || P.Inventory == None
		|| (PC.MasterHijackKey & PC.INPUT_WpnSwitch) != 0 || PC.bAllowFinishAttack || PC.ComboLevel != 0
		|| PC.Level.Pauser != None || (PC.myHUD != None && PC.myHUD.GetShowScores()) )
		return;

	Current = P.PendingWeapon;
	if ( Current == None )
		Current = P.Weapon;
	P.PendingWeapon = P.Inventory.PrevWeapon(None, Current);
	if ( P.PendingWeapon != None )
	{
		P.PendingWeapon.OldWeapon = P.Weapon;
		PC.SetFuncTimer('ClientPutDownWeapon', PC.WeaponSwitchDelay, false);
	}
}

defaultproperties
{
	Replacements(0)=(Original="UCMenu.UC2Settings_Main",Replacement="UCRevivedPatch.RevivedSettings_Main")
	Replacements(1)=(Original="UCMenu.UC2Settings_MidGame",Replacement="UCRevivedPatch.RevivedSettings_MidGame")
	Replacements(2)=(Original="UCMenu.UC2Settings_Controller",Replacement="UCRevivedPatch.RevivedSettings_Controller")
	Replacements(3)=(Original="UCMenu.UC2NetworkMain",Replacement="UCRevivedPatch.RevivedNetworkMain")
}
