	// Members of UBeamEmitter.
	virtual void Initialize(INT InMaxParticles);
	virtual void CleanUp();
	virtual void PostEditChange();
	virtual void Serialize(FArchive& Ar);
	virtual void Scale(FLOAT ScaleFactor);
	virtual void AttenMaxParticles(FLOAT AttenFactor);
	virtual void SetDynamicAtten(FLOAT AttenFactor)			{}
	virtual void SpawnParticle(INT Index, FLOAT SpawnTime, INT Flags = 0, INT SpawnFlags = 0, const FVector& LocalLocationOffset = GMath.ZeroVector);
	virtual INT UpdateParticles(FLOAT DeltaTime);
	virtual INT RenderParticles(FDynamicActor* DynActor, FLevelSceneNode* SceneNode, TList<FDynamicLight*>* Lights, FRenderInterface* RI);
	void FillVertices(struct FParticleStripVertex* Vertex, FLevelSceneNode* SceneNode);

private:
	void FindEndActors();
	void HoldAtActors();
	INT ChooseEndPoint() const;
	void Layout(INT Index, FLOAT SpawnTime, FParticle& Particle, const FVector& Direction, const FVector* EndPoint);
	void Branch(const FParticle& Particle, const FVector& Location, FLOAT SpawnTime);

public:
