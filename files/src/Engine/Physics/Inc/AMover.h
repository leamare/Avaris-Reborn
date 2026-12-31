// AMover: doors, lifts and other parts of the level that move between key positions.

	AMover() {}

	// UObject interface.
	void PostLoad();
	void PostEditChange();

	// AActor interface.
	void Spawned();
	void PostEditMove();
	void PreRaytrace();
	void PostRaytrace();
	void performPhysics(FLOAT DeltaSeconds);
	void PreNetReceive();
	void PostNetReceive();
	INT* GetOptimizedRepList(BYTE* InDefault, FPropertyRetirement* Retire, INT* Ptr, UPackageMap* Map, UActorChannel* Channel);
	UBOOL ShouldTrace(AActor* SourceActor, DWORD TraceFlags)	{ return TraceFlags & 0x002; }	// TRACE_Movers
	virtual INT AddMyMarker(AActor* S);
	virtual void ClearMarker();
	virtual UBOOL IsAMover()									{ return 1; }

	// ABrush interface.
	virtual void SetWorldRaytraceKey();
	virtual void SetBrushRaytraceKey();

private:
	void MoveBetweenKeys(FLOAT DeltaSeconds);
	void ShowAntiPortals(EDrawType DrawType);
	void StandAtKey(INT Key);
public:
