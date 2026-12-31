// Particles that draw a band behind them.
//
// OpenUT2k4 by GloriousEggroll and contributors (https://github.com/GloriousEggroll/OpenUT2k4, MIT License)
// was used as closest reference implementation.
#include "Engine.h"
#include "ParticleDrawing.h"

IMPLEMENT_CLASS(UUCTrailEmitter);

void UUCTrailEmitter::PostEditChange()
{
	Super::PostEditChange();
	MaxPointsPerTrail = Max(3, MaxPointsPerTrail);
	PointLifeTime = Max(0.f, PointLifeTime);
	DistanceThreshold = Max(2.f, DistanceThreshold);
	CleanUp();
	Initialize(MaxParticles);
}

void UUCTrailEmitter::Serialize(FArchive& Ar)
{
	guard(UUCTrailEmitter::Serialize);
	Super::Serialize(Ar);
	VisitParticleData(Ar, TrailData, TrailInfo);
	unguard;
}

void UUCTrailEmitter::Initialize(INT InMaxParticles)
{
	guard(UUCTrailEmitter::Initialize);
	Super::Initialize(InMaxParticles);
	TrailData.Empty(InMaxParticles * MaxPointsPerTrail);
	TrailData.AddZeroed(InMaxParticles * MaxPointsPerTrail);
	TrailInfo.Empty(InMaxParticles);
	TrailInfo.AddZeroed(InMaxParticles);
	unguard;
}

void UUCTrailEmitter::CleanUp()
{
	guard(UUCTrailEmitter::CleanUp);
	Super::CleanUp();
	TrailData.Empty();
	TrailInfo.Empty();
	unguard;
}

void UUCTrailEmitter::AttenMaxParticles(FLOAT AttenFactor)
{
	guard(UUCTrailEmitter::AttenMaxParticles);
	MaxPointsPerTrail = Max(3, appCeil(MaxPointsPerTrail * AttenFactor));
	PointLifeTime = Max(0.f, PointLifeTime * AttenFactor);
	Super::AttenMaxParticles(AttenFactor);
	unguard;
}

void UUCTrailEmitter::FadeColor(FColor& Color, const FColor& From, FLOAT Factor) const
{
	if (Particles::UsesAlpha(DrawStyle))
		Color.A = From.A * Factor;
	else
	{
		Color.R = From.R * Factor;
		Color.G = From.G * Factor;
		Color.B = From.B * Factor;
	}
}

void UUCTrailEmitter::SetPoint(FUCParticleTrailData& Point, const FVector& Location, const FParticle& Particle)
{
	Point.Location = Location;
	Point.Size = Particle.Size.X;
	Point.Time = Owner->Level->TimeSeconds + PointLifeTime;
	Point.Color = Particle.Color;
	if (TrailShadeType == PTTST_RandomStatic)
		FadeColor(Point.Color, Particle.Color, appFrand());
}

void UUCTrailEmitter::SpawnParticle(INT Index, FLOAT SpawnTime, INT Flags, INT SpawnFlags, const FVector& LocalLocationOffset)
{
	guard(UUCTrailEmitter::SpawnParticle);

	Super::SpawnParticle(Index, SpawnTime, Flags, SpawnFlags, LocalLocationOffset);
	const FParticle* const Particle = GetParticle(Index);
	if (!Particle || !Owner)
		return;

	FUCParticleTrailInfo& Trail = TrailInfo(Index);
	Trail.TrailIndex = 1;
	Trail.NumPoints = 2;
	Trail.LastLocation = Particle->Location;
	if (TrailLocation == PTTL_FollowEmitter)
		Trail.LastEmitterLocation = Owner->Location;
	SetPoint(GetPoint(Index, 1), Particle->Location, *Particle);
	SetPoint(GetPoint(Index, 0), Particle->Location, *Particle);

	unguard;
}

void UUCTrailEmitter::UpdateParticle(FLOAT DeltaTime, INT Index)
{
	FParticle& Particle = *GetParticle(Index);
	FUCParticleTrailInfo& Trail = TrailInfo(Index);
	const FLOAT Now = Owner->Level->TimeSeconds;

	if (TrailLocation == PTTL_FollowEmitter)
	{
		Particle.Location += Owner->Location - Trail.LastEmitterLocation;
		Trail.LastEmitterLocation = Owner->Location;
	}

	// It ends together with its trail.
	if (KillPending && Trail.NumPoints == 2)
		Particle.Time = Particle.MaxLifetime + 1.f;
	while (PointLifeTime > 0.f && Trail.NumPoints > 2 && GetPoint(Index, Trail.NumPoints - 1).Time < Now)
		--Trail.NumPoints;

	if (!KillPending)
	{
		// The newest point moves with the particle. When it has gone far enough others stay on the way.
		const FVector Last = Trail.LastLocation;
		const FLOAT Distance = FDist(Particle.Location, Last);
		for (FLOAT Step = DistanceThreshold; Step > 0.f && Distance >= Step; Step += Step)
		{
			Trail.TrailIndex = (Trail.TrailIndex + 1) % MaxPointsPerTrail;
			Trail.NumPoints = Min(Trail.NumPoints + 1, MaxPointsPerTrail);
			Trail.LastLocation = Particle.Location;
			SetPoint(GetPoint(Index, 0), Lerp(Last, Particle.Location, Step / Distance), Particle);
		}
		SetPoint(GetPoint(Index, 0), Particle.Location, Particle);
	}

	if (TrailShadeType > PTTST_RandomStatic && DrawStyle != PTDS_Regular)
	{
		for (INT Age = 0; Age < Trail.NumPoints; ++Age)
		{
			FUCParticleTrailData& Point = GetPoint(Index, Age);
			FLOAT Factor = 1.f;
			if (TrailShadeType == PTTST_RandomDynamic)
				Factor = appFrand();
			else if (TrailShadeType == PTTST_Linear)
				Factor = 1.f - Age / (FLOAT)Trail.NumPoints;
			else if (TrailShadeType == PTTST_PointLife && PointLifeTime > 0.f)
				Factor = (Point.Time - Now) / PointLifeTime;
			FadeColor(Point.Color, Particle.Color, Factor);
		}
	}
}

INT UUCTrailEmitter::UpdateParticles(FLOAT DeltaTime)
{
	guard(UUCTrailEmitter::UpdateParticles);

	if (IsUpToDate())
		return 0;
	const INT Alive = Super::UpdateParticles(DeltaTime);
	for (INT Index = 0; Index < Particles.Num(); ++Index)
		if (GetActiveParticle(Index))
			for (INT Age = 0; Age < TrailInfo(Index).NumPoints; ++Age)
				BoundingBox += GetPoint(Index, Age).Location;
	BoundingBox = BoundingBox.ExpandBy(MaxSizeScale);
	return Alive;

	unguard;
}

void UUCTrailEmitter::FillVertices(FParticleStripVertex* Vertex, FLevelSceneNode* SceneNode)
{
	for (INT Index = 0; Index < ActiveParticles; ++Index)
	{
		if (!GetActiveParticle(Index))
			continue;
		const INT Count = TrailInfo(Index).NumPoints;
		for (INT Sheet = 0; Sheet < (UseCrossedSheets ? 2 : 1); ++Sheet)
		{
			for (INT Age = 0; Age < Count; ++Age)
			{
				const FUCParticleTrailData& Point = GetPoint(Index, Age);
				const FVector& Newer = GetPoint(Index, Max(Age - 1, 0)).Location;
				const FVector& Older = GetPoint(Index, Min(Age + 1, Count - 1)).Location;
				const FVector Along = (Older - Newer).SafeNormal();

				// Level, or twisted towards the eye.
				FVector Side = (FVector(0, 0, 1) ^ Along).SafeNormal();
				INT Angle = 0;
				if (UseCrossedSheets)
					Angle = Sheet ? 16384 : 0;
				else
					Angle = MaxTrailTwistAngle * (Side | (Point.Location - SceneNode->ViewOrigin).SafeNormal());
				if (Angle)
					Side = Side.RotateAngleAxis(Angle, Along).SafeNormal();
				Side *= Point.Size;

				const FLOAT U = Age / (FLOAT)Count;
				(Vertex++)->Set(Point.Location + Side, Point.Color, U, 1.f);
				(Vertex++)->Set(Point.Location - Side, Point.Color, U, 0.f);
			}
		}
	}
}

INT UUCTrailEmitter::RenderParticles(FDynamicActor* DynActor, FLevelSceneNode* SceneNode, TList<FDynamicLight*>* Lights, FRenderInterface* RI)
{
	guard(UUCTrailEmitter::RenderParticles);

	Super::RenderParticles(DynActor, SceneNode, Lights, RI);
	if (!Texture)
		return 0;
	const INT Sheets = UseCrossedSheets ? 2 : 1;
	INT Count = 0, Pairs = 0;
	for (INT Index = 0; Index < ActiveParticles; ++Index)
	{
		if (GetActiveParticle(Index))
		{
			++Count;
			Pairs += Sheets * TrailInfo(Index).NumPoints;
		}
	}
	if (!Count)
		return 0;
	const INT Quads = Pairs - Sheets * Count;

	RI->SetTransform(TT_LocalToWorld, FMatrix::Identity);
	RI->EnableLighting(0, 1);
	Particles::SetMaterial(*this, { Texture }, SceneNode, RI);

	auto Vertices = Particles::VertexSource<FParticleStripVertex>(2 * Pairs, [&](FParticleStripVertex* Target) { FillVertices(Target, SceneNode); });
	Particles::TIndexSource Indices(6 * Quads, [&](_WORD* Target)
	{
		INT First = 0;
		for (INT Index = 0; Index < ActiveParticles; ++Index)
		{
			for (INT Sheet = 0; Sheet < Sheets && GetActiveParticle(Index); ++Sheet, First += 2)
				for (INT Number = 1; Number < TrailInfo(Index).NumPoints; ++Number, First += 2)
					Target = Particles::AddQuad(Target, First);
		}
	});
	const INT FirstVertex = RI->SetDynamicStream(0, &Vertices);
	const INT FirstIndex = RI->SetDynamicIndexBuffer(&Indices, FirstVertex);
	RI->DrawPrimitive(PT_TriangleList, FirstIndex, 2 * Quads, 0, 2 * Pairs - 1);
	return Count;

	unguard;
}
