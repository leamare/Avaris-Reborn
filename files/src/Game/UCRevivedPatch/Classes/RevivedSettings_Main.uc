//==============================================================================
// The settings menu with the pages a computer needs. What the original menu had
// beside the sound is one step further, in CONTROLS and GAME.
//==============================================================================
class RevivedSettings_Main extends UC2Settings_Main;

var() GUILabelButton btn_Profile, btn_Display, btn_Controls, btn_Play, btn_Online, btn_Language;

function InitOptions()
{
	// The profile page can rename it, so the original's own entry for that is left out.
	pnl_Options.AddItem( btn_Profile );
	pnl_Options.AddItem( btn_Display );
	pnl_Options.AddItem( btn_Audio );
	pnl_Options.AddItem( btn_Controls );
	pnl_Options.AddItem( btn_Play );
	pnl_Options.AddItem( btn_Online );
	pnl_Options.AddItem( btn_Language );
	class'RevivedSettings_PageBase'.static.FitRows( pnl_Options );

	Super(UC2Settings_PageBase).InitOptions();
}

function CloseComplete( GUIComponent Sender, EAnimationType Type )
{
	// The original would open its own page for the sound.
	if ( Selected == btn_Audio )
	{
		Super(UC2Settings_PageBase).CloseComplete(Sender, Type);
		OpenMenu("UCRevivedPatch.RevivedSettings_Audio");
		return;
	}
	Super.CloseComplete(Sender, Type);

	if ( Selected == btn_Profile )
		OpenMenu("UCRevivedPatch.RevivedSettings_Profile");
	else if ( Selected == btn_Display )
		OpenMenu("UCRevivedPatch.RevivedSettings_Display");
	else if ( Selected == btn_Controls )
		OpenMenu("UCRevivedPatch.RevivedSettings_Controls");
	else if ( Selected == btn_Play )
		OpenMenu("UCRevivedPatch.RevivedSettings_Game");
	else if ( Selected == btn_Online )
		OpenMenu("UCRevivedPatch.RevivedSettings_Online");
	else if ( Selected == btn_Language )
		OpenMenu("UCRevivedPatch.RevivedSettings_Language");
}

event Free()
{
	btn_Profile = None;
	btn_Display = None;
	btn_Controls = None;
	btn_Play = None;
	btn_Online = None;
	btn_Language = None;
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

	Begin Object Class=GUILabelButton Name=ControlsButton
		WinWidth=0.429688
		WinHeight=0.034375
		WinLeft=0.076563
		WinTop=0.454167
		Caption="CONTROLS"
		Hint="CONFIGURE KEYBOARD, MOUSE AND CONTROLLER"
		TabOrder=4
		OnClick=ButtonClick
	End Object
	btn_Controls=ControlsButton

	Begin Object Class=GUILabelButton Name=PlayButton
		WinWidth=0.429688
		WinHeight=0.034375
		WinLeft=0.076563
		WinTop=0.454167
		Caption="GAME"
		Hint="CONFIGURE GAMEPLAY, HUD AND ADVANCED OPTIONS"
		TabOrder=4
		OnClick=ButtonClick
	End Object
	btn_Play=PlayButton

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

	Begin Object Class=GUILabelButton Name=LanguageButton
		WinWidth=0.429688
		WinHeight=0.034375
		WinLeft=0.076563
		WinTop=0.454167
		Caption="LANGUAGE"
		Hint="CONFIGURE TEXTS, VOICES AND SUBTITLES"
		TabOrder=4
		OnClick=ButtonClick
	End Object
	btn_Language=LanguageButton
}
