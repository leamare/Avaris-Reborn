// The base of everything that has a shape, and what a check against a shape returns.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#pragma once

class UMesh;
class UModel;
class UPolys;
class ULevel;
class UPendingLevel;
class UPrimitive;
class UPlayer;
class UViewport;
class UNetConnection;
class UActorChannel;
class UMaterial;
class FColor;
class AActor;
class ABrush;
class AProjector;
class UTerrainSector;
class APhysicsVolume;
struct FProjectorRenderInfo;

struct FIteratorActorList : public FIteratorList
{
	AActor*	Actor;

	FIteratorActorList() {}
	FIteratorActorList(FIteratorActorList* InNext, AActor* InActor) : FIteratorList(InNext), Actor(InActor) {}
	FIteratorActorList* GetNext()	{ return (FIteratorActorList*)Next; }
};

struct FCheckResult : public FIteratorActorList
{
	FVector		Location;
	FVector		Normal;
	UPrimitive*	Primitive;
	FLOAT		Time;				// 0 at the start of a line, 1 at its end.
	INT			Item;				// Which part of the primitive, INDEX_NONE for none.
	UMaterial*	Material = NULL;

	FCheckResult() {}
	FCheckResult(FLOAT InTime, FCheckResult* InNext = NULL)
		: FIteratorActorList(InNext, NULL), Location(0, 0, 0), Normal(0, 0, 0), Primitive(NULL), Time(InTime), Item(INDEX_NONE) {}

	FCheckResult*& GetNext()		{ return *(FCheckResult**)&Next; }
};

// What moves stops a little before it touches. The time of a hit on a way of this length becomes that of the stop.
inline FLOAT FStopBefore(FLOAT Time, FLOAT Length)
{
	return Clamp(Time - Clamp(0.1f, 0.1f / Length, 4.f / Length), 0.f, 1.f);
}

// Unless a class knows better, an actor has the shape of its cylinder. All checks return 0 for a hit.
class ENGINE_API UPrimitive : public UObject
{
	DECLARE_CLASS(UPrimitive, UObject, 0, Engine)

	FBox	BoundingBox;
	FSphere	BoundingSphere;

	UPrimitive() : BoundingBox(0), BoundingSphere(0) {}
	void Serialize(FArchive& Ar);

	// A box that stands still, and one that moves. A box without a size is a point.
	virtual UBOOL PointCheck(FCheckResult& Result, AActor* Owner, const FVector& Location, const FVector& Extent, DWORD ExtraNodeFlags);
	virtual UBOOL LineCheck(FCheckResult& Result, AActor* Owner, AActor* Source, const FVector& End, const FVector& Start,
		const FVector& Extent, DWORD ExtraNodeFlags, DWORD TraceFlags);
	virtual UBOOL UseCylinderCollision(const AActor* Owner);

	// In the world, and in the space of the actor.
	virtual FBox GetCollisionBoundingBox(const AActor* Owner) const;
	virtual FBox GetRenderBoundingBox(const AActor* Owner);
	virtual FSphere GetRenderBoundingSphere(const AActor* Owner);

	// The box that stands for the actor when it is checked against another one.
	virtual FVector GetEncroachExtent(AActor* Owner);
	virtual FVector GetEncroachCenter(AActor* Owner);

	virtual void Illuminate(AActor* Owner, UBOOL ChangedOnly = 0) {}
};
