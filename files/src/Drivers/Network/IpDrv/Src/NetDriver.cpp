#include "UnIpDrv.h"
#include "NetDriver.h"

// What the other side can receive, and what the protocols below add to it (IP, UDP and the line).
static const INT MaxSentPacket = 512;
static const INT MaxReceivedPacket = 576;
static const INT PacketHeaders = 20 + 8 + 4;

static const INT MaxPacketsPerTick = 8192;
static const INT DefaultConnectionsPerMinute = 5;

// Those who have not logged in yet. Anybody can send packets from addresses that are not theirs, each one makes a connection.
static const INT MaxStrangers = 32;

IMPLEMENT_CLASS(UTcpipConnection);

UTcpipConnection::UTcpipConnection(SOCKET InSocket, UNetDriver* InDriver, const FIpAddr& InRemoteAddr, EConnectionState InState, const FURL& InURL)
:	UNetConnection(InDriver, InURL)
,	RemoteAddr(InRemoteAddr)
,	Socket(InSocket)
,	ResolveInfo(NULL)
,	OpenedTime(appSeconds())
{
	guard(UTcpipConnection::UTcpipConnection);
	State = InState;
	MaxPacket = MaxSentPacket;
	PacketOverhead = PacketHeaders;
	InitOut();

	// A server knows the address from the first packet, a client has only the name.
	if (RemoteAddr.Addr == INADDR_ANY)
	{
		const FIpAddr Address = FIpAddr::Parse(*InURL.Host, RemoteAddr.Port);
		if (Address.Addr != INADDR_NONE)
			RemoteAddr = Address;
		else
			ResolveInfo = new FResolveInfo(*InURL.Host);
	}
	unguard;
}

void UTcpipConnection::Destroy()
{
	delete ResolveInfo;
	ResolveInfo = NULL;
	Super::Destroy();
}

void UTcpipConnection::LowLevelSend(void* Data, INT Count)
{
	guard(UTcpipConnection::LowLevelSend);
	if (ResolveInfo)
	{
		if (!ResolveInfo->Resolved())
			return;		// Reliable data are sent again.
		if (ResolveInfo->GetError())
		{
			debugf(TEXT("%s was not found: %s"), ResolveInfo->GetHostName(), ResolveInfo->GetError());
			State = USOCK_Closed;
		}
		else
		{
			RemoteAddr.Addr = ResolveInfo->GetAddr();
			debugf(TEXT("Resolved %s (%s)"), ResolveInfo->GetHostName(), *RemoteAddr.GetString(0));
		}
		delete ResolveInfo;
		ResolveInfo = NULL;
	}
	if (RemoteAddr.Addr == INADDR_ANY)
		return;

	FUNC_CLOCK(SendCycles, Driver->SendCycles);
	SendSocketTo(Socket, RemoteAddr, Data, Count);
	unguard;
}

FString UTcpipConnection::LowLevelGetRemoteAddress()
{
	return RemoteAddr.GetString(1);
}

FString UTcpipConnection::LowLevelDescribe()
{
	guard(UTcpipConnection::LowLevelDescribe);
	const TCHAR* Name = State == USOCK_Pending ? TEXT("Pending") : State == USOCK_Open ? TEXT("Open") : State == USOCK_Closed ? TEXT("Closed") : TEXT("Invalid");
	return FString::Printf(TEXT("%s %s state: %s"), *URL.Host, *RemoteAddr.GetString(1), Name);
	unguard;
}

IMPLEMENT_CLASS(UTcpNetDriver);

UTcpNetDriver::UTcpNetDriver()
:	LocalAddr(0, 0)
,	Socket(INVALID_SOCKET)
{}

void UTcpNetDriver::StaticConstructor()
{
	guard(UTcpNetDriver::StaticConstructor);
	Script::Setting<UBoolProperty>(this, TEXT("AllowPlayerPortUnreach"), AllowPlayerPortUnreach, TEXT("Client"));
	Script::Setting<UBoolProperty>(this, TEXT("LogPortUnreach"), LogPortUnreach, TEXT("Client"));
	Script::Setting<UIntProperty>(this, TEXT("MaxConnPerIPPerMinute"), MaxConnPerIPPerMinute, TEXT("Client"));
	Script::Setting<UBoolProperty>(this, TEXT("LogMaxConnPerIPPerMin"), LogMaxConnPerIPPerMin, TEXT("Client"));
	unguard;
}

UBOOL UTcpNetDriver::Open(UBOOL Client, FURL& URL, FString& Error)
{
	guard(UTcpNetDriver::Open);
	if (!InitSockets(Error))
		return 0;
	LowLevelDestroy();
	Socket = OpenSocket(SOCK_DGRAM);
	SetSocketOption(Socket, SO_BROADCAST, 1);
	SetSocketOption(Socket, SO_REUSEADDR, 1);
#ifdef __linux__
	// Tells us when a player is gone.
	const INT On = 1;
	setsockopt(Socket, SOL_IP, IP_RECVERR, &On, sizeof(On));
#endif

	// The game looks at the socket once in a frame, so the system has to keep what arrives in between.
	const INT QueueSize = Client ? 0x8000 : 0x20000;
	SetSocketOption(Socket, SO_RCVBUF, QueueSize);
	SetSocketOption(Socket, SO_SNDBUF, QueueSize);

	const UBOOL FixedPort = !Client && Parse(appCmdLine(), TEXT("PORT="), URL.Port);
	const INT Port = Client ? 0 : URL.Port;
	if (!BindSocket(Socket, Port, FixedPort ? 1 : 20))
	{
		Error = FString::Printf(TEXT("UDP port %i cannot be used: %s"), Port, *GetSocketErrorText(GetSocketError()));
		CloseSocket(Socket);
		return 0;
	}
	sockaddr_in Bound = {};
	socklen_t Size = sizeof(Bound);
	getsockname(Socket, (sockaddr*)&Bound, &Size);
	LocalAddr = FIpAddr(Bound);
	return 1;
	unguard;
}

UBOOL UTcpNetDriver::InitConnect(FNetworkNotify* InNotify, FURL& ConnectURL, FString& Error)
{
	guard(UTcpNetDriver::InitConnect);
	const UBOOL bReady = Super::InitConnect(InNotify, ConnectURL, Error) && Open(1, ConnectURL, Error);
	if (bReady)
	{
		// The address stays open until the name of the server is resolved, only the port is known.
		const FIpAddr Server(INADDR_ANY, ConnectURL.Port);
		UTcpipConnection* Connection = new UTcpipConnection(Socket, this, Server, USOCK_Pending, ConnectURL);
		ServerConnection = Connection;
		Connection->CreateChannel(CHTYPE_Control, 1, 0);
		debugf(NAME_DevNet, TEXT("Joining from UDP port %i with %i bytes per second"), LocalAddr.Port, Connection->CurrentNetSpeed);
	}
	return bReady;
	unguard;
}

UBOOL UTcpNetDriver::InitListen(FNetworkNotify* InNotify, FURL& LocalURL, FString& Error)
{
	guard(UTcpNetDriver::InitListen);
	const UBOOL bReady = Super::InitListen(InNotify, LocalURL, Error) && Open(0, LocalURL, Error);
	if (bReady)
	{
		// Tell the level where it can be reached: the port may be another one than asked for.
		LocalURL.Port = LocalAddr.Port;
		LocalURL.Host = LocalAddr.GetString(0);
		debugf(NAME_DevNet, TEXT("Waiting for players on UDP port %i"), LocalAddr.Port);
	}
	return bReady;
	unguard;
}

UTcpipConnection* UTcpNetDriver::FindConnection(const FIpAddr& Address)
{
	guard(UTcpNetDriver::FindConnection);
	UTcpipConnection* Server = (UTcpipConnection*)ServerConnection;
	if (Server && Server->RemoteAddr == Address)
		return Server;
	for (INT Index = 0; Index < ClientConnections.Num(); ++Index)
	{
		UTcpipConnection* Client = (UTcpipConnection*)ClientConnections(Index);
		if (Client->RemoteAddr == Address)
			return Client;
	}
	return NULL;
	unguard;
}

UTcpipConnection* UTcpNetDriver::AcceptConnection(const FIpAddr& Address)
{
	guard(UTcpNetDriver::AcceptConnection);
	INT Recent = 0, NumStrangers = 0;
	UTcpipConnection* OldestStranger = NULL;
	for (INT Index = 0; Index < ClientConnections.Num(); ++Index)
	{
		UTcpipConnection* Client = (UTcpipConnection*)ClientConnections(Index);
		if (Client->RemoteAddr.Addr == Address.Addr && Client->OpenedTime > appSeconds() - 60.0)
			++Recent;
		if (Client->bPassedChallenge)
			continue;
		++NumStrangers;
		if (!OldestStranger || Client->OpenedTime < OldestStranger->OpenedTime)
			OldestStranger = Client;
	}
	const INT Limit = MaxConnPerIPPerMinute ? MaxConnPerIPPerMinute : DefaultConnectionsPerMinute;
	if (Recent >= Limit)
	{
		if (LogMaxConnPerIPPerMin)
			debugf(TEXT("More than %i logins per minute from %s are ignored"), Limit, *Address.GetString(0));
		return NULL;
	}
	if (Notify->NotifyAcceptingConnection() != ACCEPTC_Accept)
		return NULL;
	if (NumStrangers >= MaxStrangers)
		delete OldestStranger;

	UTcpipConnection* Client = new UTcpipConnection(Socket, this, Address, USOCK_Open, FURL());
	Client->URL.Host = Address.GetString(0);
	Notify->NotifyAcceptedConnection(Client);
	ClientConnections.AddItem(Client);
	return Client;
	unguard;
}

// The computer of a player says that the game does not run there any more. Or somebody else says so in its name.
void UTcpNetDriver::HandleUnreachable(const FIpAddr& Address)
{
	guard(UTcpNetDriver::HandleUnreachable);
	UTcpipConnection* Connection = FindConnection(Address);
	if (LogPortUnreach)
		debugf(TEXT("%s does not receive our packets"), *Address.GetString(1));
	if (Connection && Connection != ServerConnection && (Connection->State != USOCK_Open || !AllowPlayerPortUnreach))
		delete Connection;
	unguard;
}

void UTcpNetDriver::TickDispatch(FLOAT DeltaTime)
{
	guard(UTcpNetDriver::TickDispatch);
	Super::TickDispatch(DeltaTime);

	BYTE Data[MaxReceivedPacket];
	for (INT Count = 0; Count < MaxPacketsPerTick && Socket != INVALID_SOCKET; ++Count)
	{
		FIpAddr Address;
		INT Size;
		{
			FUNC_CLOCK(ReceiveCycles, RecvCycles);
			Size = ReceiveSocketFrom(Socket, Address, Data, sizeof(Data));
		}
		if (Size < 0)
		{
			if (IsSocketBusy())
				break;
			const INT Error = GetSocketError();
#ifdef __linux__
			// Only the queue of the errors knows whose packet it was.
			sockaddr_in Remote = {};
			socklen_t RemoteSize = sizeof(Remote);
			if (recvfrom(Socket, NULL, 0, MSG_ERRQUEUE, (sockaddr*)&Remote, &RemoteSize) >= 0)
				Address = FIpAddr(Remote);
#endif
			if (IsSocketPortUnreachable(Error))
				HandleUnreachable(Address);
			continue;
		}

		UTcpipConnection* Connection = FindConnection(Address);
		if (!Connection)
			Connection = AcceptConnection(Address);
		if (Connection)
		{
			UpdateLastReceiveTime();
			Connection->ReceivedRawPacket(Data, Size);
		}
	}
	unguard;
}

FString UTcpNetDriver::LowLevelGetNetworkNumber()
{
	return LocalAddr.GetString(0);
}

void UTcpNetDriver::LowLevelDestroy()
{
	CloseSocket(Socket);
}

FSocketData UTcpNetDriver::GetSocketData()
{
	return FSocketData(Socket);
}
