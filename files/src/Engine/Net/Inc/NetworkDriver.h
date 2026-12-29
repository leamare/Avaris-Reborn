// The network side of a level: the connections, their settings and the objects both sides know.
#pragma once

// Tells the other side which object is meant. Actors that came into being in the game go by the number of their channel.
class ENGINE_API UPackageMapLevel : public UPackageMap
{
	DECLARE_CLASS(UPackageMapLevel, UPackageMap, CLASS_Transient, Engine);
	UNetConnection* Connection;

	UPackageMapLevel() {}
	UPackageMapLevel(UNetConnection* InConnection) : Connection(InConnection) {}

	UBOOL CanSerializeObject(UObject* Object);
	UBOOL SerializeObject(FArchive& Ar, UClass* Class, UObject*& Object);
};

class ENGINE_API UNetDriver : public USubsystem
{
	DECLARE_ABSTRACT_CLASS(UNetDriver, USubsystem, CLASS_Transient | CLASS_Config, Engine)

	TArray<UNetConnection*>	ClientConnections;		// On a server.
	UNetConnection*			ServerConnection;		// On a client.
	FNetworkNotify*			Notify;
	UPackageMap*			MasterMap;
	FLOAT					Time;
	UProperty*				RoleProperty;
	UProperty*				RemoteRoleProperty;
	INT						SendCycles, RecvCycles;
	UBOOL					ProfileStats;
	FLOAT					LastReceiveTime;		// From anybody.
	UBOOL					bStandByCheatFound;

	// Settings.
	FLOAT					ConnectionTimeout;
	FLOAT					InitialConnectTimeout;
	FLOAT					KeepAliveTime;
	FLOAT					RelevantTimeout;
	FLOAT					SpawnPrioritySeconds;
	FLOAT					ServerTravelPause;
	INT						MaxClientRate;
	INT						MaxInternetClientRate;
	INT						NetServerMaxTickRate;
	INT						LanServerMaxTickRate;
	UBOOL					AllowDownloads;
	INT						MaxDownloadSize;
	TArray<FString>			DownloadManagers;

	UNetDriver();
	void StaticConstructor();

	void Destroy();
	void Serialize(FArchive& Ar);

	virtual void LowLevelDestroy() = 0;
	virtual FString LowLevelGetNetworkNumber() = 0;
	virtual void AssertValid() {}
	virtual UBOOL InitConnect(FNetworkNotify* InNotify, FURL& ConnectURL, FString& Error);
	virtual UBOOL InitListen(FNetworkNotify* InNotify, FURL& ListenURL, FString& Error);
	virtual void TickFlush();
	virtual void TickDispatch(FLOAT DeltaTime);
	virtual UBOOL Exec(const TCHAR* Cmd, FOutputDevice& Ar = *GLog);
	virtual void NotifyActorDestroyed(AActor* Actor);
	virtual UBOOL IsDemoDriver() { return 0; }
	virtual void PreServerTravel();
	virtual UChildConnection* CreateChild(UNetConnection* Parent);
	virtual UBOOL ShouldIncludeInStandbyCheck(const UNetConnection* Connection) const;

	void SetStandbyCheatStatus(UBOOL bStandby);
	void UpdateLastReceiveTime();

private:
	void CheckStandby(FLOAT DeltaTime);
};
