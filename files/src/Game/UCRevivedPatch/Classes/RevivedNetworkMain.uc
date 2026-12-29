//==============================================================================
// Network games: the server browser, hosting a match and online options. It
// stands in for the original page, which was about Xbox Live.
//==============================================================================
class RevivedNetworkMain extends UC2OptionPage;

var() GUILabelButton	btn_Join, btn_Host, btn_Online;

function InitOptions()
{
	pnl_Options.AddItem( btn_Join );
	pnl_Options.AddItem( btn_Host );
	pnl_Options.AddItem( btn_Online );

	Super.InitOptions();
}

function InitButtonIcons()
{
	Super.InitButtonIcons();
	ftr_ControlPanel.AddStandardButton(XC_Y, Caps(class'Localizer'.default.sProfiles));
}

function CloseComplete( GUIComponent Sender, EAnimationType Type )
{
	Super.CloseComplete(Sender, Type);

	switch ( Selected )
	{
		case btn_Join:
			OpenMenu("UCRevivedPatch.RevivedBrowser");
			break;

		case btn_Host:
			OpenMenu("UCMenu.UC2Arena_ServerMain");
			break;

		case btn_Online:
			OpenMenu("UCRevivedPatch.RevivedSettings_Online");
			break;
	}
}

// What the pages for a match leave behind must not reach the next one.
event Opened( GUIComponent Sender )
{
	Super.Opened(Sender);
	if ( GameStart != None )
		GameStart.Clear();
}

function InternalOnReopened( GUIPage ClosingMenu, bool bCancelled )
{
	Controller.ResetSplitScreen();
	Super.InternalOnReopened(ClosingMenu, bCancelled);
	if ( GameStart != None )
		GameStart.Clear();
}

event Free()
{
	btn_Join = None;
	btn_Host = None;
	btn_Online = None;

	Super.Free();
}

defaultproperties
{
	TitleText="NETWORK"
	OnOpen=InternalOnOpen
	ExtendedHint="This menu is used to play Unreal Championship 2 over the internet or a local network.||Join Game lists the matches of others and your favorite servers.||Host Game starts a match that others can join.||The online options decide where to look for matches and whether yours are listed.||You can load or change a profile by pressing Y, and you can exit this menu by pressing B."

	Begin Object Class=ItemSelectionPanel Name=MainOptionPanel
		WinWidth=0.542188
		WinHeight=0.350000
		WinLeft=0.071875
		WinTop=0.335417
	End Object
	pnl_Options=MainOptionPanel

	Begin Object Class=GUILabelButton Name=JoinButton
		WinWidth=0.429688
		WinHeight=0.034375
		WinLeft=0.076563
		WinTop=0.454167
		Caption="JOIN GAME"
		Hint="FIND A MATCH ON THE INTERNET OR LOCAL NETWORK"
		TabOrder=0
		OnClick=ButtonClick
	End Object
	btn_Join=JoinButton

	Begin Object Class=GUILabelButton Name=HostButton
		WinWidth=0.429688
		WinHeight=0.034375
		WinLeft=0.076563
		WinTop=0.454167
		Caption="HOST GAME"
		Hint="START A MATCH THAT OTHERS CAN JOIN"
		TabOrder=1
		OnClick=ButtonClick
	End Object
	btn_Host=HostButton

	Begin Object Class=GUILabelButton Name=OnlineButton
		WinWidth=0.429688
		WinHeight=0.034375
		WinLeft=0.076563
		WinTop=0.454167
		Caption="ONLINE OPTIONS"
		Hint="MASTER SERVERS AND CONNECTION"
		TabOrder=2
		OnClick=ButtonClick
	End Object
	btn_Online=OnlineButton
}
