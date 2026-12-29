//==============================================================================
// The original panel without the records of Xbox Live, for which every system
// but the Xbox shows the made-up numbers of a development build, and with a way
// to the difficulty, which is only asked for once.
//==============================================================================
class RevivedChapterPanel extends UC2SP_ChapterPanel;

function bool ValidControl( byte Code )
{
	return eXControllerCodes(Code) == XC_X || (eXControllerCodes(Code) != XC_White && Super.ValidControl(Code));
}

function bool WhiteClicked()
{
	PlayAction(CS_Error);
	return true;
}

function UpdateLiveStatus( UIXInteraction.EOnlineState OnlineState )
{
	Super.UpdateLiveStatus(OnlineState);
	pnl_Stats.SetUIXState(false);
}

event SetVisibility( bool bShow )
{
	Super.SetVisibility(bShow);
	pnl_Stats.SetUIXState(false);

	// Only this page draws it, but the bar would keep a place for it on the others.
	if ( !bShow )
		ftr_ControlPanel.pnl_Button.HideButton(XC_RightThumb);
}

// The difficulty may have changed since.
function OnPendingActivation()
{
	Super.OnPendingActivation();
	RevivedRungStats(pnl_Stats).UpdateDifficulty(SelectedCharIdx, LadderIndex, CurrentProfile);
}

function bool XClicked()
{
	local RevivedDifficultyPanel Panel;

	Panel = RevivedDifficultyPanel(Panels[DIFFICULTYIDX]);
	if ( Panel == None )
	{
		// The page may not have needed it yet.
		Panel = new(Outer) class'RevivedDifficultyPanel';
		Panels.Remove(DIFFICULTYIDX, 1);
		InsertPanel(DIFFICULTYIDX, Panel);
	}
	Panel.bAsked = true;
	PlayAction(CS_Accept);
	SetActivePanel(Panel);
	return true;
}

defaultproperties
{
	Begin Object Class=RevivedRungStats Name=RevivedStats
		WinWidth=0.551564
		WinHeight=0.198437
		WinLeft=240.000000
		WinTop=280.001770
		BoundingType=SCALE_All
		bConvertBoundX=false
		bConvertBoundY=false
		RenderWeight=0.52
	End Object
	pnl_Stats=RevivedStats

	Begin Object Class=RevivedChapterList Name=RevivedChapters
		WinWidth=0.257813
		WinHeight=0.628124
		WinLeft=55.000320
		WinTop=68.000160
		BoundingType=SCALE_All
		bConvertBoundX=false
		bConvertBoundY=false
		ScalingType=SCALE_None
		OnChange=ListOnChange
		RenderWeight=0.5
	End Object
	pnl_Chapters=RevivedChapters
}
