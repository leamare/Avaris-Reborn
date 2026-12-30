// How a bot finds its way through the network of paths.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) and
// OpenUT2k4 by GloriousEggroll and contributors (https://github.com/GloriousEggroll/OpenUT2k4, MIT License)
// were used as closest reference implementation.

#include "Engine.h"
#include "Navigation.h"
#include <algorithm>

static UBOOL CanSee(APawn* Pawn, const FVector& From, const FVector& To)
{
	FCheckResult Hit(1.f);
	Pawn->GetLevel()->SingleLineCheck(Hit, Pawn, To, From, TRACE_World | TRACE_StopAtFirstHit);
	return Hit.Actor == NULL;
}

static FVector TopOf(const AActor* Actor)
{
	return Actor->Location + FVector(0.f, 0.f, Actor->CollisionHeight);
}

/*-----------------------------------------------------------------------------
	FNearestNodes.
-----------------------------------------------------------------------------*/

void FNearestNodes::Add(ANavigationPoint* Node, INT Distance)
{
	INT Slot = Count;
	while (Slot > 0 && Distances[Slot - 1] >= Distance)
		--Slot;
	if (Slot == MaxCount)
		return;

	Count = Min<INT>(Count + 1, MaxCount);
	for (INT Index = Count - 1; Index > Slot; --Index)
	{
		Nodes[Index] = Nodes[Index - 1];
		Distances[Index] = Distances[Index - 1];
	}
	Nodes[Slot] = Node;
	Distances[Slot] = Distance;
}

ANavigationPoint* FNearestNodes::FindStart(APawn* Pawn) const
{
	for (INT Index = 0; Index < Count; ++Index)
	{
		ANavigationPoint* const Node = Nodes[Index];
		const UBOOL Visible = CanSee(Pawn, Pawn->Location, Node->Location) || CanSee(Pawn, TopOf(Pawn), TopOf(Node));
		if (Visible && Pawn->actorReachable(Node, 1, 0))
			return Node;
	}
	return NULL;
}

ANavigationPoint* FNearestNodes::FindEnd(APawn* Pawn, AActor* Goal, const FVector& Place, UBOOL AcceptVisible, UBOOL OnlyLook) const
{
	if (OnlyLook && !AcceptVisible)
		return NULL;

	ULevel* const Level = Pawn->GetLevel();
	const FVector Home = Pawn->Location;
	const FVector PlaceTop = Goal ? Place + FVector(0.f, 0.f, Goal->CollisionHeight) : Place;
	ANavigationPoint* FirstVisible = NULL;
	ANavigationPoint* Found = NULL;
	for (INT Index = 0; Index < Count && !Found; ++Index)
	{
		ANavigationPoint* const Node = Nodes[Index];
		if (!CanSee(Pawn, Node->Location, Place) && !CanSee(Pawn, TopOf(Node), PlaceTop))
			continue;
		if (OnlyLook)
			return Node;

		// The pawn itself tries it out, from the point.
		const FVector Stand = Node->Location + FVector(0.f, 0.f, Pawn->CollisionHeight - Node->CollisionHeight);
		if (!Level->FarMoveActor(Pawn, Stand, 1, 1))
			continue;
		if (Goal ? Pawn->actorReachable(Goal, 1, 0) : Pawn->pointReachable(Place, 1))
			Found = Node;
		else if (AcceptVisible && !FirstVisible)
			FirstVisible = Node;
	}
	if (Pawn->Location != Home)
		Level->FarMoveActor(Pawn, Home, 1, 1);
	return Found ? Found : FirstVisible;
}

/*-----------------------------------------------------------------------------
	The search.
-----------------------------------------------------------------------------*/

namespace
{
	// A point that waits for its turn. The cheapest one goes first, and of equal ones the latest.
	struct FWaitingNode
	{
		INT					Cost;
		INT					Number;
		ANavigationPoint*	Node;

		bool operator<(const FWaitingNode& Other) const
		{
			return Cost != Other.Cost ? Cost > Other.Cost : Number < Other.Number;
		}
	};

	// Goes from point to point until one of them is good enough. The points remember the cost of the way (visitedWeight) and
	// from where it came (previousPath), because the functions that rate them look at that.
	class FRouteSearch
	{
	public:
		FRouteSearch(APawn* InPawn) : Pawn(InPawn), Radius(appFloor(InPawn->CollisionRadius)), Height(appFloor(InPawn->CollisionHeight)),
			FallSpeed(appFloor(InPawn->MaxFallSpeed)), Abilities(InPawn->calcMoveFlags()) {}

		// Gives the best point and its rating, or nothing if none is better than the rating at the beginning.
		ANavigationPoint* Run(ANavigationPoint* Start, APawn::NodeEvaluator Rate, FLOAT& Rating);

	private:
		APawn*					Pawn;
		const INT				Radius, Height, FallSpeed, Abilities;
		TArray<FWaitingNode>	Waiting;
		INT						NumSeen = 0;

		INT CostOf(UReachSpec* Path) const;
		void Push(ANavigationPoint* Node);
		ANavigationPoint* Pop();
	};
}

void FRouteSearch::Push(ANavigationPoint* Node)
{
	const FWaitingNode Entry = { Node->visitedWeight, NumSeen++, Node };
	Waiting.AddItem(Entry);
	std::push_heap(&Waiting(0), &Waiting(0) + Waiting.Num());
}

// A point that became cheaper while it waited is there more than once. Only the last entry has the right cost.
ANavigationPoint* FRouteSearch::Pop()
{
	while (Waiting.Num())
	{
		std::pop_heap(&Waiting(0), &Waiting(0) + Waiting.Num());
		const FWaitingNode Entry = Waiting.Pop();
		if (Entry.Cost == Entry.Node->visitedWeight)
			return Entry.Node;
	}
	return NULL;
}

INT FRouteSearch::CostOf(UReachSpec* Path) const
{
	ANavigationPoint* const End = Path->End;
	if (Path->reachFlags & R_FORCED && End->bSpecialForced)
		return Path->Distance + End->cost + End->eventSpecialCost(Pawn, Path);
	// Who has to crouch is slower.
	if (Path->CollisionHeight < Pawn->GetClass()->GetDefaultActor()->CollisionHeight)
		return appTrunc(1.1f * Path->Distance + End->cost);
	return Path->Distance + End->cost;
}

ANavigationPoint* FRouteSearch::Run(ANavigationPoint* Start, APawn::NodeEvaluator Rate, FLOAT& Rating)
{
	// After that many points anything is good enough. A few more follow if there is nothing yet.
	const INT Patience = 252, MorePatience = 52;
	// Costs below zero could make the search run in circles.
	const INT MaxVisits = 20000;

	if (Pawn->Controller)
		Pawn->Controller->eventSetupSpecialPathAbilities();

	ANavigationPoint* Best = NULL;
	INT Limit = Patience;
	Push(Start);
	for (INT Visits = 1; Visits <= MaxVisits; ++Visits)
	{
		ANavigationPoint* const Node = Pop();
		if (!Node)
			break;
		const FLOAT NodeRating = Rate(Node, Pawn, Rating);
		if (NodeRating > Rating)
		{
			Rating = NodeRating;
			Best = Node;
		}
		if (Rating >= 1.f)
			break;
		if (Visits == Limit)
		{
			if (Rating > 0.f)
				break;
			Limit += MorePatience;
		}

		for (INT Index = 0; Index < Node->PathList.Num(); ++Index)
		{
			UReachSpec* const Path = Node->PathList(Index);
			if (!Path || !Path->End || !Path->supports(Radius, Height, Abilities, FallSpeed))
				continue;
			ANavigationPoint* const End = Path->End;
			if (End->bBlocked || Pawn->HurtByVolume(End))
				continue;
			const INT Cost = Node->visitedWeight + CostOf(Path);
			if (Cost < End->visitedWeight)
			{
				End->visitedWeight = Cost;
				End->previousPath = Node;
				Push(End);
			}
		}
	}
	return Best;
}

/*-----------------------------------------------------------------------------
	Detours, to pick up something on the way.
-----------------------------------------------------------------------------*/

// The neighbour of a point that is worth it most, if one can come back from it.
static ANavigationPoint* FindDetour(APawn* Pawn, ANavigationPoint* From)
{
	ANavigationPoint* Best = NULL;
	FLOAT BestWeight = 0.f;
	for (INT Index = 0; Index < From->PathList.Num(); ++Index)
	{
		ANavigationPoint* const Node = From->PathList(Index) ? From->PathList(Index)->End : NULL;
		if (!Node || Node->visitedWeight >= 2 * MAXPATHDIST)
			continue;
		const UReachSpec* const Back = Node->GetReachSpecTo(From);
		if (!Back || Back->IsForced())
			continue;
		const FLOAT Weight = Node->eventDetourWeight(Pawn, Node->visitedWeight);
		if (Weight > BestWeight)
		{
			Best = Node;
			BestWeight = Weight;
		}
	}
	return Best;
}

// Puts a detour at the beginning of the way to a goal if the bot likes that.
static void AddDetour(APawn* Pawn, ANavigationPoint* Goal)
{
	ANavigationPoint* const Start = Pawn->Anchor;
	AController* const Controller = Pawn->Controller;
	ANavigationPoint* const Detour = FindDetour(Pawn, Start);
	if (!Detour)
		return;

	// The point after the start, and whether the detour is on the way anyway.
	ANavigationPoint* Second = NULL;
	for (ANavigationPoint* Node = Goal; Node; Node = Node->previousPath)
	{
		if (Node == Detour)
			return;
		if (Node->previousPath == Start)
			Second = Node;
	}

	Controller->RouteGoal = Goal;
	Controller->RouteDist = Goal->visitedWeight;
	if (Second && Controller->eventAllowDetourTo(Detour))
	{
		Second->previousPath = Detour;
		Detour->previousPath = Start;
	}
}

/*-----------------------------------------------------------------------------
	The route in the controller.
-----------------------------------------------------------------------------*/

// Whether a pawn that is not at the first point yet does better to go to the second one at once.
static UBOOL CanSkipFirst(APawn* Pawn, const ANavigationPoint* First, ANavigationPoint* Second, FLOAT StartDistance)
{
	const FLOAT Direct = (Pawn->Location - Second->Location).Size();
	if (Direct >= 0.75f * MAXPATHDIST || Direct >= (First->Location - Second->Location).Size())
		return 0;

	// Nobody sees the difference if the pawn is out of sight and near.
	const ALevelInfo* const Info = Pawn->Level;
	const UBOOL Matters = Info->NetMode != NM_Standalone || Info->TimeSeconds - Pawn->LastRenderTime < 5.f || StartDistance > 250.f;
	return Matters && CanSee(Pawn, Pawn->Location, Second->Location) && Pawn->actorReachable(Second, 1, 1);
}

static void SetRoute(APawn* Pawn, ANavigationPoint* Goal, FLOAT StartDistance, FLOAT EndDistance)
{
	AController* const Controller = Pawn->Controller;
	Controller->RouteGoal = Goal;
	Controller->RouteDist = Goal->visitedWeight + EndDistance;

	// From the goal to the start.
	TArray<ANavigationPoint*> Way;
	for (ANavigationPoint* Node = Goal; Node && Way.FindItemIndex(Node) == INDEX_NONE; Node = Node->previousPath)
		Way.AddItem(Node);
	if (Way.Num() > 1)
	{
		ANavigationPoint* const First = Way.Last();
		ANavigationPoint* const Second = Way.Last(1);
		if (StartDistance <= 0.f || CanSkipFirst(Pawn, First, Second, StartDistance))
			Way.Pop();
	}

	const INT MaxPoints = ARRAY_COUNT(Controller->RouteCache);
	Controller->RouteCount = Min<INT>(Way.Num(), MaxPoints);
	for (INT Index = 0; Index < MaxPoints; ++Index)
		Controller->RouteCache[Index] = Index < Way.Num() ? Way.Last(Index) : NULL;

	if (Way.Num() > 1)
	{
		const UReachSpec* const Next = Way.Last()->GetReachSpecTo(Way.Last(1));
		Pawn->NextPathRadius = Next ? Next->CollisionRadius : 0.f;
	}
}

/*-----------------------------------------------------------------------------
	Where a way begins and ends.
-----------------------------------------------------------------------------*/

namespace
{
	struct FRouteEnd
	{
		AActor*				Goal;			// Or nothing, then only the place counts.
		FVector				Place;
		ANavigationPoint*	Node = NULL;	// The point of the network that is nearest.
		FLOAT				Distance = 0.f;	// From there to the place.
		UBOOL				OnlyLook = 0;	// The goal is in the air or was out of reach before.

		void Use(ANavigationPoint* InNode)
		{
			Node = InNode;
			Distance = (Node->Location - Place).Size();
		}
	};
}

// Where a pawn was a moment ago is good enough if it still sees that point.
static UBOOL StillNear(const APawn* Searcher, const APawn* Goal, FLOAT MaxAge)
{
	return Goal->LastAnchor && Goal->LastAnchor != Searcher->Anchor && Goal->Level->TimeSeconds - Goal->LastValidAnchorTime < MaxAge
		&& Goal->Controller && Goal->Controller->LineOfSightTo(Goal->LastAnchor);
}

// The point of a goal may be known already.
static void LookUpEnd(const APawn* Searcher, FRouteEnd& End)
{
	AActor* const Goal = End.Goal;
	const UBOOL Falling = Goal->Physics == PHYS_Falling;
	if (ANavigationPoint* const Node = Cast<ANavigationPoint>(Goal))
		End.Node = Node;
	else if (Goal->IsAPawn())
	{
		APawn* const Pawn = (APawn*)Goal;
		if (Pawn->ValidAnchor())
		{
			End.Use(Pawn->Anchor);
			return;
		}
		AAIController* const Bot = Cast<AAIController>(Pawn->Controller);
		if (Bot && Bot->GetStateFrame()->LatentAction == UCONST_LATENT_MOVETOWARD)
			End.Node = Cast<ANavigationPoint>(Bot->MoveTarget);
		if (End.Node)
			return;
		if (StillNear(Searcher, Pawn, Falling ? 1.f : 0.25f))
		{
			End.Use(Pawn->LastAnchor);
			return;
		}
		const APlayerController* const Player = Cast<APlayerController>(Pawn->Controller);
		End.OnlyLook = Falling || (Player && Player->FailedPathStart == Pawn->Location);
	}
	else
	{
		ACarriedObject* const Flag = Cast<ACarriedObject>(Goal);
		if (Flag && Flag->LastAnchor && Flag->Level->TimeSeconds - Flag->LastValidAnchorTime < 0.25f)
			End.Use(Flag->LastAnchor);
		else
			End.OnlyLook = Falling;
	}
}

// The next one who looks for the same goal can use what was found.
static void RememberEnd(const FRouteEnd& End)
{
	if (!End.Goal)
		return;
	const FLOAT Now = End.Goal->Level->TimeSeconds;
	if (End.Goal->IsAPawn())
	{
		APawn* const Pawn = (APawn*)End.Goal;
		Pawn->LastAnchor = End.Node;
		Pawn->LastValidAnchorTime = Now;
	}
	else if (ACarriedObject* const Flag = Cast<ACarriedObject>(End.Goal))
	{
		Flag->LastAnchor = End.Node;
		Flag->LastValidAnchorTime = Now;
	}
}

static void AddIfNear(FNearestNodes& Nodes, ANavigationPoint* Node, const FVector& Place)
{
	const FLOAT Distance = (Place - Node->Location).SizeSquared();
	if (Distance < MAXPATHDISTSQ)
		Nodes.Add(Node, appRound(Distance));
}

// Where start and end are the same point the network does not help. Then the pawn goes to that point, or from there straight
// to the goal.
static FLOAT GoStraight(APawn* Pawn, const FRouteEnd& End)
{
	const ANavigationPoint* const Node = Pawn->Anchor;
	UBOOL Passed = Pawn->ReachedDestination(Node->Location - Pawn->Location, End.Goal);
	if (Passed && !End.Goal)
		return 0.f;
	if (!Passed)
		Passed = ((Pawn->Location - Node->Location).SafeNormal() | (End.Place - Node->Location).SafeNormal()) > 0.9f;
	Pawn->Controller->RouteCache[0] = Passed ? End.Goal : Pawn->Anchor;
	return (End.Place - Pawn->Location).Size();
}

/*-----------------------------------------------------------------------------
	APawn.
-----------------------------------------------------------------------------*/

// Whether the pawn is still at its point.
UBOOL APawn::ValidAnchor()
{
	if (!Anchor || Anchor->bBlocked || !ReachedDestination(Anchor->Location - Location, Anchor))
		return 0;
	LastAnchor = Anchor;
	LastValidAnchorTime = Level->TimeSeconds;
	return 1;
}

static FLOAT RateEnd(ANavigationPoint* Node, APawn*, FLOAT)
{
	return Node->bEndPoint ? 1.f : 0.f;
}

// Finds the way to an actor, to a place, or to the point that a function likes best, and puts it into the route of the
// controller. Gives 0 if there is no way, else the rating of the last point, or the distance if no point is needed.
FLOAT APawn::findPathToward(AActor* Goal, FVector Place, NodeEvaluator Rate, FLOAT Rating, UBOOL AllowDetours)
{
	NextPathRadius = 0.f;
	if (!Controller || !Level->NavigationPointList || FindAnchorFailedTime == Level->TimeSeconds)
		return 0.f;

	FRouteEnd End = { Goal, Goal ? Goal->Location : Place };
	if (Goal)
		LookUpEnd(this, End);
	if (!ValidAnchor())
		Anchor = NULL;

	const FVector Home = Location;
	const UBOOL NeedStart = !Anchor, NeedEnd = !Rate && !End.Node;
	FNearestNodes Starts, Ends;
	for (ANavigationPoint* Node = Level->NavigationPointList; Node; Node = Node->nextNavigationPoint)
	{
		Node->ClearForPathFinding();
		if (Node->bBlocked)
			continue;
		if (NeedStart)
			AddIfNear(Starts, Node, Location);
		if (NeedEnd)
			AddIfNear(Ends, Node, End.Place);
	}

	FLOAT StartDistance = 0.f;
	if (NeedStart)
	{
		Anchor = Starts.FindStart(this);
		if (!Anchor)
		{
			FindAnchorFailedTime = Level->TimeSeconds;
			return 0.f;
		}
		LastAnchor = Anchor;
		LastValidAnchorTime = Level->TimeSeconds;
		const FVector Way = Anchor->Location - Location;
		const UBOOL Touching = Abs(Way.Z) < Max(CollisionHeight, Anchor->CollisionHeight) && Way.Size2D() <= CollisionRadius + Anchor->CollisionRadius;
		StartDistance = Touching ? 0.f : Way.Size();
	}
	if (NeedEnd)
	{
		// Trying out changes the point of the pawn.
		ANavigationPoint* const Start = Anchor;
		ANavigationPoint* const Node = Ends.Count ? Ends.FindEnd(this, Goal, End.Place, Goal && Controller->AcceptNearbyPath(Goal), End.OnlyLook) : NULL;
		Anchor = Start;
		if (!Node)
			return 0.f;
		End.Use(Node);
		RememberEnd(End);
	}
	if ((NeedStart || NeedEnd) && End.Node == Anchor)
		return GoStraight(this, End);

	if (End.Node)
		End.Node->bEndPoint = 1;
	GetLevel()->FarMoveActor(this, Home, 1, 1);

	Anchor->visitedWeight = appRound(StartDistance);
	ANavigationPoint* const Start = Anchor;
	ANavigationPoint* const Best = FRouteSearch(this).Run(Start, Rate ? Rate : RateEnd, Rating);
	if (!Best)
		return 0.f;
	if (AllowDetours && Best != Start && Anchor)
		AddDetour(this, Best);
	SetRoute(this, Best, StartDistance, End.Distance);
	Controller->LastSuccessfulRouteFind = Level->TimeSeconds;
	return Rating;
}
