// Started from the network code of OpenUT2k4 (Net/UE2ServerConnection.h, commit a3e35ed), MIT License,
// Copyright (c) 2026 OpenUT2k4 contributors. It was changed and completed here for the packets of Unreal Championship 2.
#pragma once

// One stream of data inside a connection. Reliable bunches arrive complete and in order.
class ENGINE_API UChannel : public UObject
{
	DECLARE_ABSTRACT_CLASS(UChannel, UObject, CLASS_Transient, Engine);

	UNetConnection*	Connection;
	BITFIELD		bOpenAcked:1;			// The other side knows the channel.
	BITFIELD		bClosing:1;
	BITFIELD		bOpenTemporary:1;		// One bunch that is not reliable opens and closes it.
	BITFIELD		bBroken:1;				// What comes now makes no sense and is ignored.
	BITFIELD		bTornOff:1;				// The actor lives on without the server.
	BITFIELD		bOpenedLocally:1;
	INT				OpenPacketId;			// The packet that opened it, or INDEX_NONE.
	EChannelType	ChType;
	INT				ChIndex;
	INT				NumInRec, NumOutRec;
	FInBunch*		InRec;					// Received, but others before them are missing.
	FOutBunch*		OutRec;					// Sent, but not acknowledged.

	static UClass* ChannelClasses[CHTYPE_MAX];
	static UBOOL IsKnownChannelType(INT Type);

	UChannel() {}
	void Destroy();

	virtual void Init(UNetConnection* InConnection, INT InChIndex, UBOOL InOpenedLocally);
	virtual void SetClosingFlag();
	virtual void Close();
	virtual FString Describe();
	virtual void ReceivedBunch(FInBunch& Bunch) = 0;
	virtual void ReceivedNak(INT NakPacketId);
	virtual void Tick();

	// These two can delete the channel.
	void ReceivedAcks();
	void ReceivedRawBunch(FInBunch& Bunch);

	INT SendBunch(FOutBunch* Bunch, UBOOL Merge);
	INT IsNetReady(UBOOL Saturate);
	INT MaxSendBytes();

	// Fills the gap that an earlier channel with the same index has left.
	void SendMissingSequences();

protected:
	UBOOL RouteDestroy();

private:
	bool ReceivedNextBunch(FInBunch& Bunch);
	void KeepForLater(const FInBunch& Bunch);
	void HandleCloseAnomaly(const FInBunch& Bunch);
};

// Texts: joining, travelling and errors.
class ENGINE_API UControlChannel : public UChannel, public FOutputDevice
{
	DECLARE_CLASS(UControlChannel, UChannel, CLASS_Transient, Engine);

	UControlChannel() {}
	void StaticConstructor();
	void Destroy();
	void ReceivedBunch(FInBunch& Bunch);
	void Serialize(const TCHAR* Data, EName Event);
	FString Describe();
};

// The changes of one actor and the functions that are called on the other side.
class ENGINE_API UActorChannel : public UChannel
{
	DECLARE_CLASS(UActorChannel, UChannel, CLASS_Transient, Engine);

	ULevel*			Level;
	AActor*			Actor;
	UClass*			ActorClass;
	FLOAT			RelevantTime;			// Last time the actor mattered to the player.
	FLOAT			LastUpdateTime;
	FLOAT			LastFullUpdateTime;
	BITFIELD		bSpawnAcked:1;
	BITFIELD		bActorDirty:1;
	BITFIELD		bActorMustStayDirty:1;	// Something could not be sent yet.
	BITFIELD		bActorStillInitial:1;	// The first state did not fit into one bunch.

	TArray<BYTE>	RepEval;				// Results of the conditions in the replication block of the class.
	TArray<INT>		Dirty;					// Properties to send again.
	TArray<FPropertyRetirement> Retirement;	// By which packet a property was sent or received.
	TMap<_WORD, TArray<BYTE>*> RecentMap;	// What the other side has, by the offset of the property.

	UActorChannel() {}
	void StaticConstructor();
	void Init(UNetConnection* InConnection, INT InChIndex, UBOOL InOpenedLocally);
	void Destroy();
	void SetClosingFlag();
	void ReceivedBunch(FInBunch& Bunch);
	void ReceivedNak(INT NakPacketId);
	void Close();
	void Tick();
	FString Describe();

	AActor* GetActor() { return Actor; }
	void ReplicateActor();
	void SetChannelActor(AActor* InActor);

	FORCEINLINE BYTE* GetMapValueAddr(INT Offset, UBOOL bMayFail = 0)
	{
		TArray<BYTE>** Value = RecentMap.Find(Offset);
		if (Value)
			return &(**Value)(0);
		if (!bMayFail)
			WarnMissingValue(Offset);
		return NULL;
	}

private:
	void WarnMissingValue(INT Offset);
	UBOOL IsOwnedByPlayer(UPlayer* Player);
	bool ReceiveNewActor(FInBunch& Bunch, bool& bSpawned);
	AActor* SpawnReceivedActor(UClass* Class, FVector Location, FRotator Rotation);
	void ReceiveFields(FInBunch& Bunch, bool bSpawned);
	void ReceiveProperty(FInBunch& Bunch, UProperty* Property);
	void ReceiveFunction(FInBunch& Bunch, FName Name);
	void AttachReceivedPlayer(APlayerController* PC);
	void TearOff();
	void WriteNewActor(FOutBunch& Bunch);
	INT* FindScriptChanges(FClassNetCache* ClassCache, INT* LastRep);
	INT* WriteProperties(FOutBunch& Bunch, FClassNetCache* ClassCache, INT* Reps, INT* LastRep, TArray<INT>& Unmapped);
	void SetRecentValue(UProperty* Property, INT Index);
	void FreeRecentMap();
};

// A package that a player misses.
class ENGINE_API UFileChannel : public UChannel
{
	DECLARE_CLASS(UFileChannel, UChannel, CLASS_Transient, Engine);

	UChannelDownload*	Download;			// Receiving.
	FArchive*			SendFileAr;			// Sending.
	TCHAR				SrcFilename[256];
	INT					PackageIndex;		// Receiving. The list of a server can change meanwhile, so sending has its own:
	FGuid				SentPackage;
	INT					SentFileSize;
	INT					SentData;

	UFileChannel() {}
	void StaticConstructor();
	void Destroy();
	void ReceivedBunch(FInBunch& Bunch);
	FString Describe();
	void Tick();

private:
	bool StartSending(FInBunch& Bunch);
	void CloseReliably();
};
