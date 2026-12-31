	void LimitProjectileSpeed();
	void RestoreSize();
	UBOOL ShrinkToPoint(AActor* Obstacle);
	virtual UBOOL IsAProjectile()	{ return 1; }
	virtual void CreateRecentMap(TMap<_WORD, TArray<BYTE>*>& RecentMap);
	virtual INT* GetOptimizedRepList(BYTE* InDefault, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel);
