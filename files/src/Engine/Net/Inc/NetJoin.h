// Started from the network code of OpenUT2k4 (Net/UE2NetJoin.h, commit a3e35ed), MIT License,
// Copyright (c) 2026 OpenUT2k4 contributors. It was changed and completed here for the packets of Unreal Championship 2.
#pragma once

// A level that is not there yet, because the server or a demo has to tell about it.
class UPendingLevel : public ULevelBase
{
	DECLARE_ABSTRACT_CLASS(UPendingLevel, UObject, 0, Engine)
	NO_DEFAULT_CONSTRUCTOR(UPendingLevel)

	UBOOL		Success;
	UBOOL		SentJoin;
	UBOOL		LonePlayer;
	INT			FilesNeeded;
	FString		Error;

	UPendingLevel(UEngine* InEngine, const FURL& InURL) : ULevelBase(InEngine, InURL) {}

	virtual void Tick(FLOAT DeltaTime) = 0;
	virtual UNetDriver* GetDriver() = 0;
	virtual void SendJoin() = 0;
	virtual UBOOL TrySkipFile() = 0;
};

// Joining a server.
class UNetPendingLevel : public UPendingLevel
{
	DECLARE_CLASS(UNetPendingLevel, UPendingLevel, CLASS_Transient, Engine)
	NO_DEFAULT_CONSTRUCTOR(UNetPendingLevel)

	UBOOL						bPreloadedLevel;	// The level is loaded already, only the server is missing.
	UBOOL						bSameHostAsLast;
	TArray<FString>				LoadClassNames;		// Classes whose content has to be there before the game starts.
	TArray<APlayerController*>	TempPCs;			// Look around in the level until then.

	UNetPendingLevel(UEngine* InEngine, const FURL& InURL);
	virtual void Destroy();

	EAcceptConnection NotifyAcceptingConnection()							{ return ACCEPTC_Reject; }
	void NotifyAcceptedConnection(UNetConnection* Connection)				{}
	UBOOL NotifyAcceptingChannel(UChannel* Channel)							{ return 0; }
	ULevel* NotifyGetLevel()												{ return NULL; }
	void NotifyReceivedText(UNetConnection* Connection, const TCHAR* Text);
	void NotifyReceivedFile(UNetConnection* Connection, INT PackageIndex, const TCHAR* Error, UBOOL Skipped);
	UBOOL NotifySendingFile(UNetConnection* Connection, FGuid Guid);

	void Tick(FLOAT DeltaTime);
	UNetDriver* GetDriver()													{ return NetDriver; }
	void SendJoin();
	UBOOL TrySkipFile();

	void ReceiveNextFile(UNetConnection* Connection);
	void TryPreloadingLevel(UGameEngine* GameEngine);

private:
	FLOAT						KeepAliveCountdown;

	void ReceivedVersion(const TCHAR* Text);
	void ReceivedFailure(UNetConnection* Connection, const TCHAR* Text);
	void ReceivedPackage(UNetConnection* Connection, const TCHAR* Text);
	void ReceivedChallenge(UNetConnection* Connection, const TCHAR* Text);
	void ReceivedDownloadManager(UNetConnection* Connection, const TCHAR* Text);
	void ReceivedWelcome(UNetConnection* Connection, const TCHAR* Text);
	void LoadContentOf(const TCHAR* ClassName);
	void SendKeepAlive(UNetConnection* Connection);
	bool FindMissingPackages(UNetConnection* Connection);
	bool LinkPackages(UNetConnection* Connection);
	void LoadContent(UNetConnection* Connection, UClass* GameClass);
	void LoadAllAtOnce(ALevelInfo* Info);
	void AddSpectators(UGameEngine* GameEngine, UClass* GameClass);
	void GiveDriverToLevel(ULevel* Level);
};
