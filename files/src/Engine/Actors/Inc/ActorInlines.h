// Short methods of AActor that need the classes which are declared after it.

// A list of actors.
struct FActorLink
{
	AActor*		Actor;
	FActorLink*	Next;

	FActorLink(AActor* InActor, FActorLink* InNext) : Actor(InActor), Next(InNext)	{}
};

FORCEINLINE ULevel* AActor::GetLevel() const			{ return XLevel; }

FORCEINLINE UBOOL AActor::IsBrush() const				{ return Brush && ((AActor*)this)->IsABrush(); }
FORCEINLINE UBOOL AActor::IsVolumeBrush() const			{ return Brush && ((AActor*)this)->IsAVolume(); }
FORCEINLINE UBOOL AActor::IsStaticBrush() const			{ return bStatic && IsBrush() && !((AActor*)this)->IsAVolume(); }
FORCEINLINE UBOOL AActor::IsMovingBrush() const			{ return StaticMesh && ((AActor*)this)->IsAMover(); }
FORCEINLINE UBOOL AActor::IsEncroacher() const			{ return bCollideActors && IsMovingBrush(); }

FORCEINLINE UBOOL AActor::IsOwnedBy(const AActor* TestOwner) const
{
	const AActor* Actor = this;
	while (Actor && Actor != TestOwner)
		Actor = Actor->Owner;
	return Actor != NULL;
}

FORCEINLINE AActor* AActor::GetTopOwner()
{
	AActor* Top = this;
	while (Top->Owner)
		Top = Top->Owner;
	return Top;
}

// True for the actor itself as well.
FORCEINLINE UBOOL AActor::IsBasedOn(const AActor* Other) const
{
	const AActor* Actor = this;
	while (Actor && Actor != Other)
		Actor = Actor->Base;
	return Actor != NULL;
}

// Who is in no zone in particular counts for all of them.
FORCEINLINE UBOOL AActor::IsInZone(const AZoneInfo* TestZone) const
{
	return Region.Zone == Level || Region.Zone == TestZone;
}

FORCEINLINE FRotator AActor::GetViewRotation()
{
	AController* const Controller = IsAPawn() ? ((APawn*)this)->Controller : NULL;
	return Controller ? Controller->Rotation : Rotation;
}

// Scale, then rotation, then place, all around the pivot.
FORCEINLINE FMatrix AActor::LocalToWorld() const
{
	const FLOAT SR = GMath.SinTab(Rotation.Roll),	CR = GMath.CosTab(Rotation.Roll);
	const FLOAT SP = GMath.SinTab(Rotation.Pitch),	CP = GMath.CosTab(Rotation.Pitch);
	const FLOAT SY = GMath.SinTab(Rotation.Yaw),	CY = GMath.CosTab(Rotation.Yaw);
	const FVector Scale = DrawScale3D * DrawScale;

	const FVector X = Scale.X * FVector(CP * CY, CP * SY, SP);
	const FVector Y = Scale.Y * FVector(SR * SP * CY - CR * SY, SR * SP * SY + CR * CY, -SR * CP);
	const FVector Z = Scale.Z * FVector(-(CR * SP * CY + SR * SY), CY * SR - CR * SP * SY, CR * CP);
	const FVector Origin = Location - PrePivot.X * X - PrePivot.Y * Y - PrePivot.Z * Z;
	return FMatrix(FPlane(X, 0), FPlane(Y, 0), FPlane(Z, 0), FPlane(Origin, 1));
}

FORCEINLINE FDynamicActor* AActor::GetActorRenderData()
{
	check(!bDeleteMe || GIsEditor);
	if (!ActorRenderData)
		ActorRenderData = appPointerIndex(NEW FDynamicActor(this));
	FDynamicActor* const Data = (FDynamicActor*)appPointerFromIndex(ActorRenderData);
	if (Data->Revision != RenderRevision)
		UpdateRenderData();
	return Data;
}

FORCEINLINE FDynamicLight* AActor::GetLightRenderData()
{
	check(!bDeleteMe || GIsEditor);
	if (!LightRenderData)
		LightRenderData = appPointerIndex(bDynamicLight ? NEW FVolatileDynamicLight(this) : NEW FDynamicLight(this));
	FDynamicLight* const Data = (FDynamicLight*)appPointerFromIndex(LightRenderData);
	if (Data->Revision != RenderRevision)
		Data->Update();
	return Data;
}
