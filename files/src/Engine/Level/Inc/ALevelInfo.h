// ALevelInfo: the settings and the clock of a level, and the largest zone in it.

	ALevelInfo() {}

	// AActor interface.
	INT* GetOptimizedRepList(BYTE* InDefault, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel);
	void CheckForErrors();
	void PreNetReceive();
	void PostNetReceive();
	void SetZone(UBOOL bTest, UBOOL bForceRefresh);
	void SetVolumes();

	APhysicsVolume* GetDefaultPhysicsVolume();
	APhysicsVolume* GetPhysicsVolume(FVector Loc, AActor* A, UBOOL bUseTouch);
	void NotifyPauseChange(UBOOL bNowPaused);
	void WaitForDynamicLoadingComplete();
