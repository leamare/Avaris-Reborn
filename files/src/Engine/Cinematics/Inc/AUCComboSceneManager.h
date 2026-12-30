	// Methods of AUCComboSceneManager, a scene that is spawned next to a fighter and goes along with them.

	UBOOL Tick(FLOAT DeltaTime, enum ELevelTick TickType);
	// Takes over a scene of a level, so that the editor can write it as a class.
	void CopySceneManager(ASceneManager* Scene);

	void ReleaseObjects();
	void BuildInterpolationPointSamples();

protected:
	void UpdateViewerLocation(FLOAT ScenePct);
public:
