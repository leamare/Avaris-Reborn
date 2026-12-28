//==============================================================================
// The first panel of the story mode: the saved games and, below them, the other
// options of the original first panel. That one asked whether to create a game or
// to choose one, and only then showed the list.
//==============================================================================
class RevivedStoryPanel extends UC2SP_ProfilePanel;

var() AvarisListBox				lb_Options;
var AvarisVertList				li_Options;

var localized string			OptionNames[2], OptionHints[2], NoSavesText;

const OPTION_CREATE = 0;
const OPTION_MOVIES = 1;

event InitComponent( GUIController InController, GUIComponent InOwner )
{
	local int i;

	Super.InitComponent(InController, InOwner);
	pnl_Group.WeightedInsertControl(lb_Options);

	li_Options = AvarisVertList(lb_Options.List);
	for ( i = 0; i < ArrayCount(OptionNames); i++ )
		li_Options.AddWithHint(OptionNames[i],,, OptionHints[i]);
	li_Options.SetIndex(-1);

	// A click accepts a row. The lists would also take the button of a controller for one.
	li_Profiles.OnClick = ListClick;
	li_Profiles.OnXControllerEvent = ProfilesXControllerEvent;
	li_Options.OnClick = ListClick;
	li_Options.OnXControllerEvent = OptionsXControllerEvent;

	li_Options.OnActivate = OptionsActivated;
	li_Options.OnDeactivate = OptionsDeactivated;
}

event Free()
{
	lb_Options = None;
	li_Options = None;

	Super.Free();
}

final function bool OptionsFocused()
{
	return Controller.GetFocusedControl() == li_Options;
}

// Only the list with the focus has a selected row that means something.
final function OptionsActivated( GUIComponent Sender )
{
	li_Options.InternalOnActivate(Sender);
	if ( li_Options.Index < 0 )
		li_Options.SetIndex(0);
	UpdateButtons(true);
}

final function OptionsDeactivated( GUIComponent Sender )
{
	li_Options.InternalOnDeactivate(Sender);
	li_Options.SetIndex(-1);
	UpdateButtons(false);
}

final function UpdateButtons( bool bOptions )
{
	if ( ActivePanel != Self )
		return;

	if ( bOptions || ProfileNames.Length == 0 )
		ftr_ControlPanel.pnl_Button.DisableButton(XC_X, true);
	else
	{
		ftr_ControlPanel.AddButton(XC_X, Caps(class'Localizer'.default.sDelete), 160);
		ftr_ControlPanel.pnl_Button.EnableButton(XC_X, true);
	}
}

final function bool ListClick( GUIComponent Sender )
{
	local GUIVertList List;

	List = GUIVertList(Sender);
	if ( List.IsInClientBounds() && List.ItemsPerPage > 0 && List.ItemHeight > 0
	&&	List.Top + int(Controller.MouseY - List.ClientBounds[1]) / List.ItemHeight == List.Index )
		AClicked();

	return true;
}

final function bool ProfilesXControllerEvent( GUIComponent Sender, byte Id, eXControllerCodes Code )
{
	return Code != XC_A && li_Profiles.InternalOnXControllerEvent(Sender, Id, Code);
}

final function bool OptionsXControllerEvent( GUIComponent Sender, byte Id, eXControllerCodes Code )
{
	return Code != XC_A && li_Options.InternalOnXControllerEvent(Sender, Id, Code);
}

function Load()
{
	CurrentProfile.ListProfiles(ProfileNames);
	Super.Load();

	if ( ProfileNames.Length == 0 )
	{
		pnl_Stats.SetErrorValues();
		pnl_Stats.lbl_Type.Caption = NoSavesText;
		pnl_Stats.lbl_Difficulty.SetValue("");
		img_Preview.Image = default.img_Preview.Image;
	}
}

function ShowPanel()
{
	ftr_ControlPanel.pnl_Button.EnableButton(XC_A);
	if ( ProfileNames.Length == 0 )
	{
		li_Options.SetLinks(None, None, None, None);
		li_Options.SetFocus(None);
	}
	else
	{
		li_Profiles.SetLinks(None, li_Options, None, None);
		li_Options.SetLinks(li_Profiles, None, None, None);
		li_Profiles.SetFocus(None);
	}
	UpdateButtons(OptionsFocused());
}

function bool AClicked()
{
	if ( OptionsFocused() )
	{
		PlayAction(CS_Accept);
		if ( li_Options.Index == OPTION_MOVIES )
			OnEndAnimation = OpenMoviesComplete;
		else
			OnEndAnimation = OpenNewGameComplete;
		PerformCloseAnimation();
		return true;
	}

	if ( ProfileNames.Length == 0 )
		return true;

	bFreshProfile = false;
	return Super.AClicked();
}

function bool XClicked()
{
	local GUIMessageBox Page;

	if ( OptionsFocused() || ProfileNames.Length == 0 )
		return true;

	Page = ShowQuestion(ReplaceSubstr(class'Localizer'.default.sConfirmDeleteProfileText, "%n", li_Profiles.GetItem()));
	if ( Page != None )
		OnReopen = DeleteClosed;
	return true;
}

// The original leaves for the first panel after the last saved game is gone.
final function DeleteClosed( GUIPage Closing, bool bCancelled )
{
	local string ProfileName;

	OnReopen = InternalOnReopened;
	if ( bCancelled )
		return;

	ProfileName = li_Profiles.GetItem();
	if ( !class'PlayerProfile'.static.DeleteProfile(ProfileName) )
	{
		ShowMessage(ReplaceSubstr(class'Localizer'.default.sUnableToDeleteProfileText, "%name%", ProfileName),, true);
		return;
	}

	if ( ProfileName ~= CurrentProfile.GetDisplayName() )
		LoadProfile("", true);
	LoadSettings();
	Load();
	ShowPanel();
}

final function OpenMoviesComplete( GUIComponent Sender, EAnimationType Type )
{
	Sender.OnEndAnimation = None;
	Hide();
	OpenMenu("UCMenu.UC2Extras");
}

final function OpenNewGameComplete( GUIComponent Sender, EAnimationType Type )
{
	local GUIPage Page;

	Sender.OnEndAnimation = None;
	Hide();
	Page = OpenMenu("UCMenu.UC2ProfileKeyboard", class'Localizer'.default.sInitialName);
	if ( Page != None )
		Page.OnClose = KeyboardClosed;
}

final function KeyboardClosed( GUIPage Menu, bool bCancelled )
{
	local string ProfileName;

	if ( bCancelled )
		return;

	ProfileName = Menu.GetDataString();
	if ( CurrentProfile.NewProfile(ProfileName) )
	{
		PlayerOwner().PlayerReplicationInfo.SetPlayerName(ProfileName);

		bFreshProfile = true;
		UpdateSelectedCharacter(CurrentProfile.GetCharacterClass());
		Load();
		LoadSettings();

		bRefresh = false;
		bSkipClosingAnimation = true;
		ShowNextPanel(Self);
	}
}

defaultproperties
{
	PanelTitle=""
	ExtendedHint="Choose a saved game to continue with, or create a new one.  Each saved game stores a separate state of progress in each of the tournaments.  The information panels show the current ladder and match for the highlighted one.||Select VIEW MOVIES to see the credits or cinematics that have been unlocked by playing through the Ascension Rites campaign."
	OptionNames(0)="CREATE NEW"
	OptionNames(1)="VIEW MOVIES"
	NoSavesText="NO SAVED GAMES"
	OptionHints(0)="CREATE A NEW PROFILE AND BEGIN STORY MODE"
	OptionHints(1)="VIEW CREDITS AND UNLOCKED CINEMATICS"

	Begin Object Class=AvarisListBox Name=StoryProfileList
		WinWidth=0.743440
		WinHeight=0.450000
		WinLeft=10.000000
		WinTop=42.000004
		BoundingType=SCALE_All
		ScalingType=SCALE_All
		bConvertBoundX=false
		bConvertBoundY=false
		Hint="CONTINUE THIS SAVED GAME"
		bVisibleWhenEmpty=True
	End Object
	lb_Profiles=StoryProfileList

	Begin Object Class=AvarisListBox Name=StoryOptionList
		WinWidth=0.743440
		WinHeight=0.240000
		WinLeft=10.000000
		WinTop=130.000000
		BoundingType=SCALE_All
		ScalingType=SCALE_All
		bConvertBoundX=false
		bConvertBoundY=false
	End Object
	lb_Options=StoryOptionList
}
