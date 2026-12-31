	// Members of UUCTrailEmitter.
	virtual void Initialize(INT InMaxParticles);
	virtual void CleanUp();
	virtual void PostEditChange();
	virtual void Serialize(FArchive& Ar);
	virtual void AttenMaxParticles(FLOAT AttenFactor);
	virtual void SetDynamicAtten(FLOAT AttenFactor)			{}
	virtual void SpawnParticle(INT Index, FLOAT SpawnTime, INT Flags = 0, INT SpawnFlags = 0, const FVector& LocalLocationOffset = GMath.ZeroVector);
	virtual void UpdateParticle(FLOAT DeltaTime, INT Index);
	virtual INT UpdateParticles(FLOAT DeltaTime);
	virtual INT RenderParticles(FDynamicActor* DynActor, class FLevelSceneNode* SceneNode, TList<FDynamicLight*>* Lights, class FRenderInterface* RI);
	void FillVertices(struct FParticleStripVertex* Vertex, FLevelSceneNode* SceneNode);

private:
	// A point of the trail of a particle. Age 0 is the newest one.
	FUCParticleTrailData& GetPoint(INT Index, INT Age)
	{
		const INT Place = TrailInfo(Index).TrailIndex - Age;
		return TrailData(Index * MaxPointsPerTrail + (Place < 0 ? Place + MaxPointsPerTrail : Place));
	}
	void SetPoint(FUCParticleTrailData& Point, const FVector& Location, const FParticle& Particle);
	void FadeColor(FColor& Color, const FColor& From, FLOAT Factor) const;

public:
