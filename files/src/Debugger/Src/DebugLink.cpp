// The connection between the editor and a game that it follows.
#include "DebugLink.h"

#include <string.h>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET FHandle;
static void CloseHandleOf(long long Handle)	{ closesocket((FHandle)Handle); }
static bool IsWaiting()						{ return WSAGetLastError() == WSAEWOULDBLOCK; }
enum { SendFlags = 0 };
#else
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
typedef int FHandle;
static void CloseHandleOf(long long Handle)	{ close((FHandle)Handle); }
static bool IsWaiting()						{ return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR; }
enum { SendFlags = MSG_NOSIGNAL };
#endif

static const unsigned int MaxMessage = 16 << 20;

static long long MakeSocket()
{
#ifdef _WIN32
	static bool bStarted = false;
	WSADATA Data;
	if (!bStarted && WSAStartup(MAKEWORD(2, 2), &Data))
		return -1;
	bStarted = true;
	const SOCKET Handle = socket(AF_INET, SOCK_STREAM, 0);
	return Handle == INVALID_SOCKET ? -1 : (long long)Handle;
#else
	return socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
#endif
}

static sockaddr_in LocalAddress(int Port)
{
	sockaddr_in Address;
	memset(&Address, 0, sizeof(Address));
	Address.sin_family = AF_INET;
	Address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	Address.sin_port = htons((unsigned short)Port);
	return Address;
}

static void DoNotBlock(long long Handle)
{
#ifdef _WIN32
	u_long bYes = 1;
	ioctlsocket((FHandle)Handle, FIONBIO, &bYes);
#else
	fcntl((FHandle)Handle, F_SETFL, fcntl((FHandle)Handle, F_GETFL, 0) | O_NONBLOCK);
#endif
}

// Whether something can be read, or written, within that time.
static bool IsReady(long long Handle, bool bWrite, int Milliseconds)
{
	fd_set Set;
	FD_ZERO(&Set);
	FD_SET((FHandle)Handle, &Set);
	timeval Time = { Milliseconds / 1000, (Milliseconds % 1000) * 1000 };
	return select((int)Handle + 1, bWrite ? NULL : &Set, bWrite ? &Set : NULL, NULL, &Time) > 0;
}

int FDebugLink::Listen()
{
	Close();
	Listener = MakeSocket();
	if (Listener == None)
		return 0;
	sockaddr_in Address = LocalAddress(0);
	socklen_t Size = sizeof(Address);
	if (bind((FHandle)Listener, (sockaddr*)&Address, sizeof(Address)) || listen((FHandle)Listener, 1)
		|| getsockname((FHandle)Listener, (sockaddr*)&Address, &Size))
	{
		Close();
		return 0;
	}
	DoNotBlock(Listener);
	return ntohs(Address.sin_port);
}

void FDebugLink::Start(long long NewSocket)
{
	Socket = NewSocket;
	Incoming.clear();
	DoNotBlock(Socket);
	const int bYes = 1;
	setsockopt((FHandle)Socket, IPPROTO_TCP, TCP_NODELAY, (const char*)&bYes, sizeof(bYes));
}

bool FDebugLink::Accept()
{
	if (Listener == None || !IsReady(Listener, false, 0))
		return false;
	const FHandle New = accept((FHandle)Listener, NULL, NULL);
#ifdef _WIN32
	if (New == INVALID_SOCKET)
#else
	if (New < 0)
#endif
		return false;
	CloseHandleOf(Listener);
	Listener = None;
	Start(New);
	return true;
}

bool FDebugLink::Connect(int Port)
{
	Close();
	const long long New = MakeSocket();
	if (New == None)
		return false;
	const sockaddr_in Address = LocalAddress(Port);
	if (connect((FHandle)New, (const sockaddr*)&Address, sizeof(Address)))
	{
		CloseHandleOf(New);
		return false;
	}
	Start(New);
	return true;
}

void FDebugLink::Close()
{
	if (Socket != None)
		CloseHandleOf(Socket);
	if (Listener != None)
		CloseHandleOf(Listener);
	Socket = Listener = None;
}

// The length in four bytes, then the fields, each with a zero behind it.
void FDebugLink::Send(const FDebugFields& Fields)
{
	std::string Message(4, '\0');
	for (const std::string& Field : Fields)
		Message.append(Field.c_str(), strlen(Field.c_str()) + 1);
	const unsigned int Length = (unsigned int)Message.size() - 4;
	for (int Index = 0; Index < 4; ++Index)
		Message[Index] = (char)(Length >> (Index * 8));
	for (size_t Done = 0; Done < Message.size() && IsOpen(); )
	{
		const int Count = (int)send((FHandle)Socket, Message.data() + Done, (int)(Message.size() - Done), SendFlags);
		if (Count > 0)
			Done += Count;
		else if (!IsWaiting() || !IsReady(Socket, true, 5000))
			Close();
	}
}

bool FDebugLink::Receive(FDebugFields& Fields)
{
	Fields.clear();
	for (bool bMore = IsOpen(); ; )
	{
		if (Incoming.size() >= 4)
		{
			unsigned int Length = 0;
			for (int Index = 0; Index < 4; ++Index)
				Length |= (unsigned int)(unsigned char)Incoming[Index] << (Index * 8);
			if (Length > MaxMessage)
			{
				Incoming.clear();
				Close();
				return false;
			}
			if (Incoming.size() - 4 >= Length)
			{
				const size_t End = 4 + (size_t)Length;
				for (size_t Start = 4; Start < End; )
				{
					size_t Stop = Incoming.find('\0', Start);
					Stop = Stop == std::string::npos || Stop > End ? End : Stop;
					Fields.push_back(Incoming.substr(Start, Stop - Start));
					Start = Stop + 1;
				}
				Incoming.erase(0, End);
				return !Fields.empty();
			}
		}
		if (!bMore)
			return false;
		char Buffer[16384];
		const int Count = (int)recv((FHandle)Socket, Buffer, sizeof(Buffer), 0);
		if (Count > 0)
			Incoming.append(Buffer, Count);
		else
		{
			bMore = false;
			if (!Count || !IsWaiting())
				Close();
		}
	}
}

void FDebugLink::Wait(int Milliseconds)
{
	if (IsOpen())
		IsReady(Socket, false, Milliseconds);
}
