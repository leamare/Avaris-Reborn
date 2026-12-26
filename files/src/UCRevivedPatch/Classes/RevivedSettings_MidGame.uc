//==============================================================================
// The settings menu of a running match with the pages a computer needs.
//==============================================================================
class RevivedSettings_MidGame extends UC2Settings_MidGame;

var() GUILabelButton btn_Display, btn_HUD, btn_Mouse;

function InitOptions()
{
	Super.InitOptions();
	pnl_Options.InsertItem( pnl_Options.FindBlockIndex(btn_Audio), btn_Display );
	pnl_Options.InsertItem( pnl_Options.FindBlockIndex(btn_Audio), btn_HUD );
	pnl_Options.InsertItem( pnl_Options.FindBlockIndex(btn_Controller), btn_Mouse );

	class'RevivedSettings_PageBase'.static.FitRows( pnl_Options );
}

function CloseComplete( GUIComponent Sender, EAnimationType Type )
{
	Super.CloseComplete(Sender, Type);

	if ( Selected == btn_Display )
		OpenMenu("UCRevivedPatch.RevivedSettings_Display");
	else if ( Selected == btn_HUD )
		OpenMenu("UCRevivedPatch.RevivedSettings_HUD");
	else if ( Selected == btn_Mouse )
		OpenMenu("UCRevivedPatch.RevivedSettings_Mouse");
}

event Free()
{
	btn_Display = None;
	btn_HUD = None;
	btn_Mouse = None;
	Super.Free();
}

defaultproperties
{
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
