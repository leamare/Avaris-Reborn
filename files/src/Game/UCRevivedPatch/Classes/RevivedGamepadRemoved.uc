//==============================================================================
// Somebody has lost their gamepad. A computer has no ports to name, and the
// first player can go on without it: with the keyboard, or without the other.
//==============================================================================
class RevivedGamepadRemoved extends ControllerRemovedMenu;

var() localized string	OneMessage, SplitMessage;

function Opened( GUIComponent Sender )
{
	Super.Opened(Sender);
	if ( Controller.GetViewportCount(true) > 1 )
		SetupQuestion(ReplaceSubstr(SplitMessage, "%num%", ActiveViewportIndex + 1));
	else
		SetupQuestion(OneMessage);
	ControllerMask = ControllerMask | (1 << Controller.GetViewport(0).GetGamepadID());
	ShareControl(None);
}

// As long as such a message is open only its player and the first one control the menus.
final function ShareControl( GUIPage Closing )
{
	local int i, Mask;

	for ( i = 0; i < Controller.MenuStack.Length; i++ )
		if ( RevivedGamepadRemoved(Controller.MenuStack[i]) != None && Controller.MenuStack[i] != Closing )
			Mask = Mask | (1 << RevivedGamepadRemoved(Controller.MenuStack[i]).ControllerPort) | (1 << Controller.GetViewport(0).GetGamepadID());
	Controller.ControllerMask = Mask != 0 ? Mask : 255;
}

// Only AnyXControllerEvent closes it, also for somebody else.
function bool AllowClose( GUIPage Menu, bool bCancelled )
{
	return true;
}

final function bool IsFirstPlayer( byte Id )
{
	return Controller.GetViewport(0) != None && Controller.GetViewport(0).GetGamepadID() == Id;
}

final function bool AnyXControllerEvent( GUIComponent Sender, byte Id, eXControllerCodes Code )
{
	local PlayerController PC;

	if ( !bBlockingAnimation && ((Code == XC_Start && (Id == ControllerPort || ControllerPort == ANY_PORT))
		|| (IsFirstPlayer(Id) && (Code == XC_A || Code == XC_B || Code == XC_Start || Code == XC_Back))) )
	{
		PC = PlayerOwner(ActiveViewportIndex);
		PC.ConfirmControllerAdded();
		ShareControl(Self);
		if ( Controller.MenuStack.Length == 1 && Controller.MenuStack[0] == Self )
			PC.SetPause(false);
	}
	return true;
}

defaultproperties
{
	OnXControllerEvent=AnyXControllerEvent

	OneMessage="The gamepad is disconnected.  Press Start on it when it is back, or go on with the keyboard."
	SplitMessage="The gamepad of player %num% is disconnected.  They go on with Start when it is back.  Player 1 can go on without them."
}
