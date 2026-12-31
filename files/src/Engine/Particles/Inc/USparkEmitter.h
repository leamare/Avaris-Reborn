	// Members of USparkEmitter.
	virtual void Initialize(INT InMaxParticles);
	virtual void CleanUp();
	virtual void PostEditChange();
	virtual INT UpdateParticles(FLOAT DeltaTime);
	virtual void SpawnParticle(INT Index, FLOAT SpawnTime, INT Flags = 0, INT SpawnFlags = 0, const FVector& LocalLocationOffset = GMath.ZeroVector);
	virtual INT RenderParticles(FDynamicActor* DynActor, class FLevelSceneNode* SceneNode, TList<FDynamicLight*>* Lights, class FRenderInterface* RI);
	virtual void SetDynamicAtten(FLOAT AttenFactor)			{}
	void FillVertices(struct FParticleStripVertex* Vertex);
