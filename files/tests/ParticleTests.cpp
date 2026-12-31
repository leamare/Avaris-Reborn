// Particles without a level: how emitters make, move, color and end them, and the shapes of beams, trails and ribbons.
#include "Engine.h"
#include "FConfigCacheIni.h"
#include "Messages.h"
#include "ParticleCurve.h"
#include "ParticleDrawing.h"
#include "SystemFiles.h"

#include <stdio.h>
#include <vector>

extern "C" { TCHAR GPackage[] = TEXT("ParticleTests"); }

static INT Failures = 0;
static void Expect(bool Condition, const char* What)
{
	if (Condition)
		return;
	++Failures;
	fprintf(stderr, "FAIL: %s\n", What);
}

template<class T> static T* Make(UObject* Outer = UObject::GetTransientPackage())
{
	return (T*)UObject::StaticConstructObject(T::StaticClass(), Outer);
}

static bool Near(FLOAT A, FLOAT B, FLOAT Tolerance = 0.01f)	{ return Abs(A - B) < Tolerance; }
static bool Near(const FVector& A, const FVector& B)		{ return (A - B).Size() < 0.01f; }

static ALevelInfo* Info;

static AEmitter* MakeActor(const FVector& Location)
{
	AEmitter* const Actor = Make<AEmitter>(Info->XLevel);
	Actor->Level = Info;
	Actor->XLevel = Info->XLevel;
	Actor->Region.Zone = Info;
	Actor->Location = Location;
	Actor->DrawScale = 1;
	Actor->DrawScale3D = FVector(1, 1, 1);
	Actor->Initialize();
	return Actor;
}

// Without scripts nothing has its usual values.
template<class T> static T* Add(AEmitter* Actor, INT Count, FLOAT Lifetime)
{
	T* const Emitter = Make<T>(Actor);
	Emitter->CoordinateSystem = PTCS_Independent;
	Emitter->MaxParticles = Count;
	Emitter->LifetimeRange = FRange(Lifetime, Lifetime);
	Emitter->StartSizeRange = FRangeVector(FRange(4, 4), FRange(4, 4), FRange(4, 4));
	Emitter->ColorMultiplierRange = FRangeVector(FRange(1, 1), FRange(1, 1), FRange(1, 1));
	Emitter->Opacity = 1;
	Emitter->DrawStyle = PTDS_Translucent;
	Emitter->FadeOutFactor = Emitter->FadeInFactor = FPlane(1, 1, 1, 1);
	Emitter->AddLocationFromOtherEmitter = Emitter->AddVelocityFromOtherEmitter = Emitter->SpawnFromOtherEmitter = -1;
	Actor->Emitters.AddItem(Emitter);
	return Emitter;
}

static void Update(UParticleEmitter* Emitter, FLOAT Seconds, FLOAT Step = 0.1f)
{
	for (INT Left = appRound(Seconds / Step); Left > 0; --Left)
	{
		Info->TimeSeconds += Step;
		Emitter->UpdateParticles(Step);
	}
}

// As the actor does it with the first tick.
static void Start(UParticleEmitter* Emitter, INT Count)
{
	Emitter->Initialize(Count);
	Emitter->Owner = (AEmitter*)Emitter->GetOuter();
}

static void TestCurves()
{
	TArray<FParticleTimeScale> Curve;
	Curve.AddItem({ 0.5f, 3.f });
	Curve.AddItem({ 0.75f, 7.f });
	auto At = [&](FLOAT Time, FLOAT Repeats)
	{
		FLOAT Result = -1.f;
		Particles::FollowCurve(Curve, &FParticleTimeScale::RelativeTime, &FParticleTimeScale::RelativeSize, Time, Repeats, 1.f, Result);
		return Result;
	};
	Expect(Near(At(0.25f, 0), 2) && Near(At(0.625f, 0), 5), "between the points of a curve");
	Expect(Near(At(0.9f, 0), -1), "beyond the last point of a curve");
	Expect(Near(At(0.625f, 1), 2), "a curve that starts again");
}

static void TestLife()
{
	USpriteEmitter* const Emitter = Add<USpriteEmitter>(MakeActor(FVector(100, 0, 0)), 10, 2);
	Emitter->StartVelocityRange = FRangeVector(FRange(50, 50), FRange(0, 0), FRange(0, 0));
	Emitter->Acceleration = FVector(0, 0, -10);
	Emitter->FadeOut = 1;
	Emitter->FadeOutStartTime = 1;
	Start(Emitter, 10);

	FParticle* const Particle = Emitter->SpawnNextParticle(0.f);
	Expect(Particle && Near(Particle->Location, FVector(100, 0, 0)), "a particle starts at its actor");
	if (!Particle)
		return;
	Update(Emitter, 0.9f);
	Expect(Near(Particle->Location.X, 145, 5.1f) && Near(Particle->Velocity, FVector(50, 0, -9)), "it moves and falls");
	Expect(Particle->Color.R == 255, "bright before it fades");
	Update(Emitter, 0.6f);
	Expect(Particle->Color.R > 100 && Particle->Color.R < 155 && Particle->Color.A == 255, "half faded, by its colour alone");
	Update(Emitter, 0.7f);
	Expect(!Emitter->GetActiveParticle(0) && Emitter->AllParticlesDead, "the end of its life");

	Emitter->DrawStyle = PTDS_AlphaBlend;
	Start(Emitter, 10);
	FParticle* const Second = Emitter->SpawnNextParticle(0.f);
	Update(Emitter, 1.5f);
	Expect(Second && Second->Color.R == 255 && Second->Color.A > 100 && Second->Color.A < 155, "half faded, by its opacity alone");
	Emitter->CleanUp();
}

static void TestRates()
{
	USpriteEmitter* const Emitter = Add<USpriteEmitter>(MakeActor(FVector(0, 0, 0)), 20, 1);
	Emitter->AutomaticInitialSpawning = 1;
	Emitter->RespawnDeadParticles = 1;
	Start(Emitter, 20);
	Update(Emitter, 0.5f);
	Expect(Emitter->ActiveParticles >= 9 && Emitter->ActiveParticles <= 11, "all of them come within one life");
	Update(Emitter, 3.f);
	Expect(Particles::CountActive(*Emitter) >= 18, "others take the places of the dead");
	Emitter->CleanUp();

	Emitter->AttenMaxParticles(0.5f);
	Expect(Emitter->Particles.Num() == 10, "fewer particles for a slow machine");
	Emitter->CleanUp();
}

static void TestSphere()
{
	USpriteEmitter* const Emitter = Add<USpriteEmitter>(MakeActor(FVector(0, 0, 0)), 400, 9);
	Emitter->StartLocationShape = PTLS_Sphere;
	Emitter->SphereRadiusRange = FRange(10, 20);
	Start(Emitter, 400);
	FVector Sum(0, 0, 0);
	bool Inside = true;
	for (INT Index = 0; Index < 400; ++Index)
	{
		const FParticle* const Particle = Emitter->SpawnNextParticle(0.f);
		const FLOAT Radius = Particle->Location.Size();
		Inside = Inside && Radius > 9.99f && Radius < 20.01f;
		Sum += Particle->Location;
	}
	Expect(Inside, "within the shell of a sphere");
	Expect((Sum / 400).Size() < 3, "on all sides of a sphere");
	Emitter->CleanUp();
}

static void TestBeam()
{
	UBeamEmitter* const Emitter = Add<UBeamEmitter>(MakeActor(FVector(0, 0, 0)), 2, 9);
	Emitter->LowFrequencyPoints = 3;
	Emitter->HighFrequencyPoints = 9;
	Emitter->DetermineEndPointBy = PTEP_Offset;
	Emitter->BranchEmitter = -1;
	FParticleBeamEndPoint End;
	End.DetermineEndPointBy = PTEP_Offset;
	End.ActorTag = NAME_None;
	End.Offset = FRangeVector(FRange(80, 80), FRange(0, 0), FRange(0, 0));
	End.Weight = 1;
	Emitter->BeamEndPoints.AddItem(End);
	Emitter->LowFrequencyNoiseRange = FRangeVector(FRange(0, 0), FRange(0, 0), FRange(30, 30));
	Start(Emitter, 2);
	Emitter->SpawnNextParticle(0.f);

	Expect(Near(Emitter->HFPoints(0).Location, FVector(0, 0, 0)) && Near(Emitter->HFPoints(8).Location, FVector(80, 0, 0)), "the ends of a beam");
	Expect(Near(Emitter->HFPoints(4).Location, FVector(40, 0, 30)) && Near(Emitter->HFPoints(2).Location, FVector(20, 0, 15)), "a beam goes through its points");
	Expect(Near(Emitter->HFPoints(6).t, 0.75f), "how far a point is along a beam");
	Emitter->CleanUp();
}

static void TestTrail()
{
	AEmitter* const Actor = MakeActor(FVector(0, 0, 0));
	UUCTrailEmitter* const Emitter = Add<UUCTrailEmitter>(Actor, 1, 99);
	Emitter->MaxPointsPerTrail = 5;
	Emitter->DistanceThreshold = 10;
	Emitter->PointLifeTime = 0.9f;
	Emitter->StartVelocityRange = FRangeVector(FRange(150, 150), FRange(0, 0), FRange(0, 0));
	Start(Emitter, 1);
	const FParticle* const Particle = Emitter->SpawnNextParticle(0.f);
	Update(Emitter, 2.f);
	Expect(Emitter->TrailInfo(0).NumPoints == 5, "a trail has only so many points");
	Expect(Near(Emitter->TrailData(Emitter->TrailInfo(0).TrailIndex).Location, Particle->Location), "a trail begins at its particle");
	Emitter->KillPending = 1;
	Update(Emitter, 1.5f);
	Expect(!Emitter->GetActiveParticle(0), "a trail that is over takes its particle with it");
	Emitter->CleanUp();
}

static void TestRibbon()
{
	AEmitter* const Actor = MakeActor(FVector(0, 0, 0));
	Actor->Base = MakeActor(FVector(0, 0, 0));
	UUCRibbonEmitter* const Emitter = Add<UUCRibbonEmitter>(Actor, 1, 99);
	Emitter->SampleRate = 20;
	Emitter->DecayRate = 20;
	Emitter->NumPoints = 6;
	Emitter->RibbonWidth = 10;
	Emitter->PointOriginOffset = 0.5f;
	Emitter->GetPointAxisFrom = PAXIS_AxisNormal;
	Emitter->AxisNormal = FVector(0, 0, 2);
	Emitter->bSamplePoints = Emitter->bDecayPoints = 1;
	Emitter->NumSheets = 2;
	Emitter->RibbonTextureUScale = Emitter->RibbonTextureVScale = 1;
	Start(Emitter, 1);
	Emitter->SpawnNextParticle(0.f);
	for (INT Step = 0; Step < 10; ++Step)
	{
		Actor->Location.X += 5;
		Update(Emitter, 0.1f);
	}
	Expect(Emitter->RibbonPoints.Num() == 6, "a ribbon has only so many points");
	Expect(Near(Emitter->RibbonPoints(0).Location, Actor->Location), "a ribbon begins at its actor");

	std::vector<FParticleStripVertex> Edges(12);
	Emitter->FillVertices(Edges.data(), 0);
	Expect(Near(Edges[0].Position, Actor->Location + FVector(0, 0, 5)) && Near(Edges[1].Position, Actor->Location - FVector(0, 0, 5)), "the edges of a ribbon");
	Expect(Edges[0].U == 0 && Edges[10].U == 1 && Edges[3].V == 1, "the picture on a ribbon");
	Emitter->FillVertices(Edges.data(), 1);
	Expect(Near(Abs(Edges[4].Position.Y), 5) && Near(Edges[4].Position.Z, 0), "its second sheet stands across");

	Emitter->KillPending = 1;
	Actor->Base = NULL;
	Emitter->CleanUp();
	Expect(!Emitter->RibbonPoints.Num(), "nothing is left of a ribbon");
}

int main()
{
	static FSystemFileManager Files;
	static FConsoleErrors Errors;
	static FConsoleMessages Messages;
	GIsStarted = 1;
	appInit(TEXT("Avaris"), TEXT("Test -NOHOMEDIR"), GNull, &Errors, &Messages, &Files, FConfigCacheIni::Factory, 0);
	GIsScriptable = 0;
	GEngineStats.Init();
	Info = Make<ALevelInfo>();
	Info->Level = Info;
	Info->XLevel = (ULevel*)UObject::StaticConstructObject(ULevel::StaticClass());
	Info->TimeSeconds = 1;

	TestCurves();
	TestLife();
	TestRates();
	TestSphere();
	TestBeam();
	TestTrail();
	TestRibbon();

	printf("%s\n", Failures ? "FAILED" : "PASS");
	fflush(NULL);
	_exit(Failures != 0);
}
