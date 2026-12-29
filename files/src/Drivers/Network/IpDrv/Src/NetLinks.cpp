#include "UnIpDrv.h"

// No message of the master server protocol is nearly as long.
static const INT MaxMessage = 1024 * 1024;

// Most of what a link receives in one go, so that nobody can keep the game busy.
static const INT MaxReceiveBlocks = 256;
static const INT MaxReceiveDatagrams = 1024;

static void AddBytes(TArray<BYTE>& Array, const void* Data, INT Count)
{
	if (Count > 0)
		appMemcpy(&Array(Array.Add(Count)), Data, Count);
}

FArchiveTcpWriter::FArchiveTcpWriter(FTcpLink* InLink)
:	Link(InLink)
{
	ArIsSaving = 1;
}

void FArchiveTcpWriter::Serialize(void* V, INT Length)
{
	if (!Data.Num())
		Data.AddZeroed(sizeof(INT));
	AddBytes(Data, V, Length);
}

void FArchiveTcpWriter::Flush()
{
	guard(FArchiveTcpWriter::Flush);
	if (Data.Num())
	{
		const INT Length = Data.Num() - sizeof(INT);
		appMemcpy(&Data(0), &Length, sizeof(Length));
		Link->Send(&Data(0), Data.Num());
		Data.Empty();
	}
	unguard;
}

FArchiveTcpReader::FArchiveTcpReader()
:	Start(0)
,	Left(0)
{
	ArIsLoading = 1;
	ArMaxSerializeSize = MAX_STRING_SERIALIZE_SIZE;
}

void FArchiveTcpReader::Reset()
{
	Data.Empty();
	Start = Left = 0;
	ArIsError = 0;
}

void FArchiveTcpReader::Add(const BYTE* Received, INT Count)
{
	guard(FArchiveTcpReader::Add);
	Data.Remove(0, Start);
	Start = 0;
	AddBytes(Data, Received, Count);
	unguard;
}

UBOOL FArchiveTcpReader::HasMessage()
{
	guard(FArchiveTcpReader::HasMessage);
	if (!Left && !ArIsError && Data.Num() - Start >= (INT)sizeof(INT))
	{
		INT Length;
		appMemcpy(&Length, &Data(Start), sizeof(Length));
		if (Length <= 0 || Length > MaxMessage)
			ArIsError = 1;
		else if (Data.Num() - Start - (INT)sizeof(INT) >= Length)
		{
			Start += sizeof(INT);
			Left = Length;
		}
	}
	return Left && !ArIsError;
	unguard;
}

void FArchiveTcpReader::Serialize(void* V, INT Length)
{
	guard(FArchiveTcpReader::Serialize);
	if (Length <= 0)
		return;
	if (!HasMessage() || Length > Left)
	{
		// The caller must not go on with what was in its memory.
		appMemzero(V, Length);
		ArIsError = 1;
		return;
	}
	appMemcpy(V, &Data(Start), Length);
	Start += Length;
	Left -= Length;
	unguard;
}

UBOOL FArchiveTcpReader::AtEnd()
{
	return !Left;
}

FArchiveUdpReader::FArchiveUdpReader(const BYTE* InData, INT InLength)
:	Data(InData)
,	Left(InLength)
{
	ArIsLoading = 1;
	ArMaxSerializeSize = MAX_STRING_SERIALIZE_SIZE;

	// Starts with the version of the sender.
	INT Version;
	Serialize(&Version, sizeof(Version));
	ArVer = Version;
	ArNetVer = Version | 0x80000000;
}

void FArchiveUdpReader::Serialize(void* V, INT Length)
{
	guard(FArchiveUdpReader::Serialize);
	if (Length <= 0)
		return;
	if (Length > Left)
	{
		appMemzero(V, Length);
		Left = 0;
		ArIsError = 1;
		return;
	}
	appMemcpy(V, Data, Length);
	Data += Length;
	Left -= Length;
	unguard;
}

UBOOL FArchiveUdpReader::AtEnd()
{
	return !Left;
}

FArchiveUdpWriter::FArchiveUdpWriter(FUdpLink* InLink, const FIpAddr& InDestination)
:	Link(InLink)
,	Destination(InDestination)
{
	ArIsSaving = 1;
	Begin();
}

void FArchiveUdpWriter::Begin()
{
	const INT Version = Ver();
	Data.Empty();
	AddBytes(Data, &Version, sizeof(Version));
}

void FArchiveUdpWriter::Serialize(void* V, INT Length)
{
	AddBytes(Data, V, Length);
}

void FArchiveUdpWriter::Flush()
{
	guard(FArchiveUdpWriter::Flush);
	Link->SendTo(Destination, &Data(0), Data.Num());
	Begin();
	unguard;
}

INT FArchiveUdpWriter::Tell()
{
	return Data.Num();
}

FInternetLink::FInternetLink(const FSocketData& InSocketData)
:	SocketData(InSocketData)
,	Released(0)
,	Polling(0)
{
	FString Error;
	if (!InitSockets(Error))
		debugf(TEXT("%s"), *Error);
}

UBOOL FInternetLink::Poll(INT WaitTime)
{
	guard(FInternetLink::Poll);
	++Polling;
	const UBOOL Result = Update(WaitTime);
	--Polling;
	if (Released && !Polling)
		delete this;
	return Result;
	unguard;
}

void FInternetLink::Release()
{
	Released = 1;
	if (!Polling)
		delete this;
}

FUdpLink::FUdpLink()
:	OwnSocket(1)
{
	guard(FUdpLink::FUdpLink);
	SocketData.Socket = OpenSocket(SOCK_DGRAM);
	SetSocketOption(SocketData.Socket, SO_REUSEADDR, 1);
	SetSocketOption(SocketData.Socket, SO_BROADCAST, 1);
	unguard;
}

FUdpLink::FUdpLink(const FSocketData& Shared)
:	FInternetLink(Shared)
,	OwnSocket(0)
{}

FUdpLink::~FUdpLink()
{
	if (OwnSocket)
		CloseSocket(SocketData.Socket);
}

UBOOL FUdpLink::BindPort(INT Port)
{
	guard(FUdpLink::BindPort);
	SocketData.Port = BindSocket(SocketData.Socket, Port);
	if (!SocketData.Port)
		warnf(TEXT("UDP port %i cannot be used: %s"), Port, *GetSocketErrorText(GetSocketError()));
	return SocketData.Port != 0;
	unguard;
}

INT FUdpLink::SendTo(const FIpAddr& Destination, const BYTE* Data, INT Count)
{
	guard(FUdpLink::SendTo);
	const INT Sent = SendSocketTo(SocketData.Socket, Destination, Data, Count);
	if (Sent < 0)
		warnf(TEXT("Nothing was sent to %s: %s"), *Destination.GetString(1), *GetSocketErrorText(GetSocketError()));
	return Sent;
	unguard;
}

UBOOL FUdpLink::Update(INT WaitTime)
{
	guard(FUdpLink::Update);
	if (WaitTime)
		IsSocketReadable(SocketData.Socket, WaitTime);

	BYTE Buffer[4096];
	for (INT Count = 0; Count < MaxReceiveDatagrams && !Released; ++Count)
	{
		FIpAddr Source;
		const INT Received = ReceiveSocketFrom(SocketData.Socket, Source, Buffer, sizeof(Buffer));
		if (Received > 0)
			OnReceivedData(Source, Buffer, Received);
		else if (Received < 0 && !IsSocketPortUnreachable(GetSocketError()))
		{
			if (!IsSocketBusy())
				warnf(TEXT("Nothing can be received on UDP port %i: %s"), SocketData.Port, *GetSocketErrorText(GetSocketError()));
			break;
		}
	}
	return 1;
	unguard;
}

void FTcpLink::Init()
{
	ArSend = new FArchiveTcpWriter(this);
	ArRecv = new FArchiveTcpReader;
	ResolveInfo = NULL;
}

FTcpLink::FTcpLink()
:	LinkState(LINK_Closed)
{
	Init();
}

FTcpLink::FTcpLink(const FSocketData& Accepted)
:	FInternetLink(Accepted)
,	LinkState(LINK_Connected)
{
	Init();
}

FTcpLink::~FTcpLink()
{
	guard(FTcpLink::~FTcpLink);
	Disconnect();
	delete ResolveInfo;
	delete ArSend;
	delete ArRecv;
	unguard;
}

void FTcpLink::Disconnect()
{
	CloseSocket(SocketData.Socket);
	Unsent.Empty();
	LinkState = LINK_Closed;
}

void FTcpLink::Resolve(const TCHAR* HostName)
{
	guard(FTcpLink::Resolve);
	delete ResolveInfo;
	ResolveInfo = NULL;
	const FIpAddr Address = FIpAddr::Parse(HostName, 0);
	if (Address.Addr != INADDR_NONE)
		OnResolved(Address);
	else
		ResolveInfo = new FResolveInfo(HostName);
	unguard;
}

void FTcpLink::Connect(const FIpAddr& Address)
{
	guard(FTcpLink::Connect);
	Disconnect();
	ArRecv->Reset();
	SocketData.Socket = OpenSocket(SOCK_STREAM);
	SetSocketOption(SocketData.Socket, SO_REUSEADDR, 1);
	SocketData.Port = BindSocket(SocketData.Socket, 0);

	// Poll reports what became of it, also if it has failed already.
	if (!SocketData.Port || !ConnectSocket(SocketData.Socket, Address))
		CloseSocket(SocketData.Socket);
	LinkState = LINK_Connecting;
	unguard;
}

void FTcpLink::Close()
{
	if (LinkState == LINK_Connected && Unsent.Num())
		LinkState = LINK_Closing;
	else if (LinkState != LINK_Closing)
		Disconnect();
}

UBOOL FTcpLink::Listen(INT Port)
{
	guard(FTcpLink::Listen);
	Disconnect();
	SocketData.Socket = OpenSocket(SOCK_STREAM);
	SetSocketOption(SocketData.Socket, SO_REUSEADDR, 1);
	SocketData.Port = BindSocket(SocketData.Socket, Port);
	if (!SocketData.Port || listen(SocketData.Socket, SOMAXCONN) != 0)
	{
		warnf(TEXT("TCP port %i cannot be used: %s"), Port, *GetSocketErrorText(GetSocketError()));
		Disconnect();
		return 0;
	}
	LinkState = LINK_Listening;
	return 1;
	unguard;
}

void FTcpLink::WaitForConnections(INT WaitTime)
{
	guard(FTcpLink::WaitForConnections);
	if (LinkState != LINK_Listening || !IsSocketReadable(SocketData.Socket, WaitTime))
		return;
	FIpAddr Address;
	const SOCKET Accepted = AcceptSocket(SocketData.Socket, Address);
	if (Accepted != INVALID_SOCKET)
		OnIncomingConnection(FSocketData(Accepted));
	unguard;
}

void FTcpLink::Send(const BYTE* Data, INT Count)
{
	guard(FTcpLink::Send);
	if (LinkState != LINK_Connected)
		return;
	AddBytes(Unsent, Data, Count);
	SendRest();		// The next Poll finds a lost connection too.
	unguard;
}

UBOOL FTcpLink::SendRest()
{
	guard(FTcpLink::SendRest);
	INT Done = 0;
	UBOOL Alive = 1;
	while (Done < Unsent.Num())
	{
		const INT Sent = SendSocket(SocketData.Socket, &Unsent(Done), Unsent.Num() - Done);
		if (Sent <= 0)
		{
			Alive = IsSocketBusy();
			break;
		}
		Done += Sent;
	}
	Unsent.Remove(0, Done);
	return Alive;
	unguard;
}

UBOOL FTcpLink::ReceiveMore()
{
	guard(FTcpLink::ReceiveMore);
	BYTE Buffer[4096];
	for (INT Block = 0; Block < MaxReceiveBlocks; ++Block)
	{
		const INT Received = ReceiveSocket(SocketData.Socket, Buffer, sizeof(Buffer));
		if (Received <= 0)
			return Received < 0 && IsSocketBusy();
		ArRecv->Add(Buffer, Received);
	}
	return 1;
	unguard;
}

UBOOL FTcpLink::Update(INT WaitTime)
{
	guard(FTcpLink::Update);
	if (ResolveInfo && ResolveInfo->Resolved())
	{
		// The events may look up the next name.
		FResolveInfo* Info = ResolveInfo;
		ResolveInfo = NULL;
		const UBOOL Failed = Info->GetError() != NULL;
		const FIpAddr Address(Info->GetAddr(), 0);
		delete Info;
		if (Failed)
			OnResolveFailed();
		else
			OnResolved(Address);
		return 1;
	}

	switch (LinkState)
	{
	case LINK_Connecting:
		switch (GetConnectResult(SocketData.Socket, WaitTime))
		{
		case CONNECT_Done:
			LinkState = LINK_Connected;
			OnConnectionSucceeded();
			break;
		case CONNECT_Failed:
			Disconnect();
			OnConnectionFailed();
			break;
		default:
			break;
		}
		return 1;

	case LINK_Connected:
		{
			if (WaitTime && !Unsent.Num())
				IsSocketReadable(SocketData.Socket, WaitTime);
			const UBOOL Sent = SendRest();
			const UBOOL Received = ReceiveMore();
			if (DataAvailable())
				OnDataReceived();
			// The events may have closed the link or opened another connection.
			const UBOOL Broken = ArRecv->IsError();
			if (Released || LinkState != LINK_Connected || (Sent && Received && !Broken))
				return 1;
			if (Broken)
				debugf(TEXT("A connection is closed because of data that make no sense"));
			Disconnect();
			OnClosed();
		}
		return 1;

	case LINK_Closing:
		if (WaitTime)
			IsSocketWritable(SocketData.Socket, WaitTime);
		if (!SendRest() || !Unsent.Num())
			Disconnect();
		return 1;

	default:
		return 0;
	}
	unguard;
}
