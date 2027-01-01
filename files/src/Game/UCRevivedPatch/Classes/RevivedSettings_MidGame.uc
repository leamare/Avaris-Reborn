//==============================================================================
// The settings menu of a running match, in the order of the one outside.
//==============================================================================
class RevivedSettings_MidGame extends UC2Settings_MidGame;

var() GUILabelButton btn_Display, btn_Controls, btn_Play;

function InitOptions()
{
	local PlayerController PC;
	local bool bLadderMatch;

	// As in the original menu.
	PC = PlayerOwner();
	bLadderMatch = PC.Level.Game != None && PC.Level.Game.IsLadderMatch();
	if ( !bLadderMatch && PC.GameReplicationInfo != None && PC.GameReplicationInfo.bTeamGame )
	{
		pnl_Options.AddItem( btn_Teams );
		OnPreDraw = PreDraw;
	}
	if ( !bLadderMatch )
	{
		pnl_Options.AddItem( btn_Char );
		pnl_Options.AddItem( btn_Weapons );
	}

	pnl_Options.AddItem( btn_Display );
	pnl_Options.AddItem( btn_Audio );
	pnl_Options.AddItem( btn_Controls );
	pnl_Options.AddItem( btn_Play );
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

	if ( Selected == btn_Display )
		OpenMenu("UCRevivedPatch.RevivedSettings_Display");
	else if ( Selected == btn_Controls )
		OpenMenu("UCRevivedPatch.RevivedSettings_Controls");
	else if ( Selected == btn_Play )
		OpenMenu("UCRevivedPatch.RevivedSettings_Game");
}

event Free()
{
	btn_Display = None;
	btn_Controls = None;
	btn_Play = None;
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
}
