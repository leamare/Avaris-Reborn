	// Methods of AScout, the pawn that tries out paths for the editor.

	UBOOL HurtByVolume(AActor* Other);
	void ResetAbilities();

	// Goes to a place and down to the floor. Gives 0 if there is no room or no floor to stand on.
	UBOOL StandOnFloor(const FVector& Place);
	// Goes to where a point for this actor belongs.
	void StandAt(AActor* Actor);
	// Goes to a navigation point. Gives 0 if there is no room for its size.
	UBOOL StandAtNode(ANavigationPoint* Node);
