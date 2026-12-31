	// Members of UUCRibbonEmitter.
	virtual void PostLoad();
	virtual void PostEditChange();
	virtual void Initialize(INT InMaxParticles);
	virtual void CleanUp();
	virtual void SpawnParticle(INT Index, FLOAT SpawnTime, INT Flags = 0, INT SpawnFlags = 0, const FVector& LocalLocationOffset = GMath.ZeroVector);
	virtual INT UpdateParticles(FLOAT DeltaTime);
	virtual INT RenderParticles(FDynamicActor* DynActor, FLevelSceneNode* SceneNode, TList<FDynamicLight*>* Lights, FRenderInterface* RI);
	virtual void SetDynamicAtten(FLOAT AttenFactor)			{}
	void FillVertices(struct FParticleStripVertex* Vertex, INT Sheet);

private:
	AActor* GetReference() const;
	FVector GetFixedAxis() const;
	UBOOL SamplePoint(FRibbonPoint& Point);
	void StartTimers();

public:
