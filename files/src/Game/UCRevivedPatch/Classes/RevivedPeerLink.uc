//==============================================================================
// Asks a rendezvous server for the games that can be joined through it.
// See Rendezvous/Inc/PeerProtocol.h for what the two say.
//==============================================================================
class RevivedPeerLink extends RevivedMasterLink;

const ID_LENGTH = 32;
const MAX_LIST = 262144;

// Whether an address is that of a game at a rendezvous server: id.host[:port].
static final function bool IsPeerAddress( string Address )
{
	local int i;

	if ( InStr(Address, ".") != ID_LENGTH || Len(Address) < ID_LENGTH + 2 )
		return false;
	for ( i = 0; i < ID_LENGTH; i++ )
		if ( InStr("0123456789abcdef", Locs(Mid(Address, i, 1))) == -1 )
			return false;

	return true;
}

static final function string GetServer( string Address )
{
	return Mid(Address, ID_LENGTH + 1);
}

event Opened()
{
	bAsked = true;
	SendText("LIST - 0" $ Chr(10));
}

event ReceivedText( string Text )
{
	local array<string> Lines;
	local string Host;
	local int i, Start, Size;

	if ( bDone )
		return;

	Received $= Text;
	Start = InStr(Received, Chr(10)) + 1;
	if ( Left(Received, 7) == "LIST - " )
		Size = int(Mid(Received, 7, Start - 8));
	else if ( Start > 0 )
		Size = -1;
	if ( Size < 0 || Size > MAX_LIST || Len(Received) > MAX_LIST + 64 )
	{
		Finish("unreadable answer");
		return;
	}
	if ( Start == 0 || Len(Received) < Start + Size )
		return;

	Host = Master;
	if ( InStr(Host, ":") != -1 )
		Host = Left(Host, InStr(Host, ":"));
	Split(Mid(Received, Start, Size), Lines, Chr(10));
	for ( i = 0; i < Lines.Length; i++ )
		if ( Lines[i] != "" )
			Finder.AddPeer(Lines[i], Host $ ":" $ MasterPort);
	Finish();
}

defaultproperties
{
	DefaultPort=7790
	Kind="Rendezvous server"
}
