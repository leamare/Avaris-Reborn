// The loops of scripts over actors.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"
#include "NativeBinding.h"

namespace
{

// The actors of a list from Index on. The script may change the list while it runs.
template<class F> void LoopOverList(FFrame& Stack, const TArray<AActor*>& List, INT Index, UClass* Class, AActor*& Found, F&& Fits)
{
	Script::Loop(Stack, [&]() -> bool
	{
		Found = NULL;
		while (!Found && Index < List.Num())
		{
			AActor* const Actor = List(Index++);
			if (Actor && (!Class || Actor->IsA(Class)) && Fits(Actor))
				Found = Actor;
		}
		return Found != NULL;
	});
}

// The results of a check. They lie in GMem until the loop is over.
template<class F> void LoopOverHits(FFrame& Stack, FCheckResult* Hit, UClass* Class, AActor*& Found, F&& Fits)
{
	Script::Loop(Stack, [&]() -> bool
	{
		for (Found = NULL; Hit && !Found; Hit = Hit->GetNext())
			if (Hit->Actor && (!Class || Hit->Actor->IsA(Class)) && Fits(*Hit))
				Found = Hit->Actor;
		return Found != NULL;
	});
}

bool AnyActor(AActor*)
{
	return true;
}

// Whether nothing but the actor itself is between a place and the actor.
bool IsVisibleFrom(AActor* Actor, const FVector& Place, AActor* Source, DWORD TraceFlags)
{
	FCheckResult Hit(1.f);
	Source->XLevel->SingleLineCheck(Hit, Source, Actor->Location, Place, TraceFlags);
	return !Hit.Actor || Hit.Actor == Actor;
}

} // namespace

namespace Natives
{

static void AllActors(AActor* Self, UClass* Class, AActor*& Found, FName Tag, FFrame& Stack)
{
	LoopOverList(Stack, Self->XLevel->Actors, 0, Class, Found, [&](AActor* Actor) { return Tag == NAME_None || Actor->Tag == Tag; });
}

static void DynamicActors(AActor* Self, UClass* Class, AActor*& Found, FName Tag, FFrame& Stack)
{
	LoopOverList(Stack, Self->XLevel->Actors, Self->XLevel->iFirstDynamicActor, Class, Found, [&](AActor* Actor) { return Tag == NAME_None || Actor->Tag == Tag; });
}

static void ChildActors(AActor* Self, UClass* Class, AActor*& Found, FFrame& Stack)
{
	LoopOverList(Stack, Self->XLevel->Actors, 0, Class, Found, [&](AActor* Actor) { return Actor->IsOwnedBy(Self); });
}

static void BasedActors(AActor* Self, UClass* Class, AActor*& Found, FFrame& Stack)
{
	LoopOverList(Stack, Self->XLevel->Actors, 0, Class, Found, [&](AActor* Actor) { return Actor->Base == Self; });
}

static void TouchingActors(AActor* Self, UClass* Class, AActor*& Found, FFrame& Stack)
{
	LoopOverList(Stack, Self->Touching, 0, Class, Found, AnyActor);
}

static void AttachedActors(AActor* Self, UClass* Class, AActor*& Found, FFrame& Stack)
{
	LoopOverList(Stack, Self->Attached, 0, Class, Found, AnyActor);
}

static void RadiusActors(AActor* Self, UClass* Class, AActor*& Found, FLOAT Radius, Script::Optional<FVector> Center, FFrame& Stack)
{
	const FVector Place = Center.Or(Self->Location);
	LoopOverList(Stack, Self->XLevel->Actors, 0, Class, Found, [&](AActor* Actor)
		{ return (Actor->Location - Place).SizeSquared() < Square(Radius + Actor->CollisionRadius); });
}

// Without a radius it is any distance.
static void VisibleActors(AActor* Self, UClass* Class, AActor*& Found, FLOAT Radius, Script::Optional<FVector> Center, FFrame& Stack)
{
	const FVector Place = Center.Or(Self->Location);
	LoopOverList(Stack, Self->XLevel->Actors, 0, Class, Found, [&](AActor* Actor)
	{
		return !Actor->bHidden && (Radius == 0.f || (Actor->Location - Place).SizeSquared() < Square(Radius))
			&& IsVisibleFrom(Actor, Place, Self, TRACE_World | TRACE_StopAtFirstHit);
	});
}

static void TraceActors(AActor* Self, UClass* Class, AActor*& Found, FVector& HitLocation, FVector& HitNormal, FVector End, Script::Optional<FVector> Start, FVector Extent, FFrame& Stack)
{
	FMemMark Mark(GMem);
	FCheckResult* const Hits = Self->XLevel->MultiLineCheck(GMem, End, Start.Or(Self->Location), Extent, Self->Level, TRACE_AllColliding, Self);
	LoopOverHits(Stack, Hits, Class, Found, [&](const FCheckResult& Hit)
	{
		HitLocation = Hit.Location;
		HitNormal = Hit.Normal;
		return true;
	});
	Mark.Pop();
}

static void CollidingActors(AActor* Self, UClass* Class, AActor*& Found, FLOAT Radius, Script::Optional<FVector> Center, FFrame& Stack)
{
	FMemMark Mark(GMem);
	FCheckResult* const Hits = Self->XLevel->Hash->ActorRadiusCheck(GMem, Center.Or(Self->Location), Radius, 0);
	LoopOverHits(Stack, Hits, Class, Found, [](const FCheckResult&) { return true; });
	Mark.Pop();
}

static void VisibleCollidingActors(AActor* Self, UClass* Class, AActor*& Found, FLOAT Radius, Script::Optional<FVector> Center, UBOOL bIgnoreHidden, FFrame& Stack)
{
	const FVector Place = Center.Or(Self->Location);
	FMemMark Mark(GMem);
	FCheckResult* const Hits = Self->XLevel->Hash->ActorRadiusCheck(GMem, Place, Radius, 0);
	LoopOverHits(Stack, Hits, Class, Found, [&](const FCheckResult& Hit)
		{ return !(bIgnoreHidden && Hit.Actor->bHidden) && IsVisibleFrom(Hit.Actor, Place, Self, TRACE_World); });
	Mark.Pop();
}

// The players who sit at this machine.
static void LocalPlayerControllers(AActor* Self, AActor*& Found, FFrame& Stack)
{
	INT Index = 0;
	Script::Loop(Stack, [&]() -> bool
	{
		UClient* const Client = UEngine::GEngine->Client;
		for (Found = NULL; Client && !Found && Index < Client->Viewports.Num(); ++Index)
			if (Client->Viewports(Index))
				Found = Client->Viewports(Index)->Actor;
		return Found != NULL;
	});
}

static void ZoneActors(AZoneInfo* Self, UClass* Class, AActor*& Found, FFrame& Stack)
{
	LoopOverList(Stack, Self->XLevel->Actors, 0, Class, Found, [&](AActor* Actor) { return Actor->IsInZone(Self); });
}

} // namespace Natives

SCRIPT_CODE(AActor, AllActors)
SCRIPT_CODE(AActor, DynamicActors)
SCRIPT_CODE(AActor, ChildActors)
SCRIPT_CODE(AActor, BasedActors)
SCRIPT_CODE(AActor, TouchingActors)
SCRIPT_CODE(AActor, AttachedActors)
SCRIPT_CODE(AActor, RadiusActors)
SCRIPT_CODE(AActor, VisibleActors)
SCRIPT_CODE(AActor, TraceActors)
SCRIPT_CODE(AActor, CollidingActors)
SCRIPT_CODE(AActor, VisibleCollidingActors)
SCRIPT_CODE(AActor, LocalPlayerControllers)
SCRIPT_CODE(AZoneInfo, ZoneActors)
