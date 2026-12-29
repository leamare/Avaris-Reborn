//==============================================================================
// Keyboard and mouse. The controller keeps its own settings in the profile.
//==============================================================================
class RevivedSettings_Mouse extends RevivedSettings_PageBase;

const INPUT = "UCRevivedPatch.RevivedPlayerInput";

var() moSlider			sl_XSens, sl_YSens;
var() moCheckbox		chk_Invert, chk_Dodge, chk_Pictures;
var() GUILabelButton	btn_Keys;

var localized string	XSensText, YSensText;

function InitOptions()
{
	pnl_Options.AddItem( sl_XSens );
	pnl_Options.AddItem( sl_YSens );
	pnl_Options.AddItem( chk_Invert );
	pnl_Options.AddItem( chk_Dodge );
	pnl_Options.AddItem( chk_Pictures );
	pnl_Options.AddItem( btn_Keys );

	Super.InitOptions();

	sl_XSens.MySlider.bMouseOverSound = true;
	sl_YSens.MySlider.bMouseOverSound = true;
}

function InternalOnChange( GUIComponent Sender )
{
	ShowNumber(sl_XSens, XSensText);
	ShowNumber(sl_YSens, YSensText);
	Super.InternalOnChange(Sender);
}

final function ShowNumber( moSlider Slider, string Text )
{
	Slider.SetCaption(Text $ ":" @ FRound(Slider.GetValue() * 100) $ "%");
}

function ShowSettings()
{
	if ( bRestoreDefaults )
	{
		sl_XSens.SetValue(1.0);
		sl_YSens.SetValue(0.9);
		chk_Invert.SetValue(false, true);
		chk_Dodge.SetValue(true, true);
		chk_Pictures.SetValue(true, true);
		return;
	}

	sl_XSens.SetValue(GetEngineSetting(CLIENT, "MouseSensitivityX"));
	sl_YSens.SetValue(GetEngineSetting(CLIENT, "MouseSensitivityY"));
	chk_Invert.SetValue(bool(GetEngineSetting(CLIENT, "InvertMouse")), true);
	chk_Dodge.SetValue(bool(GetEngineSetting(INPUT, "bDoubleTapDodge")), true);
	chk_Pictures.SetValue(bool(GetEngineSetting(CLIENT, "KeyPictures")), true);
}

function SaveSettings( optional bool bNoWrite )
{
	SetEngineSetting(CLIENT, "MouseSensitivityX", sl_XSens.GetValue());
	SetEngineSetting(CLIENT, "MouseSensitivityY", sl_YSens.GetValue());
	SetEngineSetting(CLIENT, "InvertMouse", chk_Invert.IsChecked());
	SetEngineSetting(INPUT, "bDoubleTapDodge", chk_Dodge.IsChecked());
	SetEngineSetting(CLIENT, "KeyPictures", chk_Pictures.IsChecked());
	PlayerOwner().ConsoleCommand("savedisplay");

	// Nothing here belongs to the player's profile.
	Super.SaveSettings(true);
}

function CloseComplete( GUIComponent Sender, EAnimationType Type )
{
	Super.CloseComplete(Sender, Type);

	if ( Selected == btn_Keys )
		OpenMenu("UCRevivedPatch.RevivedSettings_Keys");
}

event Free()
{
	sl_XSens = None;
	sl_YSens = None;
	chk_Invert = None;
	chk_Dodge = None;
	chk_Pictures = None;
	btn_Keys = None;

	Super.Free();
}

defaultproperties
{
	SubTitle="KEYBOARD AND MOUSE"
	XSensText="X SENSITIVITY"
	YSensText="Y SENSITIVITY"

	Begin Object Class=ItemSelectionPanel Name=MainOptionPanel
		WinWidth=0.606250
		WinHeight=0.501249
		WinLeft=0.071875
		WinTop=0.207709
		ItemSpacing=9
		OnChange=InternalOnChange
	End Object
	pnl_Options=MainOptionPanel

	Begin Object Class=moSlider Name=XSensSlider
		WinWidth=339
		WinHeight=0.083750
		WinLeft=0.076563
		WinTop=0.372917
		Caption="X SENSITIVITY"
		Hint="HOW FAR THE MOUSE TURNS THE VIEW"
		LabelStyleName="Sui24pt_C8C8C8FF"
		bVerticalLayout=true
		ComponentWidth=0.3
		OnChange=ValueChange
		VertLabelJustification=TXTA_Center
		ComponentJustification=TXTA_Right
		minValue=0.0
		minSettingValue=0.05
		maxValue=3.0
		bPropagateState=false
		TabOrder=0
	End Object
	sl_XSens=XSensSlider

	Begin Object Class=moSlider Name=YSensSlider
		WinWidth=339
		WinHeight=0.083750
		WinLeft=0.076563
		WinTop=0.372917
		Caption="Y SENSITIVITY"
		Hint="HOW FAR THE MOUSE TILTS THE VIEW"
		LabelStyleName="Sui24pt_C8C8C8FF"
		bVerticalLayout=true
		ComponentWidth=0.3
		OnChange=ValueChange
		VertLabelJustification=TXTA_Center
		ComponentJustification=TXTA_Right
		minValue=0.0
		minSettingValue=0.05
		maxValue=3.0
		bPropagateState=false
		TabOrder=1
	End Object
	sl_YSens=YSensSlider

	Begin Object Class=moCheckbox Name=InvertCheckbox
		WinLeft=49
		WinTop=141
		WinWidth=370
		WinHeight=0.045833
		TabOrder=2
		Caption="INVERT LOOK"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="MOVE THE MOUSE UP TO LOOK DOWN"
		OnChange=ValueChange
		bPropagateState=false
		CaptionWidth=0.9
		ComponentJustification=TXTA_Center
	End Object
	chk_Invert=InvertCheckbox

	Begin Object Class=moCheckbox Name=DodgeCheckbox
		WinLeft=49
		WinTop=141
		WinWidth=370
		WinHeight=0.045833
		TabOrder=3
		Caption="DOUBLE TAP DODGE"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="PRESS A MOVEMENT KEY TWICE TO DODGE"
		OnChange=ValueChange
		bPropagateState=false
		CaptionWidth=0.9
		ComponentJustification=TXTA_Center
	End Object
	chk_Dodge=DodgeCheckbox

	Begin Object Class=moCheckbox Name=PicturesCheckbox
		WinLeft=49
		WinTop=141
		WinWidth=370
		WinHeight=0.045833
		TabOrder=4
		Caption="KEY PICTURES"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="SHOW KEYS AS PICTURES IN MENUS AND HINTS"
		OnChange=ValueChange
		bPropagateState=false
		CaptionWidth=0.9
		ComponentJustification=TXTA_Center
	End Object
	chk_Pictures=PicturesCheckbox

	Begin Object Class=GUILabelButton Name=KeysButton
		WinLeft=49
		WinTop=141
		Caption="KEYS"
		Hint="CHOOSE KEYS FOR EACH ACTION"
		OnClick=ButtonClick
		TabOrder=5
	End Object
	btn_Keys=KeysButton
}
