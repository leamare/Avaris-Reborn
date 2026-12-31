// Water whose surface makes waves: a grid of heights that ripples spread over.
#pragma once

class UFluidSurfacePrimitive;

enum EFluidGridType
{
	FGT_Square,
	FGT_Hexagonal,		// Every second row is moved by half a step.
	FGT_MAX
};

class ENGINE_API AFluidSurfaceInfo : public AInfo
{
public:
	DECLARE_CLASS(AFluidSurfaceInfo,AInfo,0,Engine)
	NO_DEFAULT_CONSTRUCTOR(AFluidSurfaceInfo)

	// The order of the variables is the one of the script class.
	BYTE					FluidGridType;
	FLOAT					FluidGridSpacing;
	INT						FluidXSize, FluidYSize;
	FLOAT					FluidHeightScale;
	FLOAT					FluidSpeed;
	FLOAT					FluidDamping;
	FLOAT					FluidNoiseFrequency;
	FRange					FluidNoiseStrength;
	BITFIELD				TestRipple:1 GCC_PACK(4);
	FLOAT					TestRippleSpeed GCC_PACK(4);
	FLOAT					TestRippleStrength;
	FLOAT					TestRippleRadius;
	FLOAT					UTiles, UOffset;
	FLOAT					VTiles, VOffset;
	FLOAT					AlphaCurveScale;
	FLOAT					AlphaHeightScale;
	BYTE					AlphaMax;
	FLOAT					ShootStrength;
	FLOAT					ShootRadius;
	FLOAT					RippleVelocityFactor;
	FLOAT					TouchStrength;
	FString					DefaultShootEffect;
	UClass*					ShootEffect;
	BITFIELD				OrientShootEffect:1 GCC_PACK(4);
	FString					DefaultTouchEffect;
	UClass*					TouchEffect GCC_PACK(4);
	BITFIELD				OrientTouchEffect:1 GCC_PACK(4);
	TArray<DWORD>			ClampBitmap GCC_PACK(4);		// One bit for each point that never moves.
	ATerrainInfo*			ClampTerrain;
	BITFIELD				bShowBoundingBox:1 GCC_PACK(4);
	BITFIELD				bUseNoRenderZ:1;
	FLOAT					NoRenderZ GCC_PACK(4);
	FLOAT					WarmUpTime;
	FLOAT					UpdateRate;
	FColor					FluidColor;
	TArrayNoInit<FLOAT>		Verts0, Verts1;					// The heights now and one step before, see Newest().
	TArrayNoInit<BYTE>		VertAlpha;
	INT						LatestVerts;
	FBox					FluidBoundingBox;				// In the space of the actor.
	FVector					FluidOrigin;
	FLOAT					TimeRollover;
	FLOAT					TestRippleAng;
	UFluidSurfacePrimitive*	Primitive;
	TArrayNoInit<AFluidSurfaceOscillator*> Oscillators;
	BITFIELD				bHasWarmedUp GCC_PACK(4);
	FLOAT					TouchInterval;
	struct FTouchInfo
	{
		AActor*	TouchActor;
		FLOAT	TouchTime;
	};
	TArrayNoInit<FTouchInfo> RecentTouches;
	INT						Indices;						// Unused.

	DECLARE_FUNCTION(execPling);
	DECLARE_FUNCTION(execCheckTouch);

	// Makes a wave at a place in the world. Without a radius it moves only the nearest point.
	void Pling(const FVector& Position, FLOAT Strength, FLOAT Radius = 0.f);
	// Whether nothing of the level lies between a pawn and the water.
	UBOOL CheckTouch(FVector PawnPos);
	// Finds the points that lie inside of something solid. Only the editor does this.
	void RebuildClampedBitmap();

	void Render(FDynamicActor* Actor, FLevelSceneNode* SceneNode, TList<FDynamicLight*>* Lights, FRenderInterface* RI);
	void RenderEditorInfo(FLevelSceneNode* SceneNode, FRenderInterface* RI, FDynamicActor* FDA);

	void FillVertexBuffer(void* Dest) const;
	void FillIndexBuffer(void* Dest) const;

	// AActor interface.
	virtual UBOOL Tick(FLOAT DeltaTime, ELevelTick TickType);
	virtual void PostLoad();
	virtual void PostEditChange();
	virtual void PostEditMove();
	virtual void Spawned();
	virtual UPrimitive* GetPrimitive();

private:
	void Init();
	void FindOscillators();
	void Step(FLOAT DeltaTime);
	void Spread(FLOAT DeltaTime);
	void PlingVertex(INT X, INT Y, FLOAT Strength);

	FLOAT* Newest()							{ return &(LatestVerts ? Verts0 : Verts1)(0); }
	INT PointIndex(INT X, INT Y) const		{ return Y * FluidXSize + X; }
	FLOAT RowStep() const;
	FLOAT RowShift(INT Y) const				{ return FluidGridType == FGT_Hexagonal && (Y & 1) ? 0.5f : 0.f; }
	FVector PointInWorld(INT X, INT Y) const;
	FVector PointPosition(INT X, INT Y) const;
	void NearestPoint(const FVector& Position, INT& X, INT& Y) const;
	UBOOL IsInside(INT X, INT Y) const		{ return X > 0 && Y > 0 && X < FluidXSize - 1 && Y < FluidYSize - 1; }
	UBOOL IsClamped(INT Point) const		{ return (ClampBitmap(Point >> 5) >> (Point & 31)) & 1; }
	void HoldStill(INT Point)					{ ClampBitmap(Point >> 5) |= 1u << (Point & 31); }
	void FindSolidPoints();
	UBOOL IsUnderGround(const FVector& Position);
};

// The flat box around the water that actors and shots collide with.
class ENGINE_API UFluidSurfacePrimitive : public UPrimitive
{
	DECLARE_CLASS(UFluidSurfacePrimitive,UPrimitive,0,Engine);
	NO_DEFAULT_CONSTRUCTOR(UFluidSurfacePrimitive)

	AFluidSurfaceInfo* FluidInfo;

	virtual UBOOL LineCheck(FCheckResult& Result, AActor* Owner, AActor* Source, const FVector& End, const FVector& Start, const FVector& Extent, DWORD ExtraNodeFlags, DWORD TraceFlags);
	virtual UBOOL PointCheck(FCheckResult& Result, AActor* Owner, const FVector& Location, const FVector& Extent, DWORD ExtraNodeFlags);
	virtual FBox GetRenderBoundingBox(const AActor* Owner);
	virtual FSphere GetRenderBoundingSphere(const AActor* Owner);
	virtual FBox GetCollisionBoundingBox(const AActor* Owner) const;
	virtual UBOOL UseCylinderCollision(const AActor* Owner);
};
