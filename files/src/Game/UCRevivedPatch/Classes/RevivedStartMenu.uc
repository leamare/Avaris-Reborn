//==============================================================================
// The first page after the start. Any key or button goes on to the main menu,
// the original one waits for the Start button of a controller.
//==============================================================================
class RevivedStartMenu extends StartMenu;

var localized string PressKey;

event InitComponent( GUIController InController, GUIComponent InOwner )
{
	Super.InitComponent(InController, InOwner);
	lbl_PressStart.Caption = PressKey;
}

final function StartOpened()
{
	OnDeActivate = Deactivated;
	Controller.OnNeedRawKeyPress = KeyPressed;
	Controller.bAttractEnabled = true;
	Controller.IdleSeconds = 0;
}

final function bool KeyPressed( byte Key )
{
	// The keys that belong to the window: Shift, Ctrl, Alt and their left and right ones.
	if ( (Key >= 16 && Key <= 18) || (Key >= 160 && Key <= 165) )
		return true;

	Controller.IdleSeconds = 0;
	if ( Controller.ShowingTeaser() )
	{
		Controller.EndTeaser();
		return true;
	}

	Controller.OnNeedRawKeyPress = None;
	Controller.bStartMenuShown = true;
	Controller.ReplaceMenu("UCRevivedPatch.RevivedMainMenu");
	return true;
}

event Closed( GUIComponent Sender, bool bCancelled )
{
	Controller.OnNeedRawKeyPress = None;
	Super.Closed(Sender, bCancelled);
}

// Nobody is there: show the game. The computer version switched this off for all of its pages.
event Timer()
{
	if ( !bStartedLoad )
	{
		// A timer that does not repeat cannot be set again in here.
		Super.Timer();
		SetTimer(1, true);
	}
	else if ( Controller.MaxIdleSeconds > 0 && Controller.IdleSeconds > Controller.MaxIdleSeconds && !Controller.ShowingTeaser() )
	{
		Controller.OpenMenu("UCMenu.TeaserPage");
		Controller.IdleSeconds = 0;
	}
}

final function TeaserClosed( GUIPage Closing, bool bCancelled )
{
	Controller.IdleSeconds = 0;
}

defaultproperties
{
	PressKey="PRESS ANY KEY"
	OnOpen=StartOpened
	OnReopen=TeaserClosed
}
