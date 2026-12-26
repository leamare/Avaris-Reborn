//==============================================================================
// The keys of a keyboard and mouse as the settings see them.
//==============================================================================
class RevivedKeyNames extends Object
	abstract;

static final function string GetKeyName( PlayerController PC, int Key )
{
	return PC.ConsoleCommand("keyname" @ Key);
}

// How menus and prompts show the key. ButtonGlyphs.ini can change the names.
static final function string GetKeyLabel( PlayerController PC, int Key )
{
	return PC.ConsoleCommand("keylabel" @ Key);
}

// Whether the player can choose the key for an action.
static final function bool CanBind( string KeyName )
{
	return KeyName != ""
		&& !(KeyName ~= "Escape")
		&& !(KeyName ~= "MouseX") && !(KeyName ~= "MouseY")
		&& !(KeyName ~= "MouseZ") && !(KeyName ~= "MouseW")
		&& !(Left(KeyName, 7) ~= "Unknown")
		&& !IsPadKey(KeyName);
}

static final function bool IsPadKey( string KeyName )
{
	return Left(KeyName, 3) ~= "Joy";
}

defaultproperties
{
}
