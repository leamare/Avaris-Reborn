//==============================================================================
// The menu during a match without the entry for Xbox Live.
//==============================================================================
class RevivedPauseMenu extends InGame_MainMenu;

function InitOptions()
{
	local PlayerController PC;

	PC = PlayerOwner();
	pnl_Options.AddItem( btn_ReturnToGame );

	if ( PC == None || PC.Level.Game == None || !PC.Level.Game.bDedicatedServer )
		pnl_Options.AddItem( btn_Settings );

	if ( ActiveViewportIndex == 0 && PC != None && PC.Level.NetMode == NM_ListenServer )
		pnl_Options.AddItem( btn_Admin );

	pnl_Options.AddItem( btn_Forfeit );
}

defaultproperties
{
}
