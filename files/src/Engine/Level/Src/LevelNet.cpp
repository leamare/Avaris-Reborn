// The level as a server and as a client: listening, joining and the text messages between both.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"
#include "UnNet.h"
#include "ServerConsole.h"

UBOOL ULevel::IsServer()
{
	return !(NetDriver && NetDriver->ServerConnection) && !(DemoRecDriver && DemoRecDriver->ServerConnection);
}

/*-----------------------------------------------------------------------------
	Listening.
-----------------------------------------------------------------------------*/

UBOOL ULevel::Listen(FString& Error)
{
	guard(ULevel::Listen);
	if (NetDriver || !GetLinker())
	{
		Error = LocalizeError(NetDriver ? TEXT("NetAlready") : TEXT("NetListen"), TEXT("Engine"));
		return 0;
	}

	UClass* const DriverClass = StaticLoadClass(UNetDriver::StaticClass(), NULL, TEXT("ini:Engine.Engine.NetworkDevice"), NULL, LOAD_NoFail, NULL);
	NetDriver = ConstructObject<UNetDriver>(DriverClass);
	if (!NetDriver->InitListen(this, URL, Error))
	{
		debugf(TEXT("Failed to listen: %s"), *Error);
		delete NetDriver;
		NetDriver = NULL;
		return 0;
	}

	static const UBOOL IsLan = ParseParam(appCmdLine(), TEXT("lanplay"));
	if (!IsLan && NetDriver->MaxInternetClientRate > 2500)
		NetDriver->MaxClientRate = Min(NetDriver->MaxClientRate, NetDriver->MaxInternetClientRate);

	UGameEngine* const Game = CastChecked<UGameEngine>(Engine);
	Game->BuildServerMasterMap(NetDriver, this);
	SpawnServerActors(Game->ServerActors);

	ALevelInfo* const Info = GetLevelInfo();
	Info->NetMode = Engine->Client ? NM_ListenServer : NM_DedicatedServer;
	Info->NextSwitchCountdown = NetDriver->ServerTravelPause;
	Info->bLanPlay = IsLan;
	return 1;
	unguard;
}

// Helpers of a server from the settings, each a class with values for its config properties: "Package.Class Name=Value ..."
void ULevel::SpawnServerActors(const TArray<FString>& Descriptions)
{
	guard(ULevel::SpawnServerActors);
	for (INT Index = 0; Index < Descriptions.Num(); ++Index)
	{
		const TCHAR* Text = *Descriptions(Index);
		TCHAR Word[240];
		if (!ParseToken(Text, Word, ARRAY_COUNT(Word), 1))
			continue;
		debugf(TEXT("Spawning: %s"), Word);
		AActor* const Helper = SpawnActor(StaticLoadClass(AActor::StaticClass(), NULL, Word, NULL, LOAD_NoFail, NULL));
		while (Helper && ParseToken(Text, Word, ARRAY_COUNT(Word), 1))
		{
			TCHAR* const Equals = appStrchr(Word, '=');
			if (!Equals)
				continue;
			*Equals = 0;
			for (TFieldIterator<UProperty,CLASS_IsAUProperty> Property(Helper->GetClass()); Property; ++Property)
				if ((Property->PropertyFlags & CPF_Config) && appStricmp(Property->GetName(), Word) == 0)
					Property->ImportText(Equals + 1, (BYTE*)Helper + Property->Offset, 0);
		}
	}
	unguard;
}

/*-----------------------------------------------------------------------------
	Connections and channels.
-----------------------------------------------------------------------------*/

EAcceptConnection ULevel::NotifyAcceptingConnection()
{
	guard(ULevel::NotifyAcceptingConnection);
	check(NetDriver);
	EAcceptConnection Answer = ACCEPTC_Accept;
	if (NetDriver->ServerConnection)
		Answer = ACCEPTC_Reject;
	else if (GetLevelInfo()->NextURL != TEXT(""))
		Answer = ACCEPTC_Ignore;
	debugf(NAME_DevNet, TEXT("%s: new connection, answer %i"), GetName(), Answer);
	return Answer;
	unguard;
}

void ULevel::NotifyAcceptedConnection(UNetConnection* Connection)
{
	guard(ULevel::NotifyAcceptedConnection);
	check(NetDriver && !NetDriver->ServerConnection);
	debugf(NAME_NetComeGo, TEXT("Open %s %s %s"), GetName(), appTimestamp(), *Connection->LowLevelGetRemoteAddress());
	unguard;
}

// A server opens channels for actors. A client opens the one for control and those for files that it wants.
UBOOL ULevel::NotifyAcceptingChannel(UChannel* Channel)
{
	guard(ULevel::NotifyAcceptingChannel);
	check(Channel && Channel->Connection && Channel->Connection->Driver);
	const UBOOL IsWanted = Channel->Connection->Driver->ServerConnection
		? Channel->ChType == CHTYPE_Actor
		: (Channel->ChType == CHTYPE_Control && Channel->ChIndex == 0) || Channel->ChType == CHTYPE_File;
	if (!IsWanted)
		debugf(NAME_DevNet, TEXT("%s: refused channel %i of type %i"), GetName(), Channel->ChIndex, Channel->ChType);
	return IsWanted;
	unguard;
}

void ULevel::NotifyReceivedFile(UNetConnection* Connection, INT PackageIndex, const TCHAR* Error, UBOOL Skipped)
{
	appErrorf(TEXT("Level received unexpected file"));
}

UBOOL ULevel::NotifySendingFile(UNetConnection* Connection, FGuid Guid)
{
	return IsServer();
}

// Nothing arrives any more. A player who cuts the line could run around while all others stand still, so the match stops.
void ULevel::NotifyStandbyHack(UBOOL bStandby)
{
	guard(ULevel::NotifyStandbyHack);
	debugf(NAME_DevNet, TEXT("Network standby: %s"), bStandby ? GTrue : GFalse);
	UViewport* const Viewport = Engine && Engine->Client && Engine->Client->Viewports.Num() ? Engine->Client->Viewports(0) : NULL;
	const AGameReplicationInfo* const Match = GetLevelInfo()->GRI;
	if (!Viewport || !Viewport->Actor || !Match)
		return;
	const AGameInfo* const Game = GetLevelInfo()->Game;
	const UBOOL IsRunning = Match->bMatchHasBegun && !Match->bGameEnded && !(Game && Game->bAlreadyChanged);
	if (!bStandby || IsRunning)
		Viewport->Actor->eventToggleStandbyMode(bStandby);
	unguard;
}

/*-----------------------------------------------------------------------------
	Text messages.
-----------------------------------------------------------------------------*/

void ULevel::NotifyReceivedText(UNetConnection* Connection, const TCHAR* Text)
{
	guard(ULevel::NotifyReceivedText);
	if (ParseCommand(&Text, TEXT("USERFLAG")))
	{
		Connection->UserFlags = appAtoi(Text);
		return;
	}
	const UBOOL IsClient = !IsServer();
	debugf(NAME_DevNet, TEXT("Level %s received: %s"), IsClient ? TEXT("client") : TEXT("server"), Text);
	if (IsClient)
		ReceivedFromServer(Connection, Text);
	else
		ReceivedFromClient(Connection, Text);
	unguard;
}

static UClass* LoadActorClass(const TCHAR* Text)
{
	FString Name;
	Parse(Text, TEXT("CLASS="), Name);
	UClass* const Class = (UClass*)UObject::StaticLoadObject(UClass::StaticClass(), NULL, *Name, NULL, LOAD_NoWarn, NULL);
	return Class && Class->IsChildOf(AActor::StaticClass()) ? Class : NULL;
}

void ULevel::ReceivedFromServer(UNetConnection* Connection, const TCHAR* Text)
{
	if (ParseCommand(&Text, TEXT("FAILURE")) || ParseCommand(&Text, TEXT("FAILCODE")))
	{
		// Back to the menu, with the reason.
		check(Engine->Client->Viewports.Num());
		ParseCommand(&Text, TEXT("FORCED"));
		TCHAR Target[256] = TEXT("?failed");
		if (*Text)
		{
			appStrncat(Target, TEXT("?failmsg="), ARRAY_COUNT(Target));
			appStrncat(Target, Text, ARRAY_COUNT(Target));
		}
		Engine->SetClientTravel(Engine->Client->Viewports(0), Target, 0, TRAVEL_Absolute);
	}
	else if (ParseCommand(&Text, TEXT("UNLOAD")))
	{
		if (UClass* const Class = LoadActorClass(Text))
			GetLevelInfo()->eventAddUnloadClass(Class);
	}
	else if (ParseCommand(&Text, TEXT("LOAD")))
	{
		if (UClass* const Class = LoadActorClass(Text))
			GetLevelInfo()->eventDynamicLoadAssetsFor(Class);
	}
}

// HELLO, LOGIN, HAVE and SKIP for packages, JOIN, and JOINSPLIT for each further player. What comes at a wrong time does nothing:
// the list of packages has to stay as it is as soon as there are actors on their way.
void ULevel::ReceivedFromClient(UNetConnection* Connection, const TCHAR* Text)
{
	// Refused, but the rest of the packet is still there.
	if (Connection->State == USOCK_Closed)
		return;
	const UBOOL HasLogin = Connection->bPassedChallenge;
	const UBOOL HasJoined = Connection->bValidated;
	if (ParseCommand(&Text, TEXT("HELLO")))
	{
		if (!HasLogin)
			ReceivedHello(Connection, Text);
	}
	else if (ParseCommand(&Text, TEXT("NETSPEED")))
	{
		Connection->CurrentNetSpeed = Clamp(appAtoi(Text), 1800, NetDriver->MaxClientRate);
		debugf(TEXT("Client netspeed is %i"), Connection->CurrentNetSpeed);
	}
	else if (ParseCommand(&Text, TEXT("HAVE")))
	{
		FGuid Guid(0,0,0,0);
		INT Generation = 0;
		Parse(Text, TEXT("GUID="), Guid);
		if (Parse(Text, TEXT("GEN="), Generation) && HasLogin && !HasJoined)
			Connection->PackageMap->SetRemoteGeneration(Guid, Generation);
	}
	else if (ParseCommand(&Text, TEXT("SKIP")))
	{
		FGuid Guid(0,0,0,0);
		Parse(Text, TEXT("GUID="), Guid);
		if (!HasLogin || HasJoined)
			return;
		debugf(TEXT("User skipped download of %s"), Guid.String());
		Connection->PackageMap->RemovePackage(Guid);
	}
	else if (ParseCommand(&Text, TEXT("LOGIN")))
	{
		if (!HasLogin)
			ReceivedLogin(Connection, Text);
	}
	else if (ParseCommand(&Text, TEXT("JOIN")))
	{
		ReceivedJoin(Connection);
	}
	else if (ParseCommand(&Text, TEXT("JOINSPLIT")))
	{
		ReceivedJoinSplit(Connection, Text);
	}
	else if (ParseCommand(&Text, TEXT("KEEPALIVE")))
	{
		// Back again, so that the client knows that the server still waits.
		Connection->Logf(TEXT("KEEPALIVE"));
		Connection->FlushNet();
	}
}

/*-----------------------------------------------------------------------------
	Joining, step by step.
-----------------------------------------------------------------------------*/

void ULevel::RefuseClient(UNetConnection* Connection, const TCHAR* Reason)
{
	Connection->Logf(TEXT("FAILURE %s"), Reason);
	Connection->FlushNet();
	Connection->State = USOCK_Closed;
}

void ULevel::ReceivedHello(UNetConnection* Connection, const TCHAR* Text)
{
	// Clients that do not tell their version are as old as this.
	INT MinVersion = 219;
	INT Version = 219;
	Parse(Text, TEXT("MINVER="), MinVersion);
	Parse(Text, TEXT("VER="), Version);
	if (Version < ENGINE_MIN_NET_VERSION || MinVersion > ENGINE_VERSION)
	{
		Connection->Logf(TEXT("UPGRADE MINVER=%i VER=%i"), ENGINE_MIN_NET_VERSION, ENGINE_VERSION);
		Connection->FlushNet();
		Connection->State = USOCK_Closed;
		return;
	}
	Connection->NegotiatedVer = Min(Version, ENGINE_VERSION);
	Connection->Challenge = (appCycles() ^ (appRand() << 8)) | 1;
	const INT HasStatistics = GetLevelInfo()->Game->bEnableStatLogging;
	Connection->Logf(TEXT("CHALLENGE VER=%i CHALLENGE=%i STATS=%i"), Connection->NegotiatedVer, Connection->Challenge, HasStatistics);
	Connection->FlushNet();
}

void ULevel::ReceivedLogin(UNetConnection* Connection, const TCHAR* Text)
{
	guard(ULevel::ReceivedLogin);
	INT Response = 0;
	if (!Connection->Challenge || !Parse(Text, TEXT("RESPONSE="), Response) || Engine->ChallengeResponse(Connection->Challenge) != Response)
	{
		debugf(NAME_DevNet, TEXT("Client %s failed CHALLENGE."), *Connection->LowLevelGetRemoteAddress());
		RefuseClient(Connection, TEXT("CHALLENGE"));
		return;
	}
	Connection->bPassedChallenge = 1;

	TCHAR Request[1024] = TEXT("");
	Parse(Text, TEXT("URL="), Request, ARRAY_COUNT(Request));
	Connection->RequestURL = Request;
	debugf(NAME_DevNet, TEXT("Login request: %s"), Request);

	// The game looks at the password and at the list of banned players.
	const TCHAR* Options = appStrchr(Request, '?');
	FString Error, FailCode;
	GetLevelInfo()->Game->eventPreLogin(Options ? Options : TEXT(""), Connection->LowLevelGetRemoteAddress(), Error, FailCode);
	if (Error == TEXT(""))
		Error = FServerConsole::Refuse(Options ? Options : TEXT(""), Connection->LowLevelGetRemoteAddress());
	if (Error != TEXT(""))
	{
		debugf(NAME_DevNet, TEXT("PreLogin failure: %s (%s)"), *Error, *FailCode);
		Connection->Logf(TEXT("FAILURE %s"), *Error);
		if (FailCode != TEXT(""))
			Connection->Logf(TEXT("FAILCODE %s"), *FailCode);
		Connection->FlushNet();
		Connection->State = USOCK_Closed;
		return;
	}
	WelcomePlayer(Connection);
	unguard;
}

// Sends the packages of the server, the classes of all players, so that the client loads them in time, and the map.
void ULevel::WelcomePlayer(UNetConnection* Connection, const TCHAR* Optional)
{
	guard(ULevel::WelcomePlayer);
	Connection->PackageMap->Copy(Connection->Driver->MasterMap);
	Connection->SendPackageMap();

	ALevelInfo* const Info = GetLevelInfo();
	for (AController* Controller = Info->ControllerList; Controller; Controller = Controller->nextController)
	{
		UClass* const Class = Controller->PlayerReplicationInfo ? Controller->PlayerReplicationInfo->PawnClass : NULL;
		if (!Class)
			continue;
		Connection->Logf(TEXT("LOAD CLASS=%s"), Controller->PawnClass ? Controller->PawnClass->GetPathName() : Class->GetPathName());
		TArray<FString> Required;
		Class->GetDefaultObject<APawn>()->eventGetLoadClasses(Required);
		for (INT Index = 0; Index < Required.Num(); ++Index)
			Connection->Logf(TEXT("LOAD CLASS=%s"), *Required(Index));
	}

	Connection->Logf(TEXT("WELCOME LEVEL=%s GAME=%s LONE=%i%s%s"), GetOuter()->GetName(),
		Info->Game ? Info->Game->GetClass()->GetPathName() : TEXT(""), Info->bLonePlayer, *Optional ? TEXT(" ") : TEXT(""), Optional);
	Connection->FlushNet();
	unguard;
}

void ULevel::ReceivedJoin(UNetConnection* Connection)
{
	guard(ULevel::ReceivedJoin);
	if (Connection->Actor)
		return;

	// Only after a login, else the password would be good for nothing.
	if (!Connection->bPassedChallenge)
	{
		RefuseClient(Connection, TEXT("CHALLENGE"));
		return;
	}
	Connection->bValidated = 1;
	Connection->PackageMap->Compute();

	FString Error;
	debugf(NAME_DevNet, TEXT("Join request: %s"), *Connection->RequestURL);
	if (SpawnPlayActor(Connection, ROLE_AutonomousProxy, FURL(NULL, *Connection->RequestURL, TRAVEL_Absolute), Error))
	{
		debugf(NAME_DevNet, TEXT("Join succeeded: %s"), *Connection->Actor->PlayerReplicationInfo->PlayerName);
		return;
	}
	debugf(NAME_DevNet, TEXT("Join failure: %s"), *Error);
	RefuseClient(Connection, *Error);
	unguard;
}

static const INT MaxPlayersOfMachine = 4;

// Another player on the same machine. All players of a machine share one connection, and stay or leave together.
void ULevel::ReceivedJoinSplit(UNetConnection* Connection, const TCHAR* Text)
{
	guard(ULevel::ReceivedJoinSplit);
	if (!Connection->bPassedChallenge || !Connection->Actor)
	{
		RefuseClient(Connection, TEXT("CHALLENGE"));
		return;
	}
	INT Gamepad = INDEX_NONE;
	FString Request = Connection->RequestURL;
	Parse(Text, TEXT("GAMEPAD="), Gamepad);
	Parse(Text, TEXT("URL="), Request);
	if (Gamepad < 0 || Gamepad >= MaxPlayersOfMachine || Connection->Children.Num() >= MaxPlayersOfMachine - 1)
	{
		debugf(NAME_DevSplitScreen, TEXT("No further player for gamepad %d"), Gamepad);
		return;
	}
	for (INT Index = 0; Index < Connection->Children.Num(); ++Index)
	{
		const APlayerController* const Player = Connection->Children(Index)->Actor;
		if (Player && Player->NetGamepadID == Gamepad)
		{
			debugf(NAME_DevSplitScreen, TEXT("There is a player for gamepad %d already"), Gamepad);
			return;
		}
	}

	check(!Connection->IsA(UChildConnection::StaticClass()));
	UChildConnection* const Child = NetDriver->CreateChild(Connection);
	FURL Target(NULL, *Request, TRAVEL_Absolute);
	Target.AddOption(*FString::Printf(TEXT("NETGAMEPADID=%i"), Gamepad));
	debugf(NAME_DevSplitScreen, TEXT("Split screen join request: %s"), *Target.String());

	FString Error;
	if (APlayerController* const Player = SpawnPlayActor(Child, ROLE_AutonomousProxy, Target, Error))
	{
		Player->NetGamepadID = Gamepad;
		return;
	}
	debugf(NAME_DevSplitScreen, TEXT("Split screen join failure: %s"), *Error);
	Connection->Children.RemoveItem(Child);
	delete Child;
	RefuseClient(Connection, *Error);
	unguard;
}
