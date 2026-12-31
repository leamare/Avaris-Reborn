// What happens to particles from frame to frame.
//
// OpenUT2k4 by GloriousEggroll and contributors (https://github.com/GloriousEggroll/OpenUT2k4, MIT License)
// was used as closest reference implementation.
#include "Engine.h"
#include "ParticleCurve.h"
#include "ParticleDrawing.h"

namespace
{

const FVector One(1, 1, 1);

INT TurnOfFrame(FLOAT PerSecond, FLOAT Multiplier, FLOAT DeltaTime)
{
	return appTrunc(PerSecond * Multiplier * DeltaTime * 0xFFFF);
}

void LimitSpeed(FLOAT& Speed, FLOAT Limit)
{
	if (Limit)
		Speed = Clamp(Speed, -Limit, Limit);
}

}

UBOOL UParticleEmitter::IsUpToDate() const
{
	return bIsInstanced && Owner && LastUpdateTime == Owner->Level->TimeSeconds;
}

FLOAT UParticleEmitter::GetSpawnRate() const
{
	if (KillPending)
		return 0.f;

	FLOAT Rate = ParticlesPerSecond;
	if (ActiveParticles < MaxActiveParticles)
		Rate = AutomaticInitialSpawning ? MaxActiveParticles / LifetimeRange.GetCenter() : InitialParticlesPerSecond;
	return CurrentSpawnOnTrigger ? Rate + SpawnOnTriggerPPS : Rate;
}

void UParticleEmitter::MoveParticle(FParticle& Particle, FLOAT DeltaTime)
{
	STAT_INC(GStats.DWORDStats(GEngineStats.STATS_Particle_ParticlesTicked));

	Particle.Velocity += Accel * DeltaTime;
	Particle.OldLocation = Particle.Location;
	Particle.Location += DeltaTime * (Particle.Velocity * Particle.VelocityMultiplier);

	if (UseRevolution)
	{
		const FVector &Speed = Particle.RevolutionsPerSecond, &Factor = Particle.RevolutionsMultiplier;
		FVector Offset = Particle.Location - Particle.RevolutionCenter;
		Offset = Offset.RotateAngleAxis(TurnOfFrame(Speed.X, Factor.X, DeltaTime), GMath.UnitCoords.XAxis);
		Offset = Offset.RotateAngleAxis(TurnOfFrame(Speed.Y, Factor.Y, DeltaTime), GMath.UnitCoords.YAxis);
		Offset = Offset.RotateAngleAxis(TurnOfFrame(Speed.Z, Factor.Z, DeltaTime), GMath.UnitCoords.ZAxis);
		Particle.Location = Particle.RevolutionCenter + Offset;
	}
}

// Whether it flew into the level or through one of the planes of the emitter.
UBOOL UParticleEmitter::FindHit(const FParticle& Particle, FVector& HitLocation, FVector& HitNormal)
{
	if (UseCollision)
	{
		const FVector Front = (Particle.Location - Particle.OldLocation).SafeNormal() * RealExtentMultiplier * Particle.Size;
		FCheckResult Hit;
		if (!Owner->GetLevel()->SingleLineCheck(Hit, Owner, Particle.Location + Front, Particle.OldLocation, TRACE_LevelGeometry | TRACE_Level))
		{
			HitLocation = Hit.Location - Front;
			HitNormal = Hit.Normal;
			return 1;
		}
	}
	if (UseCollisionPlanes)
	{
		for (INT Index = 0; Index < CollisionPlanes.Num(); ++Index)
		{
			const FPlane& Plane = CollisionPlanes(Index);
			if (Sgn(Plane.PlaneDot(Particle.Location)) != Sgn(Plane.PlaneDot(Particle.OldLocation)))
			{
				HitLocation = FLinePlaneIntersection(Particle.Location, Particle.OldLocation, Plane);
				HitNormal = Plane;
				return 1;
			}
		}
	}
	return 0;
}

// Bounces it off or ends it. 0 if it is gone for good.
UBOOL UParticleEmitter::HandleHit(INT Index, FParticle& Particle, const FVector& HitLocation, const FVector& HitNormal, FLOAT DeltaTime)
{
	const FVector Outside = HitLocation + HitNormal * 0.01f;

	if (UseMaxCollisions && Particle.HitCount + 1 >= appFloor(MaxCollisions.GetRand()))
	{
		if (!RespawnDeadParticles)
		{
			Particle.Flags &= ~PTF_Active;
			return 0;
		}
		SpawnParticle(Index, 0.5f * DeltaTime);
	}
	else
	{
		// It was on the way only for a part of the frame, half of it on the average.
		Particle.Velocity -= Accel * DeltaTime * 0.5f;
		Particle.Velocity = Particle.Velocity.MirrorByVector(HitNormal) * DampingFactorRange.GetRand();
		if (DampRotation)
			Particle.SpinsPerSecond *= RotationDampingFactorRange.GetRand();
		Particle.Location = Outside;
		Particle.OldLocation = Outside;
		++Particle.HitCount;
	}

	UParticleEmitter* const Other = Owner->Emitters.IsValidIndex(SpawnFromOtherEmitter) ? Owner->Emitters(SpawnFromOtherEmitter) : NULL;
	if (Other && Other->Initialized && Other->Owner && DeltaTime)
		for (INT Count = 0; Count < SpawnAmount; ++Count)
			Other->SpawnNextParticle(DeltaTime, 0, PSF_NoGlobalOffset | PSF_NoOwnerLocation, Outside);
	return 1;
}

void UParticleEmitter::UpdateSize(FParticle& Particle, FLOAT RelativeTime)
{
	FLOAT Scale = 1.f;
	if (UseSizeScale && UseRegularSizeScale)
		Scale = 1.f / (1.f + Particle.Time);
	else if (UseSizeScale && Particle.MaxLifetime)
		Particles::FollowCurve(SizeScale, &FParticleTimeScale::RelativeTime, &FParticleTimeScale::RelativeSize, RelativeTime, SizeScaleRepeats, 1.f, Scale);

	Particle.Size = Scale * Particle.StartSize;
	if (Owner->bUseOwnerDrawScale3D && Owner->Owner)
		Particle.Size *= Owner->Owner->DrawScale3D;
	if (bUseEmitterDrawScale3D)
		Particle.Size *= Owner->DrawScale3D;
	if (Owner->bUseDrawScaleOnEmitters)
		Particle.Size *= Owner->DrawScale;
}

void UParticleEmitter::UpdateColor(FParticle& Particle, FLOAT RelativeTime)
{
	FPlane Color(1, 1, 1, 1);
	if (UseColorScale && Particle.MaxLifetime)
	{
		FColor From(255, 255, 255, 255), To;
		FLOAT Alpha;
		if (Particles::FindCurveSection(ColorScale, &FParticleColorScale::RelativeTime, &FParticleColorScale::Color,
			appFractional(RelativeTime * (ColorScaleRepeats + 1)), From, To, Alpha))
		{
			From.Lerp(To, Alpha);
			Color = From.Plane();
			if (DrawStyle != PTDS_AlphaBlend)
				Color.W = 1.f;
		}
	}
	Color.X *= Particle.ColorMultiplier.X;
	Color.Y *= Particle.ColorMultiplier.Y;
	Color.Z *= Particle.ColorMultiplier.Z;

	// The end of its life has precedence over the beginning.
	FLOAT Fading = 0.f;
	FPlane Factor;
	if (FadeOut && Particle.Time > FadeOutStartTime && Particle.MaxLifetime != FadeOutStartTime)
	{
		Fading = (Particle.Time - FadeOutStartTime) / (Particle.MaxLifetime - FadeOutStartTime);
		Factor = FadeOutFactor;
	}
	else if (FadeIn && FadeInEndTime && Particle.Time < FadeInEndTime)
	{
		Fading = (FadeInEndTime - Particle.Time) / FadeInEndTime;
		Factor = FadeInFactor;
	}
	if (Fading && DrawStyle == PTDS_Modulated)		// Grey changes nothing in this style.
		Color = FPlane(0.5f, 0.5f, 0.5f, 1.f - Fading * Factor.W);
	else if (Fading && DrawStyle == PTDS_AlphaBlend)
		Color.W -= Fading * Factor.W;
	else if (Fading)
	{
		Color.X -= Fading * Factor.X;
		Color.Y -= Fading * Factor.Y;
		Color.Z -= Fading * Factor.Z;	// These styles do not use the opacity, so it stays.
	}

	if (Opacity < 1.f && Particles::UsesAlpha(DrawStyle))
		Color.W *= Opacity;
	else if (Opacity < 1.f && DrawStyle != PTDS_Regular)
	{
		Color.X *= Opacity;
		Color.Y *= Opacity;
		Color.Z *= Opacity;
	}
	Particle.Color = FColor(Color);
}

INT UParticleEmitter::UpdateParticles(FLOAT DeltaTime)
{
	guard(UParticleEmitter::UpdateParticles);

	if (!Owner || IsUpToDate())
		return 0;
	LastUpdateTime = Owner->Level->TimeSeconds;
	BoundingBox.Init();

	for (INT* Other : { &AddLocationFromOtherEmitter, &AddVelocityFromOtherEmitter, &SpawnFromOtherEmitter })
		if (*Other >= 0)
			*Other = Clamp(*Other, 0, Owner->Emitters.Num() - 1);

	const FLOAT Rate = GetSpawnRate();
	if (Rate > 0)
		PPSFraction = SpawnParticles(PPSFraction, Rate, DeltaTime);
	if (!KillPending)
		SpawnWaiting();

	// Those that begin anew are spread over the way of the actor in this frame, for which their number has to be known.
	INT Respawns = 0, Respawned = 0;
	for (INT Index = 0; Index < Min(MaxActiveParticles, ActiveParticles); ++Index)
	{
		if (FParticle* Particle = GetActiveParticle(Index))
		{
			if (!(Particle->Flags & PTF_InitialSpawn))
				Particle->Time += DeltaTime;
			if (RespawnDeadParticles && Particle->Time > Particle->MaxLifetime)
				++Respawns;
		}
	}

	INT Dead = 0;
	for (INT Index = 0; Index < Min(MaxActiveParticles, ActiveParticles); ++Index)
	{
		if (!GetActiveParticle(Index))
		{
			FreeParticle(Index);
			++Dead;
			continue;
		}

		FParticle& Particle = *GetParticle(Index);
		const UBOOL IsNew = Particle.Flags & PTF_InitialSpawn;
		const UBOOL Moves = !IsNew && (!(Particle.Flags & PTF_NoTick) || CoordinateSystem == PTCS_Relative);
		Particle.Flags &= ~PTF_InitialSpawn;

		if (Particle.Time > Particle.MaxLifetime)
		{
			if (!RespawnDeadParticles)
			{
				Particle.Flags &= ~PTF_Active;
				++Dead;
				continue;
			}
			const FLOAT Age = Particle.Time - Particle.MaxLifetime + InitialTimeRange.GetRand();
			SpawnParticle(Index, Particle.MaxLifetime ? appFmod(Age, Particle.MaxLifetime) : 0.f);
			++Respawned;
			if (CoordinateSystem == PTCS_Independent)
				Particle.Location += (1.f - Respawned / (FLOAT)Respawns) * (Owner->OldLocation - Owner->Location);
		}
		else if (Moves)
			MoveParticle(Particle, DeltaTime);

		FVector HitLocation, HitNormal;
		const UBOOL Collided = Moves && CoordinateSystem != PTCS_Relative && FindHit(Particle, HitLocation, HitNormal);
		if (Collided && !HandleHit(Index, Particle, HitLocation, HitNormal, DeltaTime))
		{
			++Dead;
			continue;
		}

		const FLOAT RelativeTime = Particle.MaxLifetime ? Clamp(Particle.Time / Particle.MaxLifetime, 0.f, 1.f) : 0.f;
		UpdateSize(Particle, RelativeTime);
		if (UseVelocityScale && Particle.MaxLifetime)
			Particles::FollowCurve(VelocityScale, &FParticleVelocityScale::RelativeTime, &FParticleVelocityScale::RelativeVelocity,
				RelativeTime, VelocityScaleRepeats, One, Particle.VelocityMultiplier);
		if (UseRevolution && UseRevolutionScale && Particle.MaxLifetime)
			Particles::FollowCurve(RevolutionScale, &FParticleRevolutionScale::RelativeTime, &FParticleRevolutionScale::RelativeRevolution,
				RelativeTime, RevolutionScaleRepeats, One, Particle.RevolutionsMultiplier);
		UpdateColor(Particle, RelativeTime);
		BoundingBox += Particle.Location;

		LimitSpeed(Particle.Velocity.X, MaxAbsVelocity.X);
		LimitSpeed(Particle.Velocity.Y, MaxAbsVelocity.Y);
		LimitSpeed(Particle.Velocity.Z, MaxAbsVelocity.Z);
		Particle.Velocity -= Particle.Velocity * VelocityLossRange.GetRand() * DeltaTime;
		if (Collided && MinSquaredVelocity && Particle.Velocity.SizeSquared() < MinSquaredVelocity)
			Particle.Flags |= PTF_NoTick;

		UpdateParticle(DeltaTime, Index);
	}

	// How much larger than at the start they can get.
	MaxSizeScale = 1.f;
	if (UseSizeScale && !UseRegularSizeScale)
		for (INT Index = 0; Index < SizeScale.Num(); ++Index)
			MaxSizeScale = Max(SizeScale(Index).RelativeSize, MaxSizeScale);

	AllParticlesDead = (Dead >= MaxActiveParticles || Dead == ActiveParticles) && Rate == 0 && !RespawnDeadParticles;
	return ActiveParticles - Dead;

	unguard;
}
