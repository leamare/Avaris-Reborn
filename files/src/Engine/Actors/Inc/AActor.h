// Methods of AActor, the base of everything that is placed in a level.

	AActor() {}

	// UObject interface.
	void Destroy();
	void Serialize(FArchive& Ar);
	void PostLoad();
	void PostEditChange();
	virtual void PreEditUndo();
	virtual void PostEditUndo();
	void InitExecution();
	void ProcessEvent(UFunction* Function, void* Parms, void* Result = NULL);
	void ProcessState(FLOAT DeltaSeconds);
	UBOOL ProcessRemoteFunction(UFunction* Function, void* Parms, FFrame* Stack);
	void ProcessDemoRecFunction(UFunction* Function, void* Parms, FFrame* Stack);
	void NetDirty(UProperty* Property);

	/*---- What it is ----*/

	class ULevel* GetLevel() const;
	UBOOL IsPendingKill()							{ return bDeleteMe; }
	UBOOL IsBrush() const;
	UBOOL IsStaticBrush() const;
	UBOOL IsMovingBrush() const;
	UBOOL IsVolumeBrush() const;
	UBOOL IsEncroacher() const;						// Movers push other actors away.
	FORCEINLINE UBOOL IsDTMesh() const				{ return DrawType == DT_Mesh || DrawType == DT_NaliPawn; }
	virtual UBOOL IsABrush()						{ return 0; }
	virtual UBOOL IsAMover()						{ return 0; }
	virtual UBOOL IsAVolume()						{ return 0; }
	virtual UBOOL IsAPlayerController()				{ return 0; }
	virtual UBOOL IsAPawn()							{ return 0; }
	virtual UBOOL IsAProjectile()					{ return 0; }
	virtual UBOOL IsAWeaponAttachment()				{ return 0; }
	virtual UBOOL IsPlayer()						{ return 0; }
	virtual APawn* GetPlayerPawn() const			{ return NULL; }
	virtual UBOOL PlayerControlled();
	virtual FLOAT WorldLightRadius() const			{ return 25.f * (LightRadius + 1.0f); }
	FLOAT LifeFraction()							{ return Clamp(1.f - LifeSpan / GetClass()->GetDefaultActor()->LifeSpan, 0.f, 1.f); }
	FRotator GetViewRotation();

	/*---- Events of the engine ----*/

	virtual void Spawned() {}
	virtual void PostBeginPlay();
	virtual void PostScriptDestroyed() {}			// After Destroyed() of the script.
	virtual void NotifyBump(AActor* Other);
	virtual void NotifyAnimEnd(INT Channel);

	/*---- Time ----*/

	virtual UBOOL Tick(FLOAT DeltaTime, enum ELevelTick TickType);
	virtual void TickAuthoritative(FLOAT DeltaSeconds);
	virtual void TickSimulated(FLOAT DeltaSeconds);
	virtual void TickSpecial(FLOAT DeltaSeconds);
	virtual UBOOL CheckOwnerUpdated();
	virtual UBOOL ShouldTickInEntry()				{ return 0; }
	void UpdateTimers(FLOAT DeltaSeconds);
	void SetFuncTimer(FName FuncName, FLOAT Rate, UBOOL bLoop = 0, UBOOL bAddToTimer = 0, UBOOL bAllowMultiple = 0, FLOAT Delay = 0.f);
	void DisableFuncTimer(FName FuncName, UBOOL bAll = 0);
	UBOOL FuncTimerIsActive(FName FuncName);
	FLOAT GetFuncTimerCount(FName FuncName);
	FLOAT GetFuncTimerRate(FName FuncName);

	/*---- Owner, base and attachments ----*/

	void SetOwner(AActor* NewOwner);
	UBOOL IsOwnedBy(const AActor* TestOwner) const;
	AActor* GetTopOwner();
	virtual APlayerController* GetTopPlayerController()
	{
		AActor* const Top = GetTopOwner();
		return Top->IsAPlayerController() ? (APlayerController*)Top : NULL;
	}
	virtual void SetBase(AActor* NewBase, const FVector& NewFloor = FVector(0,0,1), INT bNotifyActor = 1);
	void FindBase();
	UBOOL IsBasedOn(const AActor* Other) const;
	UBOOL IsJoinedTo(const AActor* Other) const;
	void MeasureRelation();
	void UpdateRelativeRotation();
	void UpdateAttachments();
	UBOOL AttachToBone(AActor* Attachment, FName BoneName);
	UBOOL DetachFromBone(AActor* Attachment);

	/*---- Place in the level ----*/

	UBOOL IsInZone(const AZoneInfo* Other) const;
	virtual void SetZone(UBOOL bTest, UBOOL bForceRefresh);
	virtual void SetVolumes();
	virtual void SetVolumes(const TArray<class AVolume*>& Volumes);

	virtual FCoords ToLocal() const					{ return GMath.UnitCoords / Rotation / Location; }
	virtual FCoords ToWorld() const					{ return GMath.UnitCoords * Location * Rotation; }
	FMatrix LocalToWorld() const;
	virtual FMatrix WorldToLocal() const
	{
		return FTranslationMatrix(-Location) * FInverseRotationMatrix(Rotation)
			* FScaleMatrix(FVector(1.f / DrawScale3D.X, 1.f / DrawScale3D.Y, 1.f / DrawScale3D.Z) / DrawScale)
			* FTranslationMatrix(PrePivot);
	}

	/*---- Collision ----*/

	void SetCollision(UBOOL bNewCollideActors, UBOOL bNewBlockActors, UBOOL bNewBlockPlayers);
	void SetCollisionSize(FLOAT NewRadius, FLOAT NewHeight);
	FVector GetCylinderExtent() const				{ return FVector(CollisionRadius, CollisionRadius, CollisionHeight); }
	virtual FVector GetExtendedCylinder()			{ return GetCylinderExtent(); }
	virtual UPrimitive* GetPrimitive();
	virtual UBOOL ShouldTrace(AActor* SourceActor, DWORD TraceFlags);
	UBOOL IsBlockedBy(const AActor* Other, DWORD TraceFlags = 0) const;
	UBOOL IsOverlapping(AActor* Other, FCheckResult* Hit = NULL);
	void BeginTouch(AActor* Other);
	void EndTouch(AActor* Other, UBOOL bNoNotifySelf);
	void TouchSurroundings();
	void ClearOctreeData();
	UBOOL IsInOctree()								{ return OctreeNodes.Num() > 0; }

	/*---- Physics ----*/

	virtual void setPhysics(BYTE NewPhysics, AActor* NewFloor = NULL, const FVector& NewFloorV = FVector(0,0,1));
	virtual void performPhysics(FLOAT DeltaSeconds);
	void FinishTouch();
	void MoveAsProjectile(FLOAT DeltaSeconds);
	void MoveByAnimation(FLOAT DeltaSeconds);
	virtual void MoveFalling(FLOAT DeltaSeconds, INT Steps);
	void MeasureFall(const FVector& OldLocation, const FVector& OldVelocity, FLOAT Seconds);
	void MeasureImpact(const FVector& OldLocation, FLOAT Seconds, FLOAT HitTime);
	UBOOL FallAlongWall(const FVector& Delta, FLOAT ClimbFactor, FCheckResult& Hit);
	UBOOL SlideInAir(const FVector& Delta, FLOAT ClimbFactor, FCheckResult& Hit);
	virtual void Land(const FVector& Normal, AActor* Ground, FLOAT TimeLeft, INT Steps);
	UBOOL BounceOffVolume();
	static UBOOL IsAcrossStair(const FVector& Normal, FLOAT Downwards);
	void ClimbStair(const FVector& Down, const FVector& Direction, FVector Delta, FCheckResult& Hit);
	virtual UBOOL PushesAway(const FCheckResult& Hit, const FVector& Direction);
	virtual void WallHit(const FVector& Normal, AActor* Wall);
	virtual void WallBrushed(const FVector& Normal, AActor* Wall);
	virtual void LimitProjectileSpeed();
	virtual UBOOL ShrinkToPoint(AActor* Obstacle);
	virtual void RestoreSize();
	INT TurnAngle(INT Angle, INT Wanted, INT Rate) const;
	void TurnByRate(FLOAT DeltaSeconds);
	static void TwoWallAdjust(const FVector& DesiredDir, FVector& Delta, const FVector& HitNormal, const FVector& OldHitNormal, FLOAT HitTime);
	UBOOL moveSmooth(const FVector& Delta);
	virtual FRotator FindSlopeRotation(const FVector& FloorNormal, FRotator NewRotation);
	virtual FLOAT GetMaxSpeed();
	FVector GetGravity();
	FLOAT GetLandingTime(FVector BaseLocation, FVector LandLocation, FVector Vel, UBOOL bTrace = 0);
	void MoveVectorTo(FVector& out_Result, const FVector& Old, const FVector& Desired, const FVector& InterpSpeed, FLOAT DeltaTime, UBOOL bSkipNormalize);
	void KAddImpulse(FVector Impulse, FVector Position, FName BoneName);
	void KAddAngularImpulse(FVector AngImpulse);

	/*---- For players and bots ----*/

	UBOOL PlayerCanSeeMe();
	void MakeNoise(FLOAT Loudness);
	FVector SuggestFallVelocity(const FVector& Dest, const FVector& Start, FLOAT XYSpeed, FLOAT BaseZ, FLOAT JumpZ, FLOAT MaxXYSpeed, FLOAT GravScale = 0.f);
	FVector ThrowVelocity(FVector Destination, FVector Start, FLOAT MaxZ, FLOAT MaxXYSpeed, Script::Optional<FLOAT> GravScale);
	virtual INT AddMyMarker(AActor* S)				{ return 0; }
	virtual void ClearMarker() {}
	virtual void PrePath() {}
	virtual void PostPath() {}
	virtual AActor* AssociatedLevelGeometry();
	virtual UBOOL HasAssociatedLevelGeometry(AActor* Other);

	/*---- Looks ----*/

	void SetDrawScale(FLOAT NewScale);
	void SetDrawScale3D(FVector NewScale3D);
	void SetStaticMesh(UStaticMesh* NewStaticMesh);
	void SetDrawType(EDrawType NewDrawType);
	virtual UMaterial* GetSkin(INT Index);
	void CopyMaterialsToSkins(UBOOL bSetDefault = 0);
	virtual UBOOL IsNoRender(const UPlayer* Viewport) const		{ return bNoRender; }
	AActor* GetAmbientLightingActor()				{ return bUseLightingFromBase && Base ? Base->GetAmbientLightingActor() : this; }
	void AttachProjector(AProjector* Projector);
	void DetachProjector(AProjector* Projector);
	virtual AActor* GetProjectorBase();

	// What the renderer keeps about the actor. It is worked out again after ClearRenderData().
	class FDynamicActor* GetActorRenderData();
	class FDynamicLight* GetLightRenderData();
	void ClearRenderData();
	void UpdateRenderData();
	void FindLeaves(class FDynamicActor* Data);

	/*---- Animation ----*/

	UBOOL IsAnimating(INT Channel = 0) const;
	virtual void UpdateAnimation(FLOAT DeltaSeconds);
	virtual void StartAnimPoll();
	virtual UBOOL CheckAnimFinished(INT Channel);
	FLOAT GetAnimDuration(FName Seq, FLOAT Rate, FLOAT CurrentFrame);

	// These also reach the attachments that copy the animation of the actor.
	virtual void PlayAnim(INT Channel, FName SequenceName, FLOAT PlayAnimRate, FLOAT TweenTime, INT Loop);
	virtual void SetAnimFrame(INT Channel, FLOAT NewFrame, INT UnitFlag = 0);
	virtual void FreezeAnimAt(FLOAT Time, INT Channel);
	virtual void StopAnimating(UBOOL ClearAllButBase);
	virtual UBOOL EnableChannelNotify(INT Channel, INT Switch);
	virtual UBOOL SetBlendParams(INT Channel, FLOAT BlendAlpha, FLOAT InTime, FLOAT OutTime, FName StartBoneName, UBOOL bGlobalPose);
	virtual void SetBlendAlpha(INT Channel, FLOAT NewAlpha);
	virtual void BlendToAlpha(INT Channel, FLOAT TargetAlpha, FLOAT TimeInterval);
	virtual void UpdateBlendAlpha(INT Channel, FLOAT GoalAlpha, FLOAT StepSize);
	virtual void SetAnimSequence(INT Channel, FName NewSequence);
	virtual void ScaleAnimRate(INT Channel, FLOAT Scale);
	virtual void SetAnimRate(INT Channel, FLOAT NewRate);
	virtual void SetOrigRate(INT Channel, FLOAT NewRate);
	virtual void CopyAnimation(INT SrcChannel, INT DestChannel, AActor* DestActor = NULL);
	virtual void SetTweenRate(INT Channel, FLOAT NewRate);
	virtual void SetAnimFinished(INT Channel, UBOOL B);
	virtual void SetAnimLoop(INT Channel, UBOOL B);
	virtual void SetAnimLast(INT Channel, FLOAT Frame);
	virtual void SetAnimNotify(INT Channel, UBOOL B);
	virtual void SetOldAnimRate(INT Channel, FLOAT NewRate);
	virtual void SetBlendInTime(INT Channel, FLOAT Time);
	virtual void SetBlendOutTime(INT Channel, FLOAT Time);
	virtual void SetBlendTargetInterval(INT Channel, FLOAT Time);
	virtual void SetBlendTargetAlpha(INT Channel, FLOAT Time);
	virtual void SetTweenProgress(INT Channel, FLOAT Time);
	virtual void SetTimedBlend(INT Channel, UBOOL B);
	virtual void SetGlobalPose(INT Channel, UBOOL B);
	virtual void SetCachedSeq(INT Channel, FName NewSeq);
	virtual void SetCachedFrame(INT Channel, FLOAT NewFrame);
	virtual void SetStartBone(INT Channel, INT NewBone);
	virtual void SetAnimRangeStart(INT Channel, FLOAT NewRate);
	virtual void SetAnimRangeEnd(INT Channel, FLOAT NewRate);
	virtual void SetNotifyIgnore(INT Channel, UBOOL B);
	virtual void SetAltRange(INT Channel, UBOOL B);
	virtual void SetTweening(INT Channel, UBOOL B);
	virtual void SetMeshAnimIndex(INT Channel, INT Index);

	/*---- Sound ----*/

	void PlayAmbientSoundCue(FName Cue = NAME_None);

	/*---- Network ----*/

	// The values that a new client starts from, and the list of those that it has to get.
	virtual void CreateRecentMap(TMap<_WORD, TArray<BYTE>*>& RecentMap);
	void AddToRecentMap(UProperty* Property, BYTE* Default, TMap<_WORD, TArray<BYTE>*>& RecentMap);
	virtual INT* GetOptimizedRepList(BYTE* InDefault, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel);
	virtual FLOAT GetNetPriority(FVector& ViewPos, FVector& ViewDir, AActor* Sent, FLOAT Time, FLOAT Lag);
	virtual UBOOL IsNetRelevantFor(APlayerController* RealViewer, AActor* Viewer, const FVector& SrcLocation);
	virtual UBOOL DelayScriptReplication(FLOAT LastFullUpdateTime)		{ return 0; }

	// Around the arrival of values from the server.
	virtual void PreNetReceive();
	virtual void PostNetReceive();
	virtual void PostNetReceiveLocation(const FVector& Received);
	virtual void PostNetReceiveRotation(const FRotator& Received);
	void ReceiveRelation(FVector Offset, const FRotator& Turn, UBOOL bNewBase);

	/*---- Editor ----*/

	UBOOL IsHiddenEd()								{ return bHiddenEd || bHiddenEdGroup; }
	AActor* GetHitActor()							{ return this; }
	virtual void PostEditMove() {}
	virtual void PostEditLoad() {}
	virtual void PreRaytrace() {}
	virtual void PostRaytrace() {}
	virtual void CheckForErrors();
	virtual void RenderEditorInfo(FLevelSceneNode* SceneNode, FRenderInterface* RI, FDynamicActor* FDA);
	virtual void RenderEditorSelected(FLevelSceneNode* SceneNode, FRenderInterface* RI, FDynamicActor* FDA);

	DECLARE_FUNCTION(execPollSleep)
	DECLARE_FUNCTION(execPollFinishAnim)
	DECLARE_FUNCTION(execPollFinishInterpolation)
