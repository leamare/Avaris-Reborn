//==============================================================================
// The three maps of the story page, which the wheel and clicks can turn as well.
//==============================================================================
class RevivedChapterList extends RungSelectionPanelVert;

function bool TurnWheel( out byte Key, out byte State, float Delta )
{
	if ( State != 1 )
		return false;
	if ( Key == 236 )		// IK_MouseWheelUp
		ShowNextChapter();
	else if ( Key == 237 )	// IK_MouseWheelDown
		ShowPreviousChapter();
	else
		return false;
	return true;
}

// The smaller picture above with its arrow goes on, the one below goes back.
// The list has the focus and takes all clicks itself, so its pictures get none.
function bool TurnClick( GUIComponent Sender )
{
	if ( Controller.MouseY < img_Current.ActualTop() )
		ShowNextChapter();
	else if ( Controller.MouseY > img_Current.ActualTop() + img_Current.ActualHeight() )
		ShowPreviousChapter();
	return true;
}

defaultproperties
{
	OnClick=TurnClick
	OnKeyEvent=TurnWheel
}
