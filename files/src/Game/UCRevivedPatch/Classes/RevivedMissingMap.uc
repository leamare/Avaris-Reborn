//==============================================================================
// Says that a map is not installed. The engine opens it instead of loading the map.
//==============================================================================
class RevivedMissingMap extends ConnectionFailureMenu;

var localized string MissingText, OkText;

function HandleParameters( string MapName, string Unused )
{
	OnButtonClick = MessageBoxClicked;
	SetupQuestion(MissingText @ MapName, OkText);
}

defaultproperties
{
	MissingText="This map is not installed:"
	OkText="OK"
}
