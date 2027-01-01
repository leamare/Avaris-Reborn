	// Methods of UPlayerProfile, the settings and the progress of a player.

	// With the statistics. References to objects are not written.
	void Serialize(FArchive& Ar);
	void Destroy();

	UBOOL LoadProfile(const FString& Name);
	// Only if something has changed. A profile without a file of its own (kTransientProfile) counts as saved.
	UBOOL SaveProfile();
	static UBOOL ListProfiles(TArray<FString>& Names);
	static UBOOL DeleteProfile(const FString& Name, FFrame& Stack);
	static UBOOL SpaceAvailable(INT& BlocksNeeded)		{ return 1; }
	void MergeStats(UPlayerStats* Session, UBOOL Challenges);
