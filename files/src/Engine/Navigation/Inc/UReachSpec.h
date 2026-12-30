	// Methods of UReachSpec, a path between two navigation points. It leads one way only.

	// Whether a pawn of that size and with these abilities can use it.
	UBOOL supports(INT Radius, INT Height, INT Abilities, INT MaxFallSpeed) const;
	UBOOL IsForced() const;

	// Whether everybody who can use the other one can use this one too.
	UBOOL IsAsEasyAs(const UReachSpec* Other) const;

	// For the editor. A new path becomes the last one of the point where it starts.
	static UReachSpec* Add(ANavigationPoint* From, ANavigationPoint* To, INT Flags, INT Distance);
	// Tries out how a pawn gets from start to end and which size it can have at most. Gives 0 and changes nothing if none does.
	UBOOL Measure(AScout* Scout);
	void WidenToCommonSize();
	FPlane PathColor() const;
