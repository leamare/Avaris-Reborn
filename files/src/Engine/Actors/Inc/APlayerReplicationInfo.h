// Methods of APlayerReplicationInfo, what everybody knows about a player.

	APlayerReplicationInfo() {}
	INT* GetOptimizedRepList(BYTE* InDefault, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel);
	void PreNetReceive();
	void PostNetReceive();
