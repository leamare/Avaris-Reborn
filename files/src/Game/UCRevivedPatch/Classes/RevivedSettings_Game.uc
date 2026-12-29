//==============================================================================
// How the game plays and what it tells.
//==============================================================================
class RevivedSettings_Game extends RevivedSettings_Menu;

var() GUILabelButton btn_Gameplay, btn_HUD, btn_Advanced;

function InitOptions()
{
	pnl_Options.AddItem( btn_Gameplay );
	pnl_Options.AddItem( btn_HUD );
	pnl_Options.AddItem( btn_Advanced );

	Super.InitOptions();
}

function CloseComplete( GUIComponent Sender, EAnimationType Type )
{
	Super.CloseComplete(Sender, Type);

	if ( Selected == btn_Gameplay )
		OpenMenu("UCMenu.UC2Settings_Gameplay");
	else if ( Selected == btn_HUD )
		OpenMenu("UCRevivedPatch.RevivedSettings_HUD");
	else if ( Selected == btn_Advanced )
		OpenMenu("UCMenu.UC2Settings_Advanced");
}

event Free()
{
	btn_Gameplay = None;
	btn_HUD = None;
	btn_Advanced = None;
	Super.Free();
}

defaultproperties
{
	SubTitle="GAME"

	Begin Object Class=GUILabelButton Name=GameplayButton
		WinWidth=0.429688
		WinHeight=0.034375
		WinLeft=0.076563
		WinTop=0.454167
		Caption="GAMEPLAY"
		Hint="CONFIGURE GAMEPLAY OPTIONS"
		TabOrder=4
		OnClick=ButtonClick
	End Object
	btn_Gameplay=GameplayButton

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

	Begin Object Class=GUILabelButton Name=AdvancedButton
		WinWidth=0.429688
		WinHeight=0.034375
		WinLeft=0.076563
		WinTop=0.454167
		Caption="ADVANCED"
		Hint="CONFIGURE ADVANCED OPTIONS"
		TabOrder=4
		OnClick=ButtonClick
	End Object
	btn_Advanced=AdvancedButton
}
