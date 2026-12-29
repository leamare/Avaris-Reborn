//==============================================================================
// The original panel without the records of Xbox Live, for which every system
// but the Xbox shows the made-up numbers of a development build.
//==============================================================================
class RevivedChallengesPanel extends UC2SP_ChallengesPanel;

function bool ValidControl( byte Code )
{
	return eXControllerCodes(Code) != XC_White && Super.ValidControl(Code);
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
}

event InitComponent( GUIController InController, GUIComponent InOwner )
{
	Super.InitComponent(InController, InOwner);

	btn_Records.bHidden = true;
	btn_Records.DisableComponent();
	btn_Records.Hide();
}
