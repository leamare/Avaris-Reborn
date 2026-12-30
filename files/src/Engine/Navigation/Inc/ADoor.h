	// Methods of ADoor, the point in a doorway. Paths go through its movers as if they were open.

	void PreparePaths();
	void FinishPaths();
	void PrePath();
	void PostPath();
	void FindBase();
	AActor* AssociatedLevelGeometry();
	UBOOL HasAssociatedLevelGeometry(AActor* Other);
	UBOOL IsCalled(FName Name);
