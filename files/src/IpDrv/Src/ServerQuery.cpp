// The clients that ask servers and the master server for what they know.
#include "UnIpDrv.h"

static const DOUBLE PingTimeout = 1.5;
static const INT UnknownPing = 9999;

// With more pings than this under way, a second answer is not worth more than the first one.
static const INT ManyPings = 5;

static FInternetLink* GetLink(INT Index)
{
	return (FInternetLink*)appPointerFromIndex(Index);
}

static void SetLink(INT& Index, FInternetLink* Link)
{
	FInternetLink* Old = GetLink(Index);
	appPointerClear(Index);
	Index = appPointerIndex(Link);
	if (Old)
		Old->Release();
}

struct FPendingPing
{
	INT					ListID;
	BYTE				Cause;
	BYTE				Command;
	FIpAddr				Address;
	DOUBLE				SendTime;
	FServerResponseLine	State;			// What the list knows of the server.
	UBOOL				Answered;
	UBOOL				Repeated;
};

class FServerQueryLink : public FUdpLink
{
public:
	FServerQueryLink(AServerQueryClient* InActor, INT Port)
	:	Actor(InActor)
	{
		BindPort(Port);
	}

	void PingServer(INT ListID, BYTE Cause, const FIpAddr& Address, BYTE Command, const FServerResponseLine& State)
	{
		guard(FServerQueryLink::PingServer);
		INT Index = FindPing(Address);
		if (Index == INDEX_NONE)
			Index = Pings.AddZeroed();
		FPendingPing& Ping = Pings(Index);
		Ping.ListID = ListID;
		Ping.Cause = Cause;
		Ping.Command = Command;
		Ping.Address = Address;
		Ping.SendTime = appSeconds();
		Ping.State = State;
		Ping.Answered = Ping.Repeated = 0;

		SendCommand(Address, Command);
		// The list shows the state of the server next to its rules.
		if (Command == QI_RulesAndPlayers)
			SendCommand(Address, QI_Ping);
		unguard;
	}

	void CancelPings()
	{
		Pings.Empty();
	}

protected:
	virtual UBOOL Update(INT WaitTime)
	{
		guard(FServerQueryLink::Update);
		// The events may start or cancel pings, so every step begins with a look at the list.
		for (INT Index = 0; Index < Pings.Num() && !Released;)
		{
			FPendingPing& Ping = Pings(Index);
			if (appSeconds() <= Ping.SendTime + PingTimeout)
			{
				++Index;
				continue;
			}
			const UBOOL Lost = !Ping.Answered && Ping.Address.Addr != INADDR_BROADCAST;
			if (Lost && Ping.Cause == PC_AutoPing && !Ping.Repeated)
			{
				Ping.Repeated = 1;
				Ping.SendTime = appSeconds();
				SendCommand(Ping.Address, Ping.Command);
				++Index;
				continue;
			}
			const INT ListID = Ping.ListID;
			const BYTE Cause = Ping.Cause;
			Pings.Remove(Index);
			if (Lost)
				Actor->delegateOnPingTimeout(ListID, Cause);
		}
		return FUdpLink::Update(WaitTime);
		unguard;
	}

	virtual void OnReceivedData(FIpAddr Source, BYTE* Data, INT Count)
	{
		guard(FServerQueryLink::OnReceivedData);
		FArchiveUdpReader Reader(Data, Count);
		BYTE Command = 0;
		Reader << Command;
		if (Reader.IsError())
			return;

		const INT Index = FindPing(Source);
		FPendingPing* Ping = Index != INDEX_NONE ? &Pings(Index) : NULL;
		if (Ping)
			Ping->Answered = 1;
		if (Command == QI_Ping)
			ReceiveState(Reader, Source, Ping);
		else if (Ping && Command == QI_Rules)
			ReceiveRules(Reader, *Ping);
		else if (Ping && Command == QI_Players)
			ReceivePlayers(Reader, *Ping);
		unguard;
	}

private:
	INT FindPing(const FIpAddr& Address) const
	{
		for (INT Index = 0; Index < Pings.Num(); ++Index)
			if (Pings(Index).Address == Address)
				return Index;
		return INDEX_NONE;
	}

	void SendCommand(const FIpAddr& Address, BYTE Command)
	{
		FArchiveUdpWriter Writer(this, Address);
		Writer << Command;
		Writer.Flush();
	}

	// Milliseconds since the server was asked, alone or together with the whole network.
	INT MeasurePing(const FPendingPing* Ping) const
	{
		for (INT Index = Pings.Num() - 1; !Ping && Index >= 0; --Index)
			if (Pings(Index).Address.Addr == INADDR_BROADCAST)
				Ping = &Pings(Index);
		return Ping ? appRound((appSeconds() - Ping->SendTime) * 1000) : UnknownPing;
	}

	void ReceiveState(FArchive& Reader, const FIpAddr& Source, const FPendingPing* Ping)
	{
		guard(FServerQueryLink::ReceiveState);
		FServerResponseLine State;
		Reader << State;
		if (Reader.IsError())
			return;
		State.Ping = MeasurePing(Ping);
		State.IP = Source.GetString(0);
		State.QueryPort = Source.Port;
		if (!Ping)
		{
			Actor->delegateOnReceivedPingInfo(-1, PC_Unknown, State);
			return;
		}

		// This was asked for only to go with the rules. The list has a better ping already.
		const FServerResponseLine& Known = Ping->State;
		if (Ping->Command != QI_Ping)
		{
			if (Pings.Num() > ManyPings)
			{
				State.CurrentPlayers = Known.CurrentPlayers;
				State.MaxPlayers = Known.MaxPlayers;
				State.MapName = Known.MapName;
				State.Ping = Known.Ping;
			}
			else if (Known.Ping < UnknownPing)
				State.Ping = Known.Ping;
		}
		// The master server writes the names of the maps better.
		if (State.MapName == Known.MapName)
			State.MapName = Known.MapName;
		State.PlayerInfo = Known.PlayerInfo;
		State.ServerInfo = Known.ServerInfo;
		Actor->delegateOnReceivedPingInfo(Ping->ListID, Ping->Cause, State);
		unguard;
	}

	void ReceiveRules(FArchive& Reader, FPendingPing& Ping)
	{
		guard(FServerQueryLink::ReceiveRules);
		TArray<FKeyValuePair>& Rules = Ping.State.ServerInfo;
		while (!Reader.AtEnd())
		{
			FKeyValuePair Rule;
			Reader << Rule;
			if (Reader.IsError())
				break;
			AddRule(Rules, Rule);
		}

		UBOOL HasAddress = 0;
		for (INT Index = 0; Index < Rules.Num(); ++Index)
			HasAddress |= Rules(Index).Key == TEXT("IP");
		if (!HasAddress)
		{
			FKeyValuePair Rule;
			Rule.Key = TEXT("IP");
			Rule.Value = FString::Printf(TEXT("%s:%i"), *Ping.State.IP, Ping.State.Port);
			AddRule(Rules, Rule);
		}
		Actor->delegateOnReceivedPingInfo(Ping.ListID, Ping.Cause, Ping.State);
		unguard;
	}

	// A key may come more than once (the mutators do), but not with the same value.
	static void AddRule(TArray<FKeyValuePair>& Rules, const FKeyValuePair& Rule)
	{
		for (INT Index = 0; Index < Rules.Num(); ++Index)
			if (Rules(Index).Key == Rule.Key && Rules(Index).Value == Rule.Value)
				return;
		Rules(Rules.AddZeroed()) = Rule;
	}

	void ReceivePlayers(FArchive& Reader, FPendingPing& Ping)
	{
		guard(FServerQueryLink::ReceivePlayers);
		TArray<FPlayerResponseLine> Received;
		while (!Reader.AtEnd())
		{
			FPlayerResponseLine Player;
			Reader << Player;
			if (Reader.IsError())
				break;
			Received(Received.AddZeroed()) = Player;
		}

		TArray<FPlayerResponseLine>& Players = Ping.State.PlayerInfo;
		for (INT Index = Players.Num() - 1; Index >= 0; --Index)
			for (INT Other = 0; Other < Received.Num(); ++Other)
				if (Players(Index).PlayerNum == Received(Other).PlayerNum)
				{
					Players.Remove(Index);
					break;
				}
		for (INT Index = 0; Index < Received.Num(); ++Index)
			Players(Players.AddZeroed()) = Received(Index);
		Actor->delegateOnReceivedPingInfo(Ping.ListID, Ping.Cause, Ping.State);
		unguard;
	}

	AServerQueryClient*		Actor;
	TArray<FPendingPing>	Pings;
};

IMPLEMENT_CLASS(AMasterServerLink);
IMPLEMENT_CLASS(AServerQueryClient);

void AMasterServerLink::CloseLink()
{
	SetLink(LinkPtr, NULL);
}

void AMasterServerLink::PostScriptDestroyed()
{
	CloseLink();
	Super::PostScriptDestroyed();
}

void AMasterServerLink::Destroy()
{
	CloseLink();
	Super::Destroy();
}

UBOOL AMasterServerLink::Poll(INT WaitTime)
{
	guard(AMasterServerLink::Poll);
	FInternetLink* Link = GetLink(LinkPtr);
	return Link ? Link->Poll(WaitTime) : 0;
	unguard;
}

void AMasterServerLink::UseMasterServers(const TArray<FString>& Addresses, const TArray<INT>& Ports)
{
	guard(AMasterServerLink::UseMasterServers);
	for (INT Index = 0; Index < ARRAY_COUNT(MasterServerAddress); ++Index)
	{
		MasterServerAddress[Index] = Index < Addresses.Num() ? *Addresses(Index) : TEXT("");
		MasterServerPort[Index] = Index < Ports.Num() ? Ports(Index) : 0;
	}
	CurrentMasterServer = 0;
	SaveConfig();
	unguard;
}

void AMasterServerLink::UseNextMasterServer()
{
	++CurrentMasterServer;
	SaveConfig();
}

void AMasterServerLink::execPoll(FFrame& Stack, RESULT_DECL)
{
	guard(AMasterServerLink::execPoll);
	P_GET_INT(WaitTime);
	P_FINISH;
	*(UBOOL*)Result = Poll(WaitTime);
	unguardexec;
}

// Returns NULL if the player has switched off the network list.
static FServerQueryLink* OpenQueryLink(AServerQueryClient* Actor)
{
	if (!Actor->LinkPtr && (!Actor->bLANQuery || Actor->LANPort >= 0))
		SetLink(Actor->LinkPtr, new FServerQueryLink(Actor, Actor->bLANQuery ? Actor->LANPort : 0));
	return (FServerQueryLink*)GetLink(Actor->LinkPtr);
}

void AServerQueryClient::execPingServer(FFrame& Stack, RESULT_DECL)
{
	guard(AServerQueryClient::execPingServer);
	P_GET_INT(ListID);
	P_GET_BYTE(PingCause);
	P_GET_STR(IP);
	P_GET_INT(Port);
	P_GET_BYTE(Command);
	P_GET_STRUCT(FServerResponseLine, State);
	P_FINISH;

	FIpAddr Address = FIpAddr::Parse(*IP, Port);
	if (IP == TEXT("BROADCAST"))
		Address.Addr = INADDR_BROADCAST;
	if (FServerQueryLink* Link = OpenQueryLink(this))
		Link->PingServer(ListID, PingCause, Address, Command, State);
	unguardexec;
}

void AServerQueryClient::execCancelPings(FFrame& Stack, RESULT_DECL)
{
	guard(AServerQueryClient::execCancelPings);
	P_FINISH;
	if (LinkPtr)
		OpenQueryLink(this)->CancelPings();
	unguardexec;
}

// Asks the master server for the list of servers or for the news. Lives for one question.
class FMasterServerClientLink : public FTcpLink
{
public:
	FMasterServerClientLink(AMasterServerClient* InActor, BYTE InCommand)
	:	State(WaitChallenge)
	,	Actor(InActor)
	,	Command(InCommand)
	,	Finished(0)
	,	Expected(0)
	,	Received(0)
	,	Compressed(0)
	{
		Actor->eventGetMasterServer(HostName, HostPort);
	}

	void Start()
	{
		Resolve(*HostName);
	}

protected:
	virtual void OnResolved(FIpAddr Address)
	{
		Address.Port = HostPort;
		debugf(TEXT("Master server %s is %s"), *HostName, *Address.GetString(1));
		Connect(Address);
	}

	virtual void OnResolveFailed()		{ TryNextTime(); }
	virtual void OnConnectionFailed()	{ TryNextTime(); }

	virtual void OnClosed()
	{
		if (Expected)
			Finish(RI_ConnectionTimeout);
		else if (!Finished)
			TryNextTime();
	}

	virtual void OnDataReceived()
	{
		guard(FMasterServerClientLink::OnDataReceived);
		while (DataAvailable() && !Finished)
		{
			switch (State)
			{
			case WaitChallenge:
				AnswerChallenge();
				break;
			case WaitApproval:
				ReceiveApproval();
				break;
			case WaitAnswer:
				ReceiveAnswer();
				break;
			case WaitServers:
				ReceiveServer();
				break;
			}
		}
		unguard;
	}

private:
	enum EState { WaitChallenge, WaitApproval, WaitAnswer, WaitServers };

	void Finish(BYTE Response, INT Info = 0)
	{
		if (Finished || Released)
			return;
		Finished = 1;
		Close();
		Actor->delegateOnQueryFinished(Response, Info);
	}

	void TryNextTime()
	{
		debugf(TEXT("Master server %s does not answer"), *HostName);
		Actor->UseNextMasterServer();
		Finish(RI_ConnectionFailed);
	}

	void ReportNews(BYTE Kind, const FString& Text)
	{
		if (!Released)
			Actor->delegateOnReceivedMOTDData(Kind, Text);
	}

	void AnswerChallenge()
	{
		FString Challenge, Language = UObject::GetLanguage();
		INT Version = ENGINE_VERSION;
		BYTE Platform = GRunningOS;
		*ArRecv << Challenge;
		*ArSend << Version << Platform << Language;
		ArSend->Flush();
		State = WaitApproval;
	}

	void ReceiveApproval()
	{
		guard(FMasterServerClientLink::ReceiveApproval);
		FString Approval;
		*ArRecv << Approval;
		if (Approval == TEXT("APPROVED"))
		{
			*ArSend << Command;
			if (Command == CTM_Query)
				*ArSend << Actor->Query;
			ArSend->Flush();
			State = WaitAnswer;
		}
		else if (Approval == TEXT("UPGRADE"))
		{
			INT Version = 0;
			TArray<FString> DownloadSites;
			FString News;
			*ArRecv << Version << DownloadSites << News;
			ReportNews(MR_MandatoryUpgrade, FString::Printf(TEXT("%i"), Version));
			ReportNews(MR_MOTD, News);
			Finish(RI_MustUpgrade, Version);
		}
		else if (Approval == TEXT("MSLIST"))
		{
			TArray<FString> Addresses;
			TArray<INT> Ports;
			*ArRecv << Addresses << Ports;
			if (!ArRecv->IsError())
				Actor->UseMasterServers(Addresses, Ports);
			Finish(RI_ConnectionFailed);
		}
		else if (Approval == TEXT("DENIED"))
			Finish(RI_AuthenticationFailed);
		else
			TryNextTime();
		unguard;
	}

	void ReceiveAnswer()
	{
		guard(FMasterServerClientLink::ReceiveAnswer);
		if (Command == CTM_Query)
		{
			*ArRecv << Expected << Compressed;
			Actor->ResultCount = Expected;
			State = WaitServers;
			if (Expected <= 0)
				Finish(RI_Success);
			return;
		}
		if (Command == CTM_GetMOTD)
		{
			FString News;
			INT Version = 0;
			*ArRecv << News << Version;
			ReportNews(MR_MOTD, News);
			if (Version)
			{
				TArray<FString> DownloadSites;
				*ArRecv << DownloadSites;
				ReportNews(MR_OptionalUpgrade, FString::Printf(TEXT("%i"), Version));
			}
		}
		Finish(RI_Success);
		unguard;
	}

	void ReceiveServer()
	{
		guard(FMasterServerClientLink::ReceiveServer);
		FServerResponseLine Server;
		Server.ServerID = Server.Port = Server.QueryPort = Server.CurrentPlayers = Server.MaxPlayers = Server.Ping = 0;
		if (Compressed)
			ReadCompressed(Server);
		else
			*ArRecv << Server;
		if (ArRecv->IsError())
			return;		// The link closes and reports it.
		++Received;
		Actor->delegateOnReceivedServer(Server);
		if (Received >= Expected)
			Finish(RI_Success);
		unguard;
	}

	void ReadCompressed(FServerResponseLine& Server)
	{
		guard(FMasterServerClientLink::ReadCompressed);
		DWORD IP = 0;
		_WORD Port = 0, QueryPort = 0;
		BYTE CurrentPlayers = 0, MaxPlayers = 0;
		*ArRecv << IP << Port << QueryPort << Server.ServerName << Server.MapName << Server.GameType << CurrentPlayers << MaxPlayers;
		Server.IP = FIpAddr(ntohl(IP), 0).GetString(0);
		Server.Port = Port;
		Server.QueryPort = QueryPort;
		Server.CurrentPlayers = CurrentPlayers;
		Server.MaxPlayers = MaxPlayers;
		if (Server.ServerName.Len() == 25)
			Server.ServerName += TEXT("....");		// It was cut there.

		static const struct { const TCHAR* Class; const TCHAR* Prefix; } GameTypes[] =
		{
			{ TEXT("xDeathMatch"),	TEXT("DM-") },
			{ TEXT("xCTFGame"),		TEXT("CTF-") },
			{ TEXT("xBombingRun"),	TEXT("BR-") },
			{ TEXT("xTeamGame"),	TEXT("DM-") },
			{ TEXT("xDoubleDom"),	TEXT("DOM-") },
		};
		const INT GameType = Server.GameType.Len() == 1 ? (*Server.GameType)[0] - '0' : INDEX_NONE;
		if (GameType < 0 || GameType >= ARRAY_COUNT(GameTypes))
			return;
		Server.GameType = GameTypes[GameType].Class;
		const INT Dash = Server.MapName.InStr(TEXT("-"));
		if (Dash != 2 && Dash != 3)
			Server.MapName = FString(GameTypes[GameType].Prefix) + Server.MapName;
		unguard;
	}

	EState					State;
	AMasterServerClient*	Actor;
	BYTE					Command;
	UBOOL					Finished;
	INT						Expected, Received;
	BYTE					Compressed;
	FString					HostName;
	INT						HostPort;
};

IMPLEMENT_CLASS(AMasterServerClient);

void AMasterServerClient::CloseLink()
{
	SetLink(MSLinkPtr, NULL);
	Super::CloseLink();
}

UBOOL AMasterServerClient::Poll(INT WaitTime)
{
	guard(AMasterServerClient::Poll);
	Super::Poll(WaitTime);
	FInternetLink* Link = GetLink(MSLinkPtr);
	return Link ? Link->Poll(WaitTime) : 0;
	unguard;
}

void AMasterServerClient::execStartQuery(FFrame& Stack, RESULT_DECL)
{
	guard(AMasterServerClient::execStartQuery);
	P_GET_BYTE(Command);
	P_FINISH;
	ResultCount = 0;
	FMasterServerClientLink* Link = new FMasterServerClientLink(this, Command);
	SetLink(MSLinkPtr, Link);
	Link->Start();
	unguardexec;
}

void AMasterServerClient::execStop(FFrame& Stack, RESULT_DECL)
{
	guard(AMasterServerClient::execStop);
	P_FINISH;
	SetLink(MSLinkPtr, NULL);
	unguardexec;
}

void AMasterServerClient::execLaunchAutoUpdate(FFrame& Stack, RESULT_DECL)
{
	P_FINISH;
	debugf(TEXT("This version of the game does not update itself"));
}
