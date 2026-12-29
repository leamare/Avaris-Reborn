// Started from the network code of OpenUT2k4 (Net/UE2NetConnection.h, Net/UE2ServerConnection.h, commit a3e35ed), MIT License,
// Copyright (c) 2026 OpenUT2k4 contributors. It was changed and completed here for the packets of Unreal Championship 2.
#pragma once

enum EConnectionState
{
	USOCK_Invalid = 0,
	USOCK_Closed = 1,
	USOCK_Pending = 2,		// Joining.
	USOCK_Open = 3,
};

// A way to download packages that the server offers.
struct FDownloadInfo
{
	UClass*	Class;
	FString	ClassName;
	FString	Params;
	UBOOL	Compression;
};

// Bad lines for tests: -PktLoss=, -PktOrder=, -PktDup= (percent), -PktLag= (milliseconds).
struct FBadLine
{
	struct FPacket
	{
		TArray<BYTE>	Data;
		DOUBLE			SendTime;
	};

	INT				Loss = 0, Order = 0, Duplicates = 0, Lag = 0;
	TArray<FPacket>	Waiting;

	void ReadCommandLine();
	void Send(UNetConnection* Connection, BYTE* Data, INT Count);
	void Tick(UNetConnection* Connection);
};

// What was counted since the last time the rates were updated.
struct FNetCounters
{
	INT		Packets = 0, Bunches = 0, Bytes = 0, Lost = 0, Disordered = 0;
};

class ENGINE_API UNetConnection : public UPlayer
{
	DECLARE_ABSTRACT_CLASS(UNetConnection, UPlayer, CLASS_Transient | CLASS_Config, Engine)

	enum { MAX_CHANNELS = 255 };

	UNetDriver*			Driver = NULL;
	EConnectionState	State = USOCK_Invalid;
	FURL				URL;
	UPackageMap*		PackageMap = NULL;

	// Agreed with the other side.
	_WORD				MaxPacket = 0;			// Bytes.
	BYTE				PacketOverhead = 0;		// Bytes that the network adds to a packet.
	INT					Challenge = 0;
	_WORD				NegotiatedVer = 0;
	INT					UserFlags = 0;
	FString				RequestURL;

	BITFIELD			bInternalAck:1;			// Nothing can get lost, for demos.
	BITFIELD			bPassedChallenge:1;
	BITFIELD			bForceTimeout:1;		// The server changes the level.
	BITFIELD			bValidated:1;
	BITFIELD			bTimeSensitive:1;		// There is something to send in this frame.

	FLOAT				LastReceiveTime = 0.f, LastSendTime = 0.f, LastTickTime = 0.f, LastRepTime = 0.f;
	INT					QueuedBytes = 0;		// Below zero while the line can take more.
	INT					TickCount = 0;

	// Rates of the last second.
	FLOAT				InRate = 0.f, OutRate = 0.f;
	FLOAT				InPackets = 0.f, OutPackets = 0.f;
	FLOAT				InBunches = 0.f, OutBunches = 0.f;
	FLOAT				InLoss = 0.f, OutLoss = 0.f;
	FLOAT				InOrder = 0.f, OutOrder = 0.f;
	FLOAT				BestLag = 9999.f, AvgLag = 9999.f;
	FLOAT				AverageFrameTime = 0.f;

	// Packets. The numbers go on for as long as the connection lives.
	FBitWriter			Out{0};					// The packet that is being filled.
	INT					InPacketId = INDEX_NONE;	// The newest one received.
	INT					OutPacketId = 0;		// The one that is being filled.
	INT					OutAckPacketId = INDEX_NONE;	// The newest one the other side has.

	// Channels.
	UChannel*			Channels[MAX_CHANNELS] = {};
	INT					OutReliable[MAX_CHANNELS] = {};
	INT					InReliable[MAX_CHANNELS] = {};
	INT					PendingOutRec[MAX_CHANNELS] = {};	// The first sequence that a channel had not delivered when it ended.
	TArray<UChannel*>	OpenChannels;
	TArray<AActor*>		SentTemporaries;
	TMap<AActor*, UActorChannel*> ActorChannels;

	UDownload*			Download = NULL;
	TArray<FDownloadInfo> DownloadInfo;
	INT					CurrentPackageCount = 0, ExpectedPackageCount = 0;

	// What the level uses while it sends the actors.
	AActor*				Viewer = NULL;
	AActor**			OwnedConsiderList = NULL;
	INT					OwnedConsiderListSize = 0;

	TArray<UChildConnection*> Children;			// The other players on the same machine.

	UNetConnection();
	UNetConnection(UNetDriver* InDriver, const FURL& InURL);

	void Serialize(FArchive& Ar);
	virtual void Destroy();
	void ReadInput(FLOAT DeltaSeconds) {}
	void Serialize(const TCHAR* Data, EName MsgType);
	UBOOL Exec(const TCHAR* Cmd, FOutputDevice& Ar = *GLog);

	virtual FString LowLevelGetRemoteAddress() = 0;
	virtual FString LowLevelDescribe() = 0;
	virtual void LowLevelSend(void* Data, INT Count) = 0;
	virtual void InitOut();
	virtual void AssertValid();
	virtual void SendAck(INT PacketId, UBOOL FirstTime = 1);
	virtual void FlushNet();
	virtual void Tick();
	virtual INT IsNetReady(UBOOL Saturate);
	virtual void HandleClientPlayer(APlayerController* PC);
	virtual void ReceivedRawPacket(void* Data, INT Count);
	virtual UBOOL HasPendingData();
	virtual INT CalcPacketOverhead(INT PacketSize) { return PacketOverhead; }

	UNetDriver* GetDriver() { return Driver; }
	UBOOL IsLoadingAssets() const;
	void SetActorDirty(AActor* DirtyActor);		// In the level.
	void SendPackageMap();
	UChannel* CreateChannel(EChannelType Type, UBOOL bOpenedLocally, INT ChannelIndex = INDEX_NONE);
	void ReceiveFile(INT PackageIndex);

	// For the channels. Merging puts a bunch into the one before it, if that is still in the same packet.
	INT SendRawBunch(FOutBunch& Bunch, UBOOL bCanMergeNext);
	UBOOL CanMerge(FOutBunch& Bunch);
	void SetLastBunch(FOutBunch& Sent, FOutBunch* Kept);
	FOutBunch* MergeWithLast(FOutBunch& Bunch);
	FOutBunch* GetLastBunch() { return &LastOut; }

private:
	friend struct FBadLine;

	// The bunch that was sent last.
	FOutBunch			LastOut;
	FOutBunch*			LastKept = NULL;		// Its reliable copy that waits in the channel.
	FBitWriterMark		LastStart, LastEnd;
	bool				bMergeAllowed = false;

	TArray<INT>			QueuedAcks, ResendAcks;	// Every acknowledgement is sent twice.

	// Measuring.
	FNetCounters		In, Sent;
	FLOAT				StatUpdateTime = 0.f;
	FLOAT				LagSum = 0.f;
	INT					LagCount = 0;
	DOUBLE				LastFrame = 0.0;
	FLOAT				FrameTime = 0.f, FrameTimeSum = 0.f;
	INT					FrameCount = 0;
	INT					MalformedPackets = 0;
	struct { INT PacketId = INDEX_NONE; FLOAT Time = 0.f; } SendTimes[256];
	FBadLine			BadLine;

	void ReceivedPacket(FBitReader& Reader);
	void Malformed(const TCHAR* What);
	void ReceivedAck(INT AckPacketId);
	void ReceivedNak(INT NakPacketId);
	bool ReceivedBunch(FBitReader& Reader, INT PacketId);
	bool AcceptChannel(UChannel* Channel);
	void PreSend(INT SizeBits);
	void PostSend();
	void PurgeAcks();
	void AcknowledgeAll();
	void MeasureFrame();
	void UpdateRates();
	void UpdateQueue();
	FLOAT GetTimeout() const;
};

// Another player on the machine of the parent connection, which does all the work.
class ENGINE_API UChildConnection : public UNetConnection
{
	DECLARE_CLASS(UChildConnection, UNetConnection, CLASS_Transient | CLASS_Config, Engine)

	UNetConnection* Parent = NULL;

	virtual void Destroy();
	virtual FString LowLevelGetRemoteAddress()			{ return Parent->LowLevelGetRemoteAddress(); }
	virtual FString LowLevelDescribe()					{ return Parent->LowLevelDescribe(); }
	virtual void LowLevelSend(void* Data, INT Count)	{}
	virtual void InitOut()								{ Parent->InitOut(); }
	virtual void AssertValid()							{ Parent->AssertValid(); }
	virtual void SendAck(INT PacketId, UBOOL FirstTime = 1) {}
	virtual void FlushNet()								{ Parent->FlushNet(); }
	virtual INT IsNetReady(UBOOL Saturate)				{ return Parent->IsNetReady(Saturate); }
	virtual void Tick()									{ State = Parent->State; }
	virtual void HandleClientPlayer(APlayerController* PC);
	void SetActorDirty(AActor* DirtyActor)				{ Parent->SetActorDirty(DirtyActor); }
};
