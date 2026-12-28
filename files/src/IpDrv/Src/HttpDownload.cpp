// Gets the files of a server from a web server, if the game server names one.
#include "UnIpDrv.h"

static const DOUBLE ConnectTimeout = 30.0;
static const INT MaxHeader = 64 * 1024;
static const INT MaxBlocksPerTick = 64;

enum EDownloadState
{
	DOWNLOAD_Idle,
	DOWNLOAD_Resolving,
	DOWNLOAD_Connecting,
	DOWNLOAD_Header,
	DOWNLOAD_Data,
	DOWNLOAD_Closed,
};

class UHTTPDownload : public UDownload
{
	DECLARE_CLASS(UHTTPDownload, UDownload, CLASS_Transient | CLASS_Config, Engine)

	FStringNoInit	ProxyServerHost;
	INT				ProxyServerPort;

	EDownloadState	State;
	SOCKET			Socket;
	FResolveInfo*	ResolveInfo;
	FURL			URL;
	FString			Header;
	INT				Expected;		// Length of the file on the web server, 0 if it does not say.
	DOUBLE			ConnectTime;

	UHTTPDownload();
	void StaticConstructor();
	void Destroy();
	void Serialize(FArchive& Ar);

	void ReceiveFile(UNetConnection* InConnection, INT InPackageIndex, const TCHAR* Params = NULL, UBOOL InCompression = 0);
	UBOOL TrySkipFile();
	void Tick();

private:
	const TCHAR* GetHost() const	{ return **ProxyServerHost ? *ProxyServerHost : *URL.Host; }
	void Fail(const TCHAR* Message);
	void Connect(DWORD Address);
	void SendRequest();
	void ReceiveBlocks();
	UBOOL ReadHeader(const ANSICHAR* Data, INT Count, INT& Used);
	UBOOL CheckHeader();
	void AddData(BYTE* Data, INT Count);
};

IMPLEMENT_CLASS(UHTTPDownload);

UHTTPDownload::UHTTPDownload()
:	State(DOWNLOAD_Idle)
,	Socket(INVALID_SOCKET)
,	ResolveInfo(NULL)
{}

void UHTTPDownload::StaticConstructor()
{
	guard(UHTTPDownload::StaticConstructor);
	new(GetClass(), TEXT("ProxyServerHost"), RF_Public) UStrProperty(CPP_PROPERTY(ProxyServerHost), TEXT("Settings"), CPF_Config);
	new(GetClass(), TEXT("ProxyServerPort"), RF_Public) UIntProperty(CPP_PROPERTY(ProxyServerPort), TEXT("Settings"), CPF_Config);
	new(GetClass(), TEXT("RedirectToURL"), RF_Public) UStrProperty(CPP_PROPERTY(DownloadParams), TEXT("Settings"), CPF_Config);
	new(GetClass(), TEXT("UseCompression"), RF_Public) UBoolProperty(CPP_PROPERTY(UseCompression), TEXT("Settings"), CPF_Config);
	unguard;
}

void UHTTPDownload::Serialize(FArchive& Ar)
{
	Super::Serialize(Ar);
	Ar << Header << URL;
}

void UHTTPDownload::Destroy()
{
	CloseSocket(Socket);
	delete ResolveInfo;
	ResolveInfo = NULL;
	Super::Destroy();
}

void UHTTPDownload::Fail(const TCHAR* Message)
{
	DownloadError(Message);
	State = DOWNLOAD_Closed;
}

// The file name as a part of an address. Slashes stay, they separate the directories.
static FString Encode(const TCHAR* Path)
{
	FString Result;
	for (; *Path; ++Path)
	{
		const BYTE Letter = *Path;
		const UBOOL Plain = (Letter >= 'a' && Letter <= 'z') || (Letter >= 'A' && Letter <= 'Z') || (Letter >= '0' && Letter <= '9')
			|| strchr("-_.~/", Letter);
		Result += Plain ? FString::Printf(TEXT("%c"), Letter) : FString::Printf(TEXT("%%%02X"), Letter);
	}
	return Result;
}

void UHTTPDownload::ReceiveFile(UNetConnection* InConnection, INT InPackageIndex, const TCHAR* Params, UBOOL InCompression)
{
	guard(UHTTPDownload::ReceiveFile);
	Super::ReceiveFile(InConnection, InPackageIndex, Params, InCompression);
	if (!Params || !*Params)
		return;

	IsCompressed = InCompression;
	FURL Base(NULL, TEXT(""), TRAVEL_Absolute);
	Base.Port = 80;
	FString Address = FString(Params) + *Info->URL;
	if (IsCompressed)
		Address += COMPRESSED_EXTENSION;
	URL = FURL(&Base, *Address, TRAVEL_Relative);

	FString SocketsError;
	const FIpAddr Host = FIpAddr::Parse(GetHost(), 0);
	if (!InitSockets(SocketsError))
		Fail(*SocketsError);
	else if (Host.Addr != INADDR_NONE)
		Connect(Host.Addr);
	else
	{
		ResolveInfo = new FResolveInfo(GetHost());
		State = DOWNLOAD_Resolving;
	}
	if (State != DOWNLOAD_Closed)
		ReceiveData(NULL, 0);		// Shows the name of the file.
	unguard;
}

void UHTTPDownload::Connect(DWORD Address)
{
	guard(UHTTPDownload::Connect);
	Socket = OpenSocket(SOCK_STREAM);
	const INT Port = **ProxyServerHost ? ProxyServerPort : URL.Port;
	if (!BindSocket(Socket, 0) || !ConnectSocket(Socket, FIpAddr(Address, Port)))
	{
		Fail(LocalizeError(TEXT("ConnectionFailed"), TEXT("Engine")));
		return;
	}
	ConnectTime = appSeconds();
	State = DOWNLOAD_Connecting;
	unguard;
}

// Version 1.0, because its answers come in one piece.
void UHTTPDownload::SendRequest()
{
	guard(UHTTPDownload::SendRequest);
	const FString Host = URL.Port == 80 ? URL.Host : FString::Printf(TEXT("%s:%i"), *URL.Host, URL.Port);
	const FString Path = FString(*URL.Map && (*URL.Map)[0] == '/' ? TEXT("") : TEXT("/")) + Encode(*URL.Map);
	const FString Target = **ProxyServerHost ? FString(TEXT("http://")) + Host + Path : Path;
	const FString Request = FString::Printf(TEXT("GET %s HTTP/1.0\r\nHost: %s\r\nUser-Agent: Unreal\r\nConnection: close\r\n\r\n"), *Target, *Host);
	if (SendSocket(Socket, TCHAR_TO_ANSI(*Request), Request.Len()) == Request.Len())
		State = DOWNLOAD_Header;
	else
		Fail(LocalizeError(TEXT("ConnectionFailed"), TEXT("Engine")));
	unguard;
}

// Returns 1 with the empty line that ends the header.
UBOOL UHTTPDownload::ReadHeader(const ANSICHAR* Data, INT Count, INT& Used)
{
	guard(UHTTPDownload::ReadHeader);
	for (Used = 0; Used < Count;)
	{
		const ANSICHAR Letter = Data[Used++];
		if (Letter && Letter != '\r')
			Header += FString::Printf(TEXT("%c"), Letter);
		if (Letter == '\n' && Header.Right(2) == TEXT("\n\n"))
			return 1;
	}
	return 0;
	unguard;
}

UBOOL UHTTPDownload::CheckHeader()
{
	guard(UHTTPDownload::CheckHeader);
	if (Header.Mid(Header.InStr(TEXT(" ")), 5) != TEXT(" 200 "))
	{
		Fail(*FString::Printf(LocalizeError(TEXT("InvalidUrl"), TEXT("Engine")), *URL.String()));
		return 0;
	}
	const FString Name = TEXT("\nCONTENT-LENGTH:");
	const INT Position = Header.Caps().InStr(*Name);
	Expected = Position != INDEX_NONE ? Max(appAtoi(*Header.Mid(Position + Name.Len())), 0) : 0;
	if (!IsCompressed && Expected && Expected != Info->FileSize)
	{
		Fail(LocalizeError(TEXT("NetSize"), TEXT("Engine")));
		return 0;
	}
	Info->DownloadSize = Expected ? Expected : Info->FileSize;
	State = DOWNLOAD_Data;
	return 1;
	unguard;
}

void UHTTPDownload::AddData(BYTE* Data, INT Count)
{
	guard(UHTTPDownload::AddData);
	// A file that does not end must not fill the disk. Packing can make a file slightly larger.
	const INT Limit = Expected ? Expected : IsCompressed ? Info->FileSize + Info->FileSize / 2 + 65536 : Info->FileSize;
	Count = Min(Count, Limit - Transfered);
	if (Count > 0)
		ReceiveData(Data, Count);
	if (*Error || Transfered >= Limit)
		State = DOWNLOAD_Closed;
	unguard;
}

void UHTTPDownload::ReceiveBlocks()
{
	guard(UHTTPDownload::ReceiveBlocks);
	BYTE Buffer[8192];
	for (INT Block = 0; Block < MaxBlocksPerTick && (State == DOWNLOAD_Header || State == DOWNLOAD_Data); ++Block)
	{
		const INT Count = ReceiveSocket(Socket, Buffer, sizeof(Buffer));
		if (Count < 0 && IsSocketBusy())
			return;
		if (Count <= 0)
		{
			// Without a length the end of the connection is the end of the file.
			if (Count < 0 || State == DOWNLOAD_Header || (Expected && Transfered < Expected))
				Fail(LocalizeError(TEXT("ConnectionFailed"), TEXT("Engine")));
			State = DOWNLOAD_Closed;
			return;
		}

		INT Used = 0;
		if (State == DOWNLOAD_Header)
		{
			if (!ReadHeader((ANSICHAR*)Buffer, Count, Used))
			{
				if (Header.Len() > MaxHeader)
					Fail(LocalizeError(TEXT("ConnectionFailed"), TEXT("Engine")));
				continue;
			}
			if (!CheckHeader())
				return;
		}
		if (Used < Count)
			AddData(Buffer + Used, Count - Used);
	}
	unguard;
}

void UHTTPDownload::Tick()
{
	guard(UHTTPDownload::Tick);
	switch (State)
	{
	case DOWNLOAD_Resolving:
		if (!ResolveInfo->Resolved())
			break;
		if (ResolveInfo->GetError())
			Fail(*FString::Printf(LocalizeError(TEXT("InvalidUrl"), TEXT("Engine")), GetHost()));
		else
			Connect(ResolveInfo->GetAddr());
		delete ResolveInfo;
		ResolveInfo = NULL;
		break;

	case DOWNLOAD_Connecting:
		{
			const EConnectResult Result = GetConnectResult(Socket);
			if (Result == CONNECT_Done)
				SendRequest();
			else if (Result == CONNECT_Failed || appSeconds() - ConnectTime > ConnectTimeout)
				Fail(LocalizeError(TEXT("ConnectionFailed"), TEXT("Engine")));
		}
		break;

	case DOWNLOAD_Header:
	case DOWNLOAD_Data:
		ReceiveBlocks();
		break;

	case DOWNLOAD_Closed:
		// The connection may delete this object now.
		State = DOWNLOAD_Idle;
		CloseSocket(Socket);
		DownloadDone();
		break;

	default:
		break;
	}
	unguard;
}

UBOOL UHTTPDownload::TrySkipFile()
{
	guard(UHTTPDownload::TrySkipFile);
	if (!Super::TrySkipFile())
		return 0;
	State = DOWNLOAD_Closed;
	Connection->Logf(TEXT("SKIP GUID=%s"), Info->Guid.String());
	return 1;
	unguard;
}
