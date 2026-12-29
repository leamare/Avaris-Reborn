//==============================================================================
// A part of a page that takes clicks but leaves the focus, and so the keyboard
// and controller, to another component.
//==============================================================================
class RevivedClickArea extends GUIImage;

event SetFocus( GUIComponent Sender )
{
	if ( FocusInstead != None )
		FocusInstead.SetFocus(None);
}

defaultproperties
{
	bAcceptsInput=true
	bNeverFocus=false
	bTabStop=false
}
