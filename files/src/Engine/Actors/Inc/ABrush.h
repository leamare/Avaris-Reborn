// Methods of ABrush, a piece that the level is built from. Its scale is part of its polygons.

	ABrush() {}

	void PostEditChange()
	{
		Super::PostEditChange();
		if (Brush)
			Brush->BuildBound();
	}
	void CheckForErrors();
	UPrimitive* GetPrimitive();
	virtual UBOOL IsABrush()				{ return 1; }
	FCoords ToLocal() const					{ return GMath.UnitCoords / -PrePivot / Rotation / Location; }
	FCoords ToWorld() const					{ return GMath.UnitCoords * Location * Rotation * -PrePivot; }

	virtual void InitPosRotScale();
	virtual void CopyPosRotScaleFrom(ABrush* Other)
	{
		check(Brush && Other && Other->Brush);
		Location	= Other->Location;
		Rotation	= Other->Rotation;
		PrePivot	= Other->PrePivot;
		MainScale	= Other->MainScale;
		PostScale	= Other->PostScale;
		Brush->BuildBound();
	}

	// How the polygons are turned into the level and back. Neither rotates, because the editor turns the polygons
	// themselves. The result is negative for a mirrored brush.
	FLOAT BuildCoords(FModelCoords* Coords, FModelCoords* Uncoords)
	{
		for (FModelCoords* const Result : { Coords, Uncoords })
			if (Result)
			{
				Result->PointXform	= GMath.UnitCoords;
				Result->VectorXform	= GMath.UnitCoords.Transpose();
			}
		return 1.f;
	}
	// The same for maps of old versions, for "ucc mapconvert".
	FLOAT OldBuildCoords(FModelCoords* Coords, FModelCoords* Uncoords)
	{
		const FCoords Forth	= GMath.UnitCoords * PostScale * Rotation * MainScale;
		const FCoords Back	= GMath.UnitCoords / MainScale / Rotation / PostScale;
		if (Coords)
		{
			Coords->PointXform		= Forth;
			Coords->VectorXform		= Back.Transpose();
		}
		if (Uncoords)
		{
			Uncoords->PointXform	= Back;
			Uncoords->VectorXform	= Forth.Transpose();
		}
		return MainScale.Orientation() * PostScale.Orientation();
	}
