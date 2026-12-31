// Methods of AWeaponAttachment, the weapon as the others see it in the hands of a player.

	INT* GetOptimizedRepList(BYTE* InDefault, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel);
	void PreNetReceive();
	void PostNetReceive();
	virtual UBOOL IsAWeaponAttachment()	{ return 1; }
