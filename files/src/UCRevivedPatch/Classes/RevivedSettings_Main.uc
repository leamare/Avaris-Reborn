//==============================================================================
// The settings menu with the pages a computer needs.
//==============================================================================
class RevivedSettings_Main extends UC2Settings_Main;

var() GUILabelButton btn_Profile, btn_Online, btn_Display, btn_HUD, btn_Mouse;

function InitOptions()
{
	Super.InitOptions();
	pnl_Options.InsertItem( pnl_Options.FindBlockIndex(btn_Audio), btn_Profile );
	pnl_Options.InsertItem( pnl_Options.FindBlockIndex(btn_Audio), btn_Online );
	pnl_Options.InsertItem( pnl_Options.FindBlockIndex(btn_Audio), btn_Display );
	pnl_Options.InsertItem( pnl_Options.FindBlockIndex(btn_Audio), btn_HUD );
	pnl_Options.InsertItem( pnl_Options.FindBlockIndex(btn_Controller), btn_Mouse );

	class'RevivedSettings_PageBase'.static.FitRows( pnl_Options );
}

function CloseComplete( GUIComponent Sender, EAnimationType Type )
{
	Super.CloseComplete(Sender, Type);

	if ( Selected == btn_Profile )
		OpenMenu("UCRevivedPatch.RevivedSettings_Profile");
	else if ( Selected == btn_Online )
		OpenMenu("UCRevivedPatch.RevivedSettings_Online");
	else if ( Selected == btn_Display )
		OpenMenu("UCRevivedPatch.RevivedSettings_Display");
	else if ( Selected == btn_HUD )
		OpenMenu("UCRevivedPatch.RevivedSettings_HUD");
	else if ( Selected == btn_Mouse )
		OpenMenu("UCRevivedPatch.RevivedSettings_Mouse");
}

event Free()
{
	btn_Profile = None;
	btn_Online = None;
	btn_Display = None;
	btn_HUD = None;
	btn_Mouse = None;
	Super.Free();
}

defaultproperties
{
	Begin Object Class=GUILabelButton Name=ProfileButton
		WinWidth=0.429688
		WinHeight=0.034375
		WinLeft=0.076563
		WinTop=0.454167
		Caption="PROFILE"
		Hint="CONFIGURE NAME, CHARACTER AND WEAPONS"
		TabOrder=4
		OnClick=ButtonClick
	End Object
	btn_Profile=ProfileButton

	Begin Object Class=GUILabelButton Name=OnlineButton
		WinWidth=0.429688
		WinHeight=0.034375
		WinLeft=0.076563
		WinTop=0.454167
		Caption="ONLINE"
		Hint="CONFIGURE CONNECTION AND MASTER SERVERS"
		TabOrder=4
		OnClick=ButtonClick
	End Object
	btn_Online=OnlineButton

	Begin Object Class=GUILabelButton Name=DisplayButton
		WinWidth=0.429688
		WinHeight=0.034375
		WinLeft=0.076563
		WinTop=0.454167
		Caption="DISPLAY"
		Hint="CONFIGURE RESOLUTION AND PICTURE QUALITY"
		TabOrder=4
		OnClick=ButtonClick
	End Object
	btn_Display=DisplayButton

	Begin Object Class=GUILabelButton Name=HUDButton
		WinWidth=0.429688
		WinHeight=0.034375
		WinLeft=0.076563
		WinTop=0.454167
		Caption="HUD"
		Hint="CONFIGURE THE CHAT AND OTHER MESSAGES"
		TabOrder=4
		OnClick=ButtonClick
	End Object
	btn_HUD=HUDButton

	Begin Object Class=GUILabelButton Name=MouseButton
		WinWidth=0.429688
		WinHeight=0.034375
		WinLeft=0.076563
		WinTop=0.454167
		Caption="KEYBOARD AND MOUSE"
		Hint="CONFIGURE KEYS AND MOUSE SENSITIVITY"
		TabOrder=4
		OnClick=ButtonClick
	End Object
	btn_Mouse=MouseButton
}
