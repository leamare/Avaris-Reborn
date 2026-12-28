// Connections for the engine's own protocols: messages over TCP and datagrams over UDP, both read and written as archives.
#pragma once

class FTcpLink;
class FUdpLink;

// Collects one message and sends it with its length in front.
struct IPDRV_API FArchiveTcpWriter : public FArchive
{
	FArchiveTcpWriter(FTcpLink* InLink);
	virtual void Serialize(void* V, INT Length);
	virtual void Flush();

private:
	FTcpLink*		Link;
	TArray<BYTE>	Data;
};

// Reads the messages that have arrived completely. They follow each other without a gap.
struct IPDRV_API FArchiveTcpReader : public FArchive
{
	FArchiveTcpReader();
	virtual void Serialize(void* V, INT Length);
	virtual UBOOL AtEnd();						// Of a message.

	void Add(const BYTE* Received, INT Count);
	UBOOL HasMessage();
	void Reset();

private:
	TArray<BYTE>	Data;
	INT				Start;						// What is before this was read.
	INT				Left;						// Of the current message.
};

struct IPDRV_API FArchiveUdpReader : public FArchive
{
	FArchiveUdpReader(const BYTE* InData, INT InLength);
	virtual void Serialize(void* V, INT Length);
	virtual UBOOL AtEnd();

private:
	const BYTE*		Data;
	INT				Left;
};

// Every Flush sends one datagram.
struct IPDRV_API FArchiveUdpWriter : public FArchive
{
	FArchiveUdpWriter(FUdpLink* InLink, const FIpAddr& InDestination);
	virtual void Serialize(void* V, INT Length);
	virtual void Flush();
	virtual INT Tell();

private:
	void Begin();

	FUdpLink*		Link;
	FIpAddr			Destination;
	TArray<BYTE>	Data;
};

// What the links have in common.
class IPDRV_API FInternetLink
{
public:
	FInternetLink(const FSocketData& InSocketData = FSocketData());
	virtual ~FInternetLink() {}

	UBOOL Poll(INT WaitTime = 0);				// Does the work and calls the events. The time is in seconds.
	void Release();								// Deletes the link, also when one of its own events asks for it.

protected:
	virtual UBOOL Update(INT WaitTime) = 0;

	FSocketData		SocketData;
	UBOOL			Released;

private:
	FInternetLink(const FInternetLink&);
	void operator=(const FInternetLink&);

	INT				Polling;
};

class IPDRV_API FUdpLink : public FInternetLink
{
public:
	FUdpLink();
	FUdpLink(const FSocketData& Shared);		// Uses the socket of someone else.
	virtual ~FUdpLink();

	UBOOL BindPort(INT Port = 0);
	INT SendTo(const FIpAddr& Destination, const BYTE* Data, INT Count);

protected:
	virtual UBOOL Update(INT WaitTime);
	virtual void OnReceivedData(FIpAddr Source, BYTE* Data, INT Count) = 0;

private:
	UBOOL			OwnSocket;
};

enum ETcpLinkState
{
	LINK_Closed,
	LINK_Listening,
	LINK_Connecting,
	LINK_Connected,
	LINK_Closing,								// Sends the rest and closes.
};

class IPDRV_API FTcpLink : public FInternetLink
{
public:
	FTcpLink();
	FTcpLink(const FSocketData& Accepted);
	virtual ~FTcpLink();

	void Resolve(const TCHAR* HostName);
	void Connect(const FIpAddr& Address);
	void Close();
	UBOOL Listen(INT Port);
	void WaitForConnections(INT WaitTime);
	void Send(const BYTE* Data, INT Count);
	UBOOL DataAvailable()						{ return !Released && ArRecv->HasMessage(); }

	ETcpLinkState		LinkState;
	FArchiveTcpWriter*	ArSend;
	FArchiveTcpReader*	ArRecv;

protected:
	virtual UBOOL Update(INT WaitTime);

	virtual void OnResolved(FIpAddr Address) {}
	virtual void OnResolveFailed() {}
	virtual void OnIncomingConnection(FSocketData Accepted)	{ CloseSocket(Accepted.Socket); }
	virtual void OnConnectionSucceeded() {}
	virtual void OnConnectionFailed() {}
	virtual void OnClosed() {}					// By the other side, or because it sent nonsense.
	virtual void OnDataReceived() {}

private:
	void Init();
	void Disconnect();
	UBOOL SendRest();							// Returns 0 if the connection is lost.
	UBOOL ReceiveMore();

	FResolveInfo*	ResolveInfo;
	TArray<BYTE>	Unsent;
};
