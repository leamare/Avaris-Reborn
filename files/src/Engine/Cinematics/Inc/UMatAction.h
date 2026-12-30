	// Methods of UMatAction, a part of a scene, mostly a way of the camera.

	void PostEditChange();
	void PostLoad();
	// Tells the script when the action begins and ends. Is it still to go on?
	virtual UBOOL Update(FLOAT ScenePct, class ASceneManager* Scene);
