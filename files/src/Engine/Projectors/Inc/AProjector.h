	// Members of AProjector.
	virtual void Attach();
	virtual void Detach(UBOOL Force);
	virtual void Abandon();
	virtual void CalcMatrix();
	virtual void UpdateParticleMaterial(class UParticleMaterial* ParticleMaterial, INT ProjectorIndex);
	FProjectorRenderInfo* GetRenderInfo()		{ return RenderInfo; }

	virtual UPrimitive* GetPrimitive();
	UBOOL ShouldTrace(AActor* SourceActor, DWORD TraceFlags);
	void TickSpecial(FLOAT DeltaSeconds);
	void Destroy();
	void PostEditChange();
	void PostEditLoad();
	void PostEditMove();
	void RenderWireframe(FRenderInterface* RI);
	void RenderEditorSelected(FLevelSceneNode* SceneNode, FRenderInterface* RI, FDynamicActor* FDA);

	// Called by the scripts.
	void AttachProjector();
	void DetachProjector(Script::Optional<UBOOL> Force);
	void AbandonProjector(Script::Optional<FLOAT> Lifetime);
	void AttachActor(AActor* Actor);
	void DetachActor(AActor* Actor);
	void Update();

private:
	void ProjectOnTerrain();
	void ProjectOnBsp();
	void ProjectOnActors();

public:
