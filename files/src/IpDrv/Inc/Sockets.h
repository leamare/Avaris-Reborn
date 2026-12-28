// Sockets in the same words for Windows and Unix, addresses, and the search for the address of a name.
#pragma once

#ifndef _WIN32
typedef int SOCKET;
#define INVALID_SOCKET	-1
#define SOCKET_ERROR	-1
#endif

// An address as the scripts know it (InternetLink.IpAddr).
struct IPDRV_API FIpAddr
{
	DWORD	Addr;		// 127.0.0.1 is 0x7f000001.
	DWORD	Port;

	FIpAddr() {}
	FIpAddr(DWORD InAddr, DWORD InPort) : Addr(InAddr), Port(InPort) {}
	static FIpAddr Parse(const TCHAR* Text, INT InPort);	// INADDR_NONE if the text is not an address.
	FIpAddr(const sockaddr_in& Address);

	UBOOL operator==(const FIpAddr& Other) const	{ return Addr == Other.Addr && Port == Other.Port; }
	FString GetString(UBOOL ShowPort) const;
	sockaddr_in GetSockAddr() const;

	friend FArchive& operator<<(FArchive& Ar, FIpAddr& Address)	{ return Ar << Address.Addr << Address.Port; }
};

// A socket and the port that it has.
struct IPDRV_API FSocketData
{
	SOCKET	Socket;
	INT		Port;

	FSocketData(SOCKET InSocket = INVALID_SOCKET);
};

// Must have succeeded before anything else here is used. Also makes the names of the script events.
UBOOL	InitSockets(FString& Error);
extern UBOOL GIpDrvInitialized;

INT		GetSocketError();
FString	GetSocketErrorText(INT Code);
UBOOL	IsSocketBusy();						// The last call did not fail, it has only nothing to do now.
UBOOL	IsSocketPortUnreachable(INT Code);	// Nobody listens where the last datagrams went to.

SOCKET	OpenSocket(INT Type);				// SOCK_STREAM or SOCK_DGRAM; it does not wait.
void	CloseSocket(SOCKET& Socket);
UBOOL	SetSocketWaiting(SOCKET Socket, UBOOL Waiting);
UBOOL	SetSocketOption(SOCKET Socket, INT Option, INT Value);
INT		BindSocket(SOCKET Socket, INT Port, INT Attempts = 1);	// Tries the following ports too; returns the port or 0.
UBOOL	ConnectSocket(SOCKET Socket, const FIpAddr& Address);
INT		SendSocket(SOCKET Socket, const void* Data, INT Count);
INT		SendSocketTo(SOCKET Socket, const FIpAddr& Address, const void* Data, INT Count);
INT		ReceiveSocket(SOCKET Socket, void* Data, INT Count);
INT		ReceiveSocketFrom(SOCKET Socket, FIpAddr& Address, void* Data, INT Count);
SOCKET	AcceptSocket(SOCKET Socket, FIpAddr& Address);
UBOOL	IsSocketReadable(SOCKET Socket, INT Seconds = 0);
UBOOL	IsSocketWritable(SOCKET Socket, INT Seconds = 0);

enum EConnectResult { CONNECT_Pending, CONNECT_Failed, CONNECT_Done };
EConnectResult GetConnectResult(SOCKET Socket, INT Seconds = 0);

FIpAddr	GetLocalAddress();					// Of this computer, or the one from -MULTIHOME=.

// Looks up the address of a host in a thread of its own.
class FResolveInfo
{
public:
	FResolveInfo(const TCHAR* HostName);
	~FResolveInfo();						// Does not wait for the thread.

	UBOOL			Resolved() const;
	const TCHAR*	GetError() const;		// NULL without one.
	DWORD			GetAddr() const;
	const TCHAR*	GetHostName() const;

private:
	FResolveInfo(const FResolveInfo&);
	void operator=(const FResolveInfo&);

	struct FLookup* Lookup;
};
