// The actor that carries emitters of particles.
//
// OpenUT2k4 by GloriousEggroll and contributors (https://github.com/GloriousEggroll/OpenUT2k4, MIT License)
// was used as closest reference implementation.
#include "Engine.h"
#include "NativeBinding.h"

IMPLEMENT_CLASS(AEmitter);
IMPLEMENT_CLASS(UParticleMaterial);

SCRIPT_BODY(AEmitter, Kill)
SCRIPT_BODY(AEmitter, Reset)
SCRIPT_BODY(AEmitter, Die)

void AEmitter::Initialize()
{
	if (Initialized)
		return;
	Initialized = 1;
	ParticleMaterial = ConstructObject<UParticleMaterial>(UParticleMaterial::StaticClass());
	GlobalOffset = GlobalOffsetRange.GetRand();
	TimeTillReset = TimeTillResetRange.GetRand();
	OldLocation = Location;
	BoundingBox.Init();
}

void AEmitter::Spawned()
{
	Super::Spawned();
	if (!GIsEditor)
		DeleteParticleEmitters = 1;
}

void AEmitter::PostScriptDestroyed()
{
	guard(AEmitter::PostScriptDestroyed);
	if (DeleteParticleEmitters)
	{
		for (INT Index = 0; Index < Emitters.Num(); ++Index)
		{
			// Those of a map can belong to others too.
			if (Emitters(Index) && !(Emitters(Index)->bIsInstanced && bNoDelete))
			{
				delete Emitters(Index);
				Emitters(Index) = NULL;
			}
		}
		delete ParticleMaterial;
		ParticleMaterial = NULL;
	}
	Super::PostScriptDestroyed();
	unguard;
}

void AEmitter::Kill()
{
	guard(AEmitter::Kill);
	for (INT Index = 0; Index < Emitters.Num(); ++Index)
	{
		UParticleEmitter* const Emitter = Emitters(Index);
		if (!Emitter)
			continue;

		Emitter->KillPending = 1;
		Emitter->AutomaticInitialSpawning = 0;
		Emitter->RespawnDeadParticles = 0;
		Emitter->InitialParticlesPerSecond = 0;
		Emitter->ParticlesPerSecond = 0;
		Emitter->AutoReset = 0;
		Emitter->AutoDestroy = 0;
		Emitter->Disabled = Emitter->DisableWhenKillPending;
		if (Emitter->FadeWhenKillPending && Emitter->FadeOut)
			for (INT Slot = 0; Slot < Emitter->Particles.Num(); ++Slot)
				if (FParticle* Particle = Emitter->GetParticle(Slot))
					Particle->Time = Emitter->FadeOutStartTime;
	}
	AutoDestroy = 1;
	AutoReset = 0;
	unguard;
}

void AEmitter::Reset()
{
	guard(AEmitter::Reset);
	for (INT Index = 0; Index < Emitters.Num(); ++Index)
		if (Emitters(Index))
			Emitters(Index)->Reset();
	unguard;
}

void AEmitter::Die()
{
	guard(AEmitter::Die);
	for (INT Index = 0; Index < Emitters.Num(); ++Index)
		if (Emitters(Index))
			Emitters(Index)->Die();
	unguard;
}

// Gives the material of the particles the projectors that reach the actor.
INT AEmitter::CheckForProjectors()
{
	guard(AEmitter::CheckForProjectors);

	const INT MaxUsed = 4;
	INT Count = 0;
	if (FCollisionHashBase* Hash = Level->XLevel->Hash)
	{
		FMemMark Mark(GMem);
		for (FCheckResult* Hit = Hash->ActorPointCheck(GMem, Location, BoundingBox.GetExtent(), TRACE_Projectors, 0); Hit && Count < MaxUsed; Hit = Hit->GetNext())
		{
			AProjector* const Projector = Cast<AProjector>(Hit->Actor);
			if (Projector && Projector->bProjectParticles && (Projector->ProjectTag == NAME_None || Projector->ProjectTag == Tag))
				Projector->UpdateParticleMaterial(ParticleMaterial, Count++);
		}
		Mark.Pop();
	}
	return ParticleMaterial->NumProjectors = Count;

	unguard;
}

// 0 if there is nothing left of it.
UBOOL AEmitter::TickEmitter(UParticleEmitter& Emitter, FLOAT DeltaTime)
{
	Emitter.Owner = this;
	Emitter.RealDisableFogging = DisableFogging || Emitter.DisableFogging;
	if (Emitter.InitialDelay)
	{
		Emitter.InitialDelay = Max(Emitter.InitialDelay - DeltaTime, 0.f);
		if (Emitter.InitialDelay)
			return 1;
	}
	Emitter.GlobalOffset = GlobalOffset;
	Emitter.UpdateRelativeRot(0);

	// As if it had been there for a while.
	if (!Emitter.WarmedUp && Emitter.WarmupTicksPerSecond && Emitter.RelativeWarmupTime)
	{
		const INT Ticks = appTrunc(Emitter.WarmupTicksPerSecond * (Emitter.LifetimeRange.GetCenter() * Emitter.RelativeWarmupTime));
		for (INT Tick = 0; Tick < Ticks; ++Tick)
			Emitter.UpdateParticles(1.f / Emitter.WarmupTicksPerSecond);
		Emitter.WarmedUp = 1;
	}

	const UBOOL Alive = !Emitter.AllParticlesDead;
	if (Alive)
	{
		// It rests when nobody has seen it for some time, unless it has to come to its end.
		Emitter.InactiveTime = Emitter.Inactive ? Emitter.InactiveTime + DeltaTime : 0.f;
		if (AutoDestroy || !Emitter.SecondsBeforeInactive || Emitter.InactiveTime <= Emitter.SecondsBeforeInactive)
		{
			Emitter.SetDynamicAtten(Level->DynamicParticleAtten);
			Emitter.UpdateParticles(DeltaTime);
		}
		Emitter.Inactive = 1;		// Until it is drawn.
		OldLocation = Location;
	}
	else if (Emitter.AutoReset && !AutoReset)
	{
		if (Emitter.TimeTillReset - DeltaTime > 0)
			Emitter.TimeTillReset -= DeltaTime;
		else
			Emitter.Reset();
	}
	else if (Emitter.AutoDestroy && !AutoDestroy)
		Emitter.Disabled = 1;

	if (Emitter.CoordinateSystem == PTCS_Relative)
		BoundingBox += Emitter.BoundingBox.TransformBy(
			FRotationMatrix(Emitter.bUseRotationOverride ? Emitter.RotationOverride : Rotation) * FTranslationMatrix(Location));
	else
		BoundingBox += Emitter.BoundingBox;
	return Alive;
}

UBOOL AEmitter::Tick(FLOAT DeltaTime, ELevelTick TickType)
{
	guard(AEmitter::Tick);
	FUNC_CLOCK(PartTick, GStats.DWORDStats(GEngineStats.STATS_Game_ParticleTickCycles));

	if (!Super::Tick(DeltaTime, TickType))
		return 0;
	Initialize();
	if (bDeleteMe || bHidden || (TickType == LEVELTICK_ViewportsOnly && !GIsEditor))
		return 1;

	BoundingBox.Init();
	UseParticleProjectors = 0;
	UBOOL AllDead = 1;
	for (INT Index = 0; Index < Emitters.Num(); ++Index)
	{
		UParticleEmitter* const Emitter = Emitters(Index);
		if (!Emitter || Emitter->Disabled || Emitter->DetailLevel > Level->DetailMode)
			continue;
		if (Emitter->AcceptsProjectors)
			UseParticleProjectors = 1;
		if (!Emitter->Initialized)
			Emitter->AttenMaxParticles(Level->SpawnParticleAtten);
		if (TickEmitter(*Emitter, DeltaTime))
			AllDead = 0;
	}
	if (!Emitters.Num())
		AutoDestroy = 1;

	if (AllDead && AutoDestroy && !bNoDelete && !GIsEditor)
	{
		GetLevel()->DestroyActor(this);
		return 1;
	}
	if (AllDead && AutoReset && !AutoDestroy)
	{
		if (TimeTillReset - DeltaTime > 0)
			TimeTillReset -= DeltaTime;
		else
		{
			GlobalOffset = GlobalOffsetRange.GetRand();
			TimeTillReset = TimeTillResetRange.GetRand();
			Reset();
		}
	}

	ClearRenderData();		// The renderer has to see the new box.
	return 1;

	unguard;
}

UBOOL AEmitter::IsVisible(const UParticleEmitter& Emitter, FLevelSceneNode* SceneNode, FRenderInterface* RI) const
{
	if (!Emitter.Texture || Emitter.Disabled || Emitter.DetailLevel > Level->DetailMode || !(SceneNode->Viewport->Actor->ShowFlags & SHOW_Particles))
		return 0;

	// Those that change the finished picture are drawn on their own, and only some of them into its colour.
	const UBOOL Finishing = SceneNode->FilterMode == FSceneNode::Filter_PostProcess;
	if (Finishing != (Emitter.HasPostProcessMaterial != POSTPROCESS_NONE))
		return 0;
	return !Finishing || RI->GetPostProcessStage() != FRenderInterface::PP_STAGE_RENDER_COLOR || Emitter.HasPostProcessMaterial == POSTPROCESS_BLEND;
}

void AEmitter::Render(FDynamicActor* DynActor, FLevelSceneNode* SceneNode, TList<FDynamicLight*>* Lights, FRenderInterface* RI)
{
	guard(AEmitter::Render);

	if (!Initialized)
	{
		Initialize();
		return;
	}
	if (bDeleteMe)
		return;
	FUNC_CLOCK(PartRen, GStats.DWORDStats(GEngineStats.STATS_Particle_RenderCycles));

	if (UseParticleProjectors)
		CheckForProjectors();
	RI->SetAmbientLight(FColor(0, 0, 0, 0));

	for (INT Index = 0; Index < Emitters.Num(); ++Index)
	{
		UParticleEmitter* const Emitter = Emitters(Index);
		if (!Emitter || !IsVisible(*Emitter, SceneNode, RI))
			continue;
		Emitter->Owner = this;
		RI->PushState();
		GStats.DWORDStats(GEngineStats.STATS_Particle_Particles) += Emitter->RenderParticles(DynActor, SceneNode, Lights, RI);
		RI->PopState();
	}

	if (SceneNode->Viewport->bShowBounds)
	{
		FLineBatcher Lines(RI);
		RI->SetTransform(TT_LocalToWorld, FMatrix::Identity);
		Lines.DrawBox(BoundingBox, FColor(255, 255, 0));
	}

	unguard;
}
