	// Members of UMeshEmitter.
	virtual void Initialize(INT InMaxParticles);
	virtual void PostEditChange();
	virtual INT UpdateParticles(FLOAT DeltaTime);
	virtual INT RenderParticles(FDynamicActor* DynActor, FLevelSceneNode* SceneNode, TList<class FDynamicLight*>* Lights, FRenderInterface* RI);

private:
	INT SetSectionMaterial(INT Section, FLevelSceneNode* SceneNode, FRenderInterface* RI);
	FMatrix GetTransform(const FParticle& Particle) const;

public:
