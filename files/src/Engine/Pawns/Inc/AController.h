// Methods of AController, the mind of a pawn.

	// AActor interface.
	INT* GetOptimizedRepList(BYTE* InDefault, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel);
	UBOOL Tick(FLOAT DeltaTime, enum ELevelTick TickType);
	void StartAnimPoll();
	UBOOL CheckAnimFinished(INT Channel);

	void AddController();
	void RemoveController();
	virtual AActor* GetViewTarget();
	virtual UBOOL LocalPlayerController();

	// Seeing and hearing.
	UBOOL LineOfSightTo(AActor* Other);
	UBOOL SeesPartOf(AActor* Other, UBOOL bTakeTurns);
	UBOOL SeesSideOf(AActor* Other, const FVector& Eyes);
	UBOOL SeeActor(AActor* Other, UBOOL bMaySkipChecks = 1);
	UBOOL CanSee(AActor* Other);
	UBOOL CanHear(const FVector& Source, FLOAT Loudness, AActor* Other);
	UBOOL HearsAroundCorner(const FVector& Source, const FVector& Ears, FLOAT ReachSq, const AActor* Other);
	void ShowSelf();
	void CheckEnemyVisible();

	// Aiming.
	FLOAT GetDotToTarget(const AActor* Target, const FVector& Start, FVector Direction, FLOAT& SideDot, FLOAT& HeightDot);
	UBOOL IsRival(const APawn* Other, const APlayerReplicationInfo* Info, UBOOL bTeamGame) const;
	UBOOL SeesTarget(const AActor* Target, FLOAT EyeHeight = 0.f);
	AActor* GetTargetByDot(FLOAT& BestSide, FLOAT& BestHeight, FLOAT& BestDist, FVector ViewDir, FVector Start, FLOAT MaxRange, Script::Optional<UClass*> ExtraClass);
	APawn* AquireTarget(FLOAT& BestSide, FLOAT& BestHeight, FLOAT& BestDist, FVector ViewDir, FVector Start, FLOAT MaxRange);
	APawn* PickTarget(FLOAT& BestAim, FLOAT& BestDist, FVector FireDir, FVector Start, FLOAT MaxRange);
	AActor* PickAnyTarget(FLOAT& BestAim, FLOAT& BestDist, FVector FireDir, FVector Start);

	// Walking. Latent functions of the scripts: the poll functions run every frame until the pawn has arrived.
	UBOOL IsRunning(INT Action) const;
	void EndAction();
	void EndMoveToward();
	void MoveTo(FVector Dest, Script::Optional<AActor*> ViewFocus, Script::Optional<UBOOL> bShouldWalk);
	void MoveToward(AActor* Goal, Script::Optional<AActor*> ViewFocus, Script::Optional<FLOAT> Offset, Script::Optional<UBOOL> bStrafe, Script::Optional<UBOOL> bShouldWalk);
	FLOAT PlanWay(ANavigationPoint* Goal);
	void FinishRotation();
	void WaitForLanding();
	void PollMoveTo();
	void PollMoveToward();
	void PollFinishRotation();
	void PollWaitForLanding(FLOAT DeltaSeconds);
	UBOOL IsFacingTarget() const;
	UBOOL InLatentExecution(INT Action);
	void StopWaiting();
	void CheckFears();
	FVector EAdjustJump(FLOAT BaseZ, FLOAT XYSpeed);
	UBOOL PickWallAdjust(FVector HitNormal);
	virtual void AdjustFromWall(const FVector& HitNormal, AActor* HitActor);
	virtual void SetAdjustLocation(const FVector& NewLoc);
	virtual UBOOL WantsLedgeCheck();
	virtual UBOOL StopAtLedge();
	UBOOL IsOnPath() const;
	DECLARE_FUNCTION(execPollMoveTo)
	DECLARE_FUNCTION(execPollMoveToward)
	DECLARE_FUNCTION(execPollFinishRotation)
	DECLARE_FUNCTION(execPollWaitForLanding)

	// Routes: they end up in RouteCache, the first step is returned.
	UBOOL actorReachable(AActor* Goal);
	UBOOL pointReachable(FVector Point);
	AActor* FindPath(const FVector& Point, AActor* Goal, UBOOL bWeightDetours);
	AActor* FindPathTo(FVector Point, Script::Optional<UBOOL> bWeightDetours);
	AActor* FindPathToward(AActor* Goal, Script::Optional<UBOOL> bWeightDetours);
	AActor* FindPathToIntercept(AActor* Goal, AActor* OtherRouteGoal, Script::Optional<UBOOL> bWeightDetours);
	AActor* FindPathTowardNearest(UClass* GoalClass, Script::Optional<UBOOL> bWeightDetours);
	ANavigationPoint* FindRandomDest();
	ANavigationPoint* FindLeastVisiblePointNear(INT ObjectiveIndex, FLOAT MaxDist);
	AActor* FindBestInventoryPath(FLOAT& Weight);
	AActor* FindBestPickupInRangeOf(FVector Point, FRange Distance);
	AActor* FindBestSuperPickupPath(Script::Optional<UBOOL> bWeightDetours);
	UBOOL IsSuperPickupAvailable();
	void CheckDetour();
	AActor* BestDetour(UBOOL& bIsNode);
	void MarkRoute();
	void ForgetPreparations();
	AActor* SetPath();
	AActor* ChoosePath(AActor* Step, AActor** Chosen);
	AActor* PathToSubGoal(AActor* SubGoal, AActor* Otherwise, AActor** Chosen);
	virtual INT AcceptNearbyPath(AActor* Goal);
