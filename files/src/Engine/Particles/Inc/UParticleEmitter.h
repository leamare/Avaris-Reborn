	// Members of UParticleEmitter.
	virtual void PostLoad();
	virtual void Destroy();
	virtual void PostEditChange();
	virtual void Serialize(FArchive& Ar);

	virtual void Initialize(INT InMaxParticles);
	virtual void CleanUp();
	virtual void Reset();
	virtual void Die();
	virtual void Scale(FLOAT ScaleFactor);

	// Fewer particles, for slow machines: the first starts the emitter again, the second one does not.
	virtual void AttenMaxParticles(FLOAT AttenFactor);
	virtual void SetDynamicAtten(FLOAT AttenFactor);

	// Index is a place in Particles. SpawnTime is the age that the particle has already.
	virtual void SpawnParticle(INT Index, FLOAT SpawnTime, INT Flags = 0, INT SpawnFlags = 0, const FVector& LocalLocationOffset = GMath.ZeroVector);
	FParticle* SpawnNextParticle(FLOAT SpawnTime, INT Flags = 0, INT SpawnFlags = 0, const FVector& LocalLocationOffset = GMath.ZeroVector);

	virtual INT UpdateParticles(FLOAT DeltaTime);			// How many are alive.
	virtual void UpdateParticle(FLOAT DeltaTime, INT Index)	{}
	virtual INT RenderParticles(FDynamicActor* DynActor, class FLevelSceneNode* SceneNode, TList<FDynamicLight*>* Lights, FRenderInterface* RI);
	void UpdateRelativeRot(UBOOL bForce);

	// NULL for a place without a particle.
	FParticle* GetParticle(INT Index) const					{ return (FParticle*)appPointerFromIndex(Particles(Index)); }
	FParticle* GetActiveParticle(INT Index) const
	{
		FParticle* const Particle = GetParticle(Index);
		return Particle && (Particle->Flags & PTF_Active) ? Particle : NULL;
	}

	// Called by the scripts.
	void SpawnLater(INT Amount, Script::Optional<UBOOL> ReviveDeadParticles);
	void Trigger();

protected:
	UBOOL IsUpToDate() const;								// Several actors share it and one of them has updated it already.

private:
	void FreeParticle(INT Index);
	UBOOL PlaceOnMesh(FParticle& Particle);
	void PlaceByOther(FParticle& Particle);
	void DirectVelocity(FParticle& Particle);
	FLOAT GetSpawnRate() const;
	FLOAT SpawnParticles(FLOAT OldLeftover, FLOAT Rate, FLOAT DeltaTime);
	void SpawnWaiting();
	void MoveParticle(FParticle& Particle, FLOAT DeltaTime);
	UBOOL FindHit(const FParticle& Particle, FVector& HitLocation, FVector& HitNormal);
	UBOOL HandleHit(INT Index, FParticle& Particle, const FVector& HitLocation, const FVector& HitNormal, FLOAT DeltaTime);
	void UpdateSize(FParticle& Particle, FLOAT RelativeTime);
	void UpdateColor(FParticle& Particle, FLOAT RelativeTime);

public:
