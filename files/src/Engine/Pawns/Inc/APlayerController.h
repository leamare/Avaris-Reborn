// Methods of APlayerController, a human player here or at the other end of a connection.

	void SetPlayer(UPlayer* NewPlayer);

	// AActor interface.
	void Destroy();
	virtual void PostScriptDestroyed();
	INT* GetOptimizedRepList(BYTE* InDefault, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel);
	UBOOL Tick(FLOAT DeltaTime, enum ELevelTick TickType);
	UBOOL IsNetRelevantFor(APlayerController* RealViewer, AActor* Viewer, const FVector& SrcLocation);
	virtual UBOOL IsAPlayerController() { return 1; }

	// AController interface.
	AActor* GetViewTarget();
	virtual UBOOL LocalPlayerController();
	void ApplyLook(class UClient* Client, const struct FPlayerLook& Look);
	virtual UBOOL WantsLedgeCheck();
	virtual UBOOL StopAtLedge();

	// What the client did, played again on the server.
	void ServerMove(FLOAT TimeStamp, FVector InAccel, FVector ClientLoc, UBOOL NewbJumpStatus, UBOOL NewbDoubleJump,
		BYTE DoubleClickMove, BYTE ClientRoll, INT View, INT CompressedAim, Script::Optional<BYTE> OldTimeDelta,
		Script::Optional<INT> OldAccel, Script::Optional<BYTE> XAxis, Script::Optional<BYTE> YAxis);
	void RecoverLostMove(FLOAT TimeStamp, INT TimeDelta, DWORD Move, UBOOL NewbJumpStatus);
	FRotator TurnPawnToView(INT Pitch, INT Yaw, INT Roll);
	void CompareWithClient(FLOAT TimeStamp, const FVector& ClientLoc);

	// The view.
	UViewport* GetViewport() const;
	void SetViewTarget(AActor* NewViewTarget);
	FVector WorldToScreen(FVector Location, Script::Optional<FVector> Scale, Script::Optional<FRotator> Turn);
	FVector ScreenToWorld(FVector Location);
	INT FindStairRotation(FLOAT DeltaTime);
	INT StairPitch() const;
	UBOOL GetSplitscreenLayout(INT& ViewportIndex, INT& TotalViewports);
	UBOOL IsSplitScreen();

	// Options of the address that the level was started with.
	virtual UBOOL GetPlayerURLOption(const FString& OptionName, FString& OptionValue);
	virtual void UpdatePlayerURL(const FString& Option, const FString& Value);
	virtual void ClearPlayerURL(const FString& Option);
	void UpdateURL(FString Option, FString Value, Script::Optional<UBOOL> bUpdateOnly);
	void ClearURL(Script::Optional<FString> Option);
	UBOOL GetURLOption(FString OptionName, FString& OptionValue);
	UBOOL ClientTravel(FString URL, BYTE TravelType, UBOOL bItems);
	void SetNetSpeed(INT NewSpeed);

	// Profiles and statistics.
	UObject* GetProfile();
	UBOOL LoadProfile(FString ProfileName, Script::Optional<UBOOL> bRebindProfile);
	void EndGame(FName RungName, INT LadderIndex, INT CharacterIndex, UBOOL bWonRung);
	void UpdateLocalStatsCache();
	UBOOL IsInMatch() const;

	UObject* GetRawInputObject();
	FString ConsoleCommand(FString Command, Script::Optional<UBOOL> bWriteToLog, FFrame& Stack);

	// Of Xbox Live. The scripts still call them.
	void RegisterUIX();
	void ServerNotifyVoiceSystem(BYTE NotifyType, FString Player, FString Data);
	void ClientNotifyVoiceSystem(BYTE NotifyType, FString Player, FString Data);
	void SetDisconnectFlagValue(UBOOL bValue, UBOOL bTeamGame);
	UBOOL GetDisconnectFlagValue(BYTE& bTeamGame);
