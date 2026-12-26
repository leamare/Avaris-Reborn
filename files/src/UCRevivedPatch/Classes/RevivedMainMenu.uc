//==============================================================================
// The main menu with an entry to leave the game, which the Xbox did not need.
// Uses the profile of the last time again instead of asking for one.
//==============================================================================
class RevivedMainMenu extends UC2MainMenu;

var() GUILabelButton btn_Mods, btn_Quit;
var localized string QuitQuestion;

function InitOptions()
{
	Super.InitOptions();
	pnl_Options.AddItem( btn_Mods );
	pnl_Options.AddItem( btn_Quit );
}

final function RevivedConsole GetConsole()
{
	return RevivedConsole(PlayerOwner(0).Player.Console);
}

final function LoadLastProfile()
{
	local array<string> Names;
	local PlayerProfile Profile;
	local int i;

	Profile = GetProfile(0);
	if ( GetConsole() == None || GetConsole().LastProfile == "" || !Profile.IsTransient() )
		return;

	class'PlayerProfile'.static.ListProfiles(Names);
	for ( i = 0; i < Names.Length; i++ )
		if ( Names[i] ~= GetConsole().LastProfile )
		{
			if ( LoadProfile(Names[i], true) )
			{
				// The profile only keeps which class it is.
				Profile.SetVariant(CharInfo.IsVariant(Profile.GetCharacterClass()));
				Profile.SetCharacterClassName(Profile.GetCharacterClass());
			}
			break;
		}
}

// Also for a server that is joined by its address, without the pages for a match.
final function RememberProfile()
{
	local PlayerController PC;
	local PlayerProfile Profile;
	local string PlayerName;

	PC = PlayerOwner(0);
	Profile = GetProfile(0);
	if ( GetConsole() != None )
		GetConsole().RememberProfile(Profile);

	PlayerName = GameStart.GetName(0, Profile);
	if ( PlayerName != "" )
		PC.UpdateURL("Name", PlayerName);
	PC.UpdateURL("Class", Profile.GetCharacterClass());
	PC.UpdateURL("EnergyWeapon", Profile.GetEnergyWeapon());
	PC.UpdateURL("ExplosiveWeapon", Profile.GetExplosiveWeapon());
}

function InternalOnOpen()
{
	LoadLastProfile();
	Super.InternalOnOpen();
	RememberProfile();
}

function InternalOnReopened( GUIPage ClosedMenu, bool bCancelled )
{
	Super.InternalOnReopened(ClosedMenu, bCancelled);
	RememberProfile();
}

function Refresh( bool bCharacterOnly )
{
	Super.Refresh(bCharacterOnly);
	RememberProfile();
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

function CloseComplete( GUIComponent Sender, EAnimationType Type )
{
	Super.CloseComplete(Sender, Type);

	if ( Selected == btn_Mods )
		OpenMenu("UCRevivedPatch.RevivedMods",,,true);
}

function bool QuitAnswered( byte Button )
{
	if ( !class'GUIMessageBox'.static.IsCancelButton(Button) )
		PlayerOwner().ConsoleCommand("exit");
	return true;
}

event Free()
{
	btn_Mods = None;
	btn_Quit = None;
	Super.Free();
}

defaultproperties
{
	QuitQuestion="Do you want to quit the game?"

	Begin Object Class=GUILabelButton Name=ModsButton
		WinWidth=0.429688
		WinHeight=0.034375
		WinLeft=0.076563
		WinTop=0.683333
		Caption="USER MODS"
		StyleName="Sui24pt_C8C8C8FF"
		RenderWeight=1.0
		Hint="PLAY MODS THAT OTHERS HAVE MADE"
		AutoHorzRange=(Max=275)
		TabOrder=5
		OnClick=ButtonClick
	End Object
	btn_Mods=ModsButton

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
		TabOrder=6
		OnClick=ButtonClick
	End Object
	btn_Quit=QuitButton
}
