//==============================================================================
// Asks for the address of a server.
//==============================================================================
class RevivedAddressKeyboard extends UC2Keyboard;

var bool	bCanBeEmpty;

function InitComponent( GUIController InController, GUIComponent InOwner )
{
	Super.InitComponent(InController, InOwner);
	pnl_Keys.OnDoneClick = DoneClicked;
}

function string GetDataString()
{
	return ReplaceSubstr(Super.GetDataString(), " ", "");
}

final function bool DoneClicked()
{
	if ( bBlockingAnimation )
		return true;
	if ( GetDataString() == "" && !bCanBeEmpty )
		return false;

	BeginCloseAnimation();
	return true;
}

defaultproperties
{
	Begin Object Class=RevivedAddressKeys Name=AddressKeyPanel
		BoundingType=SCALE_All
		MaxLength=120
	End Object
	pnl_Keys=AddressKeyPanel
	ExtendedHint="Enter the address of a server, such as 192.168.0.2:7777. The part after the colon can be left out for the usual port.||When you have entered it, highlight the DONE button and press A."
}
