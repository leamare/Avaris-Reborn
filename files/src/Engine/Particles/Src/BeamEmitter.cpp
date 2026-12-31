// Particles that are beams: bands through points that noise has moved out of the line.
//
// OpenUT2k4 by GloriousEggroll and contributors (https://github.com/GloriousEggroll/OpenUT2k4, MIT License)
// was used as closest reference implementation.
#include "Engine.h"
#include "ParticleCurve.h"
#include "ParticleDrawing.h"

IMPLEMENT_CLASS(UBeamEmitter);

namespace
{

// Leaves Noise as it was where the curve ends.
void ScaledNoise(const TArray<FParticleBeamScale>& Curve, FLOAT At, FLOAT Repeats, const FRangeVector& Range, FVector& Noise)
{
	FVector From(1, 1, 1), To;
	FLOAT Alpha;
	if (Particles::FindCurveSection(Curve, &FParticleBeamScale::RelativeLength, &FParticleBeamScale::FrequencyScale,
		appFractional(At * (Repeats + 1)), From, To, Alpha))
		Noise = Lerp(From, To, Alpha) * Range.GetRand();
}

FLOAT Widest(const FRangeVector& Range)
{
	return Max3(Range.X.Size(), Range.Y.Size(), Range.Z.Size());
}

INT FewerOf(INT Number, INT Fewest, FLOAT Factor)
{
	return Number > Fewest ? Max(Fewest, appCeil(Number * Factor)) : Number;
}

}

void UBeamEmitter::PostEditChange()
{
	guard(UBeamEmitter::PostEditChange);
	Super::PostEditChange();
	CleanUp();
	Initialize(MaxParticles);
	unguard;
}

void UBeamEmitter::Serialize(FArchive& Ar)
{
	guard(UBeamEmitter::Serialize);
	Super::Serialize(Ar);
	VisitParticleData(Ar, HFPoints, LFPoints, HitActors);
	unguard;
}

void UBeamEmitter::Initialize(INT InMaxParticles)
{
	guard(UBeamEmitter::Initialize);
	Super::Initialize(InMaxParticles);

	SheetsUsed = RotatingSheets ? RotatingSheets : 1;
	VerticesPerParticle = 2 * HighFrequencyPoints * SheetsUsed;
	PrimitivesPerParticle = 2 * (HighFrequencyPoints - 1) * SheetsUsed;
	IndicesPerParticle = 3 * PrimitivesPerParticle;
	HFPoints.Empty(HighFrequencyPoints * InMaxParticles);
	HFPoints.AddZeroed(HighFrequencyPoints * InMaxParticles);
	LFPoints.Empty(LowFrequencyPoints * InMaxParticles);
	LFPoints.AddZeroed(LowFrequencyPoints * InMaxParticles);
	FindEndActors();

	unguard;
}

void UBeamEmitter::CleanUp()
{
	guard(UBeamEmitter::CleanUp);
	HFPoints.Empty();
	LFPoints.Empty();
	Super::CleanUp();
	unguard;
}

void UBeamEmitter::Scale(FLOAT ScaleFactor)
{
	Super::Scale(ScaleFactor);
	for (INT Index = 0; Index < BeamEndPoints.Num(); ++Index)
		BeamEndPoints(Index).Offset *= ScaleFactor;
	BeamDistanceRange *= ScaleFactor;
	LowFrequencyNoiseRange *= ScaleFactor;
	HighFrequencyNoiseRange *= ScaleFactor;
}

void UBeamEmitter::AttenMaxParticles(FLOAT AttenFactor)
{
	guard(UBeamEmitter::AttenMaxParticles);
	RotatingSheets = FewerOf(RotatingSheets, 1, AttenFactor);
	HighFrequencyPoints = FewerOf(HighFrequencyPoints, 3, AttenFactor);
	LowFrequencyPoints = FewerOf(LowFrequencyPoints, 3, AttenFactor);
	Super::AttenMaxParticles(AttenFactor);
	unguard;
}

// The actors at which beams end, by tag or by name.
void UBeamEmitter::FindEndActors()
{
	guard(UBeamEmitter::FindEndActors);
	if (!Owner)
		return;
	const ULevel* const Level = Owner->GetLevel();
	HitActors.Empty(BeamEndPoints.Num());
	HitActors.AddZeroed(BeamEndPoints.Num());
	for (INT Index = 0; Index < BeamEndPoints.Num(); ++Index)
	{
		const FName Wanted = BeamEndPoints(Index).ActorTag;
		for (INT Slot = 0; Slot < Level->Actors.Num() && !HitActors(Index); ++Slot)
		{
			AActor* const Actor = Level->Actors(Slot);
			if (Actor && (Actor->Tag == Wanted || Actor->GetFName() == Wanted))
				HitActors(Index) = Actor;
		}
	}
	unguard;
}

// One of the end points by their weights, -1 if there is none.
INT UBeamEmitter::ChooseEndPoint() const
{
	if (BeamValueSum)
	{
		const FLOAT Choice = appFrand() * BeamValueSum;
		FLOAT Sum = 0;
		for (INT Index = 0; Index < BeamEndPoints.Num(); ++Index)
		{
			const FLOAT Weight = BeamEndPoints(Index).Weight;
			if (Sum < Choice && Choice <= Sum + Weight)
				return Index;
			Sum += Weight;
		}
	}
	return BeamEndPoints.Num() ? 0 : -1;
}

void UBeamEmitter::SpawnParticle(INT Index, FLOAT SpawnTime, INT Flags, INT SpawnFlags, const FVector& LocalLocationOffset)
{
	guard(UBeamEmitter::SpawnParticle);

	Super::SpawnParticle(Index, SpawnTime, Flags, SpawnFlags, LocalLocationOffset);
	FParticle* const Particle = GetParticle(Index);
	if (!Particle)
		return;

	INT Way = DetermineEndPointBy;
	const FParticleBeamEndPoint* Point = NULL;
	INT PointIndex = -1;
	if (Way != PTEP_None && Way != PTEP_Velocity && Way != PTEP_Distance)
	{
		PointIndex = ChooseEndPoint();
		if (PointIndex >= 0)
		{
			Point = &BeamEndPoints(PointIndex);
			Way = Point->DetermineEndPointBy;
		}
	}

	FVector Direction(0, 0, 0), EndPoint(0, 0, 0);
	UBOOL Ends = 1;
	switch (Way)
	{
	case PTEP_Velocity:
		Direction = Particle->MaxLifetime * Particle->Velocity;
		Ends = 0;
		break;
	case PTEP_Distance:
		Particle->Velocity.Normalize();
		Direction = BeamDistanceRange.GetRand() * Particle->Velocity;
		Ends = 0;
		break;
	case PTEP_Offset:
	case PTEP_TraceOffset:
		if (Point)
		{
			Direction = Point->Offset.GetRand();
			EndPoint = Direction + Particle->Location;
			FCheckResult Hit;
			if (Way == PTEP_TraceOffset && !Owner->GetLevel()->SingleLineCheck(Hit, Owner, EndPoint, Particle->Location, TRACE_AllBlocking))
			{
				EndPoint = Hit.Location;
				Direction = EndPoint - Particle->Location;
			}
		}
		break;
	case PTEP_OffsetAsAbsolute:
		if (Point)
		{
			EndPoint = Point->Offset.GetRand();
			Direction = EndPoint - Particle->Location;
		}
		break;
	case PTEP_Actor:
		if (AActor* Target = HitActors.IsValidIndex(PointIndex) ? HitActors(PointIndex) : NULL)
		{
			EndPoint = Target->Location;
			Direction = EndPoint - Particle->Location;
			if (TriggerEndpoint)
				Target->eventTrigger(Owner, NULL);
		}
		break;
	default:
		Ends = 0;
		break;
	}
	Layout(Index, SpawnTime, *Particle, Direction, Ends && !NoiseDeterminesEndPoint ? &EndPoint : NULL);

	unguard;
}

// Places the points of a beam: a few with wide noise, and many between those with noise of their own.
void UBeamEmitter::Layout(INT Index, FLOAT SpawnTime, FParticle& Particle, const FVector& Direction, const FVector* EndPoint)
{
	guard(UBeamEmitter::Layout);
	if (LowFrequencyPoints <= 0 || HighFrequencyPoints <= 0)
		return;

	FVector* const Low = &LFPoints(Index * LowFrequencyPoints);
	const INT LastLow = LowFrequencyPoints - 1;
	const FLOAT LowStep = 1.f / LastLow;
	FVector Noise(0, 0, 0);
	Low[0] = Particle.Location;
	for (INT Number = 1; Number <= LastLow; ++Number)
	{
		if (UseLowFrequencyScale)		// It scales the noise of the many points.
			ScaledNoise(LFScaleFactors, Number * (1.f / LowFrequencyPoints), LFScaleRepeats, HighFrequencyNoiseRange, Noise);
		else
			Noise = LowFrequencyNoiseRange.GetRand();
		Low[Number] = Particle.Location + Direction * Number * LowStep + Noise;
	}
	if (EndPoint)
		Low[LastLow] = *EndPoint;

	FParticleBeamData* const High = &HFPoints(Index * HighFrequencyPoints);
	const FLOAT HighStep = 1.f / (HighFrequencyPoints - 1);
	INT Section = 0;
	FLOAT Way = HighStep;		// Since the last of the few points.
	Noise = FVector(0, 0, 0);
	High[0].Location = Low[0];
	High[0].t = 0;
	for (INT Number = 1; Number < HighFrequencyPoints; ++Number)
	{
		if (UseHighFrequencyScale)
			ScaledNoise(HFScaleFactors, Number * (1.f / HighFrequencyPoints), HFScaleRepeats, HighFrequencyNoiseRange, Noise);
		else
			Noise = HighFrequencyNoiseRange.GetRand();

		High[Number].t = Number * HighStep;
		if (Section < LastLow)
		{
			const FLOAT Alpha = Way * LastLow;
			High[Number].Location = (1 - Alpha) * Low[Section] + Alpha * Low[Section + 1] + Noise;
		}
		else
			High[Number].Location = Low[LastLow];

		if (UseBranching && Number >= BranchHFPointsRange.Min && Number <= BranchHFPointsRange.Max && BranchProbability.GetRand() >= appFrand())
			Branch(Particle, High[Number].Location, SpawnTime);

		Way += HighStep;
		if (Way >= LowStep)
		{
			Way -= LowStep;
			++Section;
		}
	}
	if (EndPoint)
		High[HighFrequencyPoints - 1].Location = *EndPoint;

	unguard;
}

void UBeamEmitter::Branch(const FParticle& Particle, const FVector& Location, FLOAT SpawnTime)
{
	UParticleEmitter* const Other = Owner->Emitters.IsValidIndex(BranchEmitter) ? Owner->Emitters(BranchEmitter) : NULL;
	if (!Other || !Other->Initialized)
		return;
	Other->Owner = Owner;
	for (INT Left = (INT)BranchSpawnAmountRange.GetRand(); Left > 0; --Left)
	{
		FParticle* const New = Other->SpawnNextParticle(SpawnTime, 0, PSF_NoGlobalOffset | PSF_NoOwnerLocation, Location);
		if (New && LinkupLifetime)
		{
			New->Time = Particle.Time;
			New->MaxLifetime = Particle.MaxLifetime;
		}
	}
}

// Beams between actors follow them.
void UBeamEmitter::HoldAtActors()
{
	if (HitActors.Num() != BeamEndPoints.Num())
		FindEndActors();
	for (INT Index = 0; Index < BeamEndPoints.Num() && Particles.Num(); ++Index)
	{
		const FParticleBeamEndPoint& Point = BeamEndPoints(Index);
		if (Point.DetermineEndPointBy != PTEP_Actor && !(Point.DetermineEndPointBy == PTEP_None && DetermineEndPointBy == PTEP_Actor))
			continue;
		if (!HitActors(Index) || (HitActors(Index)->Tag != Point.ActorTag && HitActors(Index)->GetFName() != Point.ActorTag))
			FindEndActors();

		AActor* const Target = HitActors(Index);
		const INT Slot = Index % Particles.Num();
		FParticle* const Particle = GetParticle(Slot);
		if (!Target || !Particle)
			continue;
		Particle->Location = StartLocationOffset + Owner->Location;
		Particle->RevolutionCenter += Owner->Location;
		const FVector EndPoint = Target->Location;
		Layout(Slot, 0, *Particle, EndPoint - Particle->Location, &EndPoint);
		if (TriggerEndpoint)
			Target->eventTrigger(Owner, NULL);
	}
}

INT UBeamEmitter::UpdateParticles(FLOAT DeltaTime)
{
	guard(UBeamEmitter::UpdateParticles);

	if (!Owner)
		return 0;
	BeamValueSum = 0;
	for (INT Index = 0; Index < BeamEndPoints.Num(); ++Index)
		BeamValueSum += BeamEndPoints(Index).Weight;
	HoldAtActors();
	if (BranchEmitter >= 0)
		BranchEmitter = Clamp(BranchEmitter, 0, Owner->Emitters.Num() - 1);

	const INT Alive = Super::UpdateParticles(DeltaTime);
	TimeSinceLastDynamicNoise += DeltaTime;

	BoundingBox.Init();
	for (INT Index = 0; Index < ActiveParticles; ++Index)
	{
		if (GetActiveParticle(Index))
		{
			BoundingBox += HFPoints(Index * HighFrequencyPoints).Location;
			BoundingBox += HFPoints((Index + 1) * HighFrequencyPoints - 1).Location;
		}
	}
	BoundingBox = BoundingBox.ExpandBy(MaxSizeScale * StartSizeRange.X.GetMax() * (Widest(HighFrequencyNoiseRange) + Widest(LowFrequencyNoiseRange)));
	return Alive;

	unguard;
}

void UBeamEmitter::FillVertices(FParticleStripVertex* Vertex, FLevelSceneNode* SceneNode)
{
	FVector Eye = SceneNode->ViewOrigin;
	if (CoordinateSystem == PTCS_Relative)
		Eye = Eye.TransformPointBy(GMath.UnitCoords / (bUseRotationOverride ? RotationOverride : Owner->Rotation) / Owner->Location);

	for (INT Index = 0; Index < ActiveParticles; ++Index)
	{
		const FParticle* const Particle = GetActiveParticle(Index);
		if (!Particle)
			continue;

		// Noise that goes on while the beam is there. After a long frame it is stronger.
		INT NoiseSteps = 1;
		if (const FLOAT Interval = DynamicTimeBetweenNoiseRange.GetRand())
		{
			NoiseSteps = (INT)(TimeSinceLastDynamicNoise / Interval);
			TimeSinceLastDynamicNoise = appFmod(TimeSinceLastDynamicNoise, Interval);
		}

		FParticleBeamData* const Points = &HFPoints(Index * HighFrequencyPoints);
		for (INT Sheet = 0; Sheet < SheetsUsed; ++Sheet)
		{
			FVector Last = HighFrequencyPoints > 1 ? 2 * Points[0].Location - Points[1].Location : Points[0].Location;
			for (INT Number = 0; Number < HighFrequencyPoints; ++Number)
			{
				FParticleBeamData& Point = Points[Number];
				if (NoiseSteps && Number > DynamicHFNoisePointsRange.Min && Number < DynamicHFNoisePointsRange.Max)
					Point.Location += NoiseSteps * DynamicHFNoiseRange.GetRand();

				FVector Along = Point.Location - Last;
				FVector Side = Along ^ (Last - Eye);
				Side.Normalize();
				if (Sheet)
				{
					Along.Normalize();
					Side = Side.RotateAngleAxis(Sheet * (0x8000 / SheetsUsed), Along);
				}
				Side *= Particle->Size.X;
				(Vertex++)->Set(Point.Location + Side, Particle->Color, Point.t * BeamTextureUScale, 0);
				(Vertex++)->Set(Point.Location - Side, Particle->Color, Point.t * BeamTextureUScale, BeamTextureVScale);
				Last = Point.Location;
			}
		}
	}
}

INT UBeamEmitter::RenderParticles(FDynamicActor* DynActor, FLevelSceneNode* SceneNode, TList<FDynamicLight*>* Lights, FRenderInterface* RI)
{
	guard(UBeamEmitter::RenderParticles);

	Super::RenderParticles(DynActor, SceneNode, Lights, RI);
	const INT Count = Texture ? Particles::CountActive(*this) : 0;
	if (!Count || HighFrequencyPoints < 2)
		return 0;

	RI->SetTransform(TT_LocalToWorld, Particles::GetLocalToWorld(*this, bUseRotationOverride ? RotationOverride : Owner->Rotation));
	RI->EnableLighting(0, 1);
	Particles::SetMaterial(*this, { Texture, BlendBetweenSubdivisions && !UseRandomSubdivision }, SceneNode, RI);

	auto Vertices = Particles::VertexSource<FParticleStripVertex>(Count * VerticesPerParticle, [&](FParticleStripVertex* Target) { FillVertices(Target, SceneNode); });
	Particles::TIndexSource Indices(Count * IndicesPerParticle, [&](_WORD* Target)
	{
		for (INT Band = 0; Band < Count * SheetsUsed; ++Band)
			for (INT Number = 0; Number < HighFrequencyPoints - 1; ++Number)
				Target = Particles::AddQuad(Target, 2 * (Band * HighFrequencyPoints + Number));
	});
	const INT FirstVertex = RI->SetDynamicStream(0, &Vertices);
	const INT FirstIndex = RI->SetDynamicIndexBuffer(&Indices, FirstVertex);
	RI->DrawPrimitive(PT_TriangleList, FirstIndex, Count * PrimitivesPerParticle, 0, Count * VerticesPerParticle - 1);
	return Count;

	unguard;
}
