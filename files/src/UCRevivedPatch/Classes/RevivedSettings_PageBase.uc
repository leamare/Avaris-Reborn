//==============================================================================
// Base of the settings pages for a computer. As on the original pages, changes
// take effect when the page is left and can be cancelled until then.
//==============================================================================
class RevivedSettings_PageBase extends UC2Settings_PageBase
	abstract;

const CLIENT = "ini:Engine.Engine.ViewportManager";
const RENDERER = "RENDERER";	// the running one, the ini may name another for the next start
const ROW_HEIGHT = 21.5;	// of an option in the 640x480 menu

// Moves the options closer together when they would leave the frame.
static final function FitRows( ItemSelectionPanel Panel )
{
	Panel.ItemSpacing = FMin( Panel.ItemSpacing,
		(Panel.VertAlignRegion.Max - Panel.VertAlignRegion.Min - Panel.TopPadding) / Panel.Items.Length - ROW_HEIGHT );
}

final function ValueChange( GUIComponent Sender )
{
	InternalOnChange(Sender);
	bDirty = true;
}

// Names what the accept button does with the selected option.
function InternalOnChange( GUIComponent Sender )
{
	local GUIComponent Comp;
	local string NewCaption;

	Comp = Sender;
	if ( Sender == pnl_Options )
		Comp = pnl_Options.GetFocusedControl();

	if ( moCheckbox(Comp) != None )
	{
		if ( moCheckbox(Comp).IsChecked() )
			NewCaption = class'Localizer'.default.sDisable;
		else
			NewCaption = class'Localizer'.default.sEnable;
	}
	else if ( GUILabelButton(Comp) != None || RevivedDropdown(Comp) != None )
		NewCaption = class'Localizer'.default.sSelect;
	else
		NewCaption = class'Localizer'.default.sAdjust;

	ftr_ControlPanel.pnl_Button.SetButtonCaption(XC_A, Caps(NewCaption));
	UpdateActionButton(Comp);
	if ( RevivedDropdown(Comp) != None )
		SetAButtonCode(Controller.GetXboxCharacter(XC_A));
}

function InitButtonIcons()
{
	ftr_ControlPanel.AddStandardButton(XC_A, Caps(class'Localizer'.default.sSelect));
	ftr_ControlPanel.AddButton(XC_White, Caps(class'Localizer'.default.sDefaults), 0.353125, 0);
	ftr_ControlPanel.AddButton(XC_Black, Caps(class'Localizer'.default.sCancel), 0.593750, 0);
	Super.InitButtonIcons();
}

function LoadSettings()
{
	local bool bInitialized;

	// The options must not report the values they are given here as changes.
	bInitialized = Controller.bCurMenuInitialized;
	Controller.bCurMenuInitialized = false;
	ShowSettings();
	InternalOnChange(pnl_Options.Items[0].Item);
	Controller.bCurMenuInitialized = bInitialized;

	Super.LoadSettings();
}

// Gives the options the current values, or the defaults with bRestoreDefaults.
function ShowSettings();

final function string ResolveOwner( string Owner )
{
	if ( Owner == RENDERER )
		return PlayerOwner().ConsoleCommand("getrenderer");

	return Owner;
}

// Reads a setting that only the engine knows. Empty if there is none of that name.
final function string GetEngineSetting( string Owner, string Property )
{
	local string Value;

	Value = PlayerOwner().ConsoleCommand("get" @ ResolveOwner(Owner) @ Property);
	if ( Left(Value, 12) ~= "Unrecognized" )
		return "";

	return Value;
}

final function SetEngineSetting( string Owner, string Property, coerce string Value )
{
	if ( !(GetEngineSetting(Owner, Property) ~= Value) )
		PlayerOwner().ConsoleCommand("set" @ ResolveOwner(Owner) @ Property @ Value);
}

final function ShowEngineCheck( moCheckbox Check, string Owner, string Property )
{
	Check.SetValue(bRestoreDefaults || bool(GetEngineSetting(Owner, Property)), true);
}

// Selects a value, adding it if the page does not offer it.
final function ShowValue( moTextOption Option, coerce string Value )
{
	if ( Option.FindIndex(Value, true) == -1 )
		Option.AddItem(Value, Value);

	Option.SetItem(Value, true, true, true);
}

defaultproperties
{
}
