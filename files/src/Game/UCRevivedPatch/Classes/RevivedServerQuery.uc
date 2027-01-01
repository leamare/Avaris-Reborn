//==============================================================================
// Tells programs that list servers about this one, in the way GameSpy defined,
// and announces it to the master servers if the player has chosen that.
//==============================================================================
class RevivedServerQuery extends UdpGameSpyQuery;

const PRODUCT = "UnrealChampionship2";	// Other games have the same name for GameSpy.
const MAX_QUERIES = 8;					// In one packet.
const HEARTBEAT_SECONDS = 60;

var int		NextMaster;			// Whose address is asked for, or the number of masters when all are done.
var int		MasterPort;
var int		SecondsToHeartbeat;
var bool	bFindingMasters;

function PostBeginPlay()
{
	Super.PostBeginPlay();
	SetTimer(1.0, true);
}

function Timer()
{
	local UdpBeacon Beacon;

	// The one for the local network starts later than this.
	foreach AllActors(class'UdpBeacon', Beacon)
		Beacon.UdpServerQueryPort = Port;

	if ( !class'RevivedConsole'.default.bAdvertiseServers )
		return;

	TellRendezvousServer();
	if ( Port == 0 || bFindingMasters )
		return;
	SecondsToHeartbeat--;
	if ( SecondsToHeartbeat <= 0 )
	{
		SecondsToHeartbeat = HEARTBEAT_SECONDS;
		NextMaster = -1;
		FindNextMaster();
	}
}

// =====================================================================================================================
//  Master servers
// =====================================================================================================================

final function FindNextMaster()
{
	local array<string> Parts;

	do
	{
		NextMaster++;
		bFindingMasters = NextMaster < class'RevivedConsole'.default.MasterServers.Length;
		if ( !bFindingMasters )
			return;
		Split(class'RevivedConsole'.default.MasterServers[NextMaster], Parts, ":");
	} until ( Parts.Length > 0 && Parts[0] != "" );

	MasterPort = 27900;
	if ( Parts.Length > 2 && int(Parts[2]) > 0 )
		MasterPort = int(Parts[2]);
	Resolve(Parts[0]);
}

event Resolved( IpAddr Addr )
{
	Addr.Port = MasterPort;
	SendText(Addr, "\\heartbeat\\" $ Port $ "\\gamename\\" $ GameSpyGameName());
	FindNextMaster();
}

event ResolveFailed()
{
	Log("Cannot find the master server" @ class'RevivedConsole'.default.MasterServers[NextMaster], 'Network');
	FindNextMaster();
}

// =====================================================================================================================
//  The rendezvous server
// =====================================================================================================================

// The network driver keeps the connection and only sends what has changed.
final function TellRendezvousServer()
{
	local array<string> Beacon;
	local string Tab;
	local int Flags;

	if ( class'RevivedConsole'.default.RendezvousServer == "" )
		return;

	// The order is that of GameInfo.GetBeaconText.
	Split(Level.Game.GetBeaconText(), Beacon, "|");
	if ( Beacon.Length < 10 )
		return;
	if ( NeedsPassword() )
		Flags = Flags | 1;
	if ( bool(int(Beacon[Beacon.Length - 1])) )
		Flags = Flags | 2;
	if ( int(Beacon[6]) == 0 )
		Flags = Flags | 4;

	Tab = Chr(9);
	ConsoleCommand("RENDEZVOUS HOST" @ class'RevivedConsole'.default.RendezvousServer);
	ConsoleCommand("RENDEZVOUS STATE name=" $ Beacon[1] $ Tab $ "map=" $ Beacon[2] $ Tab $ "game=" $ Beacon[0]
		$ Tab $ "players=" $ Beacon[4] $ Tab $ "max=" $ Beacon[5] $ Tab $ "flags=" $ Flags
		$ Tab $ "version=" $ Level.EngineVersion $ Tab $ "mutators=" $ Beacon[7]);
}

// =====================================================================================================================
//  Queries
// =====================================================================================================================

event ReceivedText( IpAddr Addr, string Text )
{
	local string QueryType, QueryValue, Rest;
	local int i, PacketNum, bLast;
	local bool bAnswer;

	CurrentQueryNum = CurrentQueryNum % 100 + 1;
	ReplyData = "";
	for ( i = 0; i < MAX_QUERIES && bLast == 0; i++ )
	{
		QueryValue = "";
		if ( !ParseNextQuery(Text, QueryType, QueryValue, Rest, bLast) )
			break;
		if ( Answer(Addr, QueryType, QueryValue, PacketNum) )
			bAnswer = true;
		Text = Rest;
	}

	if ( bAnswer )
		SendAPacket(Addr, CurrentQueryNum, PacketNum, 1);
}

// The original also gave away any variable of the players and the level.
final function bool Answer( IpAddr Addr, string QueryType, string QueryValue, out int PacketNum )
{
	switch ( QueryType )
	{
		case "basic":
			SendQueryPacket(Addr, GetBasic(), CurrentQueryNum, PacketNum, 0);
			return true;

		case "info":
			SendInfo(Addr, PacketNum);
			return true;

		case "rules":
			SendRules(Addr, PacketNum);
			return true;

		case "players":
			SendPlayers(Addr, CurrentQueryNum, PacketNum, 0);
			return true;

		case "status":
			SendQueryPacket(Addr, GetBasic(), CurrentQueryNum, PacketNum, 0);
			SendInfo(Addr, PacketNum);
			SendRules(Addr, PacketNum);
			SendPlayers(Addr, CurrentQueryNum, PacketNum, 0);
			return true;

		case "secure":
			SendQueryPacket(Addr, "\\validate\\" $ GameSpyValidate(QueryValue), CurrentQueryNum, PacketNum, 0);
			return true;
	}

	return false;
}

final function SendPair( IpAddr Addr, string Key, coerce string Value, out int PacketNum )
{
	SendQueryPacket(Addr, "\\" $ Key $ "\\" $ ReplaceSubstr(Value, "\\", ""), CurrentQueryNum, PacketNum, 0);
}

final function bool NeedsPassword()
{
	return bool(ConsoleCommand("NEEDSPASSWORD"));
}

final function SendInfo( IpAddr Addr, out int PacketNum )
{
	local array<string> Beacon;
	local string PeerAddress;

	SendQueryPacket(Addr, GetInfo(), CurrentQueryNum, PacketNum, 0);

	// What the game tells on a local network. The order is that of GameInfo.GetBeaconText.
	SendPair(Addr, "product", PRODUCT, PacketNum);
	if ( NeedsPassword() )
		SendPair(Addr, "password", 1, PacketNum);
	PeerAddress = ConsoleCommand("RENDEZVOUS ADDRESS");
	if ( PeerAddress != "" )
		SendPair(Addr, "peer", PeerAddress, PacketNum);
	Split(Level.Game.GetBeaconText(), Beacon, "|");
	if ( Beacon.Length < 10 )
		return;
	SendPair(Addr, "gameshort", Beacon[0], PacketNum);
	SendPair(Addr, "maplist", Beacon[3], PacketNum);
	SendPair(Addr, "purity", Beacon[6], PacketNum);
	SendPair(Addr, "mutators", Beacon[7], PacketNum);
	SendPair(Addr, "handicap", Beacon[Beacon.Length - 1], PacketNum);
}

final function SendRules( IpAddr Addr, out int PacketNum )
{
	local ServerResponseLine Details;
	local string Rules;
	local int i;

	Rules = GetRules();
	if ( NeedsPassword() )	// The original does not know about it.
		Rules = ReplaceSubstr(Rules, "\\password\\0", "");
	SendQueryPacket(Addr, Rules, CurrentQueryNum, PacketNum, 0);

	Level.Game.GetServerDetails(Details);
	for ( i = 0; i < Details.ServerInfo.Length; i++ )
		switch ( Caps(Details.ServerInfo[i].Key) )
		{
			case "ADMINNAME":	// Among the original rules.
			case "ADMINEMAIL":
			case "MUTATOR":		// In the info.
				break;

			default:
				SendPair(Addr, Caps(Details.ServerInfo[i].Key), Details.ServerInfo[i].Value, PacketNum);
		}
}

defaultproperties
{
}
