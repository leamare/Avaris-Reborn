// Particles that leave a line behind.
//
// OpenUT2k4 by GloriousEggroll and contributors (https://github.com/GloriousEggroll/OpenUT2k4, MIT License)
// was used as closest reference implementation.
#include "Engine.h"
#include "ParticleDrawing.h"

IMPLEMENT_CLASS(USparkEmitter);

void USparkEmitter::PostEditChange()
{
	Super::PostEditChange();
	CleanUp();
	Initialize(MaxParticles);
}

void USparkEmitter::Initialize(INT InMaxParticles)
{
	guard(USparkEmitter::Initialize);
	Super::Initialize(InMaxParticles);

	NumSegments = (INT)Max(2.f, LineSegmentsRange.GetMax());
	VerticesPerParticle = 2 * NumSegments;
	IndicesPerParticle = 2 * NumSegments;
	PrimitivesPerParticle = NumSegments;
	SparkData.Empty(InMaxParticles);
	SparkData.AddZeroed(InMaxParticles);

	unguard;
}

void USparkEmitter::CleanUp()
{
	guard(USparkEmitter::CleanUp);
	Super::CleanUp();
	SparkData.Empty();
	unguard;
}

void USparkEmitter::SpawnParticle(INT Index, FLOAT SpawnTime, INT Flags, INT SpawnFlags, const FVector& LocalLocationOffset)
{
	guard(USparkEmitter::SpawnParticle);
	Super::SpawnParticle(Index, SpawnTime, Flags, SpawnFlags, LocalLocationOffset);
	if (const FParticle* Particle = GetParticle(Index))
	{
		FParticleSparkData& Spark = SparkData(Index);
		Spark.TimeBeforeVisible = TimeBeforeVisibleRange.GetRand();
		Spark.TimeBetweenSegments = TimeBetweenSegmentsRange.GetRand();
		Spark.StartLocation = Particle->Location;
		Spark.StartVelocity = Particle->Velocity;
	}
	unguard;
}

INT USparkEmitter::UpdateParticles(FLOAT DeltaTime)
{
	guard(USparkEmitter::UpdateParticles);
	if (IsUpToDate())
		return 0;
	const INT Alive = Super::UpdateParticles(DeltaTime);
	BoundingBox = BoundingBox.ExpandBy(MaxSizeScale);
	return Alive;
	unguard;
}

void USparkEmitter::FillVertices(FParticleStripVertex* Vertex)
{
	for (INT Index = 0; Index < ActiveParticles; ++Index)
	{
		const FParticle* const Particle = GetActiveParticle(Index);
		if (!Particle)
			continue;

		// The way of the particle again, back from where it is now to where it began.
		const FParticleSparkData& Spark = SparkData(Index);
		auto PlaceBefore = [&](INT Segments)
		{
			const FLOAT Time = Max(0.f, Particle->Time - Segments * Spark.TimeBetweenSegments);
			return Spark.StartLocation + Spark.StartVelocity * Time + Acceleration * Time * Time;
		};
		FVector Place = PlaceBefore(0);
		for (INT Segment = 0; Segment < NumSegments; ++Segment)
		{
			const FVector Before = PlaceBefore(Segment + 1);
			const FLOAT V = Segment * (1.f / NumSegments);
			(Vertex++)->Set(Place, Particle->Color, 0.f, V);
			(Vertex++)->Set(Before, Particle->Color, 1.f, V);
			Place = Before;
		}
	}
}

INT USparkEmitter::RenderParticles(FDynamicActor* DynActor, FLevelSceneNode* SceneNode, TList<FDynamicLight*>* Lights, FRenderInterface* RI)
{
	guard(USparkEmitter::RenderParticles);

	Super::RenderParticles(DynActor, SceneNode, Lights, RI);
	const INT Count = Texture ? Particles::CountActive(*this) : 0;
	if (!Count)
		return 0;

	RI->SetTransform(TT_LocalToWorld, Particles::GetLocalToWorld(*this, Owner->Rotation));
	RI->EnableLighting(0, 1);
	Particles::SetMaterial(*this, { Texture }, SceneNode, RI);

	auto Vertices = Particles::VertexSource<FParticleStripVertex>(Count * VerticesPerParticle, [&](FParticleStripVertex* Target) { FillVertices(Target); });
	const INT FirstVertex = RI->SetDynamicStream(0, &Vertices);
	RI->SetIndexBuffer(NULL, 0);
	RI->DrawPrimitive(PT_LineList, FirstVertex, Count * PrimitivesPerParticle);
	return Count;

	unguard;
}
