//==============================================================================
// The main menu with an entry to leave the game, which the Xbox did not need.
//==============================================================================
class RevivedMainMenu extends UC2MainMenu;

var() GUILabelButton btn_Quit;
var localized string QuitQuestion;

function InitOptions()
{
	Super.InitOptions();
	pnl_Options.AddItem( btn_Quit );
}

// The question opens over the menu, so the menu stays where it is.
function bool ButtonClick( GUIComponent Sender )
{
	local GUIMessageBox Question;

	if ( Sender != btn_Quit )
		return Super.ButtonClick(Sender);

	Question = ShowQuestion(QuitQuestion);
	if ( Question != None )
		Question.OnButtonClick = QuitAnswered;
	return true;
}

function bool QuitAnswered( byte Button )
{
	if ( !class'GUIMessageBox'.static.IsCancelButton(Button) )
		PlayerOwner().ConsoleCommand("exit");
	return true;
}

event Free()
{
	btn_Quit = None;
	Super.Free();
}

defaultproperties
{
	QuitQuestion="Do you want to quit the game?"

	Begin Object Class=GUILabelButton Name=QuitButton
		WinWidth=0.429688
		WinHeight=0.034375
		WinLeft=0.076563
		WinTop=0.683333
		Caption="QUIT GAME"
		StyleName="Sui24pt_C8C8C8FF"
		RenderWeight=1.0
		Hint="RETURN TO THE DESKTOP"
		AutoHorzRange=(Max=275)
		TabOrder=5
		OnClick=ButtonClick
	End Object
	btn_Quit=QuitButton
}
