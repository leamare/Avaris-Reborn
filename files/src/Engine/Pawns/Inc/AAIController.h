// Methods of AAIController, the mind of a bot.

	INT AcceptNearbyPath(AActor* Goal);
	void AdjustFromWall(const FVector& HitNormal, AActor* HitActor);
	void SetAdjustLocation(const FVector& NewLoc);
	void WaitToSeeEnemy();
	void PollWaitToSeeEnemy();
	DECLARE_FUNCTION(execPollWaitToSeeEnemy)

	// States that can be stacked.
	DECLARE_FUNCTION(execGotoState)
	DECLARE_FUNCTION(execIsInState)
