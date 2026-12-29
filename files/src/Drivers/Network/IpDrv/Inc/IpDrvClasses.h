// What the scripts of IpDrv and the native code have in common: classes with their members in the order of the
// scripts, events that the native code calls, and functions that the scripts call.
#if SUPPORTS_PRAGMA_PACK
#pragma pack(push, 4)
#endif

#ifndef IPDRV_API
	#define IPDRV_API DLL_IMPORT
#endif

#ifndef NAMES_ONLY
#include "NativeBinding.h"
#define AUTOGENERATE_NAME(name)	extern IPDRV_API FName IPDRV_##name;
#define AUTOGENERATE_FUNCTION(cls, idx, name)
#endif

AUTOGENERATE_NAME(Accepted)
AUTOGENERATE_NAME(Closed)
AUTOGENERATE_NAME(ConnectionFailed)
AUTOGENERATE_NAME(GetMasterServer)
AUTOGENERATE_NAME(LogStatLine)
AUTOGENERATE_NAME(OnPingTimeout)
AUTOGENERATE_NAME(OnQueryFinished)
AUTOGENERATE_NAME(OnReceivedMOTDData)
AUTOGENERATE_NAME(OnReceivedPingInfo)
AUTOGENERATE_NAME(OnReceivedServer)
AUTOGENERATE_NAME(Opened)
AUTOGENERATE_NAME(ReceivedBinary)
AUTOGENERATE_NAME(ReceivedLine)
AUTOGENERATE_NAME(ReceivedText)
AUTOGENERATE_NAME(Refresh)
AUTOGENERATE_NAME(ResolveFailed)
AUTOGENERATE_NAME(Resolved)

#ifndef NAMES_ONLY

enum EReceiveMode
{
	RMODE_Manual = 0,
	RMODE_Event = 1,
	RMODE_MAX = 2,
};
enum ELinkMode
{
	MODE_Text = 0,
	MODE_Line = 1,
	MODE_Binary = 2,
	MODE_MAX = 3,
};

class IPDRV_API AInternetLink : public AInternetInfo
{
public:
	BYTE	LinkMode;
	FStringNoInit	LocalSessionID GCC_PACK(4), LocalExchangeKey, LocalHostAddr;
	INT	Socket, Port, RemoteSocket, PrivateResolveInfo, DataPending;
	BYTE	ReceiveMode;
	DECLARE_FUNCTION(execGetLocalIP);
	DECLARE_FUNCTION(execGameSpyGameName);
	DECLARE_FUNCTION(execGameSpyValidate);
	DECLARE_FUNCTION(execStringToIpAddr);
	DECLARE_FUNCTION(execIpAddrToString);
	DECLARE_FUNCTION(execGetLastError);
	DECLARE_FUNCTION(execResolve);
	DECLARE_FUNCTION(execParseURL);
	DECLARE_FUNCTION(execIsDataPending);
	void eventResolveFailed()
	{ Script::Event<void>(this, IPDRV_ResolveFailed); }
	void eventResolved(FIpAddr Addr)
	{ Script::Event<void, FIpAddr>(this, IPDRV_Resolved, Addr); }
	DECLARE_CLASS(AInternetLink, AInternetInfo, CLASS_Transient | CLASS_Config, IpDrv)
	AInternetLink();
	void PostScriptDestroyed();
	void Destroy();
	UBOOL Tick(FLOAT DeltaTime, enum ELevelTick TickType);

	FResolveInfo* GetResolveInfo() const;
	void SetResolveInfo(FResolveInfo* Info);
	INT BindLink(FFrame& Stack, INT Type, INT WantedPort, UBOOL UseNextAvailable);
	void CloseSockets();
	static void CloseLinkSocket(INT& LinkSocket);

	UBOOL IsDataPending();
	UBOOL ParseURL(const FString& Text, FString& Host, INT& HostPort, FString& LevelName, FString& Portal);
	void Resolve(const FString& Domain);
	FString IpAddrToString(FIpAddr Address);
	UBOOL StringToIpAddr(const FString& Text, FIpAddr& Address);
	INT GetLastError();
	void GetLocalIP(FIpAddr& Address);
	FString GameSpyGameName();
	FString GameSpyValidate(const FString& Challenge);
};

enum ELinkState
{
	STATE_Initialized = 0,
	STATE_Ready = 1,
	STATE_Listening = 2,
	STATE_Connecting = 3,
	STATE_Connected = 4,
	STATE_ListenClosePending=5,
	STATE_ConnectClosePending=6,
	STATE_ListenClosing = 7,
	STATE_ConnectClosing = 8,
	STATE_MAX = 9,
};

class IPDRV_API ATcpLink : public AInternetLink
{
public:
	BYTE	LinkState GCC_PACK(4);
	FIpAddr	RemoteAddr GCC_PACK(4);
	class UClass*	AcceptClass;
	TArrayNoInit<BYTE>	SendFIFO;
	DECLARE_FUNCTION(execReadBinary);
	DECLARE_FUNCTION(execReadText);
	DECLARE_FUNCTION(execSendBinary);
	DECLARE_FUNCTION(execSendText);
	DECLARE_FUNCTION(execIsConnected);
	DECLARE_FUNCTION(execClose);
	DECLARE_FUNCTION(execOpen);
	DECLARE_FUNCTION(execListen);
	DECLARE_FUNCTION(execBindPort);
	void eventReceivedBinary(INT Count, BYTE* B)
	{ Script::Event<void, INT, Script::TArrayOf<BYTE, 255>>(this, IPDRV_ReceivedBinary, Count, B); }
	void eventReceivedLine(const FString& Line)
	{ Script::Event<void, FString>(this, IPDRV_ReceivedLine, Line); }
	void eventReceivedText(const FString& Text)
	{ Script::Event<void, FString>(this, IPDRV_ReceivedText, Text); }
	void eventClosed()
	{ Script::Event<void>(this, IPDRV_Closed); }
	void eventOpened()
	{ Script::Event<void>(this, IPDRV_Opened); }
	void eventAccepted()
	{ Script::Event<void>(this, IPDRV_Accepted); }
	DECLARE_CLASS(ATcpLink, AInternetLink, CLASS_Transient | CLASS_Config, IpDrv)
	ATcpLink();
	UBOOL Tick(FLOAT DeltaTime, enum ELevelTick TickType);
	virtual UBOOL ShouldTickInEntry() { return true; }

	INT& GetDataSocket();
	UBOOL HasConnection();
	void CheckConnectionAttempt();
	void AcceptConnection();
	void ReceiveData();
	void FlushSendBuffer();
	void CheckClosed();
	INT QueueData(const void* Data, INT Count);
	INT ReadData(void* Data, INT Count);

	INT BindPort(FFrame& Stack, Script::Optional<INT> WantedPort, Script::Optional<UBOOL> UseNextAvailable);
	UBOOL IsConnected();
	UBOOL Listen(FFrame& Stack);
	UBOOL Open(FFrame& Stack, FIpAddr Address);
	UBOOL Close();
	INT SendText(const FString& Text);
	INT SendBinary(INT Count, Script::TArrayOf<BYTE, 255>& B);
	INT ReadText(FString& Text);
	INT ReadBinary(INT Count, Script::TArrayOf<BYTE, 255>& B);
};

class IPDRV_API AUdpLink : public AInternetLink
{
public:
	INT	BroadcastAddr;
	DECLARE_FUNCTION(execReadBinary);
	DECLARE_FUNCTION(execReadText);
	DECLARE_FUNCTION(execSendBinary);
	DECLARE_FUNCTION(execSendText);
	DECLARE_FUNCTION(execBindPort);
	void eventReceivedBinary(FIpAddr Addr, INT Count, BYTE* B)
	{ Script::Event<void, FIpAddr, INT, Script::TArrayOf<BYTE, 255>>(this, IPDRV_ReceivedBinary, Addr, Count, B); }
	void eventReceivedLine(FIpAddr Addr, const FString& Line)
	{ Script::Event<void, FIpAddr, FString>(this, IPDRV_ReceivedLine, Addr, Line); }
	void eventReceivedText(FIpAddr Addr, const FString& Text)
	{ Script::Event<void, FIpAddr, FString>(this, IPDRV_ReceivedText, Addr, Text); }
	DECLARE_CLASS(AUdpLink, AInternetLink, CLASS_Transient | CLASS_Config, IpDrv)
	UBOOL Tick(FLOAT DeltaTime, enum ELevelTick TickType);
	FSocketData GetSocketData();
	UBOOL SendData(FFrame& Stack, const FIpAddr& Address, const void* Data, INT Count);
	INT ReadData(FIpAddr& Address, void* Data, INT Count);

	INT BindPort(FFrame& Stack, Script::Optional<INT> WantedPort, Script::Optional<UBOOL> UseNextAvailable);
	UBOOL SendText(FFrame& Stack, FIpAddr Address, const FString& Text);
	UBOOL SendBinary(FFrame& Stack, FIpAddr Address, INT Count, Script::TArrayOf<BYTE, 255>& B);
	INT ReadText(FIpAddr& Address, FString& Text);
	INT ReadBinary(FIpAddr& Address, INT Count, Script::TArrayOf<BYTE, 255>& B);
};

class IPDRV_API AMasterServerLink : public AInfo
{
public:
	INT	LinkPtr, LANPort, LANServerPort, CurrentMasterServer, MasterServerPort[5];
	FStringNoInit	MasterServerAddress[5];
	DECLARE_FUNCTION(execPoll);
	void eventGetMasterServer(FString& OutAddress, INT& OutPort)
	{ Script::Event<void, FString&, INT&>(this, IPDRV_GetMasterServer, OutAddress, OutPort); }
	DECLARE_CLASS(AMasterServerLink, AInfo, CLASS_Transient | CLASS_Config, IpDrv)
	void PostScriptDestroyed();
	void Destroy();
	virtual UBOOL Poll(INT WaitTime);
	virtual void CloseLink();
	void UseMasterServers(const TArray<FString>& Addresses, const TArray<INT>& Ports);
	void UseNextMasterServer();
};

enum EHeartbeatType
{
	HB_QueryInterface = 0,
	HB_GamePort = 1,
	HB_GamespyQueryPort = 2,
	HB_MAX = 3,
};
enum EMasterToServer
{
	MTS_ClientChallenge = 0,
	MTS_ClientAuthFailed = 1,
	MTS_Shutdown = 2,
	MTS_MatchID = 3,
	MTS_MAX = 4,
};
enum EServerToMaster
{
	STM_ClientResponse = 0,
	STM_GameState = 1,
	STM_Stats = 2,
	STM_ClientDisconnectFailed=3,
	STM_MAX = 4,
};

class IPDRV_API AMasterServerUplink : public AMasterServerLink
{
public:
	FServerResponseLine	ServerState;
	class AUdpLink*	GamespyQueryLink;
	INT	MatchID;
	FLOAT	ReconnectTime;
	BITFIELD	bReconnectPending:1 GCC_PACK(4), DoUplink:1, UplinkToGamespy:1, ServerBehindNAT:1,
		DoLANBroadcast:1;
	DECLARE_FUNCTION(execLogStatLine);
	DECLARE_FUNCTION(execReconnect);
	BITFIELD eventLogStatLine(const FString& StatLine)
	{ return Script::Event<BITFIELD, FString>(this, IPDRV_LogStatLine, StatLine); }
	void eventRefresh()
	{ Script::Event<void>(this, IPDRV_Refresh); }
	void eventConnectionFailed(BITFIELD bShouldReconnect)
	{ Script::Event<void, BITFIELD>(this, IPDRV_ConnectionFailed, bShouldReconnect); }
	DECLARE_CLASS(AMasterServerUplink, AMasterServerLink, CLASS_Transient | CLASS_Config, IpDrv)
	void Reconnect();
	UBOOL LogStatLine(const FString& Line);
};

enum EPingCause
{
	PC_Unknown = 0,
	PC_Clicked = 1,
	PC_AutoPing = 2,
	PC_LANBroadcast = 3,
	PC_MAX = 4,
};
enum EQueryInterfaceCommand
{
	QI_Ping = 0,
	QI_Rules = 1,
	QI_Players = 2,
	QI_RulesAndPlayers = 3,
	QI_SmallPing = 4,
	QI_MAX = 5,
};

class IPDRV_API AServerQueryClient : public AMasterServerLink
{
public:
	BITFIELD	bLANQuery:1 GCC_PACK(4);
	FScriptDelegate	__OnReceivedPingInfo__Delegate GCC_PACK(4), __OnPingTimeout__Delegate;
	DECLARE_FUNCTION(execCancelPings);
	DECLARE_FUNCTION(execPingServer);
	void delegateOnPingTimeout(INT ListID, BYTE PingCause)
	{ Script::Delegate<void, INT, BYTE>(this, IPDRV_OnPingTimeout, __OnPingTimeout__Delegate, ListID, PingCause); }
	void delegateOnReceivedPingInfo(INT ListID, BYTE PingCause, FServerResponseLine S)
	{ Script::Delegate<void, INT, BYTE, FServerResponseLine>(this, IPDRV_OnReceivedPingInfo, __OnReceivedPingInfo__Delegate, ListID, PingCause, S); }
	DECLARE_CLASS(AServerQueryClient, AMasterServerLink, CLASS_Transient | CLASS_Config, IpDrv)
	void PingServer(INT ListID, BYTE PingCause, const FString& IP, INT Port, BYTE Command, FServerResponseLine State);
	void CancelPings();
};

enum EMOTDResponse
{
	MR_MOTD = 0,
	MR_MandatoryUpgrade = 1,
	MR_OptionalUpgrade = 2,
	MR_NewServer = 3,
	MR_IniSetting = 4,
	MR_Command = 5,
	MR_MAX = 6,
};
enum EResponseInfo
{
	RI_AuthenticationFailed = 0,
	RI_ConnectionFailed = 1,
	RI_ConnectionTimeout = 2,
	RI_Success = 3,
	RI_MustUpgrade = 4,
	RI_MAX = 5,
};
enum EQueryType
{
	QT_Equals = 0,
	QT_NotEquals = 1,
	QT_LessThan = 2,
	QT_LessThanEquals = 3,
	QT_GreaterThan = 4,
	QT_GreaterThanEquals = 5,
	QT_MAX = 6,
};
enum EClientToMaster
{
	CTM_Query = 0,
	CTM_GetMOTD = 1,
	CTM_QueryUpgrade = 2,
	CTM_MAX = 3,
};
struct IPDRV_API FQueryData
{
	FString	Key, Value;
	BYTE	QueryType;
	friend IPDRV_API FArchive& operator<<(FArchive& Ar,FQueryData& MyQueryData)
	{
	    return Ar << MyQueryData.Key << MyQueryData.Value << MyQueryData.QueryType;
	}
};

class IPDRV_API AMasterServerClient : public AServerQueryClient
{
public:
	INT	MSLinkPtr;
	TArrayNoInit<FQueryData>	Query;
	INT	ResultCount;
	FScriptDelegate	__OnQueryFinished__Delegate, __OnReceivedServer__Delegate, __OnReceivedMOTDData__Delegate;
	DECLARE_FUNCTION(execLaunchAutoUpdate);
	DECLARE_FUNCTION(execStop);
	DECLARE_FUNCTION(execStartQuery);
	void delegateOnReceivedMOTDData(BYTE Command, const FString& Value)
	{ Script::Delegate<void, BYTE, FString>(this, IPDRV_OnReceivedMOTDData, __OnReceivedMOTDData__Delegate, Command, Value); }
	void delegateOnReceivedServer(FServerResponseLine S)
	{ Script::Delegate<void, FServerResponseLine>(this, IPDRV_OnReceivedServer, __OnReceivedServer__Delegate, S); }
	void delegateOnQueryFinished(BYTE ResponseInfo, INT Info)
	{ Script::Delegate<void, BYTE, INT>(this, IPDRV_OnQueryFinished, __OnQueryFinished__Delegate, ResponseInfo, Info); }
	DECLARE_CLASS(AMasterServerClient, AServerQueryClient, CLASS_Transient | CLASS_Config, IpDrv)
	UBOOL Poll(INT WaitTime);
	void CloseLink();
	void StartQuery(BYTE Command);
	void Stop();
	void LaunchAutoUpdate();
};

#endif

AUTOGENERATE_FUNCTION(AInternetLink, -1, execGetLocalIP)
AUTOGENERATE_FUNCTION(AInternetLink, -1, execGameSpyGameName)
AUTOGENERATE_FUNCTION(AInternetLink, -1, execGameSpyValidate)
AUTOGENERATE_FUNCTION(AInternetLink, -1, execStringToIpAddr)
AUTOGENERATE_FUNCTION(AInternetLink, -1, execIpAddrToString)
AUTOGENERATE_FUNCTION(AInternetLink, -1, execGetLastError)
AUTOGENERATE_FUNCTION(AInternetLink, -1, execResolve)
AUTOGENERATE_FUNCTION(AInternetLink, -1, execParseURL)
AUTOGENERATE_FUNCTION(AInternetLink, -1, execIsDataPending)
AUTOGENERATE_FUNCTION(AMasterServerClient, -1, execLaunchAutoUpdate)
AUTOGENERATE_FUNCTION(AMasterServerClient, -1, execStop)
AUTOGENERATE_FUNCTION(AMasterServerClient, -1, execStartQuery)
AUTOGENERATE_FUNCTION(AMasterServerLink, -1, execPoll)
AUTOGENERATE_FUNCTION(AMasterServerUplink, -1, execLogStatLine)
AUTOGENERATE_FUNCTION(AMasterServerUplink, -1, execReconnect)
AUTOGENERATE_FUNCTION(AServerQueryClient, -1, execCancelPings)
AUTOGENERATE_FUNCTION(AServerQueryClient, -1, execPingServer)
AUTOGENERATE_FUNCTION(ATcpLink, -1, execReadBinary)
AUTOGENERATE_FUNCTION(ATcpLink, -1, execReadText)
AUTOGENERATE_FUNCTION(ATcpLink, -1, execSendBinary)
AUTOGENERATE_FUNCTION(ATcpLink, -1, execSendText)
AUTOGENERATE_FUNCTION(ATcpLink, -1, execIsConnected)
AUTOGENERATE_FUNCTION(ATcpLink, -1, execClose)
AUTOGENERATE_FUNCTION(ATcpLink, -1, execOpen)
AUTOGENERATE_FUNCTION(ATcpLink, -1, execListen)
AUTOGENERATE_FUNCTION(ATcpLink, -1, execBindPort)
AUTOGENERATE_FUNCTION(AUdpLink, -1, execReadBinary)
AUTOGENERATE_FUNCTION(AUdpLink, -1, execReadText)
AUTOGENERATE_FUNCTION(AUdpLink, -1, execSendBinary)
AUTOGENERATE_FUNCTION(AUdpLink, -1, execSendText)
AUTOGENERATE_FUNCTION(AUdpLink, -1, execBindPort)

#ifndef NAMES_ONLY
#undef AUTOGENERATE_NAME
#undef AUTOGENERATE_FUNCTION
#endif

#if SUPPORTS_PRAGMA_PACK
#pragma pack(pop)
#endif
