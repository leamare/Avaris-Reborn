// Tells the master server and the local network about a running server.
#include "UnIpDrv.h"
#include "NetDriver.h"

static const DOUBLE RefreshTime = 60.0;

// A list goes on in the next datagram after this.
static const INT FullDatagram = 450;

// The master server learns from these which ports a router gives to the server.
class FHeartbeatLink : public FUdpLink
{
public:
	FHeartbeatLink(BYTE InType) : Type(InType) {}
	FHeartbeatLink(BYTE InType, const FSocketData& Shared) : FUdpLink(Shared), Type(InType) {}

	void SendHeartbeat(const FIpAddr& Address, INT Code)
	{
		FArchiveUdpWriter Writer(this, Address);
		Writer << Type << Code;
		Writer.Flush();
	}

protected:
	virtual void OnReceivedData(FIpAddr Source, BYTE* Data, INT Count) {}

private:
	BYTE Type;
};

// Answers the questions of FServerQueryLink.
class FServerQueryInterface : public FHeartbeatLink
{
public:
	FServerQueryInterface(AMasterServerUplink* InActor, INT Port)
	:	FHeartbeatLink(HB_QueryInterface)
	,	Actor(InActor)
	{
		BindPort(Port);
	}

	void Answer(const FIpAddr& Source, const BYTE* Data, INT Count)
	{
		guard(FServerQueryInterface::Answer);
		FArchiveUdpReader Reader(Data, Count);
		BYTE Command = 0;
		Reader << Command;
		if (Reader.IsError() || !Reader.AtEnd())
			return;

		FArchiveUdpWriter Writer(this, Source);
		switch (Command)
		{
		case QI_Ping:
			SendState(Source);
			break;
		case QI_Rules:
			SendList(Writer, QI_Rules, Actor->ServerState.ServerInfo);
			break;
		case QI_Players:
			SendPlayers(Writer);
			break;
		case QI_RulesAndPlayers:
			SendList(Writer, QI_Rules, Actor->ServerState.ServerInfo);
			SendPlayers(Writer);
			break;
		case QI_SmallPing:
			{
				BYTE Letter = 'P';
				Writer << Command << Letter;
				Writer.Flush();
			}
			break;
		}
		unguard;
	}

	void SendState(const FIpAddr& Address)
	{
		guard(FServerQueryInterface::SendState);
		BYTE Command = QI_Ping;
		FServerResponseLine State = Actor->ServerState;
		State.ServerInfo.Empty();
		State.PlayerInfo.Empty();
		FArchiveUdpWriter Writer(this, Address);
		Writer << Command << State;
		Writer.Flush();
		unguard;
	}

protected:
	virtual void OnReceivedData(FIpAddr Source, BYTE* Data, INT Count)
	{
		Answer(Source, Data, Count);
	}

private:
	void SendPlayers(FArchiveUdpWriter& Writer)
	{
		if (Actor->ServerState.PlayerInfo.Num())
			SendList(Writer, QI_Players, Actor->ServerState.PlayerInfo);
	}

	template<class T> static void SendList(FArchiveUdpWriter& Writer, BYTE Command, TArray<T>& List)
	{
		Writer << Command;
		for (INT Index = 0; Index < List.Num(); ++Index)
		{
			if (Writer.Tell() > FullDatagram)
			{
				Writer.Flush();
				Writer << Command;
			}
			Writer << List(Index);
		}
		Writer.Flush();
	}

	AMasterServerUplink* Actor;
};

// Hears the questions to everybody in the local network. The answers come from the usual port.
class FServerLANInterface : public FUdpLink
{
public:
	FServerLANInterface(AMasterServerUplink* InActor, FServerQueryInterface* InQueryInterface)
	:	Actor(InActor)
	,	QueryInterface(InQueryInterface)
	{
		BindPort(Actor->LANServerPort);
		if (Actor->LANPort >= 0)
		{
			// Somebody may have the list open already.
			Actor->eventRefresh();
			QueryInterface->SendState(FIpAddr(INADDR_BROADCAST, Actor->LANPort));
		}
	}

protected:
	virtual void OnReceivedData(FIpAddr Source, BYTE* Data, INT Count)
	{
		Actor->eventRefresh();
		QueryInterface->Answer(Source, Data, Count);
	}

private:
	AMasterServerUplink*	Actor;
	FServerQueryInterface*	QueryInterface;
};

class FMasterServerUplinkLink : public FTcpLink
{
public:
	FMasterServerUplinkLink(AMasterServerUplink* InActor, UTcpNetDriver* NetDriver)
	:	State(WaitChallenge)
	,	Actor(InActor)
	,	GameHeartbeat(HB_GamePort, NetDriver->GetSocketData())
	,	GamespyHeartbeat(NULL)
	,	QueryInterface(InActor, NetDriver->GetSocketData().Port + 1)
	,	LANInterface(NULL)
	,	Failed(0)
	,	ShouldReconnect(1)
	,	LastRefresh(-RefreshTime)
	,	LastHeartbeat(0)
	,	HeartbeatPeriod(0)
	,	Server(0, 0)
	{
		if (Actor->GamespyQueryLink)
			GamespyHeartbeat = new FHeartbeatLink(HB_GamespyQueryPort, Actor->GamespyQueryLink->GetSocketData());
		if (Actor->LANServerPort >= 0)
			LANInterface = new FServerLANInterface(Actor, &QueryInterface);
	}

	virtual ~FMasterServerUplinkLink()
	{
		delete GamespyHeartbeat;
		delete LANInterface;
	}

	void Reconnect()
	{
		guard(FMasterServerUplinkLink::Reconnect);
		Close();
		State = WaitChallenge;
		Failed = 0;
		ShouldReconnect = 1;
		INT Port = 0;
		Actor->eventGetMasterServer(HostName, Port);
		Server.Port = Port;
		Resolve(*HostName);
		unguard;
	}

	void SendStatLine(const FString& Line)
	{
		guard(FMasterServerUplinkLink::SendStatLine);
		if (State != Open || LinkState != LINK_Connected)
		{
			if (Actor->DoUplink)
				WaitingStats(WaitingStats.AddZeroed()) = Line;
			return;
		}
		BYTE Command = STM_Stats;
		FString Text = Line;
		*ArSend << Command << Text;
		ArSend->Flush();
		unguard;
	}

protected:
	virtual UBOOL Update(INT WaitTime)
	{
		guard(FMasterServerUplinkLink::Update);
		const UBOOL Result = FTcpLink::Update(WaitTime);
		if (LANInterface)
			LANInterface->Poll();
		QueryInterface.Poll();
		if (Failed)
		{
			Failed = 0;
			Actor->eventConnectionFailed(ShouldReconnect);
			return Result;
		}

		if (appSeconds() - LastRefresh > RefreshTime)
			Refresh();
		if (State == Open && LinkState == LINK_Connected && Actor->ServerBehindNAT && HeartbeatPeriod > 0
			&& appSeconds() - LastHeartbeat > HeartbeatPeriod)
		{
			LastHeartbeat = appSeconds();
			SendHeartbeat(HB_QueryInterface, 0);
			SendHeartbeat(HB_GamePort, 0);
			SendHeartbeat(HB_GamespyQueryPort, 0);
		}
		return Result;
		unguard;
	}

	virtual void OnResolved(FIpAddr Address)
	{
		Server.Addr = Address.Addr;
		debugf(TEXT("Master server %s is %s"), *HostName, *Server.GetString(1));
		Connect(Server);
	}

	virtual void OnResolveFailed()		{ UseNextServer(); }
	virtual void OnConnectionFailed()	{ UseNextServer(); }
	virtual void OnClosed()				{ Failed = 1; }

	virtual void OnDataReceived()
	{
		guard(FMasterServerUplinkLink::OnDataReceived);
		while (DataAvailable() && !Failed)
		{
			switch (State)
			{
			case WaitChallenge:
				AnswerChallenge();
				break;
			case WaitApproval:
				ReceiveApproval();
				break;
			case WaitHeartbeats:
				ReceiveHeartbeatRequest();
				break;
			case Open:
				ReceiveCommand();
				break;
			}
		}
		unguard;
	}

private:
	enum EState { WaitChallenge, WaitApproval, WaitHeartbeats, Open };

	void Fail(UBOOL Reconnect)
	{
		Close();
		Failed = 1;
		ShouldReconnect = Reconnect;
	}

	void UseNextServer()
	{
		debugf(TEXT("Master server %s does not answer"), *HostName);
		Actor->UseNextMasterServer();
		Fail(1);
	}

	void SendHeartbeat(BYTE Type, INT Code)
	{
		if (Type == HB_QueryInterface)
			QueryInterface.SendHeartbeat(Server, Code);
		else if (Type == HB_GamePort)
			GameHeartbeat.SendHeartbeat(Server, Code);
		else if (Type == HB_GamespyQueryPort && GamespyHeartbeat)
			GamespyHeartbeat->SendHeartbeat(Server, Code);
	}

	void AnswerChallenge()
	{
		FString Challenge, Language = UObject::GetLanguage();
		INT Version = ENGINE_VERSION, MatchID = -1;
		BYTE Platform = GRunningOS;
		*ArRecv << Challenge;
		*ArSend << Version << MatchID << Platform << Language;
		ArSend->Flush();
		State = WaitApproval;
	}

	void ReceiveApproval()
	{
		guard(FMasterServerUplinkLink::ReceiveApproval);
		FString Approval;
		*ArRecv << Approval;
		if (Approval == TEXT("APPROVED"))
		{
			UBOOL BehindNAT = Actor->ServerBehindNAT, Gamespy = GamespyHeartbeat != NULL;
			*ArSend << BehindNAT << Gamespy;
			ArSend->Flush();
			State = WaitHeartbeats;
		}
		else if (Approval == TEXT("UPGRADE"))
		{
			INT Version = 0;
			*ArRecv << Version;
			warnf(TEXT("The master server wants version %i of the game"), Version);
			Fail(0);
		}
		else if (Approval == TEXT("MSLIST"))
		{
			TArray<FString> Addresses;
			TArray<INT> Ports;
			*ArRecv << Addresses << Ports;
			if (!ArRecv->IsError())
				Actor->UseMasterServers(Addresses, Ports);
			Fail(1);
		}
		else if (Approval == TEXT("DENIED"))
		{
			warnf(TEXT("The master server refuses this server"));
			Fail(0);
		}
		else
			UseNextServer();
		unguard;
	}

	void ReceiveHeartbeatRequest()
	{
		guard(FMasterServerUplinkLink::ReceiveHeartbeatRequest);
		BYTE Success = 0;
		*ArRecv << Success;
		if (!Success)
		{
			BYTE Type = 0;
			INT Code = 0;
			*ArRecv << Type << Code;
			if (!ArRecv->IsError())
				SendHeartbeat(Type, Code);
			return;
		}

		DWORD QueryPort, GamePort, GamespyPort;		// As seen from outside. Nobody asks for them.
		*ArRecv << HeartbeatPeriod << QueryPort << GamePort << GamespyPort;
		if (ArRecv->IsError())
			return;
		State = Open;
		LastHeartbeat = appSeconds();
		Refresh();
		TArray<FString> Lines = WaitingStats;
		WaitingStats.Empty();
		for (INT Index = 0; Index < Lines.Num(); ++Index)
			SendStatLine(Lines(Index));
		unguard;
	}

	// The number under which the master server keeps this match. The clients get it by replication.
	void ReceiveMatchNumber()
	{
		INT Number = 0;
		*ArRecv << Number;
		if (ArRecv->IsError())
			return;
		Actor->MatchID = Number;
		const AGameInfo* Game = Actor->Level->Game;
		if (AGameReplicationInfo* Info = Game ? Game->GameReplicationInfo : NULL)
			Info->MatchID = Number;
	}

	void ReceiveCommand()
	{
		guard(FMasterServerUplinkLink::ReceiveCommand);
		BYTE Command = 0;
		*ArRecv << Command;
		switch (Command)
		{
		case MTS_ClientChallenge:
			{
				// There are no CD keys to answer with.
				FString Client, Challenge;
				*ArRecv << Client << Challenge;
			}
			break;
		case MTS_ClientAuthFailed:
			{
				FString Client;
				*ArRecv << Client;
				DisconnectClient(Client);
			}
			break;
		case MTS_Shutdown:
			Fail(1);
			break;
		case MTS_MatchID:
			ReceiveMatchNumber();
			break;
		default:
			debugf(TEXT("The master server sent the unknown command %i"), Command);
			break;
		}
		unguard;
	}

	void Refresh()
	{
		guard(FMasterServerUplinkLink::Refresh);
		LastRefresh = appSeconds();
		Actor->eventRefresh();
		if (State != Open || LinkState != LINK_Connected)
			return;

		TArray<FString> Clients;
		if (const UNetDriver* NetDriver = Actor->XLevel->NetDriver)
			for (INT Index = 0; Index < NetDriver->ClientConnections.Num(); ++Index)
				if (NetDriver->ClientConnections(Index)->Actor)
					Clients(Clients.AddZeroed()) = NetDriver->ClientConnections(Index)->LowLevelGetRemoteAddress();
		BYTE Command = STM_GameState;
		*ArSend << Command << Clients << Actor->ServerState;
		ArSend->Flush();
		unguard;
	}

	void DisconnectClient(FString Client)
	{
		guard(FMasterServerUplinkLink::DisconnectClient);
		if (const UNetDriver* NetDriver = Actor->XLevel->NetDriver)
			for (INT Index = 0; Index < NetDriver->ClientConnections.Num(); ++Index)
			{
				UNetConnection* Connection = NetDriver->ClientConnections(Index);
				if (Connection->LowLevelGetRemoteAddress() != Client)
					continue;
				debugf(TEXT("The master server refuses the client %s"), *Client);
				if (Connection->Actor)
					Connection->Actor->eventClientMessage(FString(TEXT("Your CD key is invalid or in use by another player.")), NAME_None);
				delete Connection;
				return;
			}

		BYTE Command = STM_ClientDisconnectFailed;
		*ArSend << Command << Client;
		ArSend->Flush();
		unguard;
	}

	EState					State;
	AMasterServerUplink*	Actor;
	FHeartbeatLink			GameHeartbeat;
	FHeartbeatLink*			GamespyHeartbeat;
	FServerQueryInterface	QueryInterface;
	FServerLANInterface*	LANInterface;
	TArray<FString>			WaitingStats;
	UBOOL					Failed, ShouldReconnect;
	DOUBLE					LastRefresh, LastHeartbeat;
	INT						HeartbeatPeriod;
	FString					HostName;
	FIpAddr					Server;
};

IMPLEMENT_CLASS(AMasterServerUplink);

static FMasterServerUplinkLink* OpenUplink(AMasterServerUplink* Actor)
{
	guard(OpenUplink);
	if (!Actor->LinkPtr)
	{
		UTcpNetDriver* NetDriver = Cast<UTcpNetDriver>(Actor->XLevel->NetDriver);
		if (!NetDriver)
			return NULL;
		FInternetLink* Link = new FMasterServerUplinkLink(Actor, NetDriver);
		Actor->LinkPtr = appPointerIndex(Link);
	}
	return (FMasterServerUplinkLink*)(FInternetLink*)appPointerFromIndex(Actor->LinkPtr);
	unguard;
}

void AMasterServerUplink::Reconnect()
{
	guard(AMasterServerUplink::Reconnect);
	// The link answers the local network without a master server too.
	FMasterServerUplinkLink* Link = OpenUplink(this);
	if (Link && DoUplink)
		Link->Reconnect();
	unguard;
}
SCRIPT_BODY(AMasterServerUplink, Reconnect)

UBOOL AMasterServerUplink::LogStatLine(const FString& Line)
{
	guard(AMasterServerUplink::LogStatLine);
	FMasterServerUplinkLink* Link = OpenUplink(this);
	if (Link)
		Link->SendStatLine(Line);
	return Link != NULL;
	unguard;
}
SCRIPT_BODY(AMasterServerUplink, LogStatLine)
