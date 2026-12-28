//==============================================================================
// Asks for the difficulty of a tournament once. The original panel comes before
// the chapters of every saved game, although its notes say that it should not
// after the first win. The chapters have a button for those who want another one.
//==============================================================================
class RevivedDifficultyPanel extends UC2SP_DifficultyPanel
	within UC2SP_Main;

var transient bool		bAsked;		// The player wants to change the difficulty.

final function string GetTournament()
{
	return CurrentProfile.GetDisplayName() $ "," $ LadderIndex $ "," $ SelectedCharIdx;
}

// Before the first win the progress does not tell whether the player has chosen.
final function bool IsStarted()
{
	return !UsingNewProfile() || (GetConsole() != None && GetConsole().IsTournamentStarted(GetTournament()));
}

final function RevivedConsole GetConsole()
{
	return RevivedConsole(PlayerOwner().Player.Console);
}

function bool CanShowPanel()
{
	if ( !Super.CanShowPanel() )
		return false;
	return bAsked || bFreshProfile || CurrentProfile == None || !IsStarted();
}

function InitOptions()
{
	local int i;

	Super.InitOptions();
	for ( i = 0; i < lbl_Options.Length; i++ )
		lbl_Options[i].OnClick = DifficultyChosen;
}

final function bool DifficultyChosen( GUIComponent Sender )
{
	if ( CurrentProfile != None )
	{
		CurrentProfile.SetLadderDifficulty(SelectedCharIdx, LadderIndex, Sender.Tag);
		if ( !IsStarted() && GetConsole() != None )
			GetConsole().RememberTournament(GetTournament());
	}
	return ButtonClick(Sender);
}

// Not again on the way back from the chapters.
function OnPendingDeactivation()
{
	bAsked = false;
	Super.OnPendingDeactivation();
}

// Back to the chapters where it was opened from there.
function bool BClicked()
{
	if ( bAsked )
	{
		ShowNextPanel(Self);
		return true;
	}
	return Super.BClicked();
}

function bool BackClicked()
{
	return BClicked();
}

// The original one writes what it holds, which may be of another tournament when it has not been open.
function Save()
{
}
