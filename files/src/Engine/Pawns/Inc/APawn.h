// Methods of APawn, the body that a player or a bot controls.

	// Rates a navigation point for a search. The search ends at the first one that is worth more than 1.
	typedef FLOAT (*NodeEvaluator)(ANavigationPoint*, APawn*, FLOAT);

	APawn() {}

	// AActor interface.
	APawn* GetPlayerPawn() const;
	FLOAT GetNetPriority(FVector& ViewPos, FVector& ViewDir, AActor* Sent, FLOAT Time, FLOAT Lag);
	virtual UBOOL DelayScriptReplication(FLOAT LastFullUpdateTime);
	INT* GetOptimizedRepList(BYTE* InDefault, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel);
	void NotifyAnimEnd(INT Channel);
	virtual UBOOL IsNoRender(const UPlayer* Viewport) const;
	void NotifyBump(AActor* Other);
	UBOOL CheckOwnerUpdated();
	void TickSimulated(FLOAT DeltaSeconds);
	void TickSpecial(FLOAT DeltaSeconds);
	UBOOL PlayerControlled();
	void SetBase(AActor* NewBase, const FVector& NewFloor = FVector(0,0,1), INT bNotifyActor = 1);
	void CheckForErrors();
	UBOOL IsNetRelevantFor(APlayerController* RealViewer, AActor* Viewer, const FVector& SrcLocation);
	UBOOL CacheNetRelevancy(UBOOL bIsRelevant, APlayerController* RealViewer, AActor* Viewer);
	UBOOL ShouldTrace(AActor* SourceActor, DWORD TraceFlags);
	void PreNetReceive();
	void PostNetReceive();
	void PostNetReceiveLocation(const FVector& Received);
	void PostNetReceiveRotation(const FRotator& Received);
	void RenderEditorSelected(FLevelSceneNode* SceneNode, FRenderInterface* RI, FDynamicActor* FDA);
	void SetZone(UBOOL bTest, UBOOL bForceRefresh);
	virtual UBOOL IsAPawn() { return 1; }

	// Steering: chooses the acceleration and the wanted rotation, the physics do the rest.
	void SetMoveTimer(FLOAT Distance);
	virtual FLOAT GetMaxSpeed();
	FLOAT CalcMaxSpeed(FLOAT MaxSpeed);
	virtual UBOOL moveToward(const FVector& Dest, AActor* Goal);		// True on arrival, or if it makes no sense to go on.
	virtual void rotateToward(AActor* Focus, FVector FocalPoint);
	void SteerInAir(const FVector& Way, AActor* Goal);
	FVector Weave(const FVector& Direction, const FVector& Way, FLOAT Distance);
	void StartNewSerpentine(const FVector& Dir, const FVector& Start);
	void ClearSerpentine();

	// Looks for a way around an obstacle, or jumps over it.
	UBOOL PickWallAdjust();
	UBOOL JumpOverWall(const FVector& Direction);
	UBOOL SideStep(const FVector& Offset, const FVector& Further);
	UBOOL StepAside(const FVector& Direction, FLOAT Distance, const AActor* Goal, UBOOL& bNoView);

	// Can a place be reached in a straight line? These try it out with the pawn itself and put it back afterwards.
	UBOOL ReachedDestination(FVector Way, AActor* Goal);
	UBOOL HasReached(AActor* Goal);
	virtual INT pointReachable(FVector Point, INT bKnowVisible = 0);
	virtual INT actorReachable(AActor* Other, UBOOL bKnowVisible = 0, UBOOL bNoAnchorCheck = 0);
	INT Reachable(const FVector& Dest, AActor* Goal);
	INT WalkReachable(const FVector& Dest, AActor* Goal);
	INT FlyReachable(const FVector& Dest, AActor* Goal);
	virtual UBOOL HurtByVolume(AActor* Other);

	// Single trial steps, without return.
	ETestMoveResult walkMove(FVector Delta, FCheckResult& Hit, AActor* Goal, FLOAT Threshold);
	ETestMoveResult FlyMove(const FVector& Delta, AActor* Goal, FLOAT Threshold);
	ETestMoveResult JumpDown(const FVector& Dest);
	ETestMoveResult JumpUp(const FVector& Delta);
	UBOOL FallFrom(FVector Speed);
	FVector SuggestJumpVelocity(const FVector& Dest, FLOAT XYSpeed, FLOAT BaseZ);

	// Navigation.
	UBOOL ValidAnchor();
	void SetAnchor(ANavigationPoint* NewAnchor);
	FLOAT findPathToward(AActor* Goal, FVector GoalLocation, NodeEvaluator NodeEval, FLOAT BestWeight, UBOOL bWeightDetours);
	INT calcMoveFlags();

	// Physics.
	virtual void setPhysics(BYTE NewPhysics, AActor* NewFloor = NULL, const FVector& NewFloorV = FVector(0,0,1));
	void performPhysics(FLOAT DeltaSeconds);
	void MoveByPhysics(FLOAT DeltaSeconds, INT Steps);
	void MoveWalking(FLOAT DeltaSeconds, INT Steps);
	void MoveFlying(FLOAT DeltaSeconds);
	void MoveFalling(FLOAT DeltaSeconds, INT Steps);
	void Accelerate(const FVector& Direction, FLOAT DeltaSeconds, FLOAT MaxSpeed, FLOAT Friction, UBOOL InFluid, UBOOL Brakes);
	FVector AvoidLedge(const FVector& Direction, const FVector& Delta, const FVector& Down, UBOOL& AskedToFall, UBOOL& MustJump);
	void StandOnFloor(const FVector& Down, const FVector& Delta, FCheckResult& Hit);
	void StartFalling(FLOAT TimeLeft, INT Steps, UBOOL Jumped);
	FLOAT LimitAirControl(FLOAT DeltaSeconds);
	void NoticeJumpApex(FLOAT OldSpeed);
	void PredictLanding();
	void Land(const FVector& Normal, AActor* Ground, FLOAT TimeLeft, INT Steps);
	UBOOL PushesAway(const FCheckResult& Hit, const FVector& Direction);
	void WallHit(const FVector& Normal, AActor* Wall);
	void WallBrushed(const FVector& Normal, AActor* Wall);
	void TurnPawn(FLOAT DeltaSeconds, const FVector& OldVelocity);
	INT BotTurnRate(FLOAT DeltaSeconds);
	INT LeanAngle(const FRotator& Turned, FLOAT DeltaSeconds, const FVector& OldVelocity);

	// Animation of the legs.
	void UpdateMovementAnimation(FLOAT DeltaSeconds);
	void BindMovementChannels(class USkeletalMeshInstance* Instance);
	void StartMovementChannels();
	void AnimateTakeOffAndLanding(FLOAT DeltaSeconds);
	void AnimateTurning(FLOAT DeltaSeconds, FLOAT Step);
	void AnimateMoving(class USkeletalMeshInstance* Instance, FLOAT Step);
	void FadeOut(INT First, INT Last, FLOAT Step);
	virtual void UpdatePawnSpinePitch(FLOAT DeltaTime);

	// Who controls it.
	UBOOL IsPlayer()				{ return Controller && Controller->bIsPlayer; }
	UBOOL IsHumanControlled()		{ return Controller && Controller->IsAPlayerController(); }
	UBOOL IsLocallyControlled()		{ return Controller && Controller->LocalPlayerController(); }
	UBOOL IsSpectatorTarget();

	// Weapons.
	FVector GetMeleeCylinder();
	FVector GetWeaponExtent(FVector* out_AdjustLocation);
	FVector GetFireStart();
