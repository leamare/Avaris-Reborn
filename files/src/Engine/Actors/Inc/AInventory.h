// Methods of AInventory, a thing that a player carries.

	AInventory() {}
	INT* GetOptimizedRepList(BYTE* InDefault, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel);
	virtual void PreNetReceive();
	virtual void PostNetReceive();
