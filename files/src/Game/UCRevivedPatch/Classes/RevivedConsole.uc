//==============================================================================
// The console with a chat line: writes messages to all players or to the team,
// shows the ones before them and draws those on the HUD in the chosen size.
//==============================================================================
class RevivedConsole extends Console
	config;

struct ChatLine
{
	var string	Text;
	var color	TextColor;
	var bool	bColored;	// The HUD has told the color.
};

// A server to find again, even while it does not answer.
struct FavoriteServer
{
	var string	Address;	// host:port, as for joining it.
	var int		QueryPort;	// 0 for the usual one.
	var string	Title;
};

const MAX_HISTORY = 64;
const MAX_LENGTH = 128;
const NUM_SIZES = 4;
const OFF_SCREEN = 10.0;	// For the HUD, which must not draw the messages as well.

// The part of the screen for the chat, which is 640x480 wherever the console draws.
const CHAT_LEFT = 54;
const CHAT_WIDTH = 532;
const CHAT_BOTTOM = 404;
const CHAT_HEIGHT = 128;

var class<RevivedAnnouncement>	Announcements;	// Loads it for the native HUD.
var globalconfig int	ChatSize;		// 0 to NUM_SIZES - 1.
var globalconfig int	ChatMessages;	// How many the HUD shows, up to 8.

var globalconfig string	LastProfile;	// Of the first player, to use it again after a restart.
var globalconfig array<string>	StartedTournaments;	// Without a win so far, but the difficulty is chosen.

// The list of servers. Matches started here are only told to the master servers if the player wants that.
var globalconfig bool			bAdvertiseServers;
var globalconfig array<string>	MasterServers;	// host[:port of the list[:port for servers]]
var globalconfig string			RendezvousServer;	// host[:port]. Brings players together who cannot reach each other. Empty for none.
var globalconfig array<FavoriteServer>	Favorites;
var globalconfig bool			bHideFull, bHideEmpty, bOnlyPure;
var globalconfig string			GameFilter;		// Such as CTF. Empty for all.
var globalconfig int			ServerOrder;	// The column to sort by, see RevivedBrowser.
var globalconfig int			ServerList;		// The list that was open last.

var transient bool		bAskedForProfile;	// The main menu has offered to create the first one.

var string				FontNames[NUM_SIZES];
var float				FontScales[NUM_SIZES];
var transient Font		Fonts[NUM_SIZES];

var transient array<ChatLine>	ChatHistory;
var transient int		Scrolled;		// Lines below the ones shown.
var transient bool		bChat, bTeamChat;	// Whether the text is a message and for whom.
var transient bool		bTeamGame;
var transient float		CursorTime;

var localized string	SayText, TeamText, SendText, CancelText, SwitchToTeamText, SwitchToAllText;
var color				SayColor, TeamColor, PlainColor, HintColor;

final function int GetChatSize()
{
	return Clamp(ChatSize, 0, NUM_SIZES - 1);
}

final function int GetChatMessages()
{
	return Clamp(ChatMessages, 1, 8);
}

final function SetChatOptions( int NewSize, int NewMessages )
{
	ChatSize = NewSize;
	ChatMessages = NewMessages;
	ConsoleCommand("savedisplay");
}

// The defaults are what a server reads, which may have no console.
final function SetOnlineOptions( bool bAdvertise, array<string> Masters )
{
	bAdvertiseServers = bAdvertise;
	default.bAdvertiseServers = bAdvertise;
	MasterServers = Masters;
	default.MasterServers = Masters;
	ConsoleCommand("savedisplay");
}

final function SetRendezvousServer( string Address )
{
	RendezvousServer = Address;
	default.RendezvousServer = Address;
	ConsoleCommand("savedisplay");
}

final function int FindFavorite( string Address )
{
	local int i;

	for ( i = 0; i < Favorites.Length; i++ )
		if ( Favorites[i].Address ~= Address )
			return i;

	return -1;
}

final function AddFavorite( string Address, int QueryPort, string Title )
{
	local int i;

	i = FindFavorite(Address);
	if ( i == -1 )
	{
		i = Favorites.Length;
		Favorites.Length = i + 1;
	}
	Favorites[i].Address = Address;
	Favorites[i].QueryPort = QueryPort;
	Favorites[i].Title = Title;
	ConsoleCommand("savedisplay");
}

final function RemoveFavorite( string Address )
{
	local int i;

	i = FindFavorite(Address);
	if ( i != -1 )
	{
		Favorites.Remove(i, 1);
		ConsoleCommand("savedisplay");
	}
}

final function RememberProfile( PlayerProfile Profile )
{
	if ( Profile == None || Profile.IsTransient() || Profile.GetDisplayName() == LastProfile )
		return;

	LastProfile = Profile.GetDisplayName();
	ConsoleCommand("savedisplay");
}

final function bool IsTournamentStarted( string Tournament )
{
	local int i;

	for ( i = 0; i < StartedTournaments.Length; i++ )
		if ( StartedTournaments[i] ~= Tournament )
			return true;

	return false;
}

final function RememberTournament( string Tournament )
{
	StartedTournaments[StartedTournaments.Length] = Tournament;
	ConsoleCommand("savedisplay");
}

function NotifyLevelChange()
{
	if ( bTyping )
		GotoState('');
	Super.NotifyLevelChange();
}

function Tick( float DeltaTime )
{
	CursorTime += DeltaTime;
}

// A server only tells a client that it came to watch, and leaves it waiting for a match of its own.
final function FollowSpectating( PlayerController PC )
{
	if ( PC != None && PC.Level.NetMode == NM_Client && PC.PlayerReplicationInfo != None
		&& PC.PlayerReplicationInfo.bOnlySpectator && PC.IsInState('PlayerWaiting') )
		PC.GotoState('Spectating');
}

// Everything the player is told comes through here, whatever shows it.
event Message( coerce string Msg, float MsgLife )
{
	// The console repeats a command before it runs it.
	if ( Msg == "" || (bTyping && Msg == TypedStr) )
		return;

	if ( ChatHistory.Length == MAX_HISTORY )
		ChatHistory.Remove(0, 1);
	ChatHistory.Length = ChatHistory.Length + 1;
	ChatHistory[ChatHistory.Length - 1].Text = Msg;
	ChatHistory[ChatHistory.Length - 1].TextColor = PlainColor;
}

// The HUD knows the team of a player and where a member of the own team is.
final function ReadColors( HUD H )
{
	local string Tail;
	local int i, j;

	for ( i = ChatHistory.Length - 1; i >= 0 && !ChatHistory[i].bColored; i-- )
	{
		ChatHistory[i].bColored = true;
		Tail = Mid(ChatHistory[i].Text, Max(InStr(ChatHistory[i].Text, ": "), 0));
		for ( j = ArrayCount(H.TextMessages) - 1; j >= 0; j-- )
			if ( H.TextMessages[j].Text != "" && Right(H.TextMessages[j].Text, Len(Tail)) == Tail )
			{
				ChatHistory[i].Text = H.TextMessages[j].Text;
				ChatHistory[i].TextColor = H.TextMessages[j].TextColor;
				break;
			}
	}
}

// =====================================================================================================================
//  Drawing
// =====================================================================================================================

final function float SetChatFont( Canvas C, int Size )
{
	if ( Fonts[Size] == None )
		Fonts[Size] = Font(DynamicLoadObject(FontNames[Size], class'Font'));
	C.Font = Fonts[Size];

	return FontScales[Size];
}

// Draws a message above Y, which it moves up, unless it would begin above Top.
final function bool DrawAbove( Canvas C, string Text, float Scale, float X, float Width, float Top, out float Y, bool bRight, optional int SkipLines )
{
	local array<string> Lines;
	local float XL, YL, Left;
	local int i;

	C.WrapStringToArray(Text, Lines, Width, Scale, Chr(10));
	C.TextSize("A", XL, YL, Scale, Scale);

	Left = X;
	if ( bRight )
	{
		Left = X + Width;
		for ( i = 0; i < Lines.Length; i++ )
		{
			C.TextSize(Lines[i], XL, YL, Scale, Scale);
			Left = FMin(Left, X + Width - XL);
		}
	}

	for ( i = Lines.Length - 1 - SkipLines; i >= 0; i-- )
	{
		if ( Y - YL < Top )
			return false;
		Y -= YL;
		C.SetPos(Left, Y);
		C.DrawText(Lines[i], false, Scale, Scale);
	}

	return true;
}

// The messages of the HUD, where the game has always shown them.
final function DrawMessages( Canvas C, HUD H )
{
	local float Scale, X, Y, Width;
	local int i;

	Scale = SetChatFont(C, GetChatSize());
	Width = C.SizeX * H.ConsoleMessageXL;
	X = C.SizeX * (H.ConsoleMessagePosX * H.HudCanvasScale + (1.0 - H.HudCanvasScale) * 0.5) - Width;
	Y = C.SizeY * (H.default.ConsoleMessagePosY * H.HudCanvasScale + (1.0 - H.HudCanvasScale) * 0.5) - 16;

	C.Style = 5;
	for ( i = Min(H.ConsoleMessageCount, ArrayCount(H.TextMessages)) - 1; i >= 0; i-- )
		if ( H.TextMessages[i].Text != "" )
		{
			C.DrawColor = H.TextMessages[i].TextColor;
			DrawAbove(C, H.TextMessages[i].Text, Scale, X, Width, 0, Y, true);
		}
}

final function bool ShowsMessages( HUD H )
{
	local BaseGUIController GUI;

	if ( H.bHideHUD || H.bShowDebugInfo || (H.GetShowScores() && H.Scoreboard != None && !H.Scoreboard.bDisplayMessages) )
		return false;

	GUI = H.PlayerOwner.Player.GUIController;
	return GUI == None || !GUI.bActive;
}

function PostRender( Canvas C )
{
	local PlayerController PC;

	PC = C.Viewport.Actor;
	FollowSpectating(PC);
	if ( UCPlayerController(PC) != None && PC.PlayerInput != None && PC.PlayerInput.Class == class'UCPlayerInput' )
		class'RevivedPlayerInput'.static.Install(UCPlayerController(PC));
	if ( PC == None || PC.myHUD == None )
		return;

	ReadColors(PC.myHUD);
	bTeamGame = PC.GameReplicationInfo != None && PC.GameReplicationInfo.bTeamGame;

	// The small views of a split screen keep the original messages.
	if ( PC.myHUD.IsSplitScreen() )
	{
		PC.myHUD.ConsoleMessagePosY = PC.myHUD.default.ConsoleMessagePosY;
		return;
	}

	PC.myHUD.ConsoleMessagePosY = OFF_SCREEN;
	PC.myHUD.ConsoleMessageCount = GetChatMessages();
	if ( bChat )
		DrawChat(C);
	else if ( ShowsMessages(PC.myHUD) )
		DrawMessages(C, PC.myHUD);
}

final function DrawChat( Canvas C )
{
	local string Prompt, Text;
	local float Scale, X, Y, XL, YL, Height, Width;
	local int i, First;

	C.Style = 5;
	Scale = SetChatFont(C, GetChatSize());
	C.TextSize("A", XL, Height, Scale, Scale);

	if ( ChatHistory.Length > 0 )
	{
		C.SetDrawColor(0, 0, 0, 160);
		C.SetPos(CHAT_LEFT, CHAT_BOTTOM - CHAT_HEIGHT - 12);
		C.DrawTile(Texture'T_UI_2.UI_Main_WhiteBlock', CHAT_WIDTH, CHAT_HEIGHT + 10, 0, 0, 4, 4);
		C.SetDrawColor(255, 255, 255, 220);
		C.SetPos(CHAT_LEFT, CHAT_BOTTOM - CHAT_HEIGHT - 12);
		C.DrawTileStretched(Texture'T_UI_2.UI_Main_Box06', CHAT_WIDTH, CHAT_HEIGHT + 10);

		Scrolled = Clamp(Scrolled, 0, ChatHistory.Length - 1);
		Y = CHAT_BOTTOM - 7;
		for ( i = ChatHistory.Length - 1 - Scrolled; i >= 0; i-- )
		{
			C.DrawColor = ChatHistory[i].TextColor;
			if ( !DrawAbove(C, ChatHistory[i].Text, Scale, CHAT_LEFT + 10, CHAT_WIDTH - 20, CHAT_BOTTOM - CHAT_HEIGHT - 7, Y, false) )
				break;
		}
	}

	C.SetDrawColor(255, 255, 255, 255);
	C.SetPos(CHAT_LEFT, CHAT_BOTTOM);
	C.DrawTileStretched(Texture'T_UI_2.UI_Main_Box03', CHAT_WIDTH, Height + 10);

	Prompt = SayText;
	C.DrawColor = SayColor;
	if ( bTeamChat )
	{
		Prompt = TeamText;
		C.DrawColor = TeamColor;
	}
	X = CHAT_LEFT + 10;
	Y = CHAT_BOTTOM + 5;
	C.SetPos(X, Y);
	C.DrawText(Prompt, false, Scale, Scale);
	C.TextSize(Prompt, XL, YL, Scale, Scale);
	X += XL + 10;

	// The part of a long text around the cursor.
	Width = CHAT_LEFT + CHAT_WIDTH - 12 - X;
	C.TextSize(Left(TypedStr, TypedStrPos), XL, YL, Scale, Scale);
	while ( XL > Width && First < TypedStrPos )
	{
		First++;
		C.TextSize(Mid(TypedStr, First, TypedStrPos - First), XL, YL, Scale, Scale);
	}
	if ( CursorTime % 1.0 < 0.6 )
	{
		C.SetPos(X + XL, Y);
		C.DrawTile(Texture'T_UI_2.UI_Main_WhiteBlock', 1.5, Height, 0, 0, 4, 4);
	}
	Text = Mid(TypedStr, First);
	C.TextSize(Text, XL, YL, Scale, Scale);
	while ( XL > Width && Text != "" )
	{
		Text = Left(Text, Len(Text) - 1);
		C.TextSize(Text, XL, YL, Scale, Scale);
	}
	C.DrawColor = PlainColor;
	C.SetPos(X, Y);
	C.DrawText(Text, false, Scale, Scale);

	Text = SendText;
	if ( bTeamGame && bTeamChat )
		Text = Text $ "      " $ SwitchToAllText;
	else if ( bTeamGame )
		Text = Text $ "      " $ SwitchToTeamText;
	Text = Text $ "      " $ CancelText;
	C.DrawColor = HintColor;
	Y += Height + 10;
	Scale = SetChatFont(C, 0);
	C.SetPos(CHAT_LEFT + 10, Y);
	C.DrawText(Text, false, Scale, Scale);
}

// An example for the settings.
final function DrawSample( Canvas C, int Size, int Count, array<string> Texts, float X, float Y, float Width, float Height )
{
	local float Scale, Bottom;
	local int i;

	Scale = SetChatFont(C, Size);
	C.Style = 5;
	C.DrawColor = SayColor;
	Bottom = Y + Height;
	for ( i = Count - 1; i >= 0; i-- )
		if ( !DrawAbove(C, Texts[i % Texts.Length], Scale, X, Width, Y, Bottom, true) )
			break;
}

// =====================================================================================================================
//  Typing
// =====================================================================================================================

// The engine asks this for a letter that the language of the game does not have. Len and the like count it as one.
function bool TypeForeignLetter( string Letter )
{
	return false;
}

final function AddLetter( string Letter )
{
	if ( bIgnoreKeys || Letter == "" || Len(TypedStr) >= MAX_LENGTH )
		return;

	TypedStr = Left(TypedStr, TypedStrPos) $ Letter $ Mid(TypedStr, TypedStrPos);
	TypedStrPos += Len(Letter);
	CursorTime = 0;
}

state Typing
{
	function BeginState()
	{
		Super.BeginState();

		// How Talk and TeamTalk leave the text.
		bTeamChat = TypedStr ~= "TeamSay " && bTeamGame;
		bChat = TypedStr ~= "Say " || TypedStr ~= "TeamSay ";
		if ( bChat )
		{
			TypedStr = "";
			TypedStrPos = 0;
			Scrolled = 0;
			CursorTime = 0;
		}
	}

	function EndState()
	{
		Super.EndState();
		if ( bChat )
		{
			TypedStr = "";
			TypedStrPos = 0;
		}
		bChat = false;
		bVisible = true;
	}

	function bool KeyType( EInputKey Key, optional string Unicode )
	{
		// Ctrl+C and Ctrl+X.
		if ( Key == 3 || Key == 24 )
		{
			if ( TypedStr != "" )
				ConsoleCommand("CopyText " $ TypedStr);
			if ( Key == 24 )
			{
				TypedStr = "";
				TypedStrPos = 0;
				CursorTime = 0;
			}
			return true;
		}

		if ( !bChat )
			return Super.KeyType(Key, Unicode);

		AddLetter(Unicode);
		return true;
	}

	function bool TypeForeignLetter( string Letter )
	{
		if ( bChat )
			AddLetter(Letter);
		return bChat;
	}

	function bool KeyEvent( EInputKey Key, EInputAction Action, float Delta )
	{
		local string Text;

		if ( !bChat )
			return Super.KeyEvent(Key, Action, Delta);

		// The game must not see that one of these went up without having seen it go down.
		if ( Action == IST_Release && !bIgnoreKeys && (Key == IK_Enter || Key == IK_Escape) )
		{
			if ( Key == IK_Enter && TypedStr != "" )
			{
				Text = "Say " $ TypedStr;
				if ( bTeamChat )
					Text = "Team" $ Text;
			}
			GotoState('');
			if ( Text != "" )
				ConsoleCommand(Text);
			return true;
		}
		if ( Action != IST_Press )
			return false;

		bIgnoreKeys = false;
		CursorTime = 0;
		switch ( Key )
		{
			case IK_Enter:
			case IK_Escape:
				break;

			case IK_Tab:
				bTeamChat = bTeamGame && !bTeamChat;
				break;

			case IK_Up:
			case IK_PageUp:
			case IK_MouseWheelUp:
				Scrolled++;
				break;

			case IK_Down:
			case IK_PageDown:
			case IK_MouseWheelDown:
				Scrolled = Max(Scrolled - 1, 0);
				break;

			case IK_Left:
			case IK_Right:
			case IK_Home:
			case IK_End:
			case IK_Backspace:
			case IK_Delete:
				return Super.KeyEvent(Key, Action, Delta);
		}
		return true;
	}

	function PostRender( Canvas C )
	{
		Global.PostRender(C);
		if ( !bChat )
			Super.PostRender(C);
	}
}

defaultproperties
{
	Announcements=class'RevivedAnnouncement'
	bVisible=True

	ChatSize=1
	ChatMessages=4

	ServerOrder=4
	MasterServers(0)="master.333networks.com"
	MasterServers(1)="master.errorist.eu"
	MasterServers(2)="master.frag-net.com"

	FontNames(0)="T_Fonts2.SuiGeneris_12pt"
	FontNames(1)="T_Fonts2.SuiGeneris_12pt"
	FontNames(2)="T_Fonts2.SuiGeneris_24pt"
	FontNames(3)="T_Fonts2.SuiGeneris_24pt"
	FontScales(0)=0.75
	FontScales(1)=1.0
	FontScales(2)=0.95
	FontScales(3)=1.2

	SayText="SAY"
	TeamText="TEAM"
	SendText="ENTER: SEND"
	CancelText="ESCAPE: CANCEL"
	SwitchToTeamText="TAB: TEAM"
	SwitchToAllText="TAB: ALL"

	SayColor=(R=255,G=255,B=0,A=255)
	TeamColor=(R=128,G=255,B=128,A=255)
	PlainColor=(R=255,G=255,B=255,A=255)
	HintColor=(R=200,G=200,B=200,A=255)
}
