//==============================================================================
// The servers of the internet, the local network or the favorites, with the
// rules and players of the selected one.
//==============================================================================
class RevivedBrowser extends RevivedListPage
	dependson(RevivedServerFinder);

const LIST_INTERNET = 0;
const LIST_LOCAL = 1;
const LIST_FAVORITES = 2;
const NUM_LISTS = 3;

const COLUMN_SERVER = 0;
const COLUMN_GAME = 1;
const COLUMN_MAP = 2;
const COLUMN_PLAYERS = 3;
const COLUMN_PING = 4;
const NUM_COLUMNS = 5;

const DETAIL_SECONDS = 5.0;		// Between the questions for the rules and players.
const DETAIL_ROW = 10.6;
const DETAIL_SCALE = 0.8;

var automated RevivedClickArea	img_Lists;
var() RevivedClickArea		img_Columns;
var() GUIImage				img_Rules, img_Players;
var() GUILabel				lbl_Status, lbl_Count;
var() ControllerButton		btn_Options;

var transient RevivedServerFinder	Finder;
var transient array<int>	Shown;			// Which of the finder's servers each row is.
var transient int			ShownChanges;
var transient bool			bListing;		// The rows change, but not the player's choice.
var transient bool			bReverse;
var transient int			CurrentList;
var transient string		SelectedAddress;
var transient string		ChosenAddress;	// The one the player has selected, to find it again in a new list.
var transient float			DetailsAt;
var transient bool			bToOptions;		// Where to go once the page is closed.
var transient bool			bToPassword;	// The same, before anything else.
var transient bool			bWatching;		// Joins to watch.
var transient string		JoinAddress, JoinMutators, JoinOptions;

var localized string		ListNames[NUM_LISTS], EmptyTexts[NUM_LISTS];
var localized string		ColumnNames[NUM_COLUMNS];
var float					ColumnWidths[NUM_COLUMNS];	// Parts of the row.
var float					ListEnds[NUM_LISTS];		// Where the names of the lists end.

var localized string		JoinText, RefreshText, SpectateText, OptionsText, HelpText;
var localized string		SearchingText, ServersText, PlayersText, NobodyText, MoreText;
var localized string		PasswordText;
var localized string		GameText, MutatorsText, NoMutatorsText, PureText, NoAnswerText, NoMapText;
var localized array<string>	RuleKeys, RuleNames;		// Those without a name are not shown.

function InitComponent( GUIController InController, GUIComponent InOwner )
{
	Super.InitComponent(InController, InOwner);

	lb_List.WinHeight = 0.29;
	img_Background.WinHeight = 0.296;
	pnl_Container.WeightedInsertControl(img_Columns, true);
	pnl_Container.WeightedInsertControl(img_Rules, true);
	pnl_Container.WeightedInsertControl(img_Players, true);
	pnl_Container.WeightedInsertControl(lbl_Status, true);
	pnl_Container.WeightedInsertControl(lbl_Count, true);
	pnl_Container.WeightedInsertControl(btn_Options, true);

	// They take clicks for the list, which keeps the focus.
	img_Columns.FocusInstead = li_List;
	img_Columns.OnClick = ColumnsClick;
	img_Lists.FocusInstead = li_List;
	img_Lists.OnClick = ListsClick;
	img_Lists.OnDraw = DrawLists;
	img_Rules.OnDraw = DrawRules;
	img_Players.OnDraw = DrawPlayers;

	btn_Options.Setup(XC_White);
	btn_Options.SetCaption(OptionsText);
}

event Free()
{
	img_Columns = None;
	img_Rules = None;
	img_Players = None;
	lbl_Status = None;
	lbl_Count = None;
	btn_Options = None;
	if ( Finder != None )
		Finder.Destroy();
	Finder = None;

	Super.Free();
}

final function RevivedConsole GetConsole()
{
	return RevivedConsole(PlayerOwner().Player.Console);
}

function InternalOnOpen()
{
	Super.InternalOnOpen();
	StartList();
}

function InternalOnReopened( GUIPage ClosingMenu, bool bCancelled )
{
	Super.InternalOnReopened(ClosingMenu, bCancelled);
	if ( JoinOptions != "" )
		JoinWithPassword();
	else
		StartList();
}

final function StartList()
{
	CurrentList = Clamp(GetConsole().ServerList, 0, NUM_LISTS - 1);
	UpdateList();
	SetTimer(0.25, true);
}

// =====================================================================================================================
//  The list
// =====================================================================================================================

final function UpdateList()
{
	if ( Finder == None )
		Finder = PlayerOwner().Spawn(class'RevivedServerFinder');
	if ( Finder == None )
		return;

	switch ( CurrentList )
	{
		case LIST_INTERNET:		Finder.FindListed(GetConsole().MasterServers, GetConsole().RendezvousServer);	break;
		case LIST_LOCAL:		Finder.FindLocal();								break;
		case LIST_FAVORITES:	Finder.FindFavorites(GetConsole().Favorites);	break;
	}
	ShowServers();
}

final function ChangeList( int NewList )
{
	if ( NewList < 0 || NewList >= NUM_LISTS || NewList == CurrentList )
		return;

	PlayAction(CS_Modify);
	CurrentList = NewList;
	GetConsole().ServerList = NewList;	// Kept with the next setting.
	ChosenAddress = "";
	UpdateList();
}

final function bool IsShown( int i )
{
	local RevivedConsole Settings;

	if ( CurrentList == LIST_FAVORITES )
		return true;
	if ( Finder.Servers[i].Ping == -1 || Finder.Servers[i].Address == "" )
		return false;

	Settings = GetConsole();
	return !(Settings.bHideFull && Finder.Servers[i].NumPlayers >= Finder.Servers[i].MaxPlayers)
		&& !(Settings.bHideEmpty && Finder.Servers[i].NumPlayers == 0)
		&& !(Settings.bOnlyPure && !Finder.Servers[i].bPure)
		&& (Settings.GameFilter == "" || Settings.GameFilter ~= Finder.Servers[i].GameName);
}

// Whether one server belongs above another.
final function bool IsBefore( int A, int B )
{
	local string TextA, TextB;
	local int ValueA, ValueB;

	switch ( GetConsole().ServerOrder )
	{
		case COLUMN_SERVER:
			TextA = Finder.Servers[A].Title;
			TextB = Finder.Servers[B].Title;
			break;

		case COLUMN_GAME:
			TextA = Finder.Servers[A].GameName;
			TextB = Finder.Servers[B].GameName;
			break;

		case COLUMN_MAP:
			TextA = GetMapTitle(Finder.Servers[A].MapName);
			TextB = GetMapTitle(Finder.Servers[B].MapName);
			break;

		case COLUMN_PLAYERS:
			ValueA = -Finder.Servers[A].NumPlayers;
			ValueB = -Finder.Servers[B].NumPlayers;
			break;

		default:
			ValueA = Finder.Servers[A].Ping;
			ValueB = Finder.Servers[B].Ping;
			// Those that do not answer come last.
			if ( ValueA == -1 )
				ValueA = 100000;
			if ( ValueB == -1 )
				ValueB = 100000;
			if ( Finder.Servers[A].bPeer )
				ValueA = 99999;
			if ( Finder.Servers[B].bPeer )
				ValueB = 99999;
	}

	TextA = Caps(TextA);
	TextB = Caps(TextB);
	if ( TextA != TextB )
		return (TextA < TextB) != bReverse;
	if ( ValueA != ValueB )
		return (ValueA < ValueB) != bReverse;

	return A < B;
}

static final function string GetMapTitle( string MapName )
{
	return Mid(MapName, InStr(MapName, "-") + 1);
}

final function ShowServers()
{
	local int i, j, OldTop, NewIndex;
	local bool bClicked;

	ShownChanges = Finder.Changes;
	Shown.Length = 0;
	for ( i = 0; i < Finder.Servers.Length; i++ )
		if ( IsShown(i) )
		{
			for ( j = 0; j < Shown.Length && IsBefore(Shown[j], i); j++ );
			Shown.Insert(j, 1);
			Shown[j] = i;
		}

	OldTop = li_List.Top;
	bClicked = ClickedItem != -1;
	bListing = true;
	if ( li_List.ItemCount() != Shown.Length )
	{
		li_List.Clear();
		for ( i = 0; i < Shown.Length; i++ )
			li_List.Add("");
	}
	for ( i = 0; i < Shown.Length; i++ )
		if ( ChosenAddress != "" && Finder.Servers[Shown[i]].Address == ChosenAddress )
			NewIndex = i;
	li_List.SetTopItem(OldTop);
	li_List.SetIndex(NewIndex);
	if ( li_List.MyScrollBar != None )
		li_List.MyScrollBar.AlignThumb();
	bListing = false;
	if ( bClicked )
		ClickedItem = li_List.Index;

	SelectionChanged();
}

final function int GetSelected()
{
	if ( Finder != None && li_List.Index >= 0 && li_List.Index < Shown.Length && Shown[li_List.Index] < Finder.Servers.Length )
		return Shown[li_List.Index];

	return -1;
}

function ListChange( GUIComponent Sender )
{
	if ( bListing )
		return;
	SelectionChanged();
	ChosenAddress = SelectedAddress;
}

final function SelectionChanged()
{
	local int i;

	i = GetSelected();
	if ( i == -1 )
	{
		SelectedAddress = "";
		Finder.ClearDetails();
	}
	else
	{
		SelectedAddress = Finder.Servers[i].Address;
		if ( SelectedAddress != Finder.DetailAddress )
			AskDetails();
	}

	if ( i != -1 && Finder.Servers[i].Ping != -1 )
	{
		ftr_ControlPanel.pnl_Button.EnableButton(XC_Y);
		if ( Finder.Servers[i].NumPlayers < Finder.Servers[i].MaxPlayers )
			ftr_ControlPanel.pnl_Button.EnableButton(XC_A);
		else
			ftr_ControlPanel.pnl_Button.DisableButton(XC_A);
	}
	else
	{
		ftr_ControlPanel.pnl_Button.DisableButton(XC_A);
		ftr_ControlPanel.pnl_Button.DisableButton(XC_Y);
	}
	ShowStatus();
}

final function AskDetails()
{
	DetailsAt = Finder.Clock;
	Finder.AskDetails(SelectedAddress);
}

final function ShowStatus()
{
	local int i, Count;

	for ( i = 0; i < Shown.Length; i++ )
		Count += Finder.Servers[Shown[i]].NumPlayers;
	lbl_Count.Caption = ServersText $ ":" @ Shown.Length $ "    " $ PlayersText $ ":" @ Count;

	lbl_Status.bVisible = Shown.Length == 0;
	if ( Finder.IsSearching() || (Finder.bLocal && Finder.Clock < 3) )
		lbl_Status.Caption = SearchingText;
	else
		lbl_Status.Caption = EmptyTexts[CurrentList];
}

event Timer()
{
	if ( Finder == None )
		return;

	if ( ShownChanges != Finder.Changes )
		ShowServers();
	else
		ShowStatus();
	if ( SelectedAddress != "" && Finder.Clock > DetailsAt + DETAIL_SECONDS )
		AskDetails();
}

// =====================================================================================================================
//  Input
// =====================================================================================================================

function bool InternalOnXControllerEvent( GUIComponent Sender, byte Id, eXControllerCodes Code )
{
	if ( !bBlockingAnimation )
		switch ( Code )
		{
			case XC_Left:
			case XC_PadLeft:
			case XC_LeftTrigger:
				ChangeList(CurrentList - 1);
				return true;

			case XC_Right:
			case XC_PadRight:
			case XC_RightTrigger:
				ChangeList(CurrentList + 1);
				return true;
		}

	return Super.InternalOnXControllerEvent(Sender, Id, Code);
}

final function bool ListsClick( GUIComponent Sender )
{
	local int i;

	for ( i = 0; i < NUM_LISTS; i++ )
		if ( Controller.MouseX < ListEnds[i] )
		{
			ChangeList(i);
			break;
		}

	return true;
}

// Another click on the same column turns the order around.
final function bool ColumnsClick( GUIComponent Sender )
{
	local float X, W;
	local int i;

	X = lb_List.ClientBounds[0] + li_List.ItemStyle.BorderOffsets[0];
	W = lb_List.ClientBounds[2] - X;
	for ( i = 0; i < NUM_COLUMNS - 1; i++ )
	{
		X += W * ColumnWidths[i];
		if ( Controller.MouseX < X )
			break;
	}

	bReverse = GetConsole().ServerOrder == i && !bReverse;
	GetConsole().ServerOrder = i;
	PlayAction(CS_Modify);
	ShowServers();
	return true;
}

function bool ValidXControl( byte Code )
{
	return Code == eXControllerCodes.XC_White || Super.ValidXControl(Code);
}

function bool StartClicked()
{
	return AClicked();
}

final function bool CanUse( int i )
{
	if ( i == -1 || Finder.Servers[i].Ping == -1 )
	{
		PlayAction(CS_Error);
		return false;
	}

	if ( !Controller.HasContent(Controller.const.CONTENT_Map, Finder.Servers[i].MapName) )
	{
		ShowMessage(ReplaceSubstr(NoMapText, "%map%", Finder.Servers[i].MapName));
		return false;
	}
	return true;
}

// The pages for the character and weapons follow, as in the original browser.
function bool AClicked()
{
	local int i, Game;

	i = GetSelected();
	if ( i != -1 && Finder.Servers[i].NumPlayers >= Finder.Servers[i].MaxPlayers )
		i = -1;
	if ( !CanUse(i) )
		return true;

	JoinAddress = Finder.Servers[i].Address;
	JoinMutators = Finder.Servers[i].Mutators;
	bWatching = false;
	GameStart.IP = JoinAddress;
	GameStart.Map = Finder.Servers[i].MapName;
	for ( Game = 0; Game < ArrayCount(CharInfo.GameTypePrefix); Game++ )
		if ( CharInfo.GameTypePrefix[Game] ~= Finder.Servers[i].GameName )
			Controller.LastSelectedGameIdx = Game;
	GameStart.SetURLKeyValue(0, "ServerAllowsHandicaps", Finder.Servers[i].bHandicap);
	GameStart.SetURLKeyValue(0, "AllowHandicap", int(Finder.Servers[i].bHandicap));

	bToOptions = false;
	bToPassword = Finder.Servers[i].bPassword;
	BeginCloseAnimation();
	return true;
}

function bool XClicked()
{
	PlayAction(CS_Accept);
	UpdateList();
	return true;
}

// Not among the player's options, which would make the next match one to watch as well.
function bool YClicked()
{
	local int i;

	i = GetSelected();
	if ( !CanUse(i) )
		return true;

	JoinAddress = Finder.Servers[i].Address;
	if ( Finder.Servers[i].bPassword )
	{
		bWatching = true;
		bToOptions = false;
		bToPassword = true;
		BeginCloseAnimation();
	}
	else
		Watch("");
	return true;
}

final function Watch( string Options )
{
	local PlayerController PC;
	local string PlayerName;

	PC = PlayerOwner();
	if ( PC.GetURLOption("Name", PlayerName) && PlayerName != "" )
		PlayerName = "?Name=" $ PlayerName;
	PC.ClientTravel(JoinAddress $ Options $ PlayerName $ "?SpectatorOnly=true", TRAVEL_Absolute, false);
}

final function PasswordClosed( GUIPage Page, bool bCancelled )
{
	if ( !bCancelled && Page.GetDataString() != "" )
		JoinOptions = "?Password=" $ Page.GetDataString();
}

// The keyboard has to be gone before another page can open.
final function JoinWithPassword()
{
	local string Options;

	Options = JoinOptions;
	JoinOptions = "";
	if ( bWatching )
		Watch(Options);
	else
	{
		GameStart.IP = JoinAddress $ Options;
		Controller.OpenMenu("UCMenu.UC2Arena_Character", JoinMutators);
	}
}

function bool WhiteClicked()
{
	PlayAction(CS_Accept);
	bToOptions = true;
	bToPassword = false;
	BeginCloseAnimation();
	return true;
}

function CloseComplete( GUIComponent Sender, EAnimationType Type )
{
	local RevivedSettings_Browser Page;
	local GUIPage Keyboard;
	local string Title;
	local int i, QueryPort;

	Super.CloseComplete(Sender, Type);

	i = GetSelected();
	if ( i != -1 )
	{
		Title = Finder.Servers[i].Title;
		QueryPort = Finder.Servers[i].Query.Port;
	}
	KillTimer();
	Finder.StopSearch();

	if ( bToPassword )
	{
		Keyboard = OpenMenu("UCRevivedPatch.RevivedPasswordKeyboard", "", PasswordText);
		if ( Keyboard != None )
			Keyboard.OnClose = PasswordClosed;
		return;
	}

	if ( !bToOptions )
	{
		Controller.OpenMenu("UCMenu.UC2Arena_Character", JoinMutators);
		return;
	}

	Page = RevivedSettings_Browser(OpenMenu("UCRevivedPatch.RevivedSettings_Browser"));
	if ( Page != None )
		Page.SetServer(SelectedAddress, QueryPort, Title);
}

function InitButtonIcons()
{
	ftr_ControlPanel.AddStandardButton(XC_A, JoinText);
	ftr_ControlPanel.AddButton(XC_X, RefreshText, 0.200000, 0);
	ftr_ControlPanel.AddButton(XC_Y, SpectateText, 0.400000, 0);
	ftr_ControlPanel.AddButton(XC_Black, HelpText, 0.620000, 0);
	ftr_ControlPanel.AddStandardButton(XC_B, Caps(class'Localizer'.default.sBack));
}

// =====================================================================================================================
//  Drawing
// =====================================================================================================================

final function bool DrawLists( Canvas C )
{
	local float X, Y, W, H, TextW;
	local int i;

	Y = img_Lists.ActualTop();
	W = img_Lists.ActualWidth() / NUM_LISTS;
	H = img_Lists.ActualHeight();
	C.Style = 5;
	C.Font = lb_List.Style.Fonts[0].GetFont(Controller.ResX);
	for ( i = 0; i < NUM_LISTS; i++ )
	{
		X = img_Lists.ActualLeft() + W * i;
		ListEnds[i] = X + W;
		C.SetDrawColor(0, 0, 0, 110);
		if ( i == CurrentList )
			C.SetDrawColor(255, 255, 255, 255);
		C.SetPos(X + 1, Y);
		C.DrawTileStretched(Texture'T_UI_2.UI_Main_Box06', W - 2, H);
		C.SetDrawColor(150, 150, 150, 255);
		if ( i == CurrentList )
			C.SetDrawColor(255, 255, 255, 255);
		C.StrLen(ListNames[i], TextW, H);
		H = img_Lists.ActualHeight();
		C.SetPos(X + (W - TextW) * 0.5, Y + 3);
		C.DrawText(ListNames[i]);
	}

	return true;
}

function DrawHeaderColumns( Canvas C, float X, float Y, float W, float H )
{
	local eMenuState HeaderState;
	local int i;

	for ( i = 0; i < NUM_COLUMNS; i++ )
	{
		HeaderState = MSAT_Blurry;
		if ( i == GetConsole().ServerOrder )
			HeaderState = MSAT_Focused;
		DrawColumn(C, lb_List.Style, HeaderState, X, Y, W * ColumnWidths[i], H, ColumnNames[i]);
	}
}

function DrawColumns( Canvas C, int Item, eMenuState ItemState, float X, float Y, float W, float H )
{
	local string Texts[NUM_COLUMNS];
	local int i;

	if ( Item >= Shown.Length || Shown[Item] >= Finder.Servers.Length )
		return;
	i = Shown[Item];

	Texts[COLUMN_SERVER] = Finder.Servers[i].Title;
	Texts[COLUMN_PING] = "-";
	if ( Finder.Servers[i].Ping != -1 )
	{
		Texts[COLUMN_GAME] = Finder.Servers[i].GameName;
		Texts[COLUMN_MAP] = GetMapTitle(Finder.Servers[i].MapName);
		Texts[COLUMN_PLAYERS] = Finder.Servers[i].NumPlayers $ "/" $ Finder.Servers[i].MaxPlayers;
		if ( !Finder.Servers[i].bPeer )
			Texts[COLUMN_PING] = string(Finder.Servers[i].Ping);
	}

	C.Font = li_List.ItemStyle.Fonts[0].GetFont(Controller.ResX);
	for ( i = 0; i < NUM_COLUMNS; i++ )
		DrawColumn(C, li_List.ItemStyle, ItemState, X, Y, W * ColumnWidths[i], H, Shorten(C, Texts[i], W * ColumnWidths[i] - 6));
}

static final function string Shorten( Canvas C, string Text, float Width, optional float Scale )
{
	local float XL, YL;

	if ( Scale == 0 )
		Scale = 1;
	C.StrLen(Text, XL, YL);
	if ( XL * Scale <= Width )
		return Text;

	while ( Text != "" && XL * Scale > Width )
	{
		Text = Left(Text, Len(Text) - 1);
		C.StrLen(Text $ "...", XL, YL);
	}
	return Text $ "...";
}

final function bool DrawBox( Canvas C, GUIImage Box, out float X, out float Y, out float W, out float H )
{
	X = Box.ActualLeft();
	Y = Box.ActualTop();
	W = Box.ActualWidth();
	H = Box.ActualHeight();
	C.Style = 5;
	C.SetDrawColor(0, 0, 0, pnl_Container.ComponentColor.A);
	C.SetPos(X, Y);
	C.DrawTileStretched(Box.Image, W, H);
	X += 9;
	Y += 6;
	W -= 18;
	H -= 12;
	C.Font = Font'T_Fonts2.SuiGeneris_12pt';
	C.SetDrawColor(255, 255, 255, 255);

	return GetSelected() != -1;
}

final function DrawDetail( Canvas C, float X, float Y, float Width, string Text )
{
	C.SetPos(X, Y);
	C.DrawText(Shorten(C, Text, Width, DETAIL_SCALE), false, DETAIL_SCALE, DETAIL_SCALE);
}

static final function string GetYesNo( bool bValue )
{
	if ( bValue )
		return Caps(class'Localizer'.default.sYes);

	return Caps(class'Localizer'.default.sNo);
}

final function string GetRule( string Key )
{
	local int i;

	if ( Finder.DetailAddress == SelectedAddress )
		for ( i = 0; i < Finder.Rules.Length; i++ )
			if ( Finder.Rules[i].Key ~= Key )
			{
				if ( Finder.Rules[i].Value ~= "true" || Finder.Rules[i].Value ~= "false" )
					return GetYesNo(Finder.Rules[i].Value ~= "true");
				if ( Key == "servermode" )
					return GetYesNo(Finder.Rules[i].Value ~= "dedicated");
				return Caps(Finder.Rules[i].Value);
			}

	return "";
}

// The game above and the mutators below take the whole width, the others are in two columns.
final function bool DrawRules( Canvas C )
{
	local string Text;
	local float X, Y, W, H;
	local int i, Count, Selected, Rows;

	if ( !DrawBox(C, img_Rules, X, Y, W, H) )
		return true;
	Selected = GetSelected();
	if ( Finder.Servers[Selected].Ping == -1 )
	{
		DrawDetail(C, X, Y, W, NoAnswerText);
		return true;
	}

	Text = Finder.Servers[Selected].GameName;
	for ( i = 0; i < ArrayCount(CharInfo.GameTypePrefix); i++ )
		if ( CharInfo.GameTypePrefix[i] ~= Text )
			Text = CharInfo.GameTypeName[i];
	DrawDetail(C, X, Y, W, GameText $ ":" @ Caps(Text));

	Rows = int(H / DETAIL_ROW) - 2;
	DrawDetail(C, X, Y + DETAIL_ROW, W * 0.5 - 4, PureText $ ":" @ GetYesNo(Finder.Servers[Selected].bPure));
	Count = 1;
	if ( Finder.Servers[Selected].bPassword )
	{
		DrawDetail(C, X, Y + DETAIL_ROW * 2, W * 0.5 - 4, PasswordText $ ":" @ GetYesNo(true));
		Count++;
	}
	for ( i = 0; i < RuleKeys.Length && Count < Rows * 2; i++ )
	{
		Text = GetRule(RuleKeys[i]);
		if ( Text != "" )
		{
			DrawDetail(C, X + W * 0.5 * (Count / Rows), Y + DETAIL_ROW * (1 + Count % Rows), W * 0.5 - 4, RuleNames[i] $ ":" @ Text);
			Count++;
		}
	}

	Text = ReplaceSubstr(Finder.Servers[Selected].Mutators, " ", ", ");
	if ( Text == "" )
		Text = NoMutatorsText;
	DrawDetail(C, X, Y + DETAIL_ROW * (Rows + 1), W, MutatorsText $ ":" @ Text);
	return true;
}

final function bool DrawPlayers( Canvas C )
{
	local float X, Y, W, H, XL, YL;
	local int i, Rows;

	if ( !DrawBox(C, img_Players, X, Y, W, H) || Finder.DetailAddress != SelectedAddress )
		return true;

	if ( Finder.Players.Length == 0 )
	{
		// A rendezvous server only knows how many there are.
		if ( Finder.Servers[GetSelected()].NumPlayers > 0 )
			return true;
		C.SetDrawColor(150, 150, 150, 255);
		DrawDetail(C, X, Y, W, NobodyText);
		return true;
	}

	Rows = int(H / DETAIL_ROW);
	for ( i = 0; i < Finder.Players.Length; i++ )
	{
		if ( i == Rows - 1 && Finder.Players.Length > Rows )
		{
			DrawDetail(C, X, Y + DETAIL_ROW * i, W, ReplaceSubstr(MoreText, "%n%", string(Finder.Players.Length - i)));
			break;
		}
		DrawDetail(C, X, Y + DETAIL_ROW * i, W * 0.72, Finder.Players[i].Title);
		C.StrLen(string(Finder.Players[i].Score), XL, YL);
		DrawDetail(C, X + W - XL * DETAIL_SCALE, Y + DETAIL_ROW * i, W, string(Finder.Players[i].Score));
	}
	return true;
}

defaultproperties
{
	TitleText="NETWORK"
	SubTitle="JOIN GAME"
	ListHint="CHOOSE A SERVER TO JOIN"
	bRequiresNetwork=true
	ExtendedHint="This menu lists the servers that master servers on the internet know, those on the local network and your favorites. Switch between the lists with left and right.||The rules and players of the selected server are shown below the list.||Press A to choose a character and join, or Y to only watch the match.||The options have filters, the order of the list and your favorites. You can also enter the address of a server there."

	ListNames(0)="INTERNET"
	ListNames(1)="LOCAL"
	ListNames(2)="FAVORITES"
	EmptyTexts(0)="NO SERVERS FOUND"
	EmptyTexts(1)="NO SERVERS FOUND ON THE LOCAL NETWORK"
	EmptyTexts(2)="NO FAVORITES YET"
	ColumnNames(0)="SERVER"
	ColumnNames(1)="GAME"
	ColumnNames(2)="MAP"
	ColumnNames(3)="PLAYERS"
	ColumnNames(4)="PING"
	ColumnWidths(0)=0.36
	ColumnWidths(1)=0.11
	ColumnWidths(2)=0.24
	ColumnWidths(3)=0.18
	ColumnWidths(4)=0.11

	JoinText="JOIN"
	RefreshText="REFRESH"
	SpectateText="SPECTATE"
	OptionsText="OPTIONS"
	HelpText="HELP"
	SearchingText="... SEARCHING ..."
	ServersText="SERVERS"
	PlayersText="PLAYERS"
	NobodyText="NO PLAYERS"
	MoreText="AND %n% MORE"
	GameText="GAME"
	MutatorsText="MUTATORS"
	NoMutatorsText="NONE"
	PureText="PURE"
	PasswordText="PASSWORD"
	NoAnswerText="THE SERVER DOES NOT ANSWER"
	NoMapText="This server plays %map%, a map you do not have."

	RuleKeys(0)="goalscore"
	RuleKeys(1)="timelimit"
	RuleKeys(2)="servermode"
	RuleKeys(3)="minplayers"
	RuleKeys(4)="weaponstay"
	RuleKeys(5)="balanceteams"
	RuleKeys(6)="gamespeed"
	RuleKeys(7)="adminname"
	RuleNames(0)="SCORE LIMIT"
	RuleNames(1)="TIME LIMIT"
	RuleNames(2)="DEDICATED"
	RuleNames(3)="MIN PLAYERS"
	RuleNames(4)="WEAPONS STAY"
	RuleNames(5)="EVEN TEAMS"
	RuleNames(6)="GAME SPEED"
	RuleNames(7)="ADMIN"

	Begin Object Class=RevivedClickArea Name=ColumnsImage
		WinWidth=556
		WinHeight=28
		WinLeft=0
		WinTop=0
		BoundingType=SCALE_All
		bConvertBoundX=false
		bConvertBoundY=false
	End Object
	img_Columns=ColumnsImage

	Begin Object Class=RevivedClickArea Name=ListsImage
		WinWidth=330
		WinHeight=20
		WinLeft=268
		WinTop=76
		BoundingType=SCALE_All
		bConvertBoundX=false
		bConvertBoundY=false
	End Object
	img_Lists=ListsImage

	Begin Object Class=GUIImage Name=RulesImage
		WinWidth=340
		WinHeight=76
		WinLeft=0
		WinTop=171
		BoundingType=SCALE_All
		bConvertBoundX=false
		bConvertBoundY=false
		Image=Material'T_UI_2.UI_Main_Box08'
		ImageStyle=ISTY_Stretched
		RenderWeight=0.2
	End Object
	img_Rules=RulesImage

	Begin Object Class=GUIImage Name=PlayersImage
		WinWidth=212
		WinHeight=76
		WinLeft=344
		WinTop=171
		BoundingType=SCALE_All
		bConvertBoundX=false
		bConvertBoundY=false
		Image=Material'T_UI_2.UI_Main_Box08'
		ImageStyle=ISTY_Stretched
		RenderWeight=0.2
	End Object
	img_Players=PlayersImage

	Begin Object Class=GUILabel Name=StatusLabel
		WinWidth=556
		WinHeight=30
		WinLeft=0
		WinTop=82
		BoundingType=SCALE_All
		bConvertBoundX=false
		bConvertBoundY=false
		bAutoSizeHorz=false
		bAutoSizeVert=false
		TextAlign=TXTA_Center
		StyleName="Sui20pt_C8C8C87F"
		RenderWeight=0.6
		bVisible=false
	End Object
	lbl_Status=StatusLabel

	Begin Object Class=GUILabel Name=CountLabel
		WinWidth=300
		WinHeight=16
		WinLeft=9
		WinTop=254
		BoundingType=SCALE_All
		bConvertBoundX=false
		bConvertBoundY=false
		StyleName="Sui12pt_C8C8C8FF"
	End Object
	lbl_Count=CountLabel

	Begin Object Class=ControllerButton Name=OptionsButton
		WinWidth=0.221328
		WinHeight=0.051354
		WinLeft=440
		WinTop=248
		BoundingType=SCALE_All
		bConvertBoundX=false
		bConvertBoundY=false
		CaptionOffsetY=-17
	End Object
	btn_Options=OptionsButton
}
