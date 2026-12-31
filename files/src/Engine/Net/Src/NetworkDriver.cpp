// The network side of a level: the connections, their settings and the objects both sides know.
#include "Engine.h"
#include "UnNet.h"

IMPLEMENT_CLASS(UPackageMapLevel);
IMPLEMENT_CLASS(UNetDriver);

// Actors of the map are the same on both sides. Others came into being in the game and are known by their channel.
static AActor* GetSpawnedActor(UObject* Object)
{
	AActor* Actor = Cast<AActor>(Object);
	return Actor && !Actor->bStatic && !Actor->bNoDelete ? Actor : NULL;
}

UBOOL UPackageMapLevel::CanSerializeObject(UObject* Object)
{
	AActor* Actor = GetSpawnedActor(Object);
	return !Actor || Connection->ActorChannels.FindRef(Actor) != NULL;
}

// Returns whether the other side will know the object.
UBOOL UPackageMapLevel::SerializeObject(FArchive& Ar, UClass* Class, UObject*& Object)
{
	BYTE bByChannel = 0;
	DWORD Index = 0;

	if (Ar.IsLoading())
	{
		Object = NULL;
		Ar.SerializeBits(&bByChannel, 1);
		Ar.SerializeInt(Index, bByChannel ? (DWORD)UNetConnection::MAX_CHANNELS : MaxObjectIndex);
		if (Ar.IsError())
			return 1;

		if (!bByChannel)
		{
			Object = IndexToObject(Index, 1);
		}
		else if (Index != 0)	// Channel 0 is the control channel, so it stands for None.
		{
			UChannel* Channel = Index < UNetConnection::MAX_CHANNELS ? Connection->Channels[Index] : NULL;
			if (Channel && Channel->ChType == CHTYPE_Actor && !Channel->bClosing)
				Object = ((UActorChannel*)Channel)->GetActor();
		}

		if (Object && !Object->IsA(Class))
		{
			debugf(TEXT("Received %s where %s is expected"), Object->GetFullName(), Class->GetFullName());
			Object = NULL;
		}
		return 1;
	}

	UBOOL bKnown = 1;
	if (AActor* Actor = GetSpawnedActor(Object))
	{
		UActorChannel* Channel = Connection->ActorChannels.FindRef(Actor);
		bByChannel = 1;
		Index = Channel ? Channel->ChIndex : 0;
		bKnown = Channel && Channel->bOpenAcked;
	}
	else
	{
		const INT Number = Object ? ObjectToIndex(Object) : INDEX_NONE;
		bByChannel = Number == INDEX_NONE;
		Index = bByChannel ? 0 : Number;
	}
	Ar.SerializeBits(&bByChannel, 1);
	Ar.SerializeInt(Index, bByChannel ? (DWORD)UNetConnection::MAX_CHANNELS : MaxObjectIndex);
	return bKnown;
}

// Settings must not be touched here, they are there already.
UNetDriver::UNetDriver()
:	Time(0.f)
,	LastReceiveTime(0.f)
,	bStandByCheatFound(0)
,	DownloadManagers(E_NoInit)
{
	RoleProperty = FindObjectChecked<UProperty>(AActor::StaticClass(), TEXT("Role"));
	RemoteRoleProperty = FindObjectChecked<UProperty>(AActor::StaticClass(), TEXT("RemoteRole"));
	MasterMap = new UPackageMap;
	ProfileStats = ParseParam(appCmdLine(), TEXT("profilestats"));
}

void UNetDriver::StaticConstructor()
{
	MaxClientRate = 10000;
	MaxInternetClientRate = 7000;

#define SETTING(Type, Name) new(GetClass(), TEXT(#Name), RF_Public) Type(CPP_PROPERTY(Name), TEXT("Client"), CPF_Config)
	SETTING(UFloatProperty, ConnectionTimeout);
	SETTING(UFloatProperty, InitialConnectTimeout);
	SETTING(UFloatProperty, KeepAliveTime);
	SETTING(UFloatProperty, RelevantTimeout);
	SETTING(UFloatProperty, SpawnPrioritySeconds);
	SETTING(UFloatProperty, ServerTravelPause);
	SETTING(UIntProperty, MaxClientRate);
	SETTING(UIntProperty, MaxInternetClientRate);
	SETTING(UIntProperty, NetServerMaxTickRate);
	SETTING(UIntProperty, LanServerMaxTickRate);
	SETTING(UBoolProperty, AllowDownloads);
	SETTING(UIntProperty, MaxDownloadSize);
	UArrayProperty* Managers = SETTING(UArrayProperty, DownloadManagers);
	Managers->Inner = new(Managers, TEXT("StrProperty0"), RF_Public) UStrProperty;
#undef SETTING
}

void UNetDriver::Destroy()
{
	delete ServerConnection;
	while (ClientConnections.Num())
		delete ClientConnections(0);		// It removes itself.
	LowLevelDestroy();
	delete MasterMap;
	MasterMap = NULL;
	Super::Destroy();
}

void UNetDriver::Serialize(FArchive& Ar)
{
	Super::Serialize(Ar);
	Ar << ClientConnections << ServerConnection << MasterMap << RoleProperty << RemoteRoleProperty;
}

UBOOL UNetDriver::InitConnect(FNetworkNotify* InNotify, FURL& ConnectURL, FString& Error)
{
	Notify = InNotify;
	return 1;
}

UBOOL UNetDriver::InitListen(FNetworkNotify* InNotify, FURL& ListenURL, FString& Error)
{
	Notify = InNotify;
	return 1;
}

void UNetDriver::TickDispatch(FLOAT DeltaTime)
{
	SendCycles = RecvCycles = 0;
	Time += DeltaTime;

	CheckStandby(DeltaTime);

	if (!ServerConnection)
	{
		for (INT i = ClientConnections.Num() - 1; i >= 0; --i)
			if (ClientConnections(i)->State == USOCK_Closed)
				delete ClientConnections(i);
		if (!ClientConnections.Num())
			SetStandbyCheatStatus(0);
	}
}

void UNetDriver::TickFlush()
{
	if (ServerConnection)
		ServerConnection->Tick();
	for (INT i = 0; i < ClientConnections.Num(); ++i)
		ClientConnections(i)->Tick();
}

// Somebody can hold back their own packets with the standby button of a modem, run around unseen and let go again.
// The game is told when nothing at all arrives for too long.
static bool bCheckStandby = true;

UBOOL UNetDriver::ShouldIncludeInStandbyCheck(const UNetConnection* Connection) const
{
	// Loading takes its time.
	return Connection && Connection->State != USOCK_Pending && Connection->Actor;
}

// Without packets for so many seconds a connection counts as cut. Longer frames than the second value are pauses of our own.
static const FLOAT StandbyTimeout = 1.f;
static const FLOAT StandbyLongestFrame = 0.5f;

void UNetDriver::CheckStandby(FLOAT DeltaTime)
{
	if (!bCheckStandby)
		return;
	if (DeltaTime > StandbyLongestFrame)		// The pause was here.
		LastReceiveTime = Time;
	if (LastReceiveTime <= 0.f)
		return;

	FLOAT Allowed = 0.f;
	if (ServerConnection)
	{
		// With only one connection it takes longer to be sure.
		if (ServerConnection->State == USOCK_Open)
			Allowed = StandbyTimeout * 3;
	}
	else
	{
		for (INT i = 0; i < ClientConnections.Num() && !Allowed; ++i)
			if (ShouldIncludeInStandbyCheck(ClientConnections(i)))
				Allowed = StandbyTimeout;
	}
	if (Allowed && Time - LastReceiveTime > Allowed)
	{
		if (!bStandByCheatFound)
			debugf(NAME_DevNet, TEXT("Nothing received for %.1f seconds"), Time - LastReceiveTime);
		SetStandbyCheatStatus(1);
	}
}

void UNetDriver::SetStandbyCheatStatus(UBOOL bStandby)
{
	if (bStandByCheatFound == bStandby)
		return;
	bStandByCheatFound = bStandby;
	check(Notify);
	Notify->NotifyStandbyHack(bStandby);
}

void UNetDriver::UpdateLastReceiveTime()
{
	SetStandbyCheatStatus(0);
	LastReceiveTime = Time;
}

static void DescribeConnection(FOutputDevice& Ar, const TCHAR* Side, UNetConnection* Connection)
{
	Ar.Logf(TEXT("   %s %s"), Side, *Connection->LowLevelDescribe());
	for (INT i = 0; i < Connection->OpenChannels.Num(); ++i)
		Ar.Logf(TEXT("      Channel %i: %s"), Connection->OpenChannels(i)->ChIndex, *Connection->OpenChannels(i)->Describe());
}

UBOOL UNetDriver::Exec(const TCHAR* Cmd, FOutputDevice& Ar)
{
	if (ParseCommand(&Cmd, TEXT("SOCKETS")))
	{
		Ar.Logf(TEXT("Connections:"));
		if (ServerConnection)
			DescribeConnection(Ar, TEXT("Server"), ServerConnection);
		for (INT i = 0; i < ClientConnections.Num(); ++i)
			DescribeConnection(Ar, TEXT("Client"), ClientConnections(i));
		return 1;
	}
	if (ParseCommand(&Cmd, TEXT("STANDBYHACK")))
	{
		Notify->NotifyStandbyHack(appAtoi(Cmd));
		return 1;
	}
	const bool bToggle = ParseCommand(&Cmd, TEXT("TOGGLE_SP")) != 0;
	if (bToggle || ParseCommand(&Cmd, TEXT("SHOW_SP")))
	{
		if (bToggle)
			bCheckStandby = !bCheckStandby;
		Ar.Logf(TEXT("Standby cheat protection now %s"), bCheckStandby ? TEXT("ENABLED") : TEXT("DISABLED"));
		return 1;
	}
	return 0;
}

void UNetDriver::NotifyActorDestroyed(AActor* Actor)
{
	for (INT i = ClientConnections.Num() - 1; i >= 0; --i)
	{
		UNetConnection* Connection = ClientConnections(i);
		if (Actor->bNetTemporary)
			Connection->SentTemporaries.RemoveItem(Actor);
		if (UActorChannel* Channel = Connection->ActorChannels.FindRef(Actor))
			Channel->Close();
	}
}

// Who is still loading the old level cannot follow.
void UNetDriver::PreServerTravel()
{
	for (INT i = ClientConnections.Num() - 1; i >= 0; --i)
	{
		UNetConnection* Connection = ClientConnections(i);
		if (Connection && Connection->IsLoadingAssets())
		{
			Connection->Logf(TEXT("FAILURE FORCED"));
			Connection->FlushNet();
		}
	}
}

UChildConnection* UNetDriver::CreateChild(UNetConnection* Parent)
{
	// Without brackets: they would set the whole object to zero, with it what the allocation has written.
	UChildConnection* Child = new UChildConnection;
	Child->Driver = this;
	Child->Parent = Parent;
	Child->State = Parent->State;
	Child->URL = FURL();
	Child->URL.Host = Parent->URL.Host;
	Child->PackageMap = Parent->PackageMap;
	Child->CurrentNetSpeed = Parent->CurrentNetSpeed;
	Parent->Children.AddItem(Child);
	debugf(NAME_DevSplitScreen, TEXT("Player %i on the connection %s"), Parent->Children.Num() + 1, Parent->GetName());
	return Child;
}
