//==============================================================================
// The records of a chapter and, in the place of those of Xbox Live, the
// difficulty with the button that changes it. The bar at the bottom of the page
// has no room for one more button.
//==============================================================================
class RevivedRungStats extends RungStatsPanel;

var automated ControllerButton	btn_Difficulty;
var automated GUILabel			lbl_Difficulty;

var localized string			DifficultyText;

function Update( int CharacterIndex, TournamentLadderRung Rung, PlayerProfile Profile )
{
	Super.Update(CharacterIndex, Rung, Profile);
	UpdateDifficulty(CharacterIndex, Rung.LadderIndex, Profile);
}

final function UpdateDifficulty( int CharacterIndex, int LadderIndex, PlayerProfile Profile )
{
	local int i;

	i = class'Localizer'.static.FindDifficultyIndex(Profile.GetLadderDifficulty(CharacterIndex, LadderIndex));
	if ( i == -1 )
		i = class'Localizer'.static.FindDifficultyIndex(Profile.GetLadderDifficulty(CharacterIndex, LadderIndex, true));
	if ( i == -1 )
		lbl_Difficulty.Caption = "";
	else
		lbl_Difficulty.Caption = Caps(class'Localizer'.default.DifficultyLevels[i].sName);
}

// The width of the button depends on the key and the language.
final function bool PreDrawDifficulty( Canvas C )
{
	lbl_Difficulty.WinLeft = lbl_Difficulty.RelativeLeft(btn_Difficulty.ActualLeft() + btn_Difficulty.ActualWidth() + 5);
	return false;
}

event InitComponent( GUIController InController, GUIComponent InOwner )
{
	Super.InitComponent(InController, InOwner);

	btn_Difficulty.Setup(XC_X);
	btn_Difficulty.SetCaption(DifficultyText);
}

defaultproperties
{
	DifficultyText="DIFFICULTY:"

	Begin Object Class=ControllerButton Name=DifficultyButton
		WinWidth=0.4
		WinHeight=0.25
		WinLeft=0.05
		WinTop=0.6
		BoundingType=SCALE_All
	End Object
	btn_Difficulty=DifficultyButton

	Begin Object Class=GUILabel Name=DifficultyLabel
		WinWidth=0.4
		WinHeight=0.033333
		WinLeft=0.5
		WinTop=0.66
		BoundingType=SCALE_All
		StyleName="Sui18pt_FFFFFFFF"
		OnPreDraw=PreDrawDifficulty
	End Object
	lbl_Difficulty=DifficultyLabel
}
