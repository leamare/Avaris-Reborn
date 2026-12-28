#include "UnIpDrv.h"

#include <atomic>
#include <stdio.h>
#include <stdlib.h>
#ifndef _WIN32
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#endif

UBOOL GIpDrvInitialized;

UBOOL InitSockets(FString& Error)
{
	guard(InitSockets);
	if (GIpDrvInitialized)
		return 1;

#define NAMES_ONLY
#define AUTOGENERATE_NAME(name) IPDRV_##name = FName(TEXT(#name), FNAME_Intrinsic);
#define AUTOGENERATE_FUNCTION(cls, idx, name)
#include "IpDrvClasses.h"
#undef AUTOGENERATE_FUNCTION
#undef AUTOGENERATE_NAME
#undef NAMES_ONLY

#ifdef _WIN32
	WSADATA Data;
	if (const INT Code = WSAStartup(MAKEWORD(2, 2), &Data))
	{
		Error = FString::Printf(TEXT("WinSock cannot be started: %s"), *GetSocketErrorText(Code));
		return 0;
	}
#endif
	GIpDrvInitialized = 1;
	return 1;
	unguard;
}

INT GetSocketError()
{
#ifdef _WIN32
	return WSAGetLastError();
#else
	return errno;
#endif
}

FString GetSocketErrorText(INT Code)
{
#ifdef _WIN32
	return FString::Printf(TEXT("WinSock error %i"), Code);
#else
	return FString(appFromAnsi(strerror(Code)));
#endif
}

UBOOL IsSocketBusy()
{
	const INT Code = GetSocketError();
#ifdef _WIN32
	return Code == WSAEWOULDBLOCK;
#else
	return Code == EAGAIN || Code == EWOULDBLOCK || Code == EINPROGRESS || Code == EINTR;
#endif
}

UBOOL IsSocketPortUnreachable(INT Code)
{
#ifdef _WIN32
	return Code == WSAECONNRESET;
#else
	return Code == ECONNREFUSED;
#endif
}

SOCKET OpenSocket(INT Type)
{
	SOCKET Socket = socket(AF_INET, Type, 0);
	if (Socket != INVALID_SOCKET && !SetSocketWaiting(Socket, 0))
		CloseSocket(Socket);
	return Socket;
}

void CloseSocket(SOCKET& Socket)
{
	if (Socket == INVALID_SOCKET)
		return;
#ifdef _WIN32
	closesocket(Socket);
#else
	close(Socket);
#endif
	Socket = INVALID_SOCKET;
}

UBOOL SetSocketWaiting(SOCKET Socket, UBOOL Waiting)
{
#ifdef _WIN32
	u_long NoWaiting = !Waiting;
	return ioctlsocket(Socket, FIONBIO, &NoWaiting) == 0;
#else
	const int Flags = fcntl(Socket, F_GETFL, 0);
	return Flags != -1 && fcntl(Socket, F_SETFL, Waiting ? Flags & ~O_NONBLOCK : Flags | O_NONBLOCK) == 0;
#endif
}

UBOOL SetSocketOption(SOCKET Socket, INT Option, INT Value)
{
	return setsockopt(Socket, SOL_SOCKET, Option, (const char*)&Value, sizeof(Value)) == 0;
}

// The address from -MULTIHOME=, a port behind it does not matter. With one that is wrong, all addresses.
static UBOOL FindHomeAddress(FIpAddr& Address)
{
	TCHAR Home[64];
	if (!Parse(appCmdLine(), TEXT("MULTIHOME="), Home, ARRAY_COUNT(Home)))
		return 0;
	if (TCHAR* Port = appStrchr(Home, ':'))
		*Port = 0;
	Address = FIpAddr::Parse(Home, 0);
	if (Address.Addr == INADDR_NONE)
	{
		debugf(TEXT("%s is not an IP address, -MULTIHOME= is ignored"), Home);
		Address.Addr = INADDR_ANY;
	}
	return 1;
}

INT BindSocket(SOCKET Socket, INT Port, INT Attempts)
{
	guard(BindSocket);
	// All addresses of the computer, unless the player wants one of them.
	FIpAddr Address(INADDR_ANY, 0);
	if (!FindHomeAddress(Address) && ParseParam(appCmdLine(), TEXT("PRIMARYNET")))
		Address = GetLocalAddress();

	for (; Attempts > 0 && Port >= 0 && Port <= 65535; --Attempts, ++Port)
	{
		Address.Port = Port;
		const sockaddr_in Bound = Address.GetSockAddr();
		if (bind(Socket, (const sockaddr*)&Bound, sizeof(Bound)) == 0)
			return FSocketData(Socket).Port;
	}
	return 0;
	unguard;
}

UBOOL ConnectSocket(SOCKET Socket, const FIpAddr& Address)
{
	const sockaddr_in Remote = Address.GetSockAddr();
	return connect(Socket, (const sockaddr*)&Remote, sizeof(Remote)) == 0 || IsSocketBusy();
}

INT SendSocket(SOCKET Socket, const void* Data, INT Count)
{
#ifdef _WIN32
	return send(Socket, (const char*)Data, Count, 0);
#else
	return send(Socket, Data, Count, MSG_NOSIGNAL);
#endif
}

INT SendSocketTo(SOCKET Socket, const FIpAddr& Address, const void* Data, INT Count)
{
	const sockaddr_in Remote = Address.GetSockAddr();
	return sendto(Socket, (const char*)Data, Count, 0, (const sockaddr*)&Remote, sizeof(Remote));
}

INT ReceiveSocket(SOCKET Socket, void* Data, INT Count)
{
	return recv(Socket, (char*)Data, Count, 0);
}

INT ReceiveSocketFrom(SOCKET Socket, FIpAddr& Address, void* Data, INT Count)
{
	sockaddr_in Remote = {};
	socklen_t Size = sizeof(Remote);
	const INT Received = recvfrom(Socket, (char*)Data, Count, 0, (sockaddr*)&Remote, &Size);
	Address = FIpAddr(Remote);
	return Received;
}

SOCKET AcceptSocket(SOCKET Socket, FIpAddr& Address)
{
	sockaddr_in Remote = {};
	socklen_t Size = sizeof(Remote);
	SOCKET Accepted = accept(Socket, (sockaddr*)&Remote, &Size);
	if (Accepted != INVALID_SOCKET && !SetSocketWaiting(Accepted, 0))
		CloseSocket(Accepted);
	Address = FIpAddr(Remote);
	return Accepted;
}

// Whether the socket is ready; also says yes if it has failed.
static UBOOL WaitForSocket(SOCKET Socket, UBOOL Writing, INT Seconds)
{
	if (Socket == INVALID_SOCKET)
		return 0;
#ifdef _WIN32
	fd_set Sockets, Failed;
	FD_ZERO(&Sockets);
	FD_ZERO(&Failed);
	FD_SET(Socket, &Sockets);
	FD_SET(Socket, &Failed);
	timeval Time = { Seconds, 0 };
	return select(0, Writing ? NULL : &Sockets, Writing ? &Sockets : NULL, &Failed, &Time) > 0;
#else
	pollfd Wanted = { Socket, (short)(Writing ? POLLOUT : POLLIN), 0 };
	return poll(&Wanted, 1, Seconds * 1000) > 0;
#endif
}

UBOOL IsSocketReadable(SOCKET Socket, INT Seconds)
{
	return WaitForSocket(Socket, 0, Seconds);
}

UBOOL IsSocketWritable(SOCKET Socket, INT Seconds)
{
	return WaitForSocket(Socket, 1, Seconds);
}

EConnectResult GetConnectResult(SOCKET Socket, INT Seconds)
{
	if (!IsSocketWritable(Socket, Seconds))
		return Socket == INVALID_SOCKET ? CONNECT_Failed : CONNECT_Pending;
	int Code = 0;
	socklen_t Size = sizeof(Code);
	return getsockopt(Socket, SOL_SOCKET, SO_ERROR, (char*)&Code, &Size) == 0 && Code == 0 ? CONNECT_Done : CONNECT_Failed;
}

FSocketData::FSocketData(SOCKET InSocket)
:	Socket(InSocket)
,	Port(0)
{
	sockaddr_in Local = {};
	socklen_t Size = sizeof(Local);
	if (Socket != INVALID_SOCKET && getsockname(Socket, (sockaddr*)&Local, &Size) == 0)
		Port = ntohs(Local.sin_port);
}

// Not a constructor: FIpAddr(0, 0) would take it, with no text.
FIpAddr FIpAddr::Parse(const TCHAR* Text, INT InPort)
{
	FIpAddr Result(INADDR_NONE, InPort);
	unsigned int Part[4];
	int Length = 0;
	const ANSICHAR* Ansi = appToAnsi(Text);
	if (sscanf(Ansi, "%3u.%3u.%3u.%3u%n", &Part[0], &Part[1], &Part[2], &Part[3], &Length) == 4 && !Ansi[Length]
		&& Part[0] < 256 && Part[1] < 256 && Part[2] < 256 && Part[3] < 256)
		Result.Addr = Part[0] << 24 | Part[1] << 16 | Part[2] << 8 | Part[3];
	return Result;
}

FIpAddr::FIpAddr(const sockaddr_in& Address)
:	Addr(ntohl(Address.sin_addr.s_addr))
,	Port(ntohs(Address.sin_port))
{}

sockaddr_in FIpAddr::GetSockAddr() const
{
	sockaddr_in Result = {};
	Result.sin_family = AF_INET;
	Result.sin_port = htons((_WORD)Port);
	Result.sin_addr.s_addr = htonl(Addr);
	return Result;
}

FString FIpAddr::GetString(UBOOL ShowPort) const
{
	const FString Host = FString::Printf(TEXT("%i.%i.%i.%i"), Addr >> 24, Addr >> 16 & 255, Addr >> 8 & 255, Addr & 255);
	return ShowPort ? FString::Printf(TEXT("%s:%i"), *Host, Port) : Host;
}

// Returns an error or an empty string. Runs in any thread, so it keeps away from the engine.
static void FindAddress(const char* Host, DWORD& Addr, char* Error, size_t ErrorSize)
{
	addrinfo Wanted = {}, *Found = NULL;
	Wanted.ai_family = AF_INET;
	Wanted.ai_socktype = SOCK_DGRAM;
	const int Code = getaddrinfo(Host, NULL, &Wanted, &Found);
	if (Code == 0 && Found)
		Addr = ntohl(((sockaddr_in*)Found->ai_addr)->sin_addr.s_addr);
	else
#ifdef _WIN32
		snprintf(Error, ErrorSize, "WinSock error %i", Code);
#else
		snprintf(Error, ErrorSize, "%s", gai_strerror(Code));
#endif
	if (Found)
		freeaddrinfo(Found);
}

FIpAddr GetLocalAddress()
{
	guard(GetLocalAddress);
	FIpAddr Address(INADDR_ANY, 0);
	if (FindHomeAddress(Address))
		return Address;
	char Host[256] = "", Error[128] = "";
	if (gethostname(Host, sizeof(Host) - 1) == 0)
		FindAddress(Host, Address.Addr, Error, sizeof(Error));
	if (*Error)
		debugf(TEXT("The address of this computer is not known (%s)"), appFromAnsi(Error));
	return Address;
	unguard;
}

// Belongs to the thread and to the one who asked, whoever needs it longer. Not allocated by the engine,
// whose memory functions are only for its own thread.
struct FLookup
{
	std::atomic<INT>	Users;
	std::atomic<bool>	Done;
	DWORD				Addr;
	char				Host[256];
	char				Error[128];

	void Release()
	{
		if (--Users == 0)
			free(this);
	}

	void Run()
	{
		FindAddress(Host, Addr, Error, sizeof(Error));
		Done = true;
		Release();
	}
};

#ifdef _WIN32
static DWORD WINAPI RunLookup(void* Lookup)
{
	((FLookup*)Lookup)->Run();
	return 0;
}
#else
static void* RunLookup(void* Lookup)
{
	((FLookup*)Lookup)->Run();
	return NULL;
}
#endif

FResolveInfo::FResolveInfo(const TCHAR* HostName)
:	Lookup((FLookup*)calloc(1, sizeof(FLookup)))
{
	guard(FResolveInfo::FResolveInfo);
	check(Lookup);
	debugf(TEXT("Resolving %s..."), HostName);
	Lookup->Users = 2;
	// It may come from a server. No host has a longer name.
	snprintf(Lookup->Host, sizeof(Lookup->Host), "%s", appToAnsi(HostName));

#ifdef _WIN32
	const HANDLE Thread = CreateThread(NULL, 0, RunLookup, Lookup, 0, NULL);
	const bool Started = Thread != NULL;
	if (Started)
		CloseHandle(Thread);
#else
	pthread_t Thread;
	const bool Started = pthread_create(&Thread, NULL, RunLookup, Lookup) == 0;
	if (Started)
		pthread_detach(Thread);
#endif
	if (!Started)
	{
		snprintf(Lookup->Error, sizeof(Lookup->Error), "no thread");
		Lookup->Done = true;
		Lookup->Release();
	}
	unguard;
}

FResolveInfo::~FResolveInfo()
{
	Lookup->Release();
}

UBOOL FResolveInfo::Resolved() const
{
	return Lookup->Done;
}

const TCHAR* FResolveInfo::GetError() const
{
	return *Lookup->Error ? appFromAnsi(Lookup->Error) : NULL;
}

DWORD FResolveInfo::GetAddr() const
{
	return Lookup->Addr;
}

const TCHAR* FResolveInfo::GetHostName() const
{
	return appFromAnsi(Lookup->Host);
}
