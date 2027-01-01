//==============================================================================
// Finds servers with the help of master servers, on the local network or by
// their addresses, and asks them about their matches.
//==============================================================================
class RevivedServerFinder extends UdpLink
	dependson(RevivedConsole);

struct ServerEntry
{
	var string	Address;		// For joining it.
	var string	PeerAddress;	// What it is called at a rendezvous server, if it is there as well.
	var string	Favorite;		// How the favorites name it. Empty if it was found in another way.
	var IpAddr	Query;			// Where it answers. Without a port if it does not.
	var IpAddr	Beacon;			// Where it answers on the local network.
	var string	Title, MapName, Maplist, Mutators;
	var string	GameName;		// Short, such as CTF.
	var int		NumPlayers, MaxPlayers;
	var int		Ping;			// -1 until it answers.
	var bool	bPure, bHandicap, bPassword;
	var bool	bPeer;			// Joined through a rendezvous server, so nobody can ask it how fast it is.
	var float	AskedAt, SeenAt;
	var int		Tries;
};

struct ServerRule
{
	var string	Key, Value;
};

struct ServerPlayer
{
	var string	Title;
	var int		Score, Ping;
};

const PRODUCT = "UnrealChampionship2";	// See RevivedServerQuery.
const FIRST_BEACON_PORT = 8777;
const LAST_BEACON_PORT = 8780;			// For several servers on one computer.
const BROADCAST_SECONDS = 2.0;
const LAN_TIMEOUT = 7.0;
const QUERY_TIMEOUT = 1.5;
const MAX_TRIES = 2;
const MAX_SERVERS = 2000;
const MAX_DETAILS = 256;				// Rules or players of one server.

var array<ServerEntry>			Servers;
var int							Changes;	// Counts them, so that a page knows when to look again.
var float						Clock;

var array<RevivedMasterLink>	Masters;
var array<string>				Unresolved;	// Favorites with a name instead of a number, the current one first.
var bool						bLocal;		// Whether to look on the local network.
var bool						bOnlyKnown;	// A list from elsewhere adds nothing.
var float						BroadcastAt;
var string						Nonce;

var string						DetailAddress;	// Which server the rules and players belong to.
var string						DetailQuery;	// The number of the answer they are from.
var array<ServerRule>			Rules;
var array<ServerPlayer>			Players;

function PostBeginPlay()
{
	Super.PostBeginPlay();
	LinkMode = MODE_Text;
	ReceiveMode = RMODE_Event;
	Nonce = string(Rand(1000000));
	if ( BindPort() == 0 )
		Log("No port to look for servers", 'Network');
}

event Destroyed()
{
	StopSearch();
	Super.Destroyed();
}

final function StopSearch()
{
	local int i;

	for ( i = 0; i < Masters.Length; i++ )
		if ( Masters[i] != None )
			Masters[i].Destroy();
	Masters.Length = 0;
	Unresolved.Length = 0;
	bLocal = false;
	bOnlyKnown = false;
}

final function Clear()
{
	StopSearch();
	Servers.Length = 0;
	ClearDetails();
	Changes++;
}

final function ClearDetails()
{
	DetailAddress = "";
	DetailQuery = "";
	Rules.Length = 0;
	Players.Length = 0;
}

final function bool IsSearching()
{
	local int i;

	if ( Unresolved.Length > 0 )
		return true;
	for ( i = 0; i < Masters.Length; i++ )
		if ( Masters[i] != None && !Masters[i].bDone )
			return true;
	for ( i = 0; i < Servers.Length; i++ )
		if ( IsWaiting(i) )
			return true;

	return false;
}

final function bool IsWaiting( int i )
{
	return !bLocal && Servers[i].Ping == -1 && Servers[i].Query.Port != 0
		&& (Servers[i].Tries < MAX_TRIES || Clock < Servers[i].AskedAt + QUERY_TIMEOUT);
}

final function int FindAddress( string Address )
{
	local int i;

	for ( i = 0; i < Servers.Length; i++ )
		if ( Servers[i].Address == Address )
			return i;

	return -1;
}

// =====================================================================================================================
//  The ways to find servers
// =====================================================================================================================

final function FindListed( array<string> Hosts, string Rendezvous )
{
	local int i;

	Clear();
	for ( i = 0; i < Hosts.Length; i++ )
		AskMaster(class'RevivedMasterLink', Hosts[i]);
	if ( Rendezvous != "" )
		AskMaster(class'RevivedPeerLink', Rendezvous);
}

final function AskMaster( class<RevivedMasterLink> LinkClass, string Host )
{
	local RevivedMasterLink Link;
	local int i;

	for ( i = 0; i < Masters.Length; i++ )
		if ( Masters[i] != None && Masters[i].Class == LinkClass && Masters[i].Master ~= Host )
			return;

	Link = Spawn(LinkClass);
	if ( Link != None )
	{
		Masters[Masters.Length] = Link;
		Link.Start(self, Host);
	}
}

final function FindLocal()
{
	Clear();
	bLocal = true;
	BroadcastAt = -BROADCAST_SECONDS;
}

final function FindFavorites( array<RevivedConsole.FavoriteServer> Favorites )
{
	local IpAddr Addr;
	local string Host;
	local int i, Index, GamePort;

	Clear();
	bOnlyKnown = true;
	for ( i = 0; i < Favorites.Length; i++ )
	{
		Index = Servers.Length;
		Servers.Length = Index + 1;
		Servers[Index].Address = Favorites[i].Address;
		Servers[Index].Favorite = Favorites[i].Address;
		Servers[Index].Title = Favorites[i].Title;
		if ( Servers[Index].Title == "" )
			Servers[Index].Title = Favorites[i].Address;
		Servers[Index].Ping = -1;
		if ( class'RevivedPeerLink'.static.IsPeerAddress(Favorites[i].Address) )
		{
			AskMaster(class'RevivedPeerLink', class'RevivedPeerLink'.static.GetServer(Favorites[i].Address));
			continue;
		}

		SplitAddress(Favorites[i].Address, Host, GamePort);
		Addr.Port = Favorites[i].QueryPort;
		if ( Addr.Port == 0 )
			Addr.Port = GamePort + 10;
		if ( StringToIpAddr(Host, Addr) )
			Servers[Index].Query.Addr = Addr.Addr;
		else
			Unresolved[Unresolved.Length] = Favorites[i].Address;
		Servers[Index].Query.Port = Addr.Port;
	}
	ResolveNext();
}

static final function SplitAddress( string Address, out string Host, out int GamePort )
{
	local int i;

	Host = Address;
	GamePort = 7777;
	i = InStr(Address, ":");
	if ( i != -1 )
	{
		Host = Left(Address, i);
		GamePort = int(Mid(Address, i + 1));
	}
}

final function ResolveNext()
{
	local string Host;
	local int GamePort;

	if ( Unresolved.Length > 0 )
	{
		SplitAddress(Unresolved[0], Host, GamePort);
		Resolve(Host);
	}
}

event Resolved( IpAddr Addr )
{
	local int i;

	if ( Unresolved.Length == 0 )
		return;

	for ( i = 0; i < Servers.Length; i++ )
		if ( Servers[i].Favorite == Unresolved[0] )
			Servers[i].Query.Addr = Addr.Addr;
	Unresolved.Remove(0, 1);
	ResolveNext();
}

event ResolveFailed()
{
	local int i;

	if ( Unresolved.Length == 0 )
		return;

	for ( i = 0; i < Servers.Length; i++ )
		if ( Servers[i].Favorite == Unresolved[0] )
			Servers[i].Query.Port = 0;
	Unresolved.Remove(0, 1);
	ResolveNext();
}

// From a master server.
final function AddListed( string Address )
{
	local IpAddr Addr;
	local string Host;
	local int i;

	SplitAddress(Address, Host, i);
	if ( !StringToIpAddr(Host, Addr) || Addr.Addr == 0 || Servers.Length >= MAX_SERVERS )
		return;
	Addr.Port = i;

	for ( i = 0; i < Servers.Length; i++ )
		if ( Servers[i].Query == Addr )
			return;

	Servers.Length = i + 1;
	Servers[i].Query = Addr;
	Servers[i].Ping = -1;
}

// From a rendezvous server. The order is that of PeerProtocol.h.
final function AddPeer( string Line, string Server )
{
	local array<string> Parts;
	local string Address;
	local int i, Flags;

	Split(Line, Parts, Chr(9));
	if ( Parts.Length < 8 || Parts[2] == "" )
		return;

	Address = Parts[0] $ "." $ Server;
	for ( i = 0; i < Servers.Length; i++ )
		if ( Servers[i].Address ~= Address )
			break;
	if ( i == Servers.Length )
	{
		if ( bOnlyKnown || i >= MAX_SERVERS || IsDirect(Address) )
			return;
		Servers.Length = i + 1;
		Servers[i].Address = Address;
	}

	Flags = int(Parts[6]);
	Servers[i].bPeer = true;
	Servers[i].Ping = 0;
	Servers[i].Title = Parts[1];
	Servers[i].MapName = Parts[2];
	Servers[i].GameName = Parts[3];
	Servers[i].NumPlayers = int(Parts[4]);
	Servers[i].MaxPlayers = int(Parts[5]);
	Servers[i].bPassword = (Flags & 1) != 0;
	Servers[i].bHandicap = (Flags & 2) != 0;
	Servers[i].bPure = (Flags & 4) != 0;
	Servers[i].Mutators = "";
	if ( Parts.Length > 8 )		// Without any the line ends before.
		Servers[i].Mutators = Parts[8];
	Servers[i].SeenAt = Clock;
	Changes++;
}

// Whether a server has answered itself, which is better than to meet it elsewhere.
final function bool IsDirect( string Address )
{
	local int i;

	for ( i = 0; i < Servers.Length; i++ )
		if ( Servers[i].PeerAddress ~= Address )
			return true;

	return false;
}

final function SetPeerAddress( int i, string Address )
{
	local int j;

	Servers[i].PeerAddress = Address;
	if ( bOnlyKnown || Address == "" )
		return;
	for ( j = 0; j < Servers.Length; j++ )
		if ( Servers[j].bPeer && Servers[j].Address ~= Address )
			Servers[j].Address = "";	// Not shown any more.
}

// =====================================================================================================================
//  Questions
// =====================================================================================================================

// One packet at a time, so that a long list does not make every server look slow.
event Tick( float DeltaTime )
{
	local int i;

	Clock += DeltaTime;
	if ( bLocal )
	{
		if ( Clock >= BroadcastAt + BROADCAST_SECONDS )
			Broadcast();
		return;
	}

	for ( i = 0; i < Servers.Length; i++ )
		if ( Servers[i].Ping == -1 && Servers[i].Tries < MAX_TRIES && Servers[i].Query.Addr != 0 && Servers[i].Query.Port != 0
			&& (Servers[i].Tries == 0 || Clock >= Servers[i].AskedAt + QUERY_TIMEOUT) )
		{
			Servers[i].Tries++;
			Ask(i, "\\info\\");
			break;
		}
}

final function Ask( int i, string Question )
{
	Servers[i].AskedAt = Clock;
	SendText(Servers[i].Query, Question);
}

final function Broadcast()
{
	local IpAddr Addr;
	local int i;

	BroadcastAt = Clock;
	Addr.Addr = BroadcastAddr;
	for ( Addr.Port = FIRST_BEACON_PORT; Addr.Port <= LAST_BEACON_PORT; Addr.Port++ )
	{
		SendText(Addr, "REPORT?" $ Nonce);
		SendText(Addr, "REPORTQUERY");
	}

	for ( i = 0; i < Servers.Length; i++ )
		if ( Servers[i].Ping != -1 && Clock > Servers[i].SeenAt + LAN_TIMEOUT )
		{
			Servers[i].Ping = -1;
			Changes++;
		}
}

// Asks for the rules and players of a server, whose old ones stay until it has answered.
final function AskDetails( string Address )
{
	local int i;

	if ( Address != DetailAddress )
	{
		ClearDetails();
		DetailAddress = Address;
	}
	i = FindAddress(Address);
	if ( i != -1 && Servers[i].Query.Port != 0 && Servers[i].Query.Addr != 0 )
		Ask(i, "\\status\\");
}

// =====================================================================================================================
//  Answers
// =====================================================================================================================

event ReceivedText( IpAddr Addr, string Text )
{
	local int i;

	if ( Left(Text, 1) != "\\" )
	{
		if ( bLocal )
			ReadBeacon(Addr, Text);
		return;
	}

	for ( i = 0; i < Servers.Length; i++ )
		if ( Servers[i].Query == Addr )
		{
			ReadAnswer(i, Text);
			return;
		}
}

// The original answers of a match on the local network: its state, or where to ask for more.
final function ReadBeacon( IpAddr Addr, string Text )
{
	local array<string> Parts;
	local string ProductName, Details;
	local int i, ReplyPort;

	ProductName = class'UdpBeacon'.default.BeaconProduct $ " ";
	if ( !(Left(Text, Len(ProductName)) ~= ProductName) )
		return;
	Text = Mid(Text, Len(ProductName));
	ReplyPort = int(Text);
	Text = Mid(Text, InStr(Text $ "?", "?"));
	Details = class'GameInfo'.static.ParseOption(Text, "BeaconText");
	if ( Details != "" && class'GameInfo'.static.ParseOption(Text, "Nonce") != Nonce )
		return;

	for ( i = 0; i < Servers.Length; i++ )
		if ( Servers[i].Beacon == Addr )
			break;
	if ( i == Servers.Length )
	{
		if ( i >= MAX_SERVERS )
			return;
		Servers.Length = i + 1;
		Servers[i].Beacon = Addr;
		Servers[i].Ping = -1;
	}

	if ( Details == "" )
	{
		Servers[i].Query.Addr = Addr.Addr;
		Servers[i].Query.Port = ReplyPort;
		return;
	}

	// The order is that of GameInfo.GetBeaconText.
	Split(Details, Parts, "|");
	if ( Parts.Length < 8 )
		return;
	Addr.Port = ReplyPort;
	Servers[i].Address = IpAddrToString(Addr);
	Servers[i].GameName = Parts[0];
	Servers[i].Title = Parts[1];
	Servers[i].MapName = Parts[2];
	Servers[i].Maplist = Parts[3];
	Servers[i].NumPlayers = int(Parts[4]);
	Servers[i].MaxPlayers = int(Parts[5]);
	Servers[i].bPure = int(Parts[6]) == 0;
	Servers[i].Mutators = Parts[7];
	Servers[i].bHandicap = bool(int(Parts[Parts.Length - 1]));
	Servers[i].SeenAt = Clock;
	if ( Servers[i].Ping == -1 )
		Servers[i].Ping = int((Clock - BroadcastAt) * 1000);
	Changes++;
}

// Pairs of keys and values. A long answer is made of several packets, which can stand alone.
final function ReadAnswer( int i, string Text )
{
	local array<string> Parts;
	local string ProductName, GameClass, GameShort, QueryId, Key;
	local int j;

	Split(Text, Parts, "\\");
	// Only once, or the rows would move about while the player reads them.
	if ( Servers[i].Ping == -1 )
		Servers[i].Ping = int((Clock - Servers[i].AskedAt) * 1000);

	for ( j = 1; j + 1 < Parts.Length; j += 2 )
	{
		Key = Locs(Parts[j]);
		switch ( Key )
		{
			case "product":		ProductName = Parts[j + 1];							break;
			case "gametype":	GameClass = Parts[j + 1];						break;
			case "gameshort":	GameShort = Parts[j + 1];						break;
			case "hostname":	Servers[i].Title = Parts[j + 1];				break;
			case "mapname":		Servers[i].MapName = Parts[j + 1];				break;
			case "maplist":		Servers[i].Maplist = Parts[j + 1];				break;
			case "mutators":	Servers[i].Mutators = Parts[j + 1];				break;
			case "numplayers":	Servers[i].NumPlayers = int(Parts[j + 1]);		break;
			case "maxplayers":	Servers[i].MaxPlayers = int(Parts[j + 1]);		break;
			case "purity":		Servers[i].bPure = int(Parts[j + 1]) == 0;		break;
			case "handicap":	Servers[i].bHandicap = bool(int(Parts[j + 1]));	break;
			case "peer":		SetPeerAddress(i, Parts[j + 1]);				break;
			case "password":	Servers[i].bPassword = bool(int(Parts[j + 1]));	break;
			case "hostport":
				if ( Servers[i].Address == "" )
					Servers[i].Address = GetAddress(Servers[i].Query, int(Parts[j + 1]));
				break;
			case "queryid":
				QueryId = Parts[j + 1];
				NextToken(QueryId, ".");
				QueryId = Left(Parts[j + 1], Len(Parts[j + 1]) - Len(QueryId));
				break;
		}
	}
	if ( GameClass != "" )
	{
		if ( GameShort == "" )
			GameShort = FindGame(GameClass);
		// Unreal Tournament 2003 has the same name for GameSpy and is in the same lists.
		if ( GameShort == "" && ProductName != PRODUCT )
		{
			Servers[i].Address = "";
			return;
		}
		Servers[i].GameName = GameShort;
	}
	Servers[i].SeenAt = Clock;
	Changes++;

	if ( Servers[i].Address != "" && Servers[i].Address == DetailAddress )
		for ( j = 1; j + 1 < Parts.Length; j += 2 )
			ReadDetail(QueryId, Locs(Parts[j]), Parts[j + 1]);
}

final function string GetAddress( IpAddr Addr, int GamePort )
{
	Addr.Port = GamePort;
	return IpAddrToString(Addr);
}

static final function string FindGame( string GameClass )
{
	local string Known;
	local int i;

	for ( i = 0; i < ArrayCount(class'CharacterInformation'.default.GameTypeClassName); i++ )
	{
		Known = class'CharacterInformation'.default.GameTypeClassName[i];
		if ( Mid(Known, InStr(Known, ".") + 1) ~= GameClass )
			return class'CharacterInformation'.default.GameTypePrefix[i];
	}

	return "";
}

final function ReadDetail( string QueryId, string Key, string Value )
{
	local int i;

	switch ( Key )
	{
		case "gamename":
		case "gamever":
		case "minnetver":
		case "location":
		case "product":
		case "gametype":
		case "gameshort":
		case "hostname":
		case "hostport":
		case "maptitle":
		case "mapname":
		case "maplist":
		case "mutators":
		case "numplayers":
		case "maxplayers":
		case "gamemode":
		case "purity":
		case "password":
		case "peer":
		case "handicap":
		case "queryid":
		case "final":
			return;
	}

	if ( QueryId != DetailQuery )
	{
		DetailQuery = QueryId;
		Rules.Length = 0;
		Players.Length = 0;
	}

	if ( Left(Key, 7) == "player_" )
	{
		if ( Players.Length >= MAX_DETAILS )
			return;
		i = Players.Length;
		Players.Length = i + 1;
		Players[i].Title = Value;
	}
	else if ( Left(Key, 6) == "frags_" && Players.Length > 0 )
		Players[Players.Length - 1].Score = int(Value);
	else if ( Left(Key, 5) == "ping_" && Players.Length > 0 )
		Players[Players.Length - 1].Ping = int(Value);
	else if ( Left(Key, 5) != "team_" && Rules.Length < MAX_DETAILS )
	{
		i = Rules.Length;
		Rules.Length = i + 1;
		Rules[i].Key = Key;
		Rules[i].Value = Value;
	}
}

defaultproperties
{
	RemoteRole=ROLE_None
}
