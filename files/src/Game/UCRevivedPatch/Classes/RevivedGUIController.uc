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

// What the original pages say about Xbox Live, in their help and hints.
struct TextReplacement
{
	var localized string Original, Replacement;
};

var array<TextReplacement> HelpTexts;

// A page that shows a movie: the engine plays it in the whole window, then the page closes.
var transient MovieMaterial PageMovie;

var color ScrollZoneColor;

// The text of a row begins behind the portrait of the player, instead of beside it with a dark box in between.
// The portrait is Size large and as far above the row as below it.
final function JoinRow( class<ScoreboardPanelBase> Panel, int Text, int Box, int Left, int Size, int PortraitX )
{
	Panel.default.RowIcons[Text].W += Panel.default.RowPaddingX[Text] - Left;
	Panel.default.RowPaddingX[Text] = Left;
	Panel.default.RowIcons[Box].Icon = None;
	Panel.default.RowIcons[2].DrawColor.A = 255;
	Panel.default.RowIcons[2].W = Size;
	Panel.default.RowIcons[2].H = Size;
	Panel.default.RowPaddingX[2] = PortraitX;
}

// The rows of teams are higher, and so are their portraits: the names move out of the way. The row is as high as what can
// be seen of the portrait.
final function JoinTeamRow( class<ScoreboardPanelTeam> Panel )
{
	JoinRow( Panel, 0, 1, 27, 44, 1 );
	Panel.default.RowPaddingY[0] = 3;
	Panel.default.RowIcons[0].H = 38;
	Panel.default.PlayerNameX += 4;
	Panel.default.PlayerNameXL -= 4;
	Panel.default.PlayerLocationX += 2;
}

event InitializeController()
{
	local int i;

	JoinRow( class'ScoreboardPanelDM', 1, 0, 28, 33, 4 );
	JoinRow( class'ScoreboardPanelSurvival', 1, 0, 28, 33, 4 );
	class'ScoreboardPanelSurvival'.default.SpecRowPaddingX[1] = 42;
	JoinTeamRow( class'ScoreboardPanelTeam' );
	JoinTeamRow( class'ScoreboardPanelTeamDM' );
	JoinTeamRow( class'ScoreboardPanelCTF' );
	JoinTeamRow( class'ScoreboardPanelDetailTeamDM' );
	JoinTeamRow( class'ScoreboardPanelDetailCTF' );

	for ( i = 0; i < 5; i++ )
		class'STY_ScrollZone'.default.ImgColors[i] = ScrollZoneColor;
	Super.InitializeController();
}

final function string GetReplacement( string MenuName )
{
	local int i;

	for ( i = 0; i < Replacements.Length; i++ )
		if ( Replacements[i].Original ~= MenuName )
			return Replacements[i].Replacement;

	return MenuName;
}

final function ReplaceStoryPanel( string Original, string Replacement )
{
	local int i;

	for ( i = 0; i < class'UC2SP_Main'.default.PanelClasses.Length; i++ )
		if ( class'UC2SP_Main'.default.PanelClasses[i] ~= Original )
			class'UC2SP_Main'.default.PanelClasses[i] = Replacement;
}

final function string GetHelpText( string Text )
{
	local int i;

	for ( i = 0; i < HelpTexts.Length; i++ )
		Text = ReplaceSubstr(Text, HelpTexts[i].Original, HelpTexts[i].Replacement);

	return Text;
}

// Only the first page after the start, and not after a match or a lost connection.
final function bool WantsStartPage( string MenuName )
{
	return !bStartMenuShown && MenuName ~= "UCRevivedPatch.RevivedMainMenu" && RestoreMenus.Length == 0 && !bLostConnection;
}

// The original pages have room for two players, and the original function refuses a third one for them.
event bool AllowControllerJoin()
{
	if ( ChildViewports.Length < MAX_VIEWPORTS )
		return Super.AllowControllerJoin();

	return bActive && !ShowingTeaser() && ChildViewports.Length < LAST_VIEWPORT && RevivedArena_Character(ActivePage) != None
		&& ActivePage.AllowsControllerJoin();
}

event bool OpenMenu( string NewMenuName, optional string Param1, optional string Param2 )
{
	if ( WantsStartPage(NewMenuName) )
		NewMenuName = "UCRevivedPatch.RevivedStartMenu";
	else if ( !(NewMenuName ~= "UCMenu.TeaserPage") )
		bStartMenuShown = true;

	// Every page tells that nobody is signed in to Xbox Live, which has no use here.
	if ( class'Localizer'.default.sOffline != "" )
		ConsoleCommand("set Localizer sOffline");

	if ( NewMenuName ~= "UCMenu.UC2SP_Main" )
	{
		ReplaceStoryPanel("UCMenu.UC2SP_EntryPanel", "UCRevivedPatch.RevivedStoryPanel");
		ReplaceStoryPanel("UCMenu.UC2SP_ProfilePanel", "UCRevivedPatch.RevivedNoProfilePanel");
		ReplaceStoryPanel("UCMenu.UC2SP_DifficultyPanel", "UCRevivedPatch.RevivedDifficultyPanel");
		ReplaceStoryPanel("UCMenu.UC2SP_ChapterPanel", "UCRevivedPatch.RevivedChapterPanel");
		ReplaceStoryPanel("UCMenu.UC2SP_ChallengesPanel", "UCRevivedPatch.RevivedChallengesPanel");
	}

	if ( NewMenuName ~= "UCMenu.UC2OverlayHelp" )
		Param2 = GetHelpText(Param2);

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

event bool CloseMenu( optional bool bCanceled, optional bool bForce )
{
	if ( !Super.CloseMenu(bCanceled, bForce) )
		return false;

	if ( ActivePage != None )
		HideReopenedHighlight(ActivePage);
	return true;
}

// A list that fades in again hides its items first, but the original one forgets the highlight,
// which would show on the empty panel. It fades in with its item, as when the list first opens.
final function HideReopenedHighlight( GUIMultiComponent Owner )
{
	local ItemSelectionPanel Panel;
	local int i;

	Panel = ItemSelectionPanel(Owner);
	if ( Panel != None )
	{
		if ( Panel.Items.Length > 0 && Panel.Items[0].Item.bOverrideStyle && Panel.Items[0].Item.ComponentColor.A == 0 )
			Panel.hover_menu.ResetOpenAnimation();
		return;
	}

	for ( i = 0; i < Owner.Controls.Length; i++ )
		if ( GUIMultiComponent(Owner.Controls[i]) != None )
			HideReopenedHighlight(GUIMultiComponent(Owner.Controls[i]));
}

// The page gets its movie after it has been opened, so this waits until it is drawn.
final function bool PlayPageMovie( Canvas C, GUIComponent Sender )
{
	local GUIPage Page;

	Page = GUIPage(Sender);
	if ( Page != ActivePage )
		return true;

	// A page that has not played its movie yet still has it as the background.
	if ( MovieMaterial(Page.Background) != None )
	{
		PageMovie = MovieMaterial(Page.Background);
		Page.Background = None;
		ConsoleCommand("PLAYMOVIE" @ PageMovie.MovieFileName);
		return true;
	}

	// It is over. The page cleans up its movie itself.
	Page.OnPreRender = None;
	Page.OnRender = None;
	Page.Background = PageMovie;
	PageMovie = None;
	IdleSeconds = 0;
	CloseMenu(false, true);
	return true;
}

final function PageOpened( GUIPage Page )
{
	if ( UC2Keyboard(Page) != None )
	{
		Page.OnKeyType = TypeCharacter;
		// The cursor is only drawn with the focus, which stays on the keys.
		UC2Keyboard(Page).pnl_Keys.ed_Text.bHasFocus = true;
	}

	// The record on Xbox Live, which nobody can set any more.
	else if ( UC2RungDone(Page) != None )
		UC2RungDone(Page).pnl_RungDone.SetUIXState(false);

	else if ( TeaserPage(Page) != None )
		Page.OnPreRender = PlayPageMovie;

	// These ask for the page they have opened by its original name, and do not find it.
	else if ( UC2Settings_Main(Page) != None )
	{
		if ( UC2Profile(Page.ParentPage) != None )
			Page.ParentPage.OnReopen = ProfileEdited;
		else if ( UC2OverlayProfile(Page.ParentPage) != None )
			Page.OnClose = OverlayProfileEdited;
	}
}

// The original list only shows the new values of a profile after its name has changed.
final function ProfileEdited( GUIPage Closing, bool bCancelled )
{
	local UC2Profile Page;

	Page = UC2Profile(ActivePage);
	if ( Page == None )
		return;

	Page.FinishedEditingProfile(Closing, bCancelled);
	Page.ProfileListChange(Page.pnl_Profiles);
}

// The same for the list of the arena, which shows a portrait for every profile.
final function OverlayProfileEdited( GUIPage Page, bool bCancelled )
{
	local UC2OverlayProfile List;

	List = UC2OverlayProfile(Page.ParentPage);
	if ( List == None )
		return;

	List.SetState(List.const.STATE_RefreshProfiles);
	List.EditProfileClosed(Page, bCancelled);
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

	// Ctrl+C and Ctrl+X.
	if ( Key == 3 || Key == 24 )
	{
		if ( Keys.ed_Text.TextStr != "" )
			ViewportOwner.Actor.CopyToClipboard(Keys.ed_Text.TextStr);
		if ( Key == 24 )
		{
			Keys.ed_Text.SetText("");
			Keys.UpdateNonAlphaNumericStatus();
		}
		return true;
	}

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
	ScrollZoneColor=(R=0,G=49,B=41,A=160)

	Replacements(0)=(Original="UCMenu.UC2Settings_Main",Replacement="UCRevivedPatch.RevivedSettings_Main")
	Replacements(1)=(Original="UCMenu.UC2Settings_MidGame",Replacement="UCRevivedPatch.RevivedSettings_MidGame")
	Replacements(2)=(Original="UCMenu.UC2Settings_Controller",Replacement="UCRevivedPatch.RevivedSettings_Controller")
	Replacements(3)=(Original="UCMenu.UC2NetworkMain",Replacement="UCRevivedPatch.RevivedNetworkMain")
	Replacements(4)=(Original="UCMenu.InGame_MainMenu",Replacement="UCRevivedPatch.RevivedPauseMenu")
	Replacements(5)=(Original="UCMenu.UC2Arena_Character",Replacement="UCRevivedPatch.RevivedArena_Character")
	Replacements(6)=(Original="UCMenu.ControllerRemovedMenu",Replacement="UCRevivedPatch.RevivedGamepadRemoved")

	// The original one is always drawn opaque, so the selection of a text would hide it.
	DefaultPens(0)=Texture'T_UI_2.UI_Main_WhiteBlock'

	// Signs of a pending invitation from Xbox Live, shown at all times without it.
	GameInviteIcon=None
	FriendInviteIcon=None

	HelpTexts(0)=(Original="  Note that in an Xbox Live game, this will result in loss of all statistics gathered from the current match.",Replacement="")
	HelpTexts(1)=(Original="In System Link matches only, you can select",Replacement="You can select")
	HelpTexts(2)=(Original="||In Xbox Live matches only, you can set the number of PRIVATE SLOTS that are reserved for your Friends.",Replacement="")
	HelpTexts(3)=(Original="||To see more records information via Xbox Live, press c.",Replacement="")
	HelpTexts(4)=(Original="System Link or Xbox Live modes",Replacement="network games")
	HelpTexts(5)=(Original="a System Link session",Replacement="the session")
	HelpTexts(6)=(Original="a system link game",Replacement="a network game")
	HelpTexts(7)=(Original="with your friends on your Xbox",Replacement="with your friends")
	HelpTexts(8)=(Original="over system link or join your friends on Xbox Live",Replacement="over the internet or a local network")
}
