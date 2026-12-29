// Recording a game into a file and playing it. The file is what a server would send to a player, so recording is
// a server with one player and playing is joining a server. Commands: DEMOREC [name], DEMOPLAY name[?timedemo][?loop],
// STOPDEMO. The game starts recording with the option ?DemoRec=name of the level.
#pragma once

class UDemoRecDriver;

// Stands for the player who gets the packets, or for the server that sends them.
class ENGINE_API UDemoRecConnection : public UNetConnection
{
	DECLARE_CLASS(UDemoRecConnection, UNetConnection, CLASS_Config | CLASS_Transient, Engine)
	NO_DEFAULT_CONSTRUCTOR(UDemoRecConnection)

	UDemoRecConnection(UNetDriver* InDriver, const FURL& InURL);
	void StaticConstructor() {}

	FString LowLevelGetRemoteAddress()		{ return TEXT(""); }
	FString LowLevelDescribe()				{ return TEXT("Demo recording driver connection"); }
	void LowLevelSend(void* Data, INT Count);
	INT IsNetReady(UBOOL Saturate)			{ return 1; }
	void FlushNet();
	void HandleClientPlayer(APlayerController* PC);

	UDemoRecDriver* GetDriver()				{ return (UDemoRecDriver*)Driver; }
};

class ENGINE_API UDemoRecDriver : public UNetDriver
{
	DECLARE_CLASS(UDemoRecDriver, UNetDriver, CLASS_Transient | CLASS_Config, Engine)

	FString			DemoFilename;
	FStringNoInit	DemoSpectatorClass;			// Setting: the player who watches while a server records.
	FArchive*		FileAr;
	UBOOL			NoFrameCap;					// Plays as fast as it can and tells the frame rate.
	UBOOL			DemoEnded;
	UBOOL			Loop;
	DOUBLE			PlaybackStartTime;
	DOUBLE			LastFrameTime;
	INT				FrameNum;
	INT				InitialFrameStart;			// The first frame after everything was loaded.
	FLOAT			LastDeltaTime;
	FURL			LoopURL;
	DOUBLE			LastClientRecordTime;
	FLOAT			DemoRecMultiFrameDeltaTime;	// Time since the last recorded frame.
	UBOOL			WriteFailed;

	UDemoRecDriver() {}
	void StaticConstructor();

	void LowLevelDestroy();
	FString LowLevelGetNetworkNumber()		{ return TEXT(""); }
	UBOOL InitConnect(FNetworkNotify* InNotify, FURL& ConnectURL, FString& Error);
	UBOOL InitListen(FNetworkNotify* InNotify, FURL& ListenURL, FString& Error);
	void TickDispatch(FLOAT DeltaTime);
	UBOOL IsDemoDriver()					{ return 1; }
	UBOOL Exec(const TCHAR* Cmd, FOutputDevice& Ar = *GLog);

	ULevel* GetLevel();
	void SpawnDemoRecSpectator(UNetConnection* Connection);

	// Recording: returns whether this frame is to be recorded. Playing: changes the time to that of the recorded frame.
	UBOOL UpdateDemoTime(FLOAT* DeltaTime);

	void WritePacket(const void* Data, INT Count);

private:
	void WaitForNextFrame(FLOAT& DeltaTime);
	bool PlayPacket();
	void EndPlayback();
};

// The level of a demo while it is not known yet.
class UDemoPlayPendingLevel : public UPendingLevel
{
	DECLARE_CLASS(UDemoPlayPendingLevel, UPendingLevel, CLASS_Transient, Engine)
	NO_DEFAULT_CONSTRUCTOR(UDemoPlayPendingLevel)

	UDemoPlayPendingLevel(UEngine* InEngine, const FURL& InURL);

	EAcceptConnection NotifyAcceptingConnection()							{ return ACCEPTC_Reject; }
	void NotifyAcceptedConnection(UNetConnection* Connection)				{}
	UBOOL NotifyAcceptingChannel(UChannel* Channel)							{ return 1; }
	ULevel* NotifyGetLevel()												{ return NULL; }
	void NotifyReceivedText(UNetConnection* Connection, const TCHAR* Text);
	void NotifyReceivedFile(UNetConnection* Connection, INT PackageIndex, const TCHAR* Error, UBOOL Skipped) {}
	UBOOL NotifySendingFile(UNetConnection* Connection, FGuid Guid)			{ return 0; }

	void Tick(FLOAT DeltaTime);
	UNetDriver* GetDriver()													{ return DemoRecDriver; }
	void SendJoin()															{ SentJoin = 1; }
	UBOOL TrySkipFile()														{ return 0; }

private:
	bool HasAllPackages(UNetConnection* Connection);
};
