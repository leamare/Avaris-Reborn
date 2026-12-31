	// Members of USpriteEmitter.
	virtual void Initialize(INT InMaxParticles);
	virtual void PostEditChange();
	virtual INT UpdateParticles(FLOAT DeltaTime);
	virtual INT RenderParticles(FDynamicActor* DynActor, class FLevelSceneNode* SceneNode, TList<FDynamicLight*>* Lights, FRenderInterface* RI);
	void FillVertices(struct FSpriteParticleVertex* Vertex, class FLevelSceneNode* SceneNode);
