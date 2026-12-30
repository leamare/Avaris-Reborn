	// Methods of ASceneManager, which plays a filmed scene: actions that follow one another, each with steps of its own.

	void PostBeginPlay();
	UBOOL Tick(FLOAT DeltaTime, enum ELevelTick TickType);
	void PostEditChange();
	void CheckForErrors();

	// Works out the ways of the camera.
	void PreparePath();
	FLOAT GetTotalSceneTime();
	void SceneStarted();
	void SceneEnded();

	// When each action and each step begins and ends, as shares of the scene.
	void SetSceneStartTime();
	void SetCurrentTime(FLOAT Seconds);
	void UpdateViewerFromPct(FLOAT ScenePct);
	FVector GetLocation(TArray<FVector>* Places, FLOAT ScenePct);
	void ChangeOrientation(const FOrientation& New);

	class UMatAction* GetAction(INT Index)	{ return Actions.IsValidIndex(Index) ? Actions(Index) : NULL; }

protected:
	virtual void UpdateViewerLocation(FLOAT ScenePct);
	virtual void UpdateViewerRotation(FLOAT ScenePct);

private:
	class AActor* FindMoved();
	class UMatAction* FindAction(FLOAT ScenePct);
	FLOAT ShareOfScene(FLOAT Seconds) const;
	FLOAT ShareOfAction(FLOAT ScenePct);
	void BuildPath(INT Index);
	FVector DirectionOfPath(class UMatAction* Action, FLOAT Share);
	FRotator FindRotation(FLOAT ScenePct);
	void ChooseOrientation(FLOAT ScenePct);
	void RefreshSteps(FLOAT ScenePct);
	void ShowCinematicView(UBOOL bShow);
	void ShowPawns();
public:
