//==============================================================================
// Base of the pages that only lead to others.
//==============================================================================
class RevivedSettings_Menu extends UC2Settings_PageBase
	abstract;

function InitButtonIcons()
{
	ftr_ControlPanel.AddStandardButton(XC_A, Caps(class'Localizer'.default.sSelect));
	Super.InitButtonIcons();
}

defaultproperties
{
	Begin Object Class=ItemSelectionPanel Name=MainOptionPanel
		WinWidth=0.542188
		WinHeight=0.364583
		WinLeft=0.071875
		WinTop=0.285417
	End Object
	pnl_Options=MainOptionPanel
}
