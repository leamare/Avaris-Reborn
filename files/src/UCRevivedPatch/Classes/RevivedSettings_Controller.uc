//==============================================================================
// The original controller page with a choice of the buttons that prompts show.
//==============================================================================
class RevivedSettings_Controller extends UC2Settings_Controller;

const CLIENT = "ini:Engine.Engine.ViewportManager";

var() moTextOption		txt_Glyphs;

var localized string	AutoText, XboxText, PlayStationText;

function InitOptions()
{
	// There is one row more than the original page has.
	pnl_Options.ItemSpacing = 8;
	Super.InitOptions();
	pnl_Options.AddItem( txt_Glyphs );

	// The names of EGamepadGlyphs in UnCamera.h.
	txt_Glyphs.AddItem(AutoText, "Auto");
	txt_Glyphs.AddItem(XboxText, "Xbox");
	txt_Glyphs.AddItem(PlayStationText, "PlayStation");
	txt_Glyphs.img_Next.WinTop = 6;
	txt_Glyphs.img_Prev.WinTop = 6;
	txt_Glyphs.MyLabel.bAutoSizeHorz = true;
}

function InternalOnChange( GUIComponent Sender )
{
	local GUIComponent Comp;

	Super.InternalOnChange(Sender);

	Comp = Sender;
	if ( Sender == pnl_Options )
		Comp = pnl_Options.GetFocusedControl();
	if ( Comp == txt_Glyphs )
		ftr_ControlPanel.pnl_Button.SetButtonCaption(XC_A, Caps(class'Localizer'.default.sAdjust));
}

function LoadSettings()
{
	local bool bInitialized;
	local string Glyphs;

	Glyphs = "Auto";
	if ( !bRestoreDefaults )
		Glyphs = PlayerOwner().ConsoleCommand("get" @ CLIENT @ "GamepadGlyphs");

	bInitialized = Controller.bCurMenuInitialized;
	Controller.bCurMenuInitialized = false;
	txt_Glyphs.SetItem(Glyphs, true, true, true);
	Controller.bCurMenuInitialized = bInitialized;

	Super.LoadSettings();
}

function SaveSettings( optional bool bNoWrite )
{
	PlayerOwner().ConsoleCommand("set" @ CLIENT @ "GamepadGlyphs" @ txt_Glyphs.GetItem(true));
	PlayerOwner().ConsoleCommand("savedisplay");

	Super.SaveSettings(bNoWrite);
}

event Free()
{
	txt_Glyphs = None;

	Super.Free();
}

defaultproperties
{
	AutoText="AUTOMATIC"
	XboxText="XBOX"
	PlayStationText="PLAYSTATION"

	Begin Object Class=moTextOption Name=GlyphOptions
		WinLeft=49
		WinTop=141
		WinWidth=326
		WinHeight=22
		RenderWeight=10.0
		TabOrder=6
		Caption="BUTTONS"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="BUTTONS TO SHOW WHILE A CONTROLLER IS IN USE"
		OnChange=ValueChange
		bPropagateState=false
		CaptionWidth=0.3
	End Object
	txt_Glyphs=GlyphOptions
}
