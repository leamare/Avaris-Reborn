// Where a bot goes: chooses goals and turns the results of the path search into the next step.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.

#include "Engine.h"
#include "NativeBinding.h"
#include "Controllers.h"

/*-----------------------------------------------------------------------------
	Values of navigation points for a search.
-----------------------------------------------------------------------------*/

// Is the item there, or will it be soon?
static UBOOL IsAvailable(const APickup* Item, const AController* Bot)
{
	return const_cast<APickup*>(Item)->IsProbing(NAME_Touch) || Item->LatentFloat < Bot->RespawnPredictionTime;
}

static APickup* ItemAt(ANavigationPoint* Node)
{
	AInventorySpot* const Spot = Node->GetAInventorySpot();
	return Spot ? Spot->markedItem : NULL;
}

// Items are worth the less the longer the way. They tell their highest value, so most of the scripts need not be asked.
static FLOAT RateItems(ANavigationPoint* Node, APawn* Seeker, FLOAT Best)
{
	FLOAT Dropped = 0;
	if (APickup* const Item = Node->InventoryCache)
	{
		// Dropped items vanish after 8 seconds.
		if (Node->visitedWeight < (8.f - Item->TimerCounter) * Seeker->GroundSpeed)
		{
			const FLOAT Distance = Max(1.f, (Node->Location - Item->Location).Size() + Node->visitedWeight);
			if (Item->bDeleteMe)
				Node->InventoryCache = NULL;
			else if (Item->MaxDesireability / Distance > Best)
				Dropped = Seeker->Controller->eventDesireability(Item) / Distance;
			Best = Max(Best, Dropped);
		}
	}

	APickup* const Item = Seeker->Controller ? ItemAt(Node) : NULL;
	if (!Item || Item->bDeleteMe)
		return Dropped;
	const UBOOL bIsThere = Item->IsProbing(NAME_Touch);
	FLOAT Distance = Max(1, Node->visitedWeight);
	if ((!bIsThere && !(Item->bPredictRespawns && IsAvailable(Item, Seeker->Controller))) || Item->MaxDesireability / Distance <= Best)
		return Dropped;
	if (!bIsThere)
		Distance += Seeker->GroundSpeed * Item->LatentFloat;
	return Max(Dropped, Seeker->Controller->eventDesireability(Item) / Distance);
}

static FLOAT RateMarkedItems(ANavigationPoint* Node, APawn* Seeker, FLOAT Best)
{
	return Node->bEndPoint ? RateItems(Node, Seeker, Best) : 0.f;
}

static UBOOL IsWantedSuperPickup(ANavigationPoint* Node, AController* Bot)
{
	APickup* const Item = ItemAt(Node);
	return Item && Item->bSuperPickup && Bot && IsAvailable(Item, Bot) && Bot->eventDesireability(Item) > 0.f;
}

// The first one is good enough.
static FLOAT RateSuperPickups(ANavigationPoint* Node, APawn* Seeker, FLOAT)
{
	return IsWantedSuperPickup(Node, Seeker->Controller) ? 1.f : 0.f;
}

static FLOAT RateByChance(ANavigationPoint* Node, APawn*, FLOAT)
{
	if (!Node->bAcceptRaidenTeleport || Node->ManagerFlags & UCONST_PATHMANAGER_CLAIMED)
		return -1.f;
	return Node->bEndPoint ? 1000.f + appFrand() : appFrand();
}

/*-----------------------------------------------------------------------------
	Reachable in a straight line?
-----------------------------------------------------------------------------*/

INT APawn::calcMoveFlags()
{
	return R_FORCED | R_WALK | (bCanFly ? R_FLY : 0) | (bJumpCapable ? R_JUMP : 0) | (Controller->bCanOpenDoors ? R_DOOR : 0)
		| (Controller->bCanDoSpecial ? R_SPECIAL : 0) | (Controller->bIsPlayer ? R_PLAYERONLY : 0);
}

void APawn::SetAnchor(ANavigationPoint* NewAnchor)
{
	Anchor = NewAnchor;
	if (Anchor)
	{
		LastValidAnchorTime = Level->TimeSeconds;
		LastAnchor = Anchor;
	}
}

static void WarnAboutMissing(AController* Bot, const TCHAR* Function)
{
	debugf(NAME_DevPath, TEXT("Warning: No pawn or goal for %s by %s in %s"), Function, Bot->GetName(), Bot->GetStateFrame()->Describe());
}

// Scripts ask the same more than once in a frame: the last failure is remembered.
UBOOL AController::actorReachable(AActor* Goal)
{
	guard(AController::actorReachable);
	if (!Goal || !Pawn)
	{
		WarnAboutMissing(this, TEXT("ActorReachable"));
		return 0;
	}
	if (LastFailedReach == Goal && FailedReachTime == Level->TimeSeconds && FailedReachLocation == Pawn->Location)
		return 0;
	const FPathClock Clock;
	const INT Reach = Pawn->actorReachable(Goal);
	if (!Reach)
	{
		LastFailedReach = Goal;
		FailedReachTime = Level->TimeSeconds;
		FailedReachLocation = Pawn->Location;
	}
	return Reach;
	unguard;
}
SCRIPT_BODY(AController, actorReachable)

UBOOL AController::pointReachable(FVector Point)
{
	guard(AController::pointReachable);
	if (!Pawn)
	{
		WarnAboutMissing(this, TEXT("PointReachable"));
		return 0;
	}
	const FPathClock Clock;
	return Pawn->pointReachable(Point);
	unguard;
}
SCRIPT_BODY(AController, pointReachable)

/*-----------------------------------------------------------------------------
	Ways to a goal.
-----------------------------------------------------------------------------*/

void AController::ForgetPreparations()
{
	PendingMover = NULL;
	bPreparingMove = 0;
}

AActor* AController::FindPath(const FVector& Point, AActor* Goal, UBOOL bWeightDetours)
{
	guard(AController::FindPath);
	if (!Pawn)
	{
		WarnAboutMissing(this, TEXT("FindPath"));
		return NULL;
	}
	const FPathClock Clock;
	LastRouteFind = Level->TimeSeconds;
	ForgetPreparations();
	return Pawn->findPathToward(Goal, Point, NULL, 0.f, bWeightDetours) > 0.f ? SetPath() : NULL;
	unguard;
}

AActor* AController::FindPathTo(FVector Point, Script::Optional<UBOOL> bWeightDetours)
{
	return FindPath(Point, NULL, bWeightDetours.Or(0));
}
SCRIPT_BODY(AController, FindPathTo)

AActor* AController::FindPathToward(AActor* Goal, Script::Optional<UBOOL> bWeightDetours)
{
	if (Goal)
		return FindPath(FVector(0,0,0), Goal, bWeightDetours.Or(0));
	WarnAboutMissing(this, TEXT("FindPathToward"));
	return NULL;
}
SCRIPT_BODY(AController, FindPathToward)

AActor* AController::FindPathTowardNearest(UClass* GoalClass, Script::Optional<UBOOL> bWeightDetours)
{
	guard(AController::FindPathTowardNearest);
	if (!GoalClass || !Pawn)
	{
		WarnAboutMissing(this, TEXT("FindPathTowardNearest"));
		return NULL;
	}
	ANavigationPoint* Last = NULL;
	for (ANavigationPoint* Node = Level->NavigationPointList; Node; Node = Node->nextNavigationPoint)
		if (Node->GetClass() == GoalClass)
		{
			Node->bTransientEndPoint = 1;
			Last = Node;
		}
	return Last ? FindPath(FVector(0,0,0), Last, bWeightDetours.Or(0)) : NULL;
	unguard;
}
SCRIPT_BODY(AController, FindPathTowardNearest)

// The next search may end at any point of the route of this controller.
void AController::MarkRoute()
{
	if (IsRunning(LATENT_MoveToward))
		if (ANavigationPoint* const Node = Cast<ANavigationPoint>(MoveTarget))
			Node->bTransientEndPoint = 1;
	for (INT Index = 0; Index < ARRAY_COUNT(RouteCache) && RouteCache[Index]; ++Index)
		if (ANavigationPoint* const Node = Cast<ANavigationPoint>(RouteCache[Index]))
			Node->bTransientEndPoint = 1;
}

// Gets in the way of a pawn that is going to a goal of its own.
AActor* AController::FindPathToIntercept(AActor* Goal, AActor* OtherRouteGoal, Script::Optional<UBOOL> bWeightDetours)
{
	guard(AController::FindPathToIntercept);
	APawn* const Other = Goal && Goal->IsAPawn() ? (APawn*)Goal : NULL;
	if (!Other || !Pawn)
	{
		WarnAboutMissing(this, TEXT("FindPathToIntercept"));
		return NULL;
	}
	AController* const Runner = Other->Controller;
	if (Pawn->ValidAnchor() && Runner && OtherRouteGoal)
	{
		// Nobody knows where a human player will run: supposes the best way.
		UBOOL bKnowsRoute = 0;
		if (Runner->IsAPlayerController())
		{
			APlayerController* const Player = (APlayerController*)Runner;
			if (Other->Location != Player->FailedPathStart)
			{
				bKnowsRoute = Player->FindPath(FVector(0,0,0), OtherRouteGoal, 0) != NULL;
				if (!bKnowsRoute)
					Player->FailedPathStart = Other->Location;
			}
		}
		if (bKnowsRoute || Runner->IsRunning(LATENT_MoveToward) || Level->TimeSeconds - Runner->LastRouteFind < 0.75f)
		{
			UBOOL bIsOnRoute = 0;
			for (INT Index = 0; Index < ARRAY_COUNT(Runner->RouteCache) && Runner->RouteCache[Index]; ++Index)
				bIsOnRoute |= Runner->RouteCache[Index] == Pawn->Anchor;
			if (Runner->RouteCache[0] && !bIsOnRoute)
				Runner->MarkRoute();
		}
	}
	return FindPath(FVector(0,0,0), Other, bWeightDetours.Or(0));
	unguard;
}
SCRIPT_BODY(AController, FindPathToIntercept)

// Returns the goal itself, not the first step.
ANavigationPoint* AController::FindRandomDest()
{
	guard(AController::FindRandomDest);
	if (!Pawn)
		return NULL;
	const FPathClock Clock;
	ForgetPreparations();
	return Pawn->findPathToward(NULL, FVector(0,0,0), &RateByChance, 0.f, 0) > 0 ? Cast<ANavigationPoint>(RouteGoal) : NULL;
	unguard;
}
SCRIPT_BODY(AController, FindRandomDest)

// Where a sniper would hide near an objective. The distances have been calculated before. Finds no path.
ANavigationPoint* AController::FindLeastVisiblePointNear(INT ObjectiveIndex, FLOAT MaxDist)
{
	guard(AController::FindLeastVisiblePointNear);
	const FPathClock Clock;
	ANavigationPoint* Best = NULL;
	for (ANavigationPoint* Node = Level->NavigationPointList; Node; Node = Node->nextNavigationPoint)
	{
		const UBOOL bIsBetter = !Best || Node->Visibility < Best->Visibility || (Node->Visibility == Best->Visibility && appFrand() < 0.5f);
		if (bIsBetter && Node->ObjectiveDist.Num() > ObjectiveIndex && Node->ObjectiveDist(ObjectiveIndex) <= MaxDist)
			Best = Node;
	}
	return Best;
	unguard;
}
SCRIPT_BODY(AController, FindLeastVisiblePointNear)

/*-----------------------------------------------------------------------------
	Ways to items.
-----------------------------------------------------------------------------*/

// Weight: how much an item has to be worth, and how much the one that was found is.
AActor* AController::FindBestInventoryPath(FLOAT& Weight)
{
	guard(AController::FindBestInventoryPath);
	if (!Pawn)
		return NULL;
	const FPathClock Clock;
	ForgetPreparations();

	// Something was dropped just here.
	APickup* const Near = Pawn->ValidAnchor() ? Pawn->Anchor->InventoryCache : NULL;
	if (Near && (Near->bDeleteMe || eventDesireability(Near) > 0.f))
	{
		if (!Near->bDeleteMe && Pawn->actorReachable(Near))
		{
			RouteGoal = Near;
			return Near;
		}
		Pawn->Anchor->InventoryCache = NULL;
	}
	Weight = Pawn->findPathToward(NULL, FVector(0,0,0), &RateItems, Weight, 0);
	return Weight > 0.f ? SetPath() : NULL;
	unguard;
}
SCRIPT_BODY(AController, FindBestInventoryPath)

AActor* AController::FindBestPickupInRangeOf(FVector Point, FRange Distance)
{
	guard(AController::FindBestPickupInRangeOf);
	if (!Pawn)
		return NULL;
	const FPathClock Clock;
	ForgetPreparations();
	for (ANavigationPoint* Node = Level->NavigationPointList; Node; Node = Node->nextNavigationPoint)
	{
		APickup* const Item = ItemAt(Node);
		const FLOAT DistanceSq = (Node->Location - Point).SizeSquared();
		if (Item && Item->IsProbing(NAME_Touch) && DistanceSq >= Square(Distance.Min) && DistanceSq <= Square(Distance.Max))
			Node->bTransientEndPoint = 1;
	}
	return Pawn->findPathToward(NULL, FVector(0,0,0), &RateMarkedItems, 0.f, 0) > 0.f ? SetPath() : NULL;
	unguard;
}
SCRIPT_BODY(AController, FindBestPickupInRangeOf)

UBOOL AController::IsSuperPickupAvailable()
{
	guard(AController::IsSuperPickupAvailable);
	for (ANavigationPoint* Node = Level->NavigationPointList; Node; Node = Node->nextNavigationPoint)
		if (IsWantedSuperPickup(Node, this))
			return 1;
	return 0;
	unguard;
}
SCRIPT_BODY(AController, IsSuperPickupAvailable)

AActor* AController::FindBestSuperPickupPath(Script::Optional<UBOOL>)
{
	guard(AController::FindBestSuperPickupPath);
	if (!Pawn || !IsSuperPickupAvailable())
		return NULL;
	const FPathClock Clock;
	ForgetPreparations();
	return Pawn->findPathToward(NULL, FVector(0,0,0), &RateSuperPickups, 0.f, 0) > 0.f ? SetPath() : NULL;
	unguard;
}
SCRIPT_BODY(AController, FindBestSuperPickupPath)

// A dropped item is remembered by the navigation point that is nearest to it.
void APickup::AddToNavigation()
{
	guard(APickup::AddToNavigation);
	RemoveFromNavigation();
	PickupCache = NULL;

	APawn* Seeker = NULL;
	for (AController* Controller = Level->ControllerList; Controller && !Seeker; Controller = Controller->nextController)
		if (Controller->bIsPlayer)
			Seeker = Controller->Pawn;
	if (!Seeker)
		return;

	FNearestNodes Near;
	for (ANavigationPoint* Node = Level->NavigationPointList; Node; Node = Node->nextNavigationPoint)
	{
		const INT DistanceSq = appTrunc((Location - Node->Location).SizeSquared());
		const APickup* const Other = Node->InventoryCache;
		if (DistanceSq < MAXPATHDISTSQ && Location.Z - Node->Location.Z < UCONST_MAXSTEPHEIGHT + MAXJUMPHEIGHT
			&& (!Other || Other->bDeleteMe || Other->MaxDesireability <= MaxDesireability))
			Near.Add(Node, DistanceSq);
	}
	if (Near.Count > 0)
		PickupCache = Near.FindEnd(Seeker, this, Location, 0, 0);
	if (PickupCache)
		PickupCache->InventoryCache = this;
	unguard;
}
SCRIPT_BODY(APickup, AddToNavigation)

void APickup::RemoveFromNavigation()
{
	if (PickupCache && PickupCache->InventoryCache == this)
		PickupCache->InventoryCache = NULL;
}
SCRIPT_BODY(APickup, RemoveFromNavigation)

/*-----------------------------------------------------------------------------
	Detours.
-----------------------------------------------------------------------------*/

// The most interesting thing beside the anchor from which there is a way back.
AActor* AController::BestDetour(UBOOL& bIsNode)
{
	guard(AController::BestDetour);
	const INT Radius = appTrunc(Pawn->CollisionRadius), Height = appTrunc(Pawn->CollisionHeight), FallSpeed = appTrunc(Pawn->MaxFallSpeed);
	const INT MoveFlags = Pawn->calcMoveFlags();
	ANavigationPoint* const From = Pawn->Anchor;
	AActor* Best = NULL;
	FLOAT BestWeight = 0.f;
	bIsNode = 1;
	for (INT Index = 0; Index < From->PathList.Num(); ++Index)
	{
		UReachSpec* const Path = From->PathList(Index);
		ANavigationPoint* const To = Path->End;
		if (!To || To->bBlocked || !Path->supports(Radius, Height, MoveFlags, FallSpeed))
			continue;
		const UReachSpec* const Back = To->GetReachSpecTo(From);
		if (!Back || Back->reachFlags & R_FORCED)
			continue;
		INT Distance = Path->Distance + To->cost;
		if (Path->reachFlags & R_FORCED && To->bSpecialForced)
			Distance += To->eventSpecialCost(Pawn, Path);
		if (Distance >= 2 * MAXPATHDIST)
			continue;
		const FLOAT Weight = To->eventDetourWeight(Pawn, Distance);
		if (Weight > BestWeight)
		{
			Best = To;
			BestWeight = Weight;
		}
	}

	if (APickup* const Dropped = From->InventoryCache)
	{
		if (!Dropped->bDeleteMe && Dropped->eventDetourWeight(Pawn, (Dropped->Location - Pawn->Location).Size()) <= BestWeight)
			return Best;
		if (!Dropped->bDeleteMe && Pawn->actorReachable(Dropped))
		{
			bIsNode = 0;
			return Dropped;
		}
		From->InventoryCache = NULL;
	}
	return Best;
	unguard;
}

// Puts a detour before the route. What does not fit any more at the end falls out.
void AController::CheckDetour()
{
	guard(AController::CheckDetour);
	if (!Pawn || !Pawn->ValidAnchor())
		return;
	UBOOL bIsNode;
	AActor* const Detour = BestDetour(bIsNode);
	if (!Detour)
		return;
	const INT Count = ARRAY_COUNT(RouteCache);
	for (INT Index = 0; Index < Count && RouteCache[Index]; ++Index)
		if (RouteCache[Index] == Detour)
			return;

	// Either there is a path from the detour to the route or the pawn has to come back to its anchor.
	ANavigationPoint* const First = Cast<ANavigationPoint>(RouteCache[0]);
	const INT Added = bIsNode && First && ((ANavigationPoint*)Detour)->GetReachSpecTo(First) ? 1 : 2;
	for (INT Index = Count - 1; Index >= Added; --Index)
		if (RouteCache[Index - Added])
			RouteCache[Index] = RouteCache[Index - Added];
	RouteCache[0] = Detour;
	if (Added == 2)
		RouteCache[1] = Pawn->Anchor;
	unguard;
}
SCRIPT_BODY(AController, CheckDetour)

/*-----------------------------------------------------------------------------
	The first step. On the way there may be things to do first, like to press a switch. They are goals too: GoalList
	holds the real one and those that have to be reached before.
-----------------------------------------------------------------------------*/

static const INT MaxGoals = 4;

AActor* AController::SetPath()
{
	guard(AController::SetPath);
	if (!Pawn->ValidAnchor())
		return RouteCache[0];
	AActor* Chosen[MaxGoals] = {};
	AActor* Best = RouteCache[0];
	if (RouteGoal != GoalList[0])
	{
		GoalList[0] = RouteGoal;
		for (INT Index = 1; Index < MaxGoals; ++Index)
			GoalList[Index] = NULL;
	}
	else if (GoalList[1])
	{
		INT Last = 1;
		while (Last + 1 < MaxGoals && GoalList[Last + 1])
			++Last;
		AActor* const SubGoal = GoalList[Last];
		if (Pawn->actorReachable(SubGoal))
		{
			GoalList[Last] = NULL;
			ForgetPreparations();
			return SubGoal;
		}
		Best = PathToSubGoal(SubGoal, Best, Chosen);
	}
	return ChoosePath(Best, Chosen);
	unguard;
}

// Searches a way to something that has to be done first. Without one everything stays as it was.
AActor* AController::PathToSubGoal(AActor* SubGoal, AActor* Otherwise, AActor** Chosen)
{
	guard(AController::PathToSubGoal);
	AMover* const OldMover = PendingMover;
	const UBOOL bOldPreparing = bPreparingMove;
	ForgetPreparations();
	if (Pawn->findPathToward(SubGoal, SubGoal->Location, NULL, 0.f, 0) <= 0.f)
	{
		PendingMover = OldMover;
		bPreparingMove = bOldPreparing;
		return Otherwise;
	}
	if (!Pawn->ValidAnchor())
		return RouteCache[0];
	for (INT Index = 0; Index < MaxGoals && GoalList[Index] != RouteGoal; ++Index)
		if (!GoalList[Index])
		{
			GoalList[Index] = RouteGoal;
			break;
		}
	return ChoosePath(RouteCache[0], Chosen);
	unguard;
}

// Asks the first point of the way whether something else has to be done before. Chosen: the points that were asked already.
AActor* AController::ChoosePath(AActor* Step, AActor** Chosen)
{
	guard(AController::ChoosePath);
	for (INT Index = 0; Index < MaxGoals; ++Index)
	{
		if (Chosen[Index] && Chosen[Index] == Step)
			return Step;
		if (!Chosen[Index])
		{
			Chosen[Index] = Step;
			break;
		}
	}
	if (!Step || !Step->IsProbing(NAME_SpecialHandling) || !bCanDoSpecial || GoalList[MaxGoals - 1])
		return Step;
	AActor* const SubGoal = Step->eventSpecialHandling(Pawn);
	if (!SubGoal || SubGoal == Step)
		return Step;

	AMover* const OldMover = PendingMover;
	const UBOOL bOldPreparing = bPreparingMove;
	ForgetPreparations();
	if (Pawn->actorReachable(SubGoal))
		return SubGoal;
	PendingMover = OldMover;
	bPreparingMove = bOldPreparing;
	return PathToSubGoal(SubGoal, Step, Chosen);
	unguard;
}

// All that is satisfied with a place near a goal that cannot be reached.
INT AController::AcceptNearbyPath(AActor*)
{
	return 0;
}

INT AAIController::AcceptNearbyPath(AActor* Goal)
{
	return Goal && (Goal->IsAPawn() || Goal->Physics == PHYS_Falling);
}

// foreach RouteActors(class, actor)
void AController::execRouteActors(FFrame& Stack, RESULT_DECL)
{
	guard(AController::execRouteActors);
	P_GET_OBJECT(UClass, BaseClass);
	P_GET_ACTOR_REF(OutActor);
	P_FINISH;
	INT Index = 0;
	PRE_ITERATOR;
		*OutActor = NULL;
		while (Index < ARRAY_COUNT(RouteCache) && RouteCache[Index] && !*OutActor)
		{
			AActor* const Next = RouteCache[Index++];
			if (!BaseClass || Next->IsA(BaseClass))
				*OutActor = Next;
		}
		if (!*OutActor)
		{
			Stack.Code = &Stack.Node->Script(wEndOffset + 1);
			break;
		}
	POST_ITERATOR;
	unguardexec;
}
