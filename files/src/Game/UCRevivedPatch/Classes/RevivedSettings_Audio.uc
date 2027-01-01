//==============================================================================
// The original page for the sound, with what the sound driver of a computer can
// do besides.
//==============================================================================
class RevivedSettings_Audio extends UC2Settings_Audio;

const AUDIO = "ini:Engine.Engine.AudioDevice";

var() moCheckbox	chk_Reverb;
var() moTextOption	txt_Headphones;

function InitOptions()
{
	Super.InitOptions();

	// Not every driver has to know them.
	if ( PlayerOwner().ConsoleCommand("get" @ AUDIO @ "Reverb") == "" )
		return;
	pnl_Options.AddItem( chk_Reverb );
	pnl_Options.AddItem( txt_Headphones );
	class'RevivedSettings_PageBase'.static.FitRows(pnl_Options);
}

// The original does not expect an option with several values.
function InternalOnChange( GUIComponent Sender )
{
	local GUIComponent Comp;

	Super.InternalOnChange(Sender);
	Comp = Sender;
	if ( Sender == pnl_Options )
		Comp = pnl_Options.GetFocusedControl();
	if ( moTextOption(Comp) != None )
		ftr_ControlPanel.pnl_Button.SetButtonCaption(XC_A, Caps(class'Localizer'.default.sAdjust));
}

function LoadSettings()
{
	local bool bInitialized;

	bInitialized = Controller.bCurMenuInitialized;
	Controller.bCurMenuInitialized = false;
	if ( bRestoreDefaults )
	{
		chk_Reverb.SetValue(true, true);
		txt_Headphones.SetItem("0", true, true, true);
	}
	else if ( chk_Reverb.MenuOwner != None )
	{
		chk_Reverb.SetValue(bool(PlayerOwner().ConsoleCommand("get" @ AUDIO @ "Reverb")), true);
		txt_Headphones.SetItem(PlayerOwner().ConsoleCommand("get" @ AUDIO @ "Hrtf"), true, true, true);
	}
	Controller.bCurMenuInitialized = bInitialized;

	Super.LoadSettings();
}

function SaveSettings( optional bool bNoWrite )
{
	if ( chk_Reverb.MenuOwner != None )
	{
		PlayerOwner().ConsoleCommand("set" @ AUDIO @ "Reverb" @ chk_Reverb.IsChecked());
		PlayerOwner().ConsoleCommand("set" @ AUDIO @ "Hrtf" @ txt_Headphones.GetItem(true));
		PlayerOwner().ConsoleCommand("savedisplay");
	}
	Super.SaveSettings(bNoWrite);
}

event Free()
{
	chk_Reverb = None;
	txt_Headphones = None;
	Super.Free();
}

defaultproperties
{
	Begin Object Class=ItemSelectionPanel Name=AudioOptionPanel
		WinWidth=0.640625
		WinHeight=0.501249
		WinLeft=0.071875
		WinTop=0.207709
		ItemSpacing=11
		OnChange=InternalOnChange
	End Object
	pnl_Options=AudioOptionPanel

	// In one row with their names, or there would be no room for the rest.
	Begin Object Class=moSlider Name=MusicRowSlider
		WinLeft=49
		WinTop=141
		WinWidth=370
		WinHeight=22
		TabOrder=3
		Caption="MUSIC"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="SET VOLUME OF MUSIC SCORE"
		OnChange=SliderChanged
		bPropagateState=false
		CaptionWidth=0.5
	End Object
	sl_Music=MusicRowSlider

	Begin Object Class=moSlider Name=SoundRowSlider
		WinLeft=49
		WinTop=141
		WinWidth=370
		WinHeight=22
		TabOrder=4
		Caption="SOUND"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="SET VOLUME OF SOUND EFFECTS"
		OnChange=SliderChanged
		bPropagateState=false
		CaptionWidth=0.5
	End Object
	sl_Sound=SoundRowSlider

	Begin Object Class=moSlider Name=VoiceRowSlider
		WinLeft=49
		WinTop=141
		WinWidth=370
		WinHeight=22
		TabOrder=5
		Caption="VOICE"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="SET VOLUME FOR TAUNTS AND ANNOUNCEMENTS"
		OnChange=SliderChanged
		bPropagateState=false
		CaptionWidth=0.5
	End Object
	sl_Voice=VoiceRowSlider

	Begin Object Class=moCheckbox Name=ReverbCheckbox
		WinLeft=49
		WinTop=141
		WinWidth=313
		WinHeight=0.045833
		TabOrder=6
		Caption="ROOM ECHO"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="HALLS, TUNNELS AND CAVES HAVE AN ECHO"
		OnChange=ValueChange
		bPropagateState=false
		CaptionWidth=0.9
		ComponentJustification=TXTA_Center
	End Object
	chk_Reverb=ReverbCheckbox

	Begin Object Class=moTextOption Name=HeadphonesOption
		WinLeft=49
		WinTop=141
		WinWidth=370
		WinHeight=22
		TabOrder=7
		Caption="HEADPHONES"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="3D SOUND FOR HEADPHONES (HRTF)"
		Items(0)=(Item="AUTOMATIC",ExtraStrData="0")
		Items(1)=(Item="ON",ExtraStrData="1")
		Items(2)=(Item="OFF",ExtraStrData="2")
		Index=0
		OnChange=ValueChange
		bPropagateState=false
		CaptionWidth=0.5
	End Object
	txt_Headphones=HeadphonesOption
}
