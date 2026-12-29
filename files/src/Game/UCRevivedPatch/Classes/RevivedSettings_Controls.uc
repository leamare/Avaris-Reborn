//==============================================================================
// What the player holds in the hands.
//==============================================================================
class RevivedSettings_Controls extends RevivedSettings_Menu;

var() GUILabelButton btn_Mouse, btn_Controller;

function InitOptions()
{
	pnl_Options.AddItem( btn_Mouse );
	pnl_Options.AddItem( btn_Controller );

	Super.InitOptions();
}

function CloseComplete( GUIComponent Sender, EAnimationType Type )
{
	Super.CloseComplete(Sender, Type);

	if ( Selected == btn_Mouse )
		OpenMenu("UCRevivedPatch.RevivedSettings_Mouse");
	else if ( Selected == btn_Controller )
		OpenMenu("UCMenu.UC2Settings_Controller");
}

event Free()
{
	btn_Mouse = None;
	btn_Controller = None;
	Super.Free();
}

defaultproperties
{
	SubTitle="CONTROLS"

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

	Begin Object Class=GUILabelButton Name=ControllerButton
		WinWidth=0.429688
		WinHeight=0.034375
		WinLeft=0.076563
		WinTop=0.454167
		Caption="CONTROLLER"
		Hint="CONFIGURE CONTROLLER OPTIONS"
		TabOrder=4
		OnClick=ButtonClick
	End Object
	btn_Controller=ControllerButton
}
