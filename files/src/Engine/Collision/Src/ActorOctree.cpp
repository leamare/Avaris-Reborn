// Where the actors of a level are: a tree of cubes, each divided into eight smaller ones where there are many actors.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
// The walk of a line through the cubes is that of J. Revelles, C. Urena and M. Lastra,
// "An Efficient Parametric Algorithm for Octree Traversal", 2000.
#include "Engine.h"

namespace
{

const INT MaxActors = 6;			// A cube with more is divided,
const FLOAT MinSize = 256.f;		// unless it is that small.
const FLOAT BoxMargin = 4.2f;		// Hits lie a little in front of what was hit.
const FLOAT Endless = 3.402823466e+38f;

// One bit of the number of a smaller cube says on which side of the middle it is.
INT AxisBit(INT Axis)
{
	return 4 >> Axis;
}

struct FCube
{
	FVector	Center;
	FLOAT	Size;				// half of a side

	FCube Child(INT Number) const
	{
		const FLOAT Half = 0.5f * Size;
		return {Center + FVector(Number & 4 ? Half : -Half, Number & 2 ? Half : -Half, Number & 1 ? Half : -Half), Half};
	}
	UBOOL IsInside(const FBox& Box) const
	{
		for (INT Axis = 0; Axis < 3; ++Axis)
			if (Center.Component(Axis) - Size < Box.Min.Component(Axis) || Center.Component(Axis) + Size > Box.Max.Component(Axis))
				return 0;
		return 1;
	}
	// The one smaller cube that holds a whole box, or INDEX_NONE.
	INT ChildAround(const FBox& Box) const
	{
		INT Number = 0;
		for (INT Axis = 0; Axis < 3; ++Axis)
			if (Box.Min.Component(Axis) > Center.Component(Axis))
				Number |= AxisBit(Axis);
			else if (Box.Max.Component(Axis) > Center.Component(Axis))
				return INDEX_NONE;
		return Number;
	}
	// Calls Visit(Number) for all smaller cubes that a box touches.
	template <class T> void ForEachChild(const FBox& Box, T Visit) const
	{
		INT High = 0;
		INT Low = 0;
		for (INT Axis = 0; Axis < 3; ++Axis)
		{
			if (Box.Max.Component(Axis) > Center.Component(Axis))
				High |= AxisBit(Axis);
			if (Box.Min.Component(Axis) <= Center.Component(Axis))
				Low |= AxisBit(Axis);
		}
		for (INT Number = 7; Number >= 0; --Number)
			if ((Number & ~High) == 0 && (~Number & 7 & ~Low) == 0)
				Visit(Number);
	}
};

const FCube World = {FVector(0, 0, 0), HALF_WORLD_MAX};

UBOOL BoxesTouch(const FBox& A, const FBox& B)
{
	return !(A.Min.X > B.Max.X || B.Min.X > A.Max.X || A.Min.Y > B.Max.Y || B.Min.Y > A.Max.Y || A.Min.Z > B.Max.Z || B.Min.Z > A.Max.Z);
}

// What a search has found so far, the last hit first.
struct FSearch
{
	FMemStack&		Mem;
	const INT		Tag;			// An actor can be in several nodes. The tag says that this search has seen it.
	DWORD			TraceFlags;
	FCheckResult*	Hits = NULL;
	UBOOL			bDone = 0;

	FSearch(FMemStack& InMem, INT InTag, DWORD InTraceFlags = 0) : Mem(InMem), Tag(InTag), TraceFlags(InTraceFlags) {}
	UBOOL IsNew(AActor* Actor) const
	{
		if (Actor->CollisionTag == Tag)
			return 0;
		Actor->CollisionTag = Tag;
		return 1;
	}
	void Add(const FCheckResult& Hit)
	{
		FCheckResult* const Added = new(Mem) FCheckResult(Hit);
		Added->GetNext() = Hits;
		Hits = Added;
	}
	UBOOL IgnoresExtent(const AActor* Actor) const
	{
		return Actor->bAcceptExtraTraceFlags && (TraceFlags & TRACE_IgnoreExtent);
	}
};

struct FLineSearch : public FSearch
{
	const FVector&	Start;
	const FVector&	End;
	const FVector&	Extent;
	const FVector	Way;
	const FVector	OneOverWay;
	const DWORD		ExtraNodeFlags;
	AActor* const	Source;
	const UBOOL		bThin;
	FCheckResult*	Nearest = NULL;

	// How a thin line walks: always up, through a world that is mirrored where it goes down.
	INT				Mirrored = 0;
	INT				Parallel = 0;

	FLineSearch(FMemStack& InMem, INT InTag, const FVector& InStart, const FVector& InEnd, const FVector& InExtent, DWORD InTraceFlags, DWORD InExtraNodeFlags, AActor* InSource)
		: FSearch(InMem, InTag, InTraceFlags), Start(InStart), End(InEnd), Extent(InExtent), Way(InEnd - InStart)
		, OneOverWay(1.f / Way.X, 1.f / Way.Y, 1.f / Way.Z), ExtraNodeFlags(InExtraNodeFlags), Source(InSource), bThin(InExtent.IsZero()) {}

	// Whether the line, as thick as it is, touches a box.
	UBOOL Touches(const FVector& Center, const FVector& Size) const
	{
		FLOAT Enter = 0.f;
		FLOAT Leave = 1.f;
		for (INT Axis = 0; Axis < 3; ++Axis)
		{
			const FLOAT From = Start.Component(Axis) - Center.Component(Axis);
			if (Way.Component(Axis) == 0.f)
			{
				if (!(Abs(From) <= Size.Component(Axis)))
					return 0;
				continue;
			}
			const FLOAT Middle = -(From * OneOverWay.Component(Axis));
			const FLOAT Half = Size.Component(Axis) * Abs(OneOverWay.Component(Axis));
			Enter = Max(Enter, Middle - Half);
			Leave = Min(Leave, Middle + Half);
			if (Leave < Enter)
				return 0;
		}
		return 1;
	}

	UBOOL TryActor(AActor* Actor)
	{
		if (!IgnoresExtent(Actor) && !(bThin ? Actor->bBlockZeroExtentTraces : Actor->bBlockNonZeroExtentTraces))
			return 0;
		if (Actor == Source || (Source && Source->IsOwnedBy(Actor)) || !Actor->ShouldTrace(Source, TraceFlags))
			return 0;
		if (!Touches(Actor->OctreeBoxCenter, bThin ? Actor->OctreeBoxRadii : Actor->OctreeBoxRadii + Extent))
			return 0;
		FCheckResult Hit(0.f);
		if (Actor->GetPrimitive()->LineCheck(Hit, Actor, Source, End, Start, Extent, ExtraNodeFlags, TraceFlags))
			return 0;
		Add(Hit);
		// Of two at the same place a thin line takes the first, a thick one the last.
		if (!Nearest || Hit.Time < Nearest->Time || (!bThin && Hit.Time == Nearest->Time))
			Nearest = Hits;
		return 1;
	}
	// Nothing behind this can matter any more.
	FLOAT Limit() const
	{
		return (TraceFlags & TRACE_SingleResult) && Nearest ? Nearest->Time : 1.f;
	}
	FCheckResult* Result()
	{
		if (!(TraceFlags & TRACE_SingleResult) || !Nearest)
			return Hits;
		Nearest->GetNext() = NULL;
		return Nearest;
	}
};

class FActorOctree : public FCollisionHashBase
{
public:
	FActorOctree()
	{
		Nodes.AddZeroed();
	}
	~FActorOctree()
	{
		for (INT Index = 0; Index < Nodes.Num(); ++Index)
			for (INT Actor = 0; Actor < Nodes(Index).Actors.Num(); ++Actor)
				Nodes(Index).Actors(Actor)->OctreeNodes.Empty();
	}

	void AddActor(AActor* Actor);
	void RemoveActor(AActor* Actor);
	FCheckResult* ActorLineCheck(FMemStack& Mem, const FVector& End, const FVector& Start, const FVector& Extent, DWORD TraceFlags, DWORD ExtraNodeFlags, AActor* SourceActor);
	FCheckResult* ActorPointCheck(FMemStack& Mem, const FVector& Location, const FVector& Extent, DWORD TraceFlags, DWORD ExtraNodeFlags, UBOOL bSingleResult);
	FCheckResult* ActorRadiusCheck(FMemStack& Mem, const FVector& Location, FLOAT Radius, DWORD ExtraNodeFlags);
	FCheckResult* ActorEncroachmentCheck(FMemStack& Mem, AActor* Actor, FVector Location, FRotator Rotation, DWORD TraceFlags, DWORD ExtraNodeFlags);

private:
	struct FNode
	{
		TArray<AActor*>	Actors;
		INT				Children;		// The first of eight nodes, 0 for none.
	};
	TArray<FNode>	Nodes;				// The first one is the whole world.
	INT				LastTag = 0;

	void Place(AActor* Actor, INT Index, const FCube& Cube);
	template <class T> void SearchBox(FSearch& Search, const FBox& Box, INT Index, const FCube& Cube, T& Test) const;
	void SearchThick(FLineSearch& Line, const FBox& Box, INT Index, const FCube& Cube) const;
	void SearchThin(FLineSearch& Line, INT Index, const FCube& Cube, const FVector& Enter, const FVector& Leave) const;
};

/*-----------------------------------------------------------------------------
	Actors come and go.
-----------------------------------------------------------------------------*/

void FActorOctree::AddActor(AActor* Actor)
{
	guard(FActorOctree::AddActor);
	if (!Actor || Actor->bDeleteMe || Actor->bPendingDelete)
		return;
	if (!(Actor->Location == Actor->Location))
	{
		debugf(TEXT("%s has no valid location and cannot be hit"), Actor->GetName());
		return;
	}
	if (Actor->OctreeNodes.Num())
	{
		if (!GIsEditor)
			debugf(TEXT("%s was added for collision twice"), Actor->GetName());
		RemoveActor(Actor);
	}

	// The box must not change until the actor is removed.
	UPrimitive* const Primitive = Actor->GetPrimitive();
	const FBox Box = (Primitive ? Primitive->GetCollisionBoundingBox(Actor) : FBox(0)).ExpandBy(BoxMargin);
	Actor->OctreeBox = Box;
	Box.GetCenterAndExtents(Actor->OctreeBoxCenter, Actor->OctreeBoxRadii);
	const FVector Corner(World.Size, World.Size, World.Size);
	if (!BoxesTouch(Box, FBox(-Corner, Corner)))
	{
		debugf(TEXT("%s is outside of the world and cannot be hit"), Actor->GetName());
		return;
	}

	// What is there from the start goes into all the small cubes that it touches. That takes longer, but is found less often in vain.
	ULevel* const Level = Actor->GetLevel();
	Actor->bWasSNFiltered = !Level || Level->GetLevelInfo()->bBegunPlay;
	Actor->CollisionTag = 0;
	Place(Actor, 0, World);
	unguard;
}

void FActorOctree::RemoveActor(AActor* Actor)
{
	guard(FActorOctree::RemoveActor);
	if (!Actor)
		return;
	for (INT Index = 0; Index < Actor->OctreeNodes.Num(); ++Index)
		Nodes(Actor->OctreeNodes(Index)).Actors.RemoveItem(Actor);
	Actor->OctreeNodes.Empty();
	unguard;
}

void FActorOctree::Place(AActor* Actor, INT Index, const FCube& Cube)
{
	const INT Children = Nodes(Index).Children;
	if (Children && Actor->bWasSNFiltered)
	{
		const INT Number = Cube.ChildAround(Actor->OctreeBox);
		if (Number != INDEX_NONE)
			return Place(Actor, Children + Number, Cube.Child(Number));
	}
	else if (Children && !Cube.IsInside(Actor->OctreeBox))
		return Cube.ForEachChild(Actor->OctreeBox, [&](INT Number) { Place(Actor, Children + Number, Cube.Child(Number)); });

	if (Children || Nodes(Index).Actors.Num() < MaxActors || 0.5f * Cube.Size <= MinSize)
	{
		Nodes(Index).Actors.AddItem(Actor);
		Actor->OctreeNodes.AddItem(Index);
		return;
	}

	// Too many. Those that were here have to look for their places again.
	const INT Added = Nodes.AddZeroed(8);
	Nodes(Index).Children = Added;
	TArray<AActor*> Moving = Nodes(Index).Actors;
	Nodes(Index).Actors.Empty();
	Moving.AddItem(Actor);
	for (INT Moved = 0; Moved < Moving.Num(); ++Moved)
	{
		Moving(Moved)->OctreeNodes.RemoveItem(Index);
		Place(Moving(Moved), Index, Cube);
	}
}

/*-----------------------------------------------------------------------------
	Boxes.
-----------------------------------------------------------------------------*/

// Calls Test(Actor) once for all actors that can be in a box.
template <class T> void FActorOctree::SearchBox(FSearch& Search, const FBox& Box, INT Index, const FCube& Cube, T& Test) const
{
	const FNode& Node = Nodes(Index);
	for (INT Actor = 0; Actor < Node.Actors.Num() && !Search.bDone; ++Actor)
		if (Search.IsNew(Node.Actors(Actor)))
			Test(Node.Actors(Actor));
	if (Node.Children && !Search.bDone)
		Cube.ForEachChild(Box, [&](INT Number) { SearchBox(Search, Box, Node.Children + Number, Cube.Child(Number), Test); });
}

FCheckResult* FActorOctree::ActorPointCheck(FMemStack& Mem, const FVector& Location, const FVector& Extent, DWORD TraceFlags, DWORD ExtraNodeFlags, UBOOL bSingleResult)
{
	guard(FActorOctree::ActorPointCheck);
	FSearch Search(Mem, ++LastTag, TraceFlags);
	const FBox Box(Location - Extent, Location + Extent);
	const auto Test = [&](AActor* Actor)
	{
		if (!(Search.IgnoresExtent(Actor) || Actor->bBlockNonZeroExtentTraces) || !Actor->ShouldTrace(NULL, TraceFlags) || !BoxesTouch(Actor->OctreeBox, Box))
			return;
		FCheckResult Hit(1.f);
		if (Actor->GetPrimitive()->PointCheck(Hit, Actor, Location, Extent, 0))
			return;
		Search.Add(Hit);
		Search.bDone = bSingleResult || (TraceFlags & TRACE_StopAtFirstHit);
	};
	SearchBox(Search, Box, 0, World, Test);
	return Search.Hits;
	unguard;
}

// Only the middle of an actor counts.
FCheckResult* FActorOctree::ActorRadiusCheck(FMemStack& Mem, const FVector& Location, FLOAT Radius, DWORD ExtraNodeFlags)
{
	guard(FActorOctree::ActorRadiusCheck);
	FSearch Search(Mem, ++LastTag);
	const FVector Extent(Radius, Radius, Radius);
	const auto Test = [&](AActor* Actor)
	{
		if (!((Actor->OctreeBox.GetCenter() - Location).SizeSquared() < Radius * Radius))
			return;
		FCheckResult Hit(0.f);
		Hit.Actor = Actor;
		Search.Add(Hit);
	};
	SearchBox(Search, FBox(Location - Extent, Location + Extent), 0, World, Test);
	return Search.Hits;
	unguard;
}

// What an actor would touch at another place.
FCheckResult* FActorOctree::ActorEncroachmentCheck(FMemStack& Mem, AActor* Actor, FVector Location, FRotator Rotation, DWORD TraceFlags, DWORD ExtraNodeFlags)
{
	guard(FActorOctree::ActorEncroachmentCheck);
	FSearch Search(Mem, ++LastTag);
	Exchange(Location, Actor->Location);
	Exchange(Rotation, Actor->Rotation);

	// First only the list: the closer look can start another search.
	const FBox Box = Actor->GetPrimitive()->GetCollisionBoundingBox(Actor);
	TArray<AActor*> Others;
	const auto Test = [&](AActor* Other)
	{
		if (!Other->IsJoinedTo(Actor) && Other->ShouldTrace(Actor, TraceFlags) && !(Actor->IsEncroacher() && Other->bWorldGeometry)
			&& BoxesTouch(Other->OctreeBox, Box))
			Others.AddItem(Other);
	};
	if (Box.IsValid())
		SearchBox(Search, Box, 0, World, Test);
	for (AActor* Other : Others)
	{
		FCheckResult Hit(1.f);
		if (!Actor->IsOverlapping(Other, &Hit))
			continue;
		Hit.Actor = Other;
		Hit.Primitive = NULL;
		Search.Add(Hit);
	}

	Exchange(Location, Actor->Location);
	Exchange(Rotation, Actor->Rotation);
	return Search.Hits;
	unguard;
}

/*-----------------------------------------------------------------------------
	Lines.
-----------------------------------------------------------------------------*/

void FActorOctree::SearchThick(FLineSearch& Line, const FBox& Box, INT Index, const FCube& Cube) const
{
	const FNode& Node = Nodes(Index);
	for (INT Actor = 0; Actor < Node.Actors.Num(); ++Actor)
		if (Line.IsNew(Node.Actors(Actor)) && Line.TryActor(Node.Actors(Actor)) && (Line.TraceFlags & TRACE_StopAtFirstHit))
		{
			Line.bDone = 1;
			return;
		}
	if (Node.Children)
		Cube.ForEachChild(Box, [&](INT Number)
		{
			if (Line.bDone)
				return;
			const FCube Child = Cube.Child(Number);
			if (Line.Touches(Child.Center, FVector(Child.Size, Child.Size, Child.Size) + Line.Extent))
				SearchThick(Line, Box, Node.Children + Number, Child);
		});
}

// Enter and Leave: when the line comes to the near and the far sides of the cube, for each axis. It is inside after the
// last near one and before the first far one.
void FActorOctree::SearchThin(FLineSearch& Line, INT Index, const FCube& Cube, const FVector& Enter, const FVector& Leave) const
{
	const FLOAT Limit = Line.Limit();
	if (Line.bDone || Leave.X < 0.f || Leave.Y < 0.f || Leave.Z < 0.f || Enter.X > Limit || Enter.Y > Limit || Enter.Z > Limit)
		return;

	const FNode& Node = Nodes(Index);
	for (INT Actor = 0; Actor < Node.Actors.Num(); ++Actor)
		if (Line.IsNew(Node.Actors(Actor)) && Line.TryActor(Node.Actors(Actor)) && (Line.TraceFlags & TRACE_StopAtFirstHit))
		{
			Line.bDone = !(Line.TraceFlags & TRACE_SingleResult);		// Else a nearer cube can still have a nearer hit.
			return;
		}
	if (!Node.Children)
		return;

	FVector Middle = 0.5f * (Enter + Leave);
	for (INT Axis = 0; Line.Parallel && Axis < 3; ++Axis)
		if (Line.Parallel & AxisBit(Axis))
			Middle.Component(Axis) = Line.Start.Component(Axis) < Cube.Center.Component(Axis) ? Endless : -Endless;

	// It comes in through the side that it reaches last, and is then in the far half of all axes whose middle it has passed.
	const INT Last = Enter.X > Enter.Y && Enter.X > Enter.Z ? 0 : Enter.Y > Enter.Z && !(Enter.X > Enter.Y) ? 1 : 2;
	INT Number = 0;
	for (INT Axis = 0; Axis < 3; ++Axis)
		if (Axis != Last && Middle.Component(Axis) < Enter.Component(Last))
			Number |= AxisBit(Axis);

	// From there it always crosses the nearest middle, until it leaves the whole cube.
	for (;;)
	{
		FVector ChildEnter = Enter;
		FVector ChildLeave = Middle;
		for (INT Axis = 0; Axis < 3; ++Axis)
			if (Number & AxisBit(Axis))
			{
				ChildEnter.Component(Axis) = Middle.Component(Axis);
				ChildLeave.Component(Axis) = Leave.Component(Axis);
			}
		const INT Real = Number ^ Line.Mirrored;
		SearchThin(Line, Node.Children + Real, Cube.Child(Real), ChildEnter, ChildLeave);

		const INT Next = ChildLeave.X < ChildLeave.Y ? (ChildLeave.X < ChildLeave.Z ? 0 : 2) : (ChildLeave.Y < ChildLeave.Z ? 1 : 2);
		if (Number & AxisBit(Next))
			return;
		Number |= AxisBit(Next);
	}
}

FCheckResult* FActorOctree::ActorLineCheck(FMemStack& Mem, const FVector& End, const FVector& Start, const FVector& Extent, DWORD TraceFlags, DWORD ExtraNodeFlags, AActor* SourceActor)
{
	guard(FActorOctree::ActorLineCheck);
	FLineSearch Line(Mem, ++LastTag, Start, End, Extent, TraceFlags, ExtraNodeFlags, SourceActor);
	if (!Line.bThin)
	{
		FBox Box(0);
		Box += Start;
		Box += End;
		SearchThick(Line, FBox(Box.Min - Extent, Box.Max + Extent), 0, World);
		return Line.Result();
	}

	FVector Enter, Leave;
	for (INT Axis = 0; Axis < 3; ++Axis)
	{
		FLOAT From = Start.Component(Axis);
		FLOAT Way = Line.Way.Component(Axis);
		if (Way < 0.f)
		{
			From = -From;
			Way = -Way;
			Line.Mirrored |= AxisBit(Axis);
		}
		if (Way > 0.f)
		{
			Enter.Component(Axis) = (-World.Size - From) / Way;
			Leave.Component(Axis) = (World.Size - From) / Way;
		}
		else
		{
			Enter.Component(Axis) = -World.Size - From > 0.f ? Endless : -Endless;
			Leave.Component(Axis) = World.Size - From > 0.f ? Endless : -Endless;
			Line.Parallel |= AxisBit(Axis);
		}
	}
	if (Enter.GetMax() < Leave.GetMax())
		SearchThin(Line, 0, World, Enter, Leave);
	return Line.Result();
	unguard;
}

}

FCollisionHashBase* GNewCollisionHash()
{
	return new FActorOctree;
}
