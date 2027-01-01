//==============================================================================
// The options of the server browser: favorites, addresses, order and filters.
//==============================================================================
class RevivedSettings_Browser extends RevivedSettings_PageBase;

var() GUILabelButton	btn_Favorite, btn_Add, btn_Join;
var() moTextOption		txt_Order, txt_Game;
var() moCheckbox		chk_HideFull, chk_HideEmpty, chk_OnlyPure;

var transient string	ServerAddress, ServerTitle;	// The one selected in the browser.
var transient int		ServerQueryPort;

var localized string	AddCaption, RemoveCaption, AllGamesText, AddTitle, JoinTitle;

function InitOptions()
{
	local int i;

	pnl_Options.AddItem( btn_Favorite );
	pnl_Options.AddItem( btn_Add );
	pnl_Options.AddItem( btn_Join );
	pnl_Options.AddItem( txt_Order );
	pnl_Options.AddItem( txt_Game );
	pnl_Options.AddItem( chk_HideFull );
	pnl_Options.AddItem( chk_HideEmpty );
	pnl_Options.AddItem( chk_OnlyPure );
	FitRows( pnl_Options );

	txt_Game.AddItem(AllGamesText, "ALL");
	for ( i = 0; i < ArrayCount(CharInfo.GameTypePrefix); i++ )
		txt_Game.AddItem(Caps(CharInfo.GameTypeName[i]), CharInfo.GameTypePrefix[i]);

	Super.InitOptions();
}

final function RevivedConsole GetConsole()
{
	return RevivedConsole(PlayerOwner().Player.Console);
}

final function SetServer( string NewAddress, int NewQueryPort, string NewTitle )
{
	ServerAddress = NewAddress;
	ServerQueryPort = NewQueryPort;
	ServerTitle = NewTitle;
	ShowFavorite();
}

final function ShowFavorite()
{
	if ( ServerAddress != "" && GetConsole().FindFavorite(ServerAddress) != -1 )
		btn_Favorite.Caption = RemoveCaption;
	else
		btn_Favorite.Caption = AddCaption;
}

function ShowSettings()
{
	local string Game;

	Game = GetConsole().GameFilter;
	if ( Game == "" || bRestoreDefaults )
		Game = "ALL";
	ShowFavorite();
	ShowValue(txt_Game, Game);
	if ( bRestoreDefaults )
		ShowValue(txt_Order, class'RevivedBrowser'.const.COLUMN_PING);
	else
		ShowValue(txt_Order, GetConsole().ServerOrder);
	chk_HideFull.SetValue(!bRestoreDefaults && GetConsole().bHideFull, true);
	chk_HideEmpty.SetValue(!bRestoreDefaults && GetConsole().bHideEmpty, true);
	chk_OnlyPure.SetValue(!bRestoreDefaults && GetConsole().bOnlyPure, true);
}

function SaveSettings( optional bool bNoWrite )
{
	local RevivedConsole Settings;

	Settings = GetConsole();
	Settings.GameFilter = txt_Game.GetItem(true);
	if ( Settings.GameFilter == "ALL" )
		Settings.GameFilter = "";
	Settings.ServerOrder = int(txt_Order.GetItem(true));
	Settings.bHideFull = chk_HideFull.IsChecked();
	Settings.bHideEmpty = chk_HideEmpty.IsChecked();
	Settings.bOnlyPure = chk_OnlyPure.IsChecked();
	Settings.ConsoleCommand("savedisplay");

	// Nothing here belongs to the player's profile.
	Super.SaveSettings(true);
}

// Takes effect at once, unlike the options.
final function bool FavoriteClick( GUIComponent Sender )
{
	if ( ServerAddress == "" )
	{
		PlayAction(CS_Error);
		return true;
	}

	if ( GetConsole().FindFavorite(ServerAddress) != -1 )
		GetConsole().RemoveFavorite(ServerAddress);
	else
		GetConsole().AddFavorite(ServerAddress, ServerQueryPort, ServerTitle);
	ShowFavorite();
	return true;
}

function CloseComplete( GUIComponent Sender, EAnimationType Type )
{
	local GUIPage Page;

	Super.CloseComplete(Sender, Type);

	if ( bDirty )
		SaveSettings();
	if ( Selected == btn_Add )
	{
		Page = OpenMenu("UCRevivedPatch.RevivedAddressKeyboard", "", AddTitle);
		if ( Page != None )
			Page.OnClose = AddClosed;
	}
	else if ( Selected == btn_Join )
	{
		Page = OpenMenu("UCRevivedPatch.RevivedAddressKeyboard", "", JoinTitle);
		if ( Page != None )
			Page.OnClose = JoinClosed;
	}
}

final function AddClosed( GUIPage Page, bool bCancelled )
{
	local string Address;

	Address = Page.GetDataString();
	if ( bCancelled || Address == "" )
		return;

	if ( InStr(Address, ":") == -1 )
	{
		if ( class'RevivedPeerLink'.static.IsPeerAddress(Address) )
			Address $= ":7790";
		else
			Address $= ":7777";
	}
	GetConsole().AddFavorite(Address, 0, "");
	GetConsole().ServerList = class'RevivedBrowser'.const.LIST_FAVORITES;
}

final function JoinClosed( GUIPage Page, bool bCancelled )
{
	if ( !bCancelled && Page.GetDataString() != "" )
		PlayerOwner().ConsoleCommand("open" @ Page.GetDataString());
}

event Free()
{
	btn_Favorite = None;
	btn_Add = None;
	btn_Join = None;
	txt_Order = None;
	txt_Game = None;
	chk_HideFull = None;
	chk_HideEmpty = None;
	chk_OnlyPure = None;

	Super.Free();
}

defaultproperties
{
	TitleText="NETWORK"
	SubTitle="SERVER LIST"
	AddCaption="ADD SERVER TO FAVORITES"
	RemoveCaption="REMOVE SERVER FROM FAVORITES"
	AllGamesText="ALL"
	AddTitle="ADD FAVORITE"
	JoinTitle="JOIN GAME"

	Begin Object Class=ItemSelectionPanel Name=MainOptionPanel
		WinWidth=0.640625
		WinHeight=0.501249
		WinLeft=0.071875
		WinTop=0.207709
		ItemSpacing=7
		OnChange=InternalOnChange
	End Object
	pnl_Options=MainOptionPanel

	Begin Object Class=GUILabelButton Name=FavoriteButton
		WinWidth=0.429688
		WinHeight=0.034375
		WinLeft=0.076563
		WinTop=0.454167
		Caption="ADD SERVER TO FAVORITES"
		Hint="THE SERVER THAT IS SELECTED IN THE LIST"
		TabOrder=0
		OnClick=FavoriteClick
	End Object
	btn_Favorite=FavoriteButton

	Begin Object Class=GUILabelButton Name=AddButton
		WinWidth=0.429688
		WinHeight=0.034375
		WinLeft=0.076563
		WinTop=0.454167
		Caption="ADD FAVORITE BY ADDRESS"
		Hint="ENTER THE ADDRESS OF A SERVER"
		TabOrder=1
		OnClick=ButtonClick
	End Object
	btn_Add=AddButton

	Begin Object Class=GUILabelButton Name=JoinButton
		WinWidth=0.429688
		WinHeight=0.034375
		WinLeft=0.076563
		WinTop=0.454167
		Caption="JOIN BY ADDRESS"
		Hint="ENTER THE ADDRESS OF A SERVER"
		TabOrder=2
		OnClick=ButtonClick
	End Object
	btn_Join=JoinButton

	Begin Object Class=moTextOption Name=OrderOption
		WinLeft=49
		WinTop=141
		WinWidth=370
		WinHeight=22
		TabOrder=3
		Caption="SORT BY"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="ORDER OF THE LIST"
		Items(0)=(Item="SERVER",ExtraStrData="0")
		Items(1)=(Item="GAME",ExtraStrData="1")
		Items(2)=(Item="MAP",ExtraStrData="2")
		Items(3)=(Item="PLAYERS",ExtraStrData="3")
		Items(4)=(Item="PING",ExtraStrData="4")
		Index=0
		OnChange=ValueChange
		bPropagateState=false
		CaptionWidth=0.45
	End Object
	txt_Order=OrderOption

	Begin Object Class=moTextOption Name=GameOption
		WinLeft=49
		WinTop=141
		WinWidth=370
		WinHeight=22
		TabOrder=4
		Caption="GAME"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="ONLY SHOW SERVERS WITH THIS GAME"
		Index=0
		OnChange=ValueChange
		bPropagateState=false
		CaptionWidth=0.45
	End Object
	txt_Game=GameOption

	Begin Object Class=moCheckbox Name=HideFullCheckbox
		WinLeft=49
		WinTop=141
		WinWidth=370
		WinHeight=0.045833
		TabOrder=5
		Caption="HIDE FULL SERVERS"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="DO NOT SHOW SERVERS WITHOUT ROOM"
		OnChange=ValueChange
		bPropagateState=false
		CaptionWidth=0.9
		ComponentJustification=TXTA_Center
	End Object
	chk_HideFull=HideFullCheckbox

	Begin Object Class=moCheckbox Name=HideEmptyCheckbox
		WinLeft=49
		WinTop=141
		WinWidth=370
		WinHeight=0.045833
		TabOrder=6
		Caption="HIDE EMPTY SERVERS"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="DO NOT SHOW SERVERS WITHOUT PLAYERS"
		OnChange=ValueChange
		bPropagateState=false
		CaptionWidth=0.9
		ComponentJustification=TXTA_Center
	End Object
	chk_HideEmpty=HideEmptyCheckbox

	Begin Object Class=moCheckbox Name=OnlyPureCheckbox
		WinLeft=49
		WinTop=141
		WinWidth=370
		WinHeight=0.045833
		TabOrder=7
		Caption="PURE SERVERS ONLY"
		LabelStyleName="Sui24pt_C8C8C8FF"
		Hint="DO NOT SHOW SERVERS THAT CHANGE THE GAME"
		OnChange=ValueChange
		bPropagateState=false
		CaptionWidth=0.9
		ComponentJustification=TXTA_Center
	End Object
	chk_OnlyPure=OnlyPureCheckbox
}
