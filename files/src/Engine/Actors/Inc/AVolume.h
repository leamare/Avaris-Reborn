// Methods of AVolume, an invisible brush that knows who is inside.

	INT Encompasses(FVector Point);
	void SetVolumes();
	UBOOL ShouldTrace(AActor* SourceActor, DWORD TraceFlags);
	virtual UBOOL IsAVolume()			{ return 1; }
