//==============================================================================
// The gyroscope of a gamepad: turning the gamepad itself turns the view.
//==============================================================================
class RevivedSettings_Gyro extends RevivedSettings_PageBase;

var() moTextOption		txt_Use;
var() moSlider			sl_Sensitivity;

var localized string	OffText, AlwaysText, ZoomedText;
var localized string	SensitivityText;

function InitOptions()
{
	pnl_Options.AddItem( txt_Use );
	pnl_Options.AddItem( sl_Sensitivity );
	Super.InitOptions();

	// The names of EGyroAim in Client.h.
	txt_Use.AddItem(OffText, "Off");
	txt_Use.AddItem(AlwaysText, "Always");
	txt_Use.AddItem(ZoomedText, "Zoomed");
	sl_Sensitivity.MySlider.bMouseOverSound = true;
}

function InternalOnChange( GUIComponent Sender )
{
	sl_Sensitivity.SetCaption(SensitivityText $ ":" @ FRound(sl_Sensitivity.GetValue() * 100) $ "%");
	Super.InternalOnChange(Sender);
}

function ShowSettings()
{
	if ( bRestoreDefaults )
	{
		ShowValue(txt_Use, "Off");
		sl_Sensitivity.SetValue(3.0);
		return;
	}

	ShowValue(txt_Use, GetEngineSetting(CLIENT, "GyroAim"));
	sl_Sensitivity.SetValue(GetEngineSetting(CLIENT, "GyroSensitivity"));
}

function SaveSettings( optional bool bNoWrite )
{
	SetEngineSetting(CLIENT, "GyroAim", txt_Use.GetItem(true));
	SetEngineSetting(CLIENT, "GyroSensitivity", sl_Sensitivity.GetValue());
	PlayerOwner().ConsoleCommand("savedisplay");

	// Nothing here belongs to the player's profile.
	Super.SaveSettings(true);
}

event Free()
{
	txt_Use = None;
	sl_Sensitivity = None;

	Super.Free();
}

defaultproperties
{
	SubTitle="GYROSCOPE"
	OffText="OFF"
	AlwaysText="ALWAYS"
	ZoomedText="WITH SCOPE"
	SensitivityText="SENSITIVITY"

	Begin Object Class=ItemSelectionPanel Name=MainOptionPanel
		WinWidth=0.606250
		WinHeight=0.501249
		WinLeft=0.071875
		WinTop=0.207709
		ItemSpacing=9
		OnChange=InternalOnChange
	End Object
	pnl_Options=MainOptionPanel

	Begin Object Class=moTextOption Name=UseOption
		WinLeft=49
		WinTop=141
		WinWidth=339
		WinHeight=22
		RenderWeight=10.0
		TabOrder=0
		Caption="GYRO AIM"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="TURN THE CONTROLLER ITSELF TO AIM"
		OnChange=ValueChange
		bPropagateState=false
		CaptionWidth=0.45
	End Object
	txt_Use=UseOption

	Begin Object Class=moSlider Name=SensitivitySlider
		WinWidth=339
		WinHeight=0.083750
		WinLeft=0.076563
		WinTop=0.372917
		Caption="SENSITIVITY"
		Hint="AT 100% THE VIEW TURNS AS FAR AS THE CONTROLLER"
		LabelStyleName="Sui24pt_C8C8C8FF"
		bVerticalLayout=true
		ComponentWidth=0.3
		OnChange=ValueChange
		VertLabelJustification=TXTA_Center
		ComponentJustification=TXTA_Right
		minValue=0.0
		minSettingValue=0.5
		maxValue=10.0
		bPropagateState=false
		TabOrder=1
	End Object
	sl_Sensitivity=SensitivitySlider
}
