// TcpLink and UdpLink, the sockets of the scripts.
#include "UnIpDrv.h"
#include "ScriptTrust.h"

static const INT PortAttempts = 20;		// With bUseNextAvailable.

// Of the parameter B in the scripts.
static const INT MaxBinary = 255;

static INT LimitBinary(INT Count)
{
	return Clamp(Count, 0, MaxBinary);
}

IMPLEMENT_CLASS(AInternetLink);

AInternetLink::AInternetLink()
{
	guard(AInternetLink::AInternetLink);
	FString Error;
	if (!InitSockets(Error))
		debugf(TEXT("%s"), *Error);
	LinkMode = MODE_Text;
	ReceiveMode = RMODE_Event;
	Socket = RemoteSocket = INVALID_SOCKET;
	unguard;
}

void AInternetLink::CloseSockets()
{
	guard(AInternetLink::CloseSockets);
	CloseLinkSocket(Socket);
	CloseLinkSocket(RemoteSocket);
	SetResolveInfo(NULL);
	unguard;
}

void AInternetLink::CloseLinkSocket(INT& LinkSocket)
{
	SOCKET Handle = LinkSocket;
	if (LinkSocket != INDEX_NONE)
		CloseSocket(Handle);
	LinkSocket = INDEX_NONE;
}

void AInternetLink::SetResolveInfo(FResolveInfo* Info)
{
	delete GetResolveInfo();
	appPointerClear(PrivateResolveInfo);
	PrivateResolveInfo = appPointerIndex(Info);
}

FResolveInfo* AInternetLink::GetResolveInfo() const
{
	return (FResolveInfo*)appPointerFromIndex(PrivateResolveInfo);
}

void AInternetLink::PostScriptDestroyed()
{
	CloseSockets();
	Super::PostScriptDestroyed();
}

void AInternetLink::Destroy()
{
	CloseSockets();
	Super::Destroy();
}

UBOOL AInternetLink::Tick(FLOAT DeltaTime, enum ELevelTick TickType)
{
	guard(AInternetLink::Tick);
	const UBOOL Ticked = Super::Tick(DeltaTime, TickType);
	const FResolveInfo* Info = GetResolveInfo();
	if (Info && Info->Resolved())
	{
		// The events may look up the next name, so this one has to be over.
		const FIpAddr Address(Info->GetAddr(), 0);
		const UBOOL Failed = Info->GetError() != NULL;
		if (Failed)
			debugf(TEXT("%s was not found: %s"), Info->GetHostName(), Info->GetError());
		else
			debugf(TEXT("Resolved %s (%s)"), Info->GetHostName(), *Address.GetString(0));
		SetResolveInfo(NULL);
		if (Failed)
			eventResolveFailed();
		else
			eventResolved(Address);
	}
	return Ticked;
	unguard;
}

// Makes a socket with a port of its own. Returns the port, or 0 without a socket.
INT AInternetLink::BindLink(FFrame& Stack, INT Type, INT WantedPort, UBOOL UseNextAvailable)
{
	guard(AInternetLink::BindLink);
	if (Socket != INDEX_NONE)
	{
		Stack.Logf(TEXT("BindPort: already bound"));
		return 0;
	}
	if (IsScriptOfServer(Stack))
	{
		Stack.Logf(TEXT("BindPort: a script of the server gets no connections of its own"));
		return 0;
	}
	SOCKET Handle = OpenSocket(Type);
	SetSocketOption(Handle, Type == SOCK_STREAM ? SO_REUSEADDR : SO_BROADCAST, 1);
	const INT Bound = BindSocket(Handle, WantedPort, UseNextAvailable ? PortAttempts : 1);
	if (!Bound)
	{
		Stack.Logf(TEXT("BindPort: port %i cannot be used: %s"), WantedPort, *GetSocketErrorText(GetSocketError()));
		CloseSocket(Handle);
		return 0;
	}
	Socket = Handle;
	Port = Bound;
	return Bound;
	unguard;
}

UBOOL AInternetLink::IsDataPending()
{
	return DataPending != 0;
}
SCRIPT_BODY(AInternetLink, IsDataPending)

UBOOL AInternetLink::ParseURL(const FString& Text, FString& Host, INT& HostPort, FString& LevelName, FString& Portal)
{
	guard(AInternetLink::ParseURL);
	const FURL URL(NULL, *Text, TRAVEL_Absolute);
	Host = URL.Host;
	HostPort = URL.Port;
	LevelName = URL.Map;
	Portal = URL.Portal;
	return 1;
	unguard;
}
SCRIPT_BODY(AInternetLink, ParseURL)

// Calls Resolved or ResolveFailed, at once if the text is an address already.
void AInternetLink::Resolve(const FString& Domain)
{
	guard(AInternetLink::Resolve);
	const FIpAddr Address = FIpAddr::Parse(*Domain, 0);
	if (Address.Addr != INADDR_NONE)
		eventResolved(Address);
	else if (Domain == TEXT("255.255.255.255"))
		eventResolveFailed();
	else
		SetResolveInfo(new FResolveInfo(*Domain));
	unguard;
}
SCRIPT_BODY(AInternetLink, Resolve)

FString AInternetLink::IpAddrToString(FIpAddr Address)
{
	guard(AInternetLink::IpAddrToString);
	return Address.GetString(1);
	unguard;
}
SCRIPT_BODY(AInternetLink, IpAddrToString)

UBOOL AInternetLink::StringToIpAddr(const FString& Text, FIpAddr& Address)
{
	guard(AInternetLink::StringToIpAddr);
	const FIpAddr Parsed = FIpAddr::Parse(*Text, 0);
	const UBOOL Valid = Parsed.Addr != INADDR_NONE;
	if (Valid)
		Address = Parsed;
	return Valid;
	unguard;
}
SCRIPT_BODY(AInternetLink, StringToIpAddr)

INT AInternetLink::GetLastError()
{
	return GetSocketError();
}
SCRIPT_BODY(AInternetLink, GetLastError)

void AInternetLink::GetLocalIP(FIpAddr& Address)
{
	guard(AInternetLink::GetLocalIP);
	Address = GetLocalAddress();
	unguard;
}
SCRIPT_BODY(AInternetLink, GetLocalIP)

FString AInternetLink::GameSpyGameName()
{
	return ::GameSpyGameName();
}
SCRIPT_BODY(AInternetLink, GameSpyGameName)

FString AInternetLink::GameSpyValidate(const FString& Challenge)
{
	guard(AInternetLink::GameSpyValidate);
	return ::GameSpyValidate(*Challenge);
	unguard;
}
SCRIPT_BODY(AInternetLink, GameSpyValidate)

IMPLEMENT_CLASS(ATcpLink);

ATcpLink::ATcpLink()
{
	LinkState = STATE_Initialized;
}

// The socket that data go through. A listener has one of its own for that.
INT& ATcpLink::GetDataSocket()
{
	const UBOOL Listener = LinkState == STATE_Listening || LinkState == STATE_ListenClosePending || LinkState == STATE_ListenClosing;
	return Listener ? RemoteSocket : Socket;
}

UBOOL ATcpLink::HasConnection()
{
	return LinkState >= STATE_Listening && LinkState != STATE_Connecting && GetDataSocket() != INDEX_NONE;
}

UBOOL ATcpLink::Tick(FLOAT DeltaTime, enum ELevelTick TickType)
{
	guard(ATcpLink::Tick);
	const UBOOL Ticked = Super::Tick(DeltaTime, TickType);

	if (LinkState == STATE_Listening)
		AcceptConnection();
	else if (LinkState == STATE_Connecting)
		CheckConnectionAttempt();

	const UBOOL Closing = LinkState == STATE_ListenClosing || LinkState == STATE_ConnectClosing;
	if (HasConnection() && !Closing)
	{
		ReceiveData();
		FlushSendBuffer();
	}

	// Both sides have to know the end before the events do.
	if (HasConnection() && !SendFIFO.Num() && (LinkState == STATE_ListenClosePending || LinkState == STATE_ConnectClosePending))
	{
		shutdown(GetDataSocket(), 2);
		LinkState = LinkState == STATE_ListenClosePending ? STATE_ListenClosing : STATE_ConnectClosing;
	}
	CheckClosed();
	return Ticked;
	unguard;
}

void ATcpLink::CheckConnectionAttempt()
{
	guard(ATcpLink::CheckConnectionAttempt);
	switch (GetConnectResult(Socket))
	{
	case CONNECT_Done:
		LinkState = STATE_Connected;
		eventOpened();
		break;
	case CONNECT_Failed:
		CloseLinkSocket(Socket);
		LinkState = STATE_Initialized;
		eventClosed();
		break;
	default:
		break;
	}
	unguard;
}

void ATcpLink::AcceptConnection()
{
	guard(ATcpLink::AcceptConnection);
	if (!IsSocketReadable(Socket))
		return;
	FIpAddr Address;
	SOCKET Accepted = AcceptSocket(Socket, Address);
	if (Accepted == INVALID_SOCKET)
		return;

	if (AcceptClass)
	{
		ATcpLink* Child = AcceptClass->IsChildOf(ATcpLink::StaticClass())
			? Cast<ATcpLink>(GetLevel()->SpawnActor(AcceptClass, NAME_None, Location, Rotation, NULL, 0, 0, this, Instigator)) : NULL;
		if (Child)
		{
			Child->LinkState = STATE_Connected;
			Child->LinkMode = LinkMode;
			Child->Socket = Accepted;
			Child->RemoteAddr = Address;
			Child->eventAccepted();
			return;
		}
		debugf(TEXT("%s cannot be spawned for a connection"), AcceptClass->GetName());
	}
	else if (RemoteSocket == INDEX_NONE)
	{
		RemoteSocket = Accepted;
		RemoteAddr = Address;
		eventAccepted();
		return;
	}
	CloseSocket(Accepted);
	unguard;
}

// One piece per tick. The scripts expect no more.
void ATcpLink::ReceiveData()
{
	guard(ATcpLink::ReceiveData);
	const SOCKET Handle = GetDataSocket();
	if (ReceiveMode == RMODE_Manual)
	{
		DataPending = IsSocketReadable(Handle);
		return;
	}

	BYTE Buffer[1000];
	const INT Received = ReceiveSocket(Handle, Buffer, LinkMode == MODE_Binary ? MaxBinary : sizeof(Buffer) - 1);
	if (Received <= 0)
		return;
	Buffer[Received] = 0;
	switch (LinkMode)
	{
	case MODE_Text:
		eventReceivedText(appFromAnsi((ANSICHAR*)Buffer));
		break;
	case MODE_Line:
		eventReceivedLine(appFromAnsi((ANSICHAR*)Buffer));
		break;
	case MODE_Binary:
		eventReceivedBinary(Received, Buffer);
		break;
	}
	unguard;
}

void ATcpLink::FlushSendBuffer()
{
	guard(ATcpLink::FlushSendBuffer);
	if (!HasConnection() || LinkState == STATE_ListenClosing || LinkState == STATE_ConnectClosing)
		return;
	INT Done = 0;
	while (Done < SendFIFO.Num())
	{
		const INT Sent = SendSocket(GetDataSocket(), &SendFIFO(Done), SendFIFO.Num() - Done);
		if (Sent <= 0)
		{
			if (!IsSocketBusy())
				Done = SendFIFO.Num();		// Nobody is there to get it.
			break;
		}
		Done += Sent;
	}
	SendFIFO.Remove(0, Done);
	unguard;
}

// Ends a connection that the other side has closed, but not before everything was read.
void ATcpLink::CheckClosed()
{
	guard(ATcpLink::CheckClosed);
	if (!HasConnection())
		return;
	BYTE Next;
	const INT Waiting = recv(GetDataSocket(), (char*)&Next, sizeof(Next), MSG_PEEK);
	if (Waiting > 0 || (Waiting < 0 && IsSocketBusy()))
		return;

	CloseLinkSocket(GetDataSocket());
	SendFIFO.Empty();
	DataPending = 0;
	if (LinkState != STATE_Listening)
		LinkState = STATE_Initialized;
	eventClosed();
	unguard;
}

INT ATcpLink::QueueData(const void* Data, INT Count)
{
	guard(ATcpLink::QueueData);
	if (Socket == INDEX_NONE || Count <= 0)
		return 0;
	appMemcpy(&SendFIFO(SendFIFO.Add(Count)), Data, Count);
	FlushSendBuffer();
	return Count;
	unguard;
}

INT ATcpLink::ReadData(void* Data, INT Count)
{
	guard(ATcpLink::ReadData);
	if (LinkState != STATE_Listening && LinkState != STATE_Connected)
		return 0;
	return HasConnection() ? Max(ReceiveSocket(GetDataSocket(), Data, Count), 0) : 0;
	unguard;
}

INT ATcpLink::BindPort(FFrame& Stack, Script::Optional<INT> WantedPort, Script::Optional<UBOOL> UseNextAvailable)
{
	guard(ATcpLink::BindPort);
	const INT Bound = BindLink(Stack, SOCK_STREAM, WantedPort.Or(0), UseNextAvailable.Or(0));
	if (Bound)
		LinkState = STATE_Ready;
	return Bound;
	unguard;
}
SCRIPT_BODY(ATcpLink, BindPort)

UBOOL ATcpLink::IsConnected()
{
	guard(ATcpLink::IsConnected);
	return HasConnection() && IsSocketWritable(GetDataSocket());
	unguard;
}
SCRIPT_BODY(ATcpLink, IsConnected)

UBOOL ATcpLink::Listen(FFrame& Stack)
{
	guard(ATcpLink::Listen);
	if (Socket == INDEX_NONE || (LinkState != STATE_Ready && LinkState != STATE_ListenClosing))
		return 0;
	if (LinkState == STATE_Ready && listen(Socket, AcceptClass ? 10 : 1) != 0)
	{
		Stack.Logf(TEXT("Listen: %s"), *GetSocketErrorText(GetSocketError()));
		return 0;
	}
	LinkState = STATE_Listening;
	SendFIFO.Empty();
	return 1;
	unguard;
}
SCRIPT_BODY(ATcpLink, Listen)

UBOOL ATcpLink::Open(FFrame& Stack, FIpAddr Address)
{
	guard(ATcpLink::Open);
	if (Socket == INDEX_NONE)
		return 0;
	if (!ConnectSocket(Socket, Address))
	{
		Stack.Logf(TEXT("Open: %s"), *GetSocketErrorText(GetSocketError()));
		return 0;
	}
	LinkState = STATE_Connecting;
	SendFIFO.Empty();
	return 1;
	unguard;
}
SCRIPT_BODY(ATcpLink, Open)

// Closed is called when it is done. A listener without a connection stops to accept any.
UBOOL ATcpLink::Close()
{
	if (Socket == INDEX_NONE)
		return 1;
	if (LinkState == STATE_Listening)
		LinkState = RemoteSocket != INDEX_NONE ? STATE_ListenClosePending : STATE_ListenClosing;
	else if (LinkState < STATE_ListenClosePending)
		LinkState = STATE_ConnectClosePending;
	return 1;
}
SCRIPT_BODY(ATcpLink, Close)

INT ATcpLink::SendText(const FString& Text)
{
	guard(ATcpLink::SendText);
	const FString Sent = LinkMode == MODE_Line ? Text + TEXT("\r\n") : Text;
	return QueueData(TCHAR_TO_ANSI(*Sent), Sent.Len());
	unguard;
}
SCRIPT_BODY(ATcpLink, SendText)

INT ATcpLink::SendBinary(INT Count, Script::TArrayOf<BYTE, 255>& B)
{
	guard(ATcpLink::SendBinary);
	return QueueData(B.Values, LimitBinary(Count));
	unguard;
}
SCRIPT_BODY(ATcpLink, SendBinary)

INT ATcpLink::ReadText(FString& Text)
{
	guard(ATcpLink::ReadText);
	ANSICHAR Buffer[MAX_STRING_CONST_SIZE];
	const INT Received = ReadData(Buffer, sizeof(Buffer) - 1);
	if (Received)
	{
		Buffer[Received] = 0;
		Text = appFromAnsi(Buffer);
	}
	return Received;
	unguard;
}
SCRIPT_BODY(ATcpLink, ReadText)

INT ATcpLink::ReadBinary(INT Count, Script::TArrayOf<BYTE, 255>& B)
{
	guard(ATcpLink::ReadBinary);
	return ReadData(B.Values, LimitBinary(Count));
	unguard;
}
SCRIPT_BODY(ATcpLink, ReadBinary)

IMPLEMENT_CLASS(AUdpLink);

UBOOL AUdpLink::Tick(FLOAT DeltaTime, enum ELevelTick TickType)
{
	guard(AUdpLink::Tick);
	const UBOOL Ticked = Super::Tick(DeltaTime, TickType);
	if (Socket == INDEX_NONE)
		return Ticked;

	// The defaults are made up. UdpBeacon must not tell them to anybody.
	LocalSessionID = LocalExchangeKey = LocalHostAddr = TEXT("");

	if (ReceiveMode == RMODE_Manual)
	{
		DataPending = IsSocketReadable(Socket);
		return Ticked;
	}

	BYTE Buffer[4096];
	FIpAddr Source;
	const INT Received = ReceiveSocketFrom(Socket, Source, Buffer, sizeof(Buffer) - 1);
	if (Received < 0)
		return Ticked;
	Buffer[Received] = 0;
	switch (LinkMode)
	{
	case MODE_Text:
		eventReceivedText(Source, appFromAnsi((ANSICHAR*)Buffer));
		break;
	case MODE_Line:
		eventReceivedLine(Source, appFromAnsi((ANSICHAR*)Buffer));
		break;
	case MODE_Binary:
		eventReceivedBinary(Source, Min(Received, MaxBinary), Buffer);
		break;
	}
	return Ticked;
	unguard;
}

FSocketData AUdpLink::GetSocketData()
{
	return FSocketData(Socket);
}

UBOOL AUdpLink::SendData(FFrame& Stack, const FIpAddr& Address, const void* Data, INT Count)
{
	guard(AUdpLink::SendData);
	if (Socket == INDEX_NONE || SendSocketTo(Socket, Address, Data, Count) >= 0)
		return 1;
	Stack.Logf(TEXT("Nothing was sent to %s: %s"), *Address.GetString(1), *GetSocketErrorText(GetSocketError()));
	return 0;
	unguard;
}

INT AUdpLink::ReadData(FIpAddr& Address, void* Data, INT Count)
{
	guard(AUdpLink::ReadData);
	FIpAddr Source;
	const INT Received = Socket != INDEX_NONE ? ReceiveSocketFrom(Socket, Source, Data, Count) : 0;
	if (Received <= 0)
		return 0;
	Address = Source;
	return Received;
	unguard;
}

INT AUdpLink::BindPort(FFrame& Stack, Script::Optional<INT> WantedPort, Script::Optional<UBOOL> UseNextAvailable)
{
	guard(AUdpLink::BindPort);
	return BindLink(Stack, SOCK_DGRAM, WantedPort.Or(0), UseNextAvailable.Or(0));
	unguard;
}
SCRIPT_BODY(AUdpLink, BindPort)

UBOOL AUdpLink::SendText(FFrame& Stack, FIpAddr Address, const FString& Text)
{
	guard(AUdpLink::SendText);
	return SendData(Stack, Address, TCHAR_TO_ANSI(*Text), Text.Len());
	unguard;
}
SCRIPT_BODY(AUdpLink, SendText)

UBOOL AUdpLink::SendBinary(FFrame& Stack, FIpAddr Address, INT Count, Script::TArrayOf<BYTE, 255>& B)
{
	guard(AUdpLink::SendBinary);
	return SendData(Stack, Address, B.Values, LimitBinary(Count));
	unguard;
}
SCRIPT_BODY(AUdpLink, SendBinary)

INT AUdpLink::ReadText(FIpAddr& Address, FString& Text)
{
	guard(AUdpLink::ReadText);
	ANSICHAR Buffer[4096];
	const INT Received = ReadData(Address, Buffer, sizeof(Buffer) - 1);
	Buffer[Received] = 0;
	Text = appFromAnsi(Buffer);
	return Received;
	unguard;
}
SCRIPT_BODY(AUdpLink, ReadText)

INT AUdpLink::ReadBinary(FIpAddr& Address, INT Count, Script::TArrayOf<BYTE, 255>& B)
{
	guard(AUdpLink::ReadBinary);
	return ReadData(Address, B.Values, LimitBinary(Count));
	unguard;
}
SCRIPT_BODY(AUdpLink, ReadBinary)
