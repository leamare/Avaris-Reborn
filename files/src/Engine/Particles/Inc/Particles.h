// Particles and the tables of the emitters that make them. The scripts and the packages know these structures.
#pragma once

enum EParticleFlags
{
	PTF_None			= 0,
	PTF_Active			= 1,
	PTF_NoTick			= 2,	// Has come to rest.
	PTF_InitialSpawn	= 4,	// New in this frame, its age is right already.
	PTF_Respawn			= 8,
};

enum EParticleSpawnFlags
{
	PSF_None			= 0,
	PSF_NoGlobalOffset	= 1,
	PSF_NoOwnerLocation	= 2,
};

// What an emitter makes while it runs is never part of a package. Other archives, those that count memory for example,
// want to see it.
template<class... T> FArchive& VisitParticleData(FArchive& Ar, T&... Members)
{
	if (!Ar.IsLoading() && !Ar.IsSaving())
		(Ar << ... << Members);
	return Ar;
}

struct FParticle
{
	FVector	Location;
	FVector	OldLocation;
	FVector	Velocity;
	FVector	StartSize;
	FVector	SpinsPerSecond;			// In units of a rotation, as StartSpin.
	FVector	StartSpin;
	FVector	RevolutionCenter;
	FVector	RevolutionsPerSecond;
	FVector	RevolutionsMultiplier;
	FVector	Size;
	FVector	StartLocation;
	FVector	ColorMultiplier;
	FVector	VelocityMultiplier;
	FColor	Color;
	FLOAT	Time;					// Its age.
	FLOAT	MaxLifetime;
	INT		HitCount;
	INT		Flags;
	INT		Subdivision;			// The part of the texture that it shows, -1 if that follows its age.
	FLOAT	SubdivisionPlayTime;

	friend FArchive& operator<<(FArchive& Ar, FParticle& P)
	{
		return VisitParticleData(Ar, P.Location, P.OldLocation, P.Velocity, P.StartSize, P.SpinsPerSecond, P.StartSpin,
			P.RevolutionCenter, P.RevolutionsPerSecond, P.RevolutionsMultiplier, P.Size, P.StartLocation, P.ColorMultiplier,
			P.VelocityMultiplier, P.Color, P.Time, P.MaxLifetime, P.HitCount, P.Flags, P.Subdivision, P.SubdivisionPlayTime);
	}
};

// Points of curves over the life of a particle, from 0 to 1.
struct FParticleTimeScale
{
	FLOAT	RelativeTime;
	FLOAT	RelativeSize;

	friend FArchive& operator<<(FArchive& Ar, FParticleTimeScale& P)		{ return VisitParticleData(Ar, P.RelativeTime, P.RelativeSize); }
};
struct FParticleRevolutionScale
{
	FLOAT	RelativeTime;
	FVector	RelativeRevolution;

	friend FArchive& operator<<(FArchive& Ar, FParticleRevolutionScale& P)	{ return VisitParticleData(Ar, P.RelativeTime, P.RelativeRevolution); }
};
struct FParticleColorScale
{
	FLOAT	RelativeTime;
	FColor	Color;

	friend FArchive& operator<<(FArchive& Ar, FParticleColorScale& P)		{ return VisitParticleData(Ar, P.RelativeTime, P.Color); }
};
struct FParticleVelocityScale
{
	FLOAT	RelativeTime;
	FVector	RelativeVelocity;

	friend FArchive& operator<<(FArchive& Ar, FParticleVelocityScale& P)	{ return VisitParticleData(Ar, P.RelativeTime, P.RelativeVelocity); }
};

// Beams.
struct FParticleBeamData
{
	FVector	Location;
	FLOAT	t;						// How far along the beam, from 0 to 1.

	friend FArchive& operator<<(FArchive& Ar, FParticleBeamData& P)			{ return VisitParticleData(Ar, P.Location, P.t); }
};
struct FParticleBeamEndPoint
{
	INT				DetermineEndPointBy;
	FName			ActorTag;
	FRangeVector	Offset;
	FLOAT			Weight;

	friend FArchive& operator<<(FArchive& Ar, FParticleBeamEndPoint& P)		{ return VisitParticleData(Ar, P.DetermineEndPointBy, P.ActorTag, P.Offset, P.Weight); }
};
struct FParticleBeamScale			// A point of a curve along the beam.
{
	FVector	FrequencyScale;
	FLOAT	RelativeLength;

	friend FArchive& operator<<(FArchive& Ar, FParticleBeamScale& P)		{ return VisitParticleData(Ar, P.FrequencyScale, P.RelativeLength); }
};

struct FParticleSparkData
{
	FLOAT	TimeBeforeVisible;
	FLOAT	TimeBetweenSegments;
	FVector	StartLocation;
	FVector	StartVelocity;

	friend FArchive& operator<<(FArchive& Ar, FParticleSparkData& P)		{ return VisitParticleData(Ar, P.TimeBeforeVisible, P.TimeBetweenSegments, P.StartLocation, P.StartVelocity); }
};

// Trails: the points of each particle form a ring.
struct FUCParticleTrailData
{
	FVector	Location;
	FColor	Color;
	FLOAT	Size;
	DOUBLE	Time;					// When it vanishes.

	friend FArchive& operator<<(FArchive& Ar, FUCParticleTrailData& P)		{ return VisitParticleData(Ar, P.Location, P.Color, P.Size, P.Time); }
};
struct FUCParticleTrailInfo
{
	INT		TrailIndex;				// The newest point.
	INT		NumPoints;
	FVector	LastLocation;			// Where the last point was left behind.
	FVector	LastEmitterLocation;

	friend FArchive& operator<<(FArchive& Ar, FUCParticleTrailInfo& P)		{ return VisitParticleData(Ar, P.TrailIndex, P.NumPoints, P.LastLocation, P.LastEmitterLocation); }
};

struct FParticleSound
{
	class USound*	Sound;
	FRange			Radius;
	FRange			Pitch;
	INT				Weight;
	FRange			Volume;
	FRange			Probability;

	friend FArchive& operator<<(FArchive& Ar, FParticleSound& P)			{ return VisitParticleData(Ar, P.Radius, P.Pitch, P.Weight, P.Volume, P.Probability); }
};
