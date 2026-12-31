	// Members of AEmitter.
	virtual UBOOL Tick(FLOAT DeltaTime, enum ELevelTick TickType);
	virtual void Spawned();
	virtual void PostScriptDestroyed();

	virtual void Initialize();
	virtual INT CheckForProjectors();
	virtual void Kill();			// Lets the particles die out and then removes the actor.
	virtual void Reset();
	virtual void Die();
	void Render(FDynamicActor* DynActor, class FLevelSceneNode* SceneNode, TList<class FDynamicLight*>* Lights, FRenderInterface* RI);
	void RenderEditorInfo(FLevelSceneNode* SceneNode, FRenderInterface* RI, FDynamicActor* FDA);

private:
	UBOOL TickEmitter(class UParticleEmitter& Emitter, FLOAT DeltaTime);
	UBOOL IsVisible(const class UParticleEmitter& Emitter, FLevelSceneNode* SceneNode, FRenderInterface* RI) const;

public:
