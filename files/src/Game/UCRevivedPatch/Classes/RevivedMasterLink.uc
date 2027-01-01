//==============================================================================
// Asks one master server for the addresses of the game's servers, in the way
// GameSpy defined.
//==============================================================================
class RevivedMasterLink extends TcpLink;

const TIMEOUT_SECONDS = 10;
const MAX_RECEIVED = 65536;	// Characters without a complete entry.

var RevivedServerFinder	Finder;
var string				Master;		// For the log.
var int					MasterPort;
var string				Received;
var bool				bAsked, bDone;
var int					DefaultPort;
var string				Kind;

// Master is host[:port].
final function Start( RevivedServerFinder NewFinder, string NewMaster )
{
	local array<string> Parts;

	Finder = NewFinder;
	Master = NewMaster;
	LinkMode = MODE_Text;
	ReceiveMode = RMODE_Event;

	Split(Master, Parts, ":");
	if ( Parts.Length == 0 )
	{
		bDone = true;
		return;
	}
	MasterPort = DefaultPort;
	if ( Parts.Length > 1 && int(Parts[1]) > 0 )
		MasterPort = int(Parts[1]);
	SetTimer(TIMEOUT_SECONDS, false);
	Resolve(Parts[0]);
}

final function Finish( optional string Problem )
{
	if ( bDone )
		return;

	bDone = true;
	SetTimer(0.0, false);
	if ( Problem != "" )
		Log(Kind @ Master $ ":" @ Problem, 'Network');
	if ( IsConnected() )
		Close();
}

event Resolved( IpAddr Addr )
{
	Addr.Port = MasterPort;
	if ( BindPort() == 0 || !Open(Addr) )
		Finish("cannot connect");
}

event ResolveFailed()
{
	Finish("unknown address");
}

function Timer()
{
	Finish("no answer");
}

// Also when the connection has failed.
event Closed()
{
	if ( !bAsked )
		Finish("refused");
	else
		Finish();
}

event ReceivedText( string Text )
{
	local int i;

	if ( bDone )
		return;

	Received $= Text;
	if ( Len(Received) > MAX_RECEIVED )
	{
		Finish("unreadable answer");
		return;
	}
	if ( !bAsked )
	{
		i = InStr(Received, "\\secure\\");
		if ( i != -1 && Len(Received) >= i + 14 )
		{
			bAsked = true;
			SendText("\\gamename\\" $ GameSpyGameName() $ "\\gamever\\" $ Level.EngineVersion $ "\\location\\0\\validate\\"
				$ GameSpyValidate(Mid(Received, i + 8, 6)) $ "\\final\\");
			SendText("\\list\\\\gamename\\" $ GameSpyGameName() $ "\\final\\");
			Received = "";
		}
		return;
	}

	ReadList();
}

// \ip\1.2.3.4:7787\ip\... with \final\ at the end. A part of it may still be on the way.
final function ReadList()
{
	local string Key, Value;
	local int KeyEnd, ValueEnd;

	while ( !bDone )
	{
		KeyEnd = InStr(Mid(Received, 1), "\\") + 1;
		if ( KeyEnd == 0 )
			return;
		Key = Mid(Received, 1, KeyEnd - 1);
		if ( Key ~= "final" )
		{
			Finish();
			return;
		}

		Value = Mid(Received, KeyEnd + 1);
		ValueEnd = InStr(Value, "\\");
		if ( ValueEnd == -1 )
			return;
		Received = Mid(Value, ValueEnd);
		if ( Key ~= "ip" )
			Finder.AddListed(Left(Value, ValueEnd));
	}
}

defaultproperties
{
	RemoteRole=ROLE_None
	DefaultPort=28900
	Kind="Master server"
}
