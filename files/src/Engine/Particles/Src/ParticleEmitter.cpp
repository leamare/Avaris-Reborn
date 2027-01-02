// An emitter of particles: its beginning and end, what the scripts and the editor do with it, and new particles.
//
// OpenUT2k4 by GloriousEggroll and contributors (https://github.com/GloriousEggroll/OpenUT2k4, MIT License)
// and SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) were used as closest reference implementations.
#include "Engine.h"
#include "NativeBinding.h"

IMPLEMENT_CLASS(UParticleEmitter);
IMPLEMENT_POOL(FParticle)

namespace
{

const FLOAT FullTurn = 0xFFFF;

// Another emitter of the same actor.
UParticleEmitter* FindSibling(const AEmitter* Owner, INT Index)
{
	return Index >= 0 && Index < Owner->Emitters.Num() ? Owner->Emitters(Index) : NULL;
}

FParticle* FindOther(const AEmitter* Owner, INT Emitter, INT Number)
{
	const UParticleEmitter* Other = FindSibling(Owner, Emitter);
	return Other && Other->ActiveParticles > 0 ? Other->GetParticle(Number % Other->ActiveParticles) : NULL;
}

// Which way round it turns. Chance is that of the other way.
FLOAT ChooseTurn(FLOAT Chance)
{
	return !(Chance < 0.01f) && (Chance > 0.99f || Chance > appFrand()) ? -1.f : 1.f;
}

FVector SpherePoint(const FVector& Polar)		// Angles in X and Y, radius in Z.
{
	const FLOAT Around = Polar.X * PI / 32768.f, Down = Polar.Y * PI / 32768.f;
	return FVector(
		Polar.Z * GMath.CosFloat(Around) * GMath.SinFloat(Down),
		Polar.Z * GMath.SinFloat(Around) * GMath.SinFloat(Down),
		Polar.Z * GMath.CosFloat(Down));
}

}

// The scripts.

void UParticleEmitter::SpawnLater(INT Amount, Script::Optional<UBOOL> ReviveDeadParticles)
{
	if (Amount > 0 && ReviveDeadParticles.Or(0))
		AllParticlesDead = 0;
	DeferredParticles += Amount;
}

void UParticleEmitter::execSpawnParticle(FFrame& Stack, RESULT_DECL)
{
	guard(UParticleEmitter::execSpawnParticle);
	Script::Detail::Invoke(this, &UParticleEmitter::SpawnLater, Stack, Result);
	unguardexec;
}

void UParticleEmitter::Trigger()
{
	if (TriggerDisabled)
		Disabled = !Disabled;
	if (ResetOnTrigger)
		Reset();

	CurrentSpawnOnTrigger += appTrunc(SpawnOnTriggerRange.GetRand());
	if (CurrentSpawnOnTrigger)
	{
		AllParticlesDead = 0;
		Inactive = 0;
	}
}
SCRIPT_BODY(UParticleEmitter, Trigger)
SCRIPT_BODY(UParticleEmitter, Reset)
SCRIPT_BODY(UParticleEmitter, Die)

// Beginning and end.

void UParticleEmitter::PostLoad()
{
	guard(UParticleEmitter::PostLoad);
	Super::PostLoad();

	// Materials that distort what is behind them need alpha.
	if (DrawStyle == PTDS_Translucent && Texture && Texture->IsA(UPSDistortionBaseMaterial::StaticClass()))
		DrawStyle = PTDS_AlphaBlend;
	Initialize(MaxParticles);

	unguard;
}

void UParticleEmitter::Destroy()
{
	guard(UParticleEmitter::Destroy);
	CleanUp();
	Super::Destroy();
	unguard;
}

void UParticleEmitter::PostEditChange()
{
	guard(UParticleEmitter::PostEditChange);
	if (ResetAfterChange || Particles.Num() != MaxParticles)
	{
		CleanUp();
		Initialize(MaxParticles);
	}
	if (UseCollisionPlanes)
		for (INT Index = 0; Index < CollisionPlanes.Num(); ++Index)
			CollisionPlanes(Index).Normalize();
	unguard;
}

void UParticleEmitter::Serialize(FArchive& Ar)
{
	guard(UParticleEmitter::Serialize);

	if (GIsEditor && Ar.IsSaving() && !Ar.IsTrans())
	{
		// It belongs to the level, so that several actors can use it.
		AEmitter* const Actor = Cast<AEmitter>(GetOuter());
		if (Actor && Actor->GetLevel())
			Rename(NULL, Actor->GetLevel());

		const ULevel* const Level = Cast<ULevel>(GetOuter());
		INT Users = 0;
		for (INT Index = 0; Level && !bIsInstanced && Index < Level->Actors.Num(); ++Index)
			if (const AEmitter* User = Cast<AEmitter>(Level->Actors(Index)))
				for (INT Slot = 0; Slot < User->Emitters.Num(); ++Slot)
					Users += User->Emitters(Slot) == this;
		if (Users > 1)
		{
			warnf(NAME_Warning, TEXT("%s is used by %i emitters, bIsInstanced is set to true"), GetFullName(), Users);
			bIsInstanced = 1;
		}
	}

	if (Ar.IsTrans() && (Ar.IsLoading() || Ar.IsSaving()))
	{
		// Undo brings back what was set, but not the particles of that moment. They may be gone.
		TArray<INT> Kept;
		if (Ar.IsLoading())
			CleanUp();
		else
			ExchangeArray(Particles, Kept);
		Super::Serialize(Ar);
		if (Ar.IsLoading())
			CleanUp();
		else
			ExchangeArray(Particles, Kept);
		return;
	}

	Super::Serialize(Ar);
	if (!Ar.IsLoading() && !Ar.IsSaving())
	{
		Ar << Particles;
		for (INT Index = 0; Index < Particles.Num(); ++Index)
			if (FParticle* Particle = GetParticle(Index))
				Ar << *Particle;
	}

	unguard;
}

void UParticleEmitter::Initialize(INT InMaxParticles)
{
	guard(UParticleEmitter::Initialize);

	Particles.Empty(InMaxParticles);
	Particles.AddZeroed(InMaxParticles);
	Reset();

	RealExtentMultiplier = ExtentMultiplier;
	RealMeshNormal = MeshNormal.SafeNormal();
	MaxActiveParticles = InMaxParticles;
	DynAttenMaxActive = 1.f;
	Initialized = 1;

	// The acceleration turns with the actor from its first own rotation on.
	UpdateRelativeRot(1);
	Accel = Acceleration;

	unguard;
}

void UParticleEmitter::FreeParticle(INT Index)
{
	if (FParticle* Particle = GetParticle(Index))
	{
		TPooledList<FParticle>::ReturnInstance((TPooledList<FParticle>*)Particle);
		appPointerClear(Particles(Index));
		Particles(Index) = 0;
	}
}

void UParticleEmitter::CleanUp()
{
	guard(UParticleEmitter::CleanUp);
	for (INT Index = 0; Index < Particles.Num(); ++Index)
		FreeParticle(Index);
	Particles.Empty();
	ActiveParticles = 0;
	ParticleIndex = 0;
	Initialized = 0;
	unguard;
}

void UParticleEmitter::Reset()
{
	guard(UParticleEmitter::Reset);

	ActiveParticles = 0;
	ParticleIndex = 0;
	OtherIndex = 0;
	AllParticlesDead = 0;
	WarmedUp = 0;
	Owner = NULL;
	InitialDelay = InitialDelayRange.GetRand();
	TimeTillReset = AutoResetTimeRange.GetRand();
	SetDynamicAtten(1.f);
	if (RespawnDeadParticlesOnReset)
		RespawnDeadParticles = 1;

	unguard;
}

void UParticleEmitter::Die()
{
	RespawnDeadParticles = 0;
}

void UParticleEmitter::Scale(FLOAT ScaleFactor)
{
	StartLocationRange *= ScaleFactor;
	StartLocationPolarRange.Z *= ScaleFactor;
	StartSizeRange *= ScaleFactor;
	StartVelocityRange *= ScaleFactor;
	MaxAbsVelocity *= ScaleFactor;
}

void UParticleEmitter::AttenMaxParticles(FLOAT AttenFactor)
{
	guard(UParticleEmitter::AttenMaxParticles);
	InitAttenMax = Max(AttenFactor, 0.f);
	CleanUp();
	Initialize(appCeil(MaxParticles * InitAttenMax));
	unguard;
}

void UParticleEmitter::SetDynamicAtten(FLOAT AttenFactor)
{
	guardSlow(UParticleEmitter::SetDynamicAtten);
	if (AttenFactor < 0.f || AttenFactor > 1.f)
		return;

	// Particles that were already left out when the emitter was set up are not taken away a second time.
	const FLOAT Wanted = AttenFactor >= InitAttenMax ? 1.f : AttenFactor;

	// Follow only clear changes of the frame rate, one slow frame is none.
	if (Wanted == DynAttenMaxActive || (Wanted < 1.f && Abs(Wanted - DynAttenMaxActive) < 0.2f))
		return;

	// Emitters that spawn once keep their number, more room would make them spawn again.
	if (Wanted > DynAttenMaxActive && !RespawnDeadParticles)
		return;

	// Rounded up: an emitter with a single particle, as the flag of a base, keeps it.
	DynAttenMaxActive = Wanted;
	MaxActiveParticles = appCeil(Particles.Num() * DynAttenMaxActive);
	ActiveParticles = Min(MaxActiveParticles, ActiveParticles);
	if (MaxActiveParticles > 0)
		ParticleIndex %= MaxActiveParticles;
	for (INT Index = ActiveParticles; Index < Particles.Num(); ++Index)
		FreeParticle(Index);

	unguardSlow;
}

void UParticleEmitter::UpdateRelativeRot(UBOOL bForce)
{
	const FRotator Rotation = Owner ? Owner->Rotation : FRotator(0, 0, 0);
	const UBOOL Follows = !Owner || UseRotationFrom == PTRS_Actor;
	if (!bForce && (!Follows || LastOwnerRot == Rotation))
		return;

	LastOwnerRot = Rotation;
	switch (UseRotationFrom)
	{
	case PTRS_Actor:
		RelRotCoords = GMath.UnitCoords * RotationOffset * LastOwnerRot;
		break;
	case PTRS_Offset:
		RelRotCoords = GMath.UnitCoords * RotationOffset;
		break;
	case PTRS_Normal:
	{
		FRotator Direction = RotationNormal.Rotation();
		RelRotCoords = GMath.UnitCoords * Direction;
		if (EffectAxis == PTEA_PositiveZ)		// Made along Z and not along -X.
			Direction.Pitch -= 16384;
		RelRotAdjZCoords = GMath.UnitCoords * Direction;
		break;
	}
	}

	Accel = Acceleration;
	if (bTransformAccel && UseRotationFrom != PTRS_None)
		Accel = Accel.TransformVectorBy(RelRotCoords);
}

INT UParticleEmitter::RenderParticles(FDynamicActor*, FLevelSceneNode*, TList<FDynamicLight*>*, FRenderInterface*)
{
	Inactive = 0;
	return 0;
}

// New particles.

FParticle* UParticleEmitter::SpawnNextParticle(FLOAT SpawnTime, INT Flags, INT SpawnFlags, const FVector& LocalLocationOffset)
{
	if (MaxActiveParticles <= 0)
		return NULL;

	const INT Index = ParticleIndex;
	SpawnParticle(Index, SpawnTime, Flags, SpawnFlags, LocalLocationOffset);
	ActiveParticles = Max(ActiveParticles, Index + 1);
	ParticleIndex = (Index + 1) % MaxActiveParticles;
	return GetParticle(Index);
}

// On a vertex of a mesh. 0 if the vertex looks in the wrong direction.
UBOOL UParticleEmitter::PlaceOnMesh(FParticle& Particle)
{
	// The last vertex is never chosen.
	const INT Choices = MeshSpawningStaticMesh->VertexStream.Vertices.Num() - 1;
	if (Choices <= 0)
		return 1;
	const INT Choice = MeshSpawning == PTMS_Linear ? CurrentMeshSpawningIndex++ : appTrunc(appSRand() * Choices);
	const FStaticMeshVertex& Vertex = MeshSpawningStaticMesh->VertexStream.Vertices(Choice % Choices);

	if (SpawnOnlyInDirectionOfNormal && (Vertex.Normal | RealMeshNormal) < 1.f - 2.f * MeshNormalThresholdRange.GetRand())
		return 0;

	if (UniformMeshScale)
		Particle.Location += Vertex.Position * MeshScaleRange.X.GetRand();
	else
		Particle.Location += Vertex.Position * MeshScaleRange.GetRand();

	if (VelocityFromMesh && UniformVelocityScale)
		Particle.Velocity += Vertex.Normal * VelocityScaleRange.X.GetRand();
	else if (VelocityFromMesh)
		Particle.Velocity += Vertex.Normal * VelocityScaleRange.GetRand();
	return 1;
}

// At a particle of another emitter.
void UParticleEmitter::PlaceByOther(FParticle& Particle)
{
	if (const FParticle* Other = FindOther(Owner, AddLocationFromOtherEmitter, OtherIndex))
	{
		Particle.Location += Other->Location;
		if (Owner->Emitters(AddLocationFromOtherEmitter)->CoordinateSystem != PTCS_Relative)
			Particle.Location -= Owner->Location;
	}
}

void UParticleEmitter::DirectVelocity(FParticle& Particle)
{
	if (UseRotationFrom != PTRS_None)
		Particle.Velocity = Particle.Velocity.TransformVectorBy(RelRotCoords);

	if (GetVelocityDirectionFrom != PTVD_None)
	{
		const FVector Direction = (CoordinateSystem == PTCS_Relative ? Particle.Location : Owner->Location - Particle.Location).SafeNormal();
		if (GetVelocityDirectionFrom == PTVD_StartPositionAndOwner)
			Particle.Velocity = -Particle.Velocity * Direction;
		else if (GetVelocityDirectionFrom == PTVD_OwnerAndStartPosition)
			Particle.Velocity = Particle.Velocity * Direction;
		else if (GetVelocityDirectionFrom == PTVD_AddRadial)
			Particle.Velocity += StartVelocityRadialRange.GetRand() * Direction;
	}

	if (const FParticle* Other = FindOther(Owner, AddVelocityFromOtherEmitter, OtherIndex))
		Particle.Velocity += AddVelocityMultiplierRange.GetRand() * Other->Velocity;
}

void UParticleEmitter::SpawnParticle(INT Index, FLOAT SpawnTime, INT Flags, INT SpawnFlags, const FVector& LocalLocationOffset)
{
	guard(UParticleEmitter::SpawnParticle);

	if (!MaxParticles || !Owner || KillPending || LifetimeRange.Max <= 0)
		return;
	if (!GetParticle(Index))
		Particles(Index) = appPointerIndex(&TPooledList<FParticle>::GetInstance(NULL)->Element);
	FParticle& Particle = *GetParticle(Index);

	Particle.Location = StartLocationOffset;
	Particle.Velocity = StartVelocityRange.GetRand();

	const UBOOL AnyShape = StartLocationShape == PTLS_All;
	if (AnyShape || StartLocationShape == PTLS_Box)
		Particle.Location += StartLocationRange.GetRand();
	if (AnyShape || StartLocationShape == PTLS_Sphere)
		Particle.Location += SphereRadiusRange.GetRand() * VRand();
	if (AnyShape || StartLocationShape == PTLS_Polar)
		Particle.Location += SpherePoint(StartLocationPolarRange.GetRand());

	if (MeshSpawning != PTMS_None && MeshSpawningStaticMesh && !PlaceOnMesh(Particle))
	{
		Particle.Flags &= ~PTF_Active;
		return;
	}
	++OtherIndex;
	PlaceByOther(Particle);

	if (UseRotationFrom == PTRS_Normal)
		Particle.Location = Particle.Location.TransformVectorBy(RelRotAdjZCoords);
	else if (UseRotationFrom != PTRS_None)
		Particle.Location = Particle.Location.TransformVectorBy(RelRotCoords);

	if (UseRevolution)
	{
		Particle.RevolutionCenter = RevolutionCenterOffsetRange.GetRand();
		Particle.RevolutionsPerSecond = RevolutionsPerSecondRange.GetRand();
		if (CoordinateSystem == PTCS_Independent)
			Particle.RevolutionCenter += Owner->Location;
	}

	if (CoordinateSystem == PTCS_Independent && !(SpawnFlags & PSF_NoOwnerLocation))
		Particle.Location += Owner->Location + SpawnTime * Owner->Velocity;
	if (!(SpawnFlags & PSF_NoGlobalOffset))
		Particle.Location += GlobalOffset;
	Particle.Location += LocalLocationOffset;
	Particle.OldLocation = Particle.Location;
	Particle.StartLocation = Particle.Location;

	Particle.ColorMultiplier = ColorMultiplierRange.GetRand();
	Particle.MaxLifetime = LifetimeRange.GetRand();
	Particle.SubdivisionPlayTime = SubdivisionPlayTimeRange.GetRand();
	Particle.Time = SpawnTime + InitialTimeRange.GetRand();
	Particle.HitCount = 0;
	Particle.Flags = PTF_Active | Flags;

	if (UniformSize)
	{
		const FLOAT Size = StartSizeRange.X.GetRand();
		Particle.StartSize = FVector(Size, Size, Size);
	}
	else
		Particle.StartSize = StartSizeRange.GetRand();
	Particle.Size = Particle.StartSize;

	Particle.VelocityMultiplier = FVector(1, 1, 1);
	Particle.RevolutionsMultiplier = FVector(1, 1, 1);
	Particle.Velocity += Accel * SpawnTime;
	DirectVelocity(Particle);
	Particle.Location += SpawnTime * Particle.Velocity;

	Particle.StartSpin = StartSpinRange.GetRand() * FullTurn;
	Particle.SpinsPerSecond = SpinsPerSecondRange.GetRand() * FullTurn;
	Particle.SpinsPerSecond.X *= ChooseTurn(SpinCCWorCW.X);
	Particle.SpinsPerSecond.Y *= ChooseTurn(SpinCCWorCW.Y);
	Particle.SpinsPerSecond.Z *= ChooseTurn(SpinCCWorCW.Z);

	Particle.Subdivision = -1;
	if (UseRandomSubdivision && SubdivisionEnd)
		Particle.Subdivision = appTrunc((SubdivisionEnd - SubdivisionStart) * appFrand() + SubdivisionStart);
	else if (UseRandomSubdivision)
		Particle.Subdivision = appTrunc(appFrand() * TextureUSubdivisions * TextureVSubdivisions);

	// It would have died already: take the one that would have followed. Without an end if all of them begin too old.
	if (Particle.MaxLifetime && Particle.Time > Particle.MaxLifetime && InitialTimeRange.GetMin() < Particle.MaxLifetime)
		SpawnParticle(Index, appFmod(Particle.Time, Particle.MaxLifetime));

	AllParticlesDead = 0;
	unguard;
}

// The first of them come in between the frames. Gives what is left for the next frame.
FLOAT UParticleEmitter::SpawnParticles(FLOAT OldLeftover, FLOAT Rate, FLOAT DeltaTime)
{
	guard(UParticleEmitter::SpawnParticles);

	const FLOAT Due = OldLeftover + DeltaTime * Rate, Interval = 1.f / Rate;
	const FLOAT Oldest = DeltaTime + OldLeftover * Interval - Interval;
	INT Number = Clamp(appTrunc(Due), 0, MaxActiveParticles);
	if (CurrentSpawnOnTrigger)
	{
		Number = Clamp(Number, 0, CurrentSpawnOnTrigger);
		CurrentSpawnOnTrigger -= Number;
	}
	if (bOnlySpawnIfSpace)
		Number = Min(Number, MaxActiveParticles - ActiveParticles);

	const FVector WayBack = Owner->OldLocation - Owner->Location;
	for (INT Index = 0; Index < Number; ++Index)
	{
		FParticle* const Particle = SpawnNextParticle(Oldest - Index * Interval, PTF_InitialSpawn);
		if (Particle && CoordinateSystem == PTCS_Independent)
			Particle->Location += (1.f - (Index + 1) / (FLOAT)Number) * WayBack;
	}
	return Due - appTrunc(Due);

	unguard;
}

// Those that the scripts asked for.
void UParticleEmitter::SpawnWaiting()
{
	INT Number = Clamp(DeferredParticles, 0, MaxActiveParticles);
	if (bOnlySpawnIfSpace)
		Number = Min(Number, MaxActiveParticles - ActiveParticles);
	for (INT Index = 0; Index < Number; ++Index)
		SpawnNextParticle(0);
	DeferredParticles = 0;
}
