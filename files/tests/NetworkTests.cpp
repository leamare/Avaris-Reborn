// The links of IpDrv over the loopback interface: messages, large transfers, refused connections and broken data; the address to use.
#ifndef _WIN32
#include <errno.h>
#endif
#include "UnIpDrv.h"
#include "SystemMalloc.h"
#include "FConfigCacheIni.h"
#include "FFeedbackContextAnsi.h"
#ifdef _WIN32
#include "FFileManagerWindows.h"
#else
#include "FFileManagerLinux.h"
#endif

#include <stdio.h>
#ifdef _WIN32
#define PAUSE() Sleep(1)
#else
#define PAUSE() usleep(1000)
#endif

static INT Failures = 0;

static void Expect(bool Condition, const ANSICHAR* What)
{
	if (!Condition)
	{
		fprintf(stderr, "FAIL: %s\n", What);
		++Failures;
	}
}

class FTestLink : public FTcpLink
{
public:
	FTestLink() {}
	FTestLink(const FSocketData& Data) : FTcpLink(Data) {}
	~FTestLink()						{ delete Child; }

	virtual void OnIncomingConnection(FSocketData Data)	{ delete Child; Child = new FTestLink(Data); }
	virtual void OnConnectionSucceeded()	{ ++Succeeded; }
	virtual void OnConnectionFailed()		{ ++Failed; }
	virtual void OnClosed()					{ ++Closed; }
	virtual void OnDataReceived()
	{
		for (INT Tries = 0; DataAvailable() && Tries < 100000; ++Tries)
		{
			if (Raw)
			{
				FString Text;
				*ArRecv << Text;
				if (ArRecv->IsError())
				{
					++Errors;
					return;
				}
				Last = Text;
				++Messages;
				continue;
			}
			INT Number = 0;
			FString Text;
			*ArRecv << Number << Text;
			Sum += Number;
			Last = Text;
			++Messages;
		}
	}

	INT			Port() const	{ return SocketData.Port; }
	SOCKET		Handle() const	{ return SocketData.Socket; }

	FTestLink*	Child = NULL;
	INT			Succeeded = 0, Failed = 0, Closed = 0, Messages = 0, Sum = 0, Errors = 0;
	bool		Raw = false;
	FString		Last;
};

static const INT TestPort = 28733;

template<class T> static bool Wait(FTestLink& Server, FTestLink* Client, T Done)
{
	for (INT Tries = 0; Tries < 3000 && !Done(); ++Tries)
	{
		Server.WaitForConnections(0);
		if (Server.Child)
			Server.Child->Poll(0);
		if (Client)
			Client->Poll(0);
		PAUSE();
	}
	return Done();
}

static void TestTcp()
{
	FTestLink Server, Client;
	Server.Listen(TestPort);
	Client.Connect(FIpAddr::Parse(TEXT("127.0.0.1"), TestPort));
	Expect(Wait(Server, &Client, [&] { return Client.Succeeded && Server.Child; }), "a link connects");
	if (!Server.Child)
		return;

	INT Number = 5;
	FString Text = TEXT("hello");
	*Client.ArSend << Number << Text;
	Client.ArSend->Flush();
	Expect(Wait(Server, &Client, [&] { return Server.Child->Messages == 1; }), "a message arrives");
	Expect(Server.Child->Sum == 5 && Server.Child->Last == TEXT("hello"), "the message is the one that was sent");

	// More than a socket takes at once, in both directions.
	FString Long;
	for (INT Index = 0; Index < 100; ++Index)
		Long += TEXT("0123456789");
	for (INT Index = 0; Index < 4000; ++Index)
	{
		*Client.ArSend << Index << Long;
		Client.ArSend->Flush();
	}
	*Server.Child->ArSend << Number << Long;
	Server.Child->ArSend->Flush();
	Expect(Wait(Server, &Client, [&] { return Server.Child->Messages == 4001 && Client.Messages == 1; }), "4 MB arrive in 4000 messages");
	Expect(Server.Child->Sum == 5 + 4000 * 3999 / 2 && Server.Child->Last == Long, "all of them are complete");

	// What is still to be sent goes out before the link closes.
	for (INT Index = 0; Index < 1000; ++Index)
	{
		*Client.ArSend << Index << Long;
		Client.ArSend->Flush();
	}
	Client.Close();
	Expect(Wait(Server, &Client, [&] { return Server.Child->Closed == 1; }), "the other side sees the end");
	Expect(Server.Child->Messages == 5001, "nothing is lost by closing");
}

static void TestRefused()
{
	FTestLink Server, Client;
	Client.Connect(FIpAddr::Parse(TEXT("127.0.0.1"), TestPort + 1));
	for (INT Tries = 0; Tries < 3000 && !Client.Failed; ++Tries)
	{
		Client.Poll(0);
		PAUSE();
	}
	Expect(Client.Failed == 1, "a refused connection is reported as failed");
	Expect(Client.Succeeded == 0, "a refused connection is not reported as opened");
}

// What a stranger sends as the length of a message must not hang or crash the game.
static void TestBroken(INT Length, const ANSICHAR* What)
{
	FTestLink Server, Client;
	Server.Listen(TestPort + 2);
	Client.Connect(FIpAddr::Parse(TEXT("127.0.0.1"), TestPort + 2));
	if (!Wait(Server, &Client, [&] { return Client.Succeeded && Server.Child; }))
	{
		Expect(false, "the test of broken data connects");
		return;
	}
	Server.Child->Raw = true;
	BYTE Data[64];
	appMemset(Data, 0xff, sizeof(Data));
	appMemcpy(Data, &Length, sizeof(Length));
	Data[4] = 0x48;		// The string has 5000 characters, if anybody reads that far.
	Data[5] = 0x4e;
	send(Client.Handle(), (char*)Data, sizeof(Data), 0);
	Wait(Server, &Client, [&] { return Server.Child->Closed != 0; });
	Expect(Server.Child->Closed == 1, What);
	Expect(Server.Child->Messages == 0, "broken data are not a message");
}

class FTestUdpLink : public FUdpLink
{
public:
	virtual void OnReceivedData(FIpAddr Source, BYTE* Data, INT Count)
	{
		FArchiveUdpReader Reader(Data, Count);
		INT Number = 0;
		FString Text;
		Reader << Number << Text;
		Error = Reader.IsError();
		AtEnd = Reader.AtEnd();
		From = Source;
		Sum += Number;
		Last = Text;
		++Messages;
	}
	INT		Port() const { return SocketData.Port; }

	INT		Messages = 0, Sum = 0;
	UBOOL	Error = 0, AtEnd = 0;
	FIpAddr	From;
	FString	Last;
};

static void TestUdp()
{
	FTestUdpLink First, Second;
	First.BindPort(0);
	Second.BindPort(0);
	Expect(First.Port() != 0 && First.Port() != Second.Port(), "every link gets a port of its own");

	const auto Receive = [&](INT Messages)
	{
		for (INT Tries = 0; Tries < 1000 && Second.Messages < Messages; ++Tries)
		{
			Second.Poll();
			PAUSE();
		}
		return Second.Messages == Messages;
	};
	INT Number = 7;
	FString Text = TEXT("ping");
	{
		FArchiveUdpWriter Writer(&First, FIpAddr::Parse(TEXT("127.0.0.1"), Second.Port()));
		Writer << Number << Text;
		Expect(Writer.Tell() == 4 + 4 + 4 + 5, "a datagram has the version and the data");
		Writer.Flush();
		Writer << Number << Text;
		Writer.Flush();
	}
	Expect(Receive(2), "two datagrams arrive");
	Expect(Second.Sum == 14 && Second.Last == TEXT("ping") && Second.AtEnd && !Second.Error, "their content is right");
	Expect(Second.From.Port == (DWORD)First.Port() && Second.From.GetString(0) == TEXT("127.0.0.1"), "the sender is known");

	BYTE Short[2] = { 1, 2 };
	First.SendTo(FIpAddr::Parse(TEXT("127.0.0.1"), Second.Port()), Short, sizeof(Short));
	Expect(Receive(3) && Second.Error, "a datagram that is too short is an error");
}

static DWORD GetBoundAddress(const TCHAR* CommandLine)
{
	appStrcpy(const_cast<TCHAR*>(appCmdLine()), CommandLine);
	SOCKET Socket = OpenSocket(SOCK_DGRAM);
	Expect(BindSocket(Socket, TestPort + 3) == TestPort + 3, "the port can be used");
	sockaddr_in Bound = {};
	socklen_t Size = sizeof(Bound);
	getsockname(Socket, (sockaddr*)&Bound, &Size);
	CloseSocket(Socket);
	appStrcpy(const_cast<TCHAR*>(appCmdLine()), TEXT(""));
	return ntohl(Bound.sin_addr.s_addr);
}

static void TestHomeAddress()
{
	Expect(GetBoundAddress(TEXT("")) == INADDR_ANY, "without an option, all addresses");
	Expect(GetBoundAddress(TEXT("-MULTIHOME=127.0.0.1")) == INADDR_LOOPBACK, "the address of -MULTIHOME=");
	Expect(GetBoundAddress(TEXT("-MULTIHOME=127.0.0.1:7777")) == INADDR_LOOPBACK, "-MULTIHOME= with a port");
	Expect(GetBoundAddress(TEXT("-MULTIHOME=myhost")) == INADDR_ANY, "a wrong -MULTIHOME= is all addresses");
}

// The text can contain an address that the server has sent.
static void TestDownloadError()
{
	static BYTE Memory[sizeof(UChannelDownload) + 1024];
	UDownload* Download = (UDownload*)Memory;
	TCHAR Text[600];
	for (TCHAR& Letter : Text)
		Letter = 'A';
	Text[ARRAY_COUNT(Text) - 1] = 0;
	Download->UDownload::DownloadError(Text);
	Expect(appStrlen(Download->Error) == ARRAY_COUNT(Download->Error) - 1, "a long error is cut");
	Expect(Download->Transfered == 0, "a long error stays in its place");
}

int main()
{
	static FSystemMalloc Malloc;
	static FFeedbackContextAnsi Warn;
#ifdef _WIN32
	static FFileManagerWindows FileManager;
#else
	static FFileManagerLinux FileManager;
#endif
	GMalloc = &Malloc;
	GFileManager = &FileManager;
	GWarn = &Warn;
	GLog = GNull;
	FName::StaticInit();
	GConfig = new FConfigCacheIni;
	GConfig->Init(TEXT("Default.ini"), TEXT("User.ini"), 0);

	TestTcp();
	TestUdp();
	TestHomeAddress();
	TestDownloadError();
	TestRefused();
	TestBroken(-5, "a negative length ends the link");
	TestBroken(0, "an empty message ends the link");
	TestBroken(0x7ffffff0, "an endless message ends the link");
	TestBroken(30, "a string that is too long ends the link");
	fprintf(stderr, "%s\n", Failures ? "failed" : "passed");
	fflush(NULL);
	_Exit(Failures != 0);
}
