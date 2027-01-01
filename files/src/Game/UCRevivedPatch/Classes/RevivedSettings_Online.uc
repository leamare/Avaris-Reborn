//==============================================================================
// How this computer takes part in games on the internet.
//==============================================================================
class RevivedSettings_Online extends RevivedSettings_PageBase;

var() moCheckbox		chk_Advertise;
var() moTextOption		txt_Speed;
var() GUILabelButton	btn_Masters, btn_Rendezvous;

var localized string	RendezvousTitle;

function InitOptions()
{
	pnl_Options.AddItem( chk_Advertise );
	pnl_Options.AddItem( txt_Speed );
	pnl_Options.AddItem( btn_Masters );
	pnl_Options.AddItem( btn_Rendezvous );

	Super.InitOptions();
}

final function RevivedConsole GetConsole()
{
	return RevivedConsole(PlayerOwner().Player.Console);
}

function ShowSettings()
{
	chk_Advertise.SetValue(!bRestoreDefaults && GetConsole().bAdvertiseServers, true);
	if ( bRestoreDefaults )
		ShowValue(txt_Speed, 10000);
	else
		ShowValue(txt_Speed, class'Player'.default.ConfiguredInternetSpeed);
}

function SaveSettings( optional bool bNoWrite )
{
	PlayerOwner().ConsoleCommand("netspeed" @ txt_Speed.GetItem(true));
	GetConsole().SetOnlineOptions(chk_Advertise.IsChecked(), GetConsole().MasterServers);

	// Nothing here belongs to the player's profile.
	Super.SaveSettings(true);
}

function CloseComplete( GUIComponent Sender, EAnimationType Type )
{
	local RevivedAddressKeyboard Keyboard;

	Super.CloseComplete(Sender, Type);

	if ( Selected != btn_Masters && Selected != btn_Rendezvous )
		return;
	if ( bDirty )
		SaveSettings();
	if ( Selected == btn_Masters )
	{
		OpenMenu("UCRevivedPatch.RevivedMasterList");
		return;
	}

	Keyboard = RevivedAddressKeyboard(OpenMenu("UCRevivedPatch.RevivedAddressKeyboard", GetConsole().RendezvousServer, RendezvousTitle));
	if ( Keyboard != None )
	{
		Keyboard.bCanBeEmpty = true;
		Keyboard.OnClose = RendezvousClosed;
	}
}

final function RendezvousClosed( GUIPage Page, bool bCancelled )
{
	if ( !bCancelled )
		GetConsole().SetRendezvousServer(Page.GetDataString());
}

event Free()
{
	chk_Advertise = None;
	txt_Speed = None;
	btn_Masters = None;
	btn_Rendezvous = None;

	Super.Free();
}

defaultproperties
{
	SubTitle="ONLINE"
	RendezvousTitle="CONNECTION SERVER"

	Begin Object Class=ItemSelectionPanel Name=MainOptionPanel
		WinWidth=0.640625
		WinHeight=0.32
		WinLeft=0.071875
		WinTop=0.257708
		ItemSpacing=14
		OnChange=InternalOnChange
	End Object
	pnl_Options=MainOptionPanel

	Begin Object Class=moCheckbox Name=AdvertiseCheckbox
		WinLeft=49
		WinTop=141
		WinWidth=370
		WinHeight=0.045833
		TabOrder=0
		Caption="SHOW MY GAMES ONLINE"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="LIST MATCHES YOU HOST ON THE MASTER SERVERS"
		OnChange=ValueChange
		bPropagateState=false
		CaptionWidth=0.9
		ComponentJustification=TXTA_Center
	End Object
	chk_Advertise=AdvertiseCheckbox

	Begin Object Class=moTextOption Name=SpeedOption
		WinLeft=49
		WinTop=141
		WinWidth=370
		WinHeight=22
		TabOrder=1
		Caption="CONNECTION"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="HOW MUCH A SERVER SENDS YOU PER SECOND"
		Items(0)=(Item="MODEM",ExtraStrData="2600")
		Items(1)=(Item="ISDN",ExtraStrData="5000")
		Items(2)=(Item="DSL",ExtraStrData="10000")
		Items(3)=(Item="LAN",ExtraStrData="20000")
		Index=0
		OnChange=ValueChange
		bPropagateState=false
		CaptionWidth=0.45
	End Object
	txt_Speed=SpeedOption

	Begin Object Class=GUILabelButton Name=MastersButton
		WinWidth=0.429688
		WinHeight=0.034375
		WinLeft=0.076563
		WinTop=0.454167
		Caption="MASTER SERVERS"
		Hint="WHERE TO LOOK FOR GAMES ON THE INTERNET"
		TabOrder=2
		OnClick=ButtonClick
	End Object
	btn_Masters=MastersButton

	Begin Object Class=GUILabelButton Name=RendezvousButton
		WinWidth=0.429688
		WinHeight=0.034375
		WinLeft=0.076563
		WinTop=0.454167
		Caption="CONNECTION SERVER"
		Hint="LETS PLAYERS JOIN YOU WITHOUT OPEN PORTS"
		TabOrder=3
		OnClick=ButtonClick
	End Object
	btn_Rendezvous=RendezvousButton
}
