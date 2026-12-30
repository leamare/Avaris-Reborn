	// Methods of ANavigationPoint, a point in the network of paths.

	UReachSpec* GetReachSpecTo(const ANavigationPoint* Other) const;
	virtual void ClearForPathFinding();
	void SetObjectiveDistance(INT Index, FLOAT Distance);
	virtual class AInventorySpot* GetAInventorySpot() { return NULL; }

	// Steps of FPathNetwork in their order.
	virtual INT AddMyMarker(AActor* Scout);
	virtual void ClearPaths();
	virtual void FindBase();
	virtual void PreparePaths() {}
	virtual void AddPaths(class AScout* Scout, UBOOL OnlyChanged);
	virtual void AcceptForcedPath(class AScout* Scout, UReachSpec* Path) {}
	virtual void FinishPaths() {}
	void DropNeedlessPaths();
	virtual void ReviewPaths();

	// Whether a level designer means this point with a name. The name may be the one of what it belongs to.
	virtual UBOOL IsCalled(FName Name);
	UBOOL NeedsFloor() const;

	void RemovePathsTo(const ANavigationPoint* Other);

	void PostEditMove();
	void Spawned();
	void Destroy();
	void CheckForErrors();
