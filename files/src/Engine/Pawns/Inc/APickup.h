// Methods of APickup, an item that lies in the level.

	APickup() {}

	// AActor interface.
	virtual void CreateRecentMap(TMap<_WORD, TArray<BYTE>*>& RecentMap);
	INT* GetOptimizedRepList(BYTE* InDefault, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel);
	virtual INT AddMyMarker(AActor* Scout);
	virtual void ClearMarker();
	virtual void CheckForErrors();

	// Lets bots find it, if it does not lie where the level designer has put it.
	void AddToNavigation();
	void RemoveFromNavigation();
	void ReplicateOnlyHidden(UBOOL bNewValue);
