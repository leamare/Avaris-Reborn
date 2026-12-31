// The kinds of navigation points and what is special about their paths.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) and
// OpenUT2k4 by GloriousEggroll and contributors (https://github.com/GloriousEggroll/OpenUT2k4, MIT License)
// were used as closest reference implementation.

#include "Engine.h"
#include "Navigation.h"

static void Report(INT Type, AActor* Actor, const TCHAR* Text)
{
	GWarn->MapCheck_Add(Type, Actor, Text);
}

static INT DistanceBetween(const AActor* A, const AActor* B)
{
	return appTrunc((A->Location - B->Location).Size());
}

/*-----------------------------------------------------------------------------
	Any point: while the game runs.
-----------------------------------------------------------------------------*/

UReachSpec* ANavigationPoint::GetReachSpecTo(const ANavigationPoint* Other) const
{
	for (INT Index = 0; Index < PathList.Num(); ++Index)
		if (PathList(Index) && PathList(Index)->End == Other)
			return PathList(Index);
	return NULL;
}

void ANavigationPoint::execIsForcedPathTo(FFrame& Stack, RESULT_DECL)
{
	P_GET_OBJECT(ANavigationPoint, Other);
	P_FINISH;
	const UReachSpec* const Path = Other ? GetReachSpecTo(Other) : NULL;
	*(UBOOL*)Result = Path && Path->IsForced();
}

// Forgets the last search.
void ANavigationPoint::ClearForPathFinding()
{
	previousPath = NULL;
	visitedWeight = UCONST_INFINITE_PATH_COST;
	bEndPoint = bTransientEndPoint;
	bTransientEndPoint = 0;
	cost = ExtraCost + FearCost;
	if (!ExtraCostRange.IsZero())
		cost += ExtraCostRange.GetRand();
}

// Notes in all points how long the way from here to them is, for objectives that many ask for.
void ANavigationPoint::SetObjectiveDistance(INT Index, FLOAT Distance)
{
	const FLOAT Unknown = 1000000.f;
	auto Shorten = [&](ANavigationPoint* Node, FLOAT Length) -> UBOOL
	{
		while (Node->ObjectiveDist.Num() <= Index)
			Node->ObjectiveDist.AddItem(Unknown);
		if (Node->ObjectiveDist(Index) <= Length)
			return 0;
		Node->ObjectiveDist(Index) = Length;
		return 1;
	};

	TArray<ANavigationPoint*> Changed;
	if (Shorten(this, Distance))
		Changed.AddItem(this);
	for (INT Next = 0; Next < Changed.Num(); ++Next)
	{
		ANavigationPoint* const Node = Changed(Next);
		for (INT PathIndex = 0; PathIndex < Node->PathList.Num(); ++PathIndex)
		{
			const UReachSpec* const Path = Node->PathList(PathIndex);
			if (Path && Path->End && !(Path->reachFlags & R_PROSCRIBED) && Path->Distance >= 0
				&& Shorten(Path->End, Node->ObjectiveDist(Index) + Path->Distance))
				Changed.AddItem(Path->End);
		}
	}
}

void ANavigationPoint::execSetObjectiveDistance(FFrame& Stack, RESULT_DECL)
{
	P_GET_INT(Index);
	P_FINISH;
	if (Index >= 0)
		SetObjectiveDistance(Index, 0.f);
}

/*-----------------------------------------------------------------------------
	Any point: in the editor.
-----------------------------------------------------------------------------*/

static void PathsAreOld(ANavigationPoint* Node)
{
	Node->bPathsChanged = 1;
	Node->Level->bPathsRebuilt = 0;
}

void ANavigationPoint::PostEditMove()	{ PathsAreOld(this); }
void ANavigationPoint::Spawned()		{ PathsAreOld(this); }

void ANavigationPoint::RemovePathsTo(const ANavigationPoint* Other)
{
	for (INT Index = PathList.Num() - 1; Index >= 0; --Index)
		if (PathList(Index) && PathList(Index)->End == Other)
		{
			PathList(Index)->End = NULL;
			PathList.Remove(Index);
		}
}

// Only the editor takes points away. In a game all of them stay.
void ANavigationPoint::Destroy()
{
	Super::Destroy();
	if (!GIsEditor || !GetLevel())
		return;

	Level->bPathsRebuilt = 0;
	for (INT Index = 0; Index < PathList.Num(); ++Index)
		if (PathList(Index))
			PathList(Index)->Start = NULL;
	for (INT Index = 0; Index < GetLevel()->Actors.Num(); ++Index)
		if (ANavigationPoint* const Node = Cast<ANavigationPoint>(GetLevel()->Actors(Index)))
			Node->RemovePathsTo(this);
}

UBOOL ANavigationPoint::IsCalled(FName Name)	{ return Name == GetFName(); }
UBOOL AInventorySpot::IsCalled(FName Name)		{ return Super::IsCalled(Name) || (markedItem && Name == markedItem->GetFName()); }
UBOOL AAIMarker::IsCalled(FName Name)			{ return Super::IsCalled(Name) || (markedScript && Name == markedScript->GetFName()); }
UBOOL ADoor::IsCalled(FName Name)				{ return Super::IsCalled(Name) || (MyDoor && Name == MyDoor->GetFName()); }

UBOOL ANavigationPoint::NeedsFloor() const
{
	return !bNotBased && !PhysicsVolume->bWaterVolume;
}

void ANavigationPoint::ClearPaths()
{
	PathList.Empty();
	nextNavigationPoint = nextOrdered = prevOrdered = previousPath = NULL;
}

// Puts the point onto what is below. It may stick in the floor a little, so a thin slice of it does the search.
void ANavigationPoint::FindBase()
{
	if (!GIsEditor)
		return;
	SetZone(1, 1);
	if (!NeedsFloor() || Region.ZoneNumber == 0)
		return;

	const FLOAT Radius = Min<FLOAT>(CollisionRadius, HUMANRADIUS);
	FCheckResult Hit(1.f);
	GetLevel()->SingleLineCheck(Hit, this, Location - FVector(0.f, 0.f, 2.f * CollisionHeight), Location, TRACE_AllBlocking, FVector(Radius, Radius, 1.f));
	const UBOOL IsFloor = Hit.Actor && Hit.Normal.Z > UCONST_MINFLOORZ;
	if (IsFloor)
		GetLevel()->FarMoveActor(this, Hit.Location + FVector(0.f, 0.f, CollisionHeight - 1.f), 0, 1, 0);
	SetBase(IsFloor ? Hit.Actor : NULL, Hit.Normal);
}

static UBOOL IsNamedIn(const FName (&Names)[4], ANavigationPoint* Node, UBOOL OnlyItself)
{
	for (INT Index = 0; Index < ARRAY_COUNT(Names); ++Index)
		if (OnlyItself ? Names[Index] == Node->GetFName() : Node->IsCalled(Names[Index]))
			return 1;
	return 0;
}

static void ReportPlace(ANavigationPoint* Node)
{
	if (!Node->Base && Node->NeedsFloor() && Node->GetClass()->ClassFlags & CLASS_Placeable)
		Report(MCTYPE_ERROR, Node, TEXT("There is no floor below this navigation point, or it is too steep"));
	if (Node->Base && Node->Base->bPathColliding)
		Report(MCTYPE_ERROR, Node, *FString::Printf(TEXT("A navigation point cannot stand on %s"), Node->Base->GetName()));
	if (Node->Region.ZoneNumber == 0)
		Report(MCTYPE_ERROR, Node, TEXT("This navigation point is inside a wall"));
}

void ANavigationPoint::AddPaths(AScout* Scout, UBOOL OnlyChanged)
{
	if (!OnlyChanged)
		bPathsChanged = 1;
	ReportPlace(this);

	UReachSpec* Spare = NULL;
	for (INT Index = 0; Index < GetLevel()->Actors.Num(); ++Index)
	{
		ANavigationPoint* const Other = Cast<ANavigationPoint>(GetLevel()->Actors(Index));
		if (!Other || Other == this || Other->bDeleteMe || Other->bNoAutoConnect || Other->bSourceOnly || !(bPathsChanged || Other->bPathsChanged))
			continue;

		const FVector Way = Other->Location - Location;
		if (Way.SizeSquared() < 72.f && Other->GetClass()->ClassFlags & CLASS_Placeable)
			Report(MCTYPE_WARNING, this, *FString::Printf(TEXT("This navigation point is almost in the same place as %s"), Other->GetName()));

		const UBOOL OutOfReach = Way.SizeSquared() > MAXPATHDISTSQ || (bOneWayPath && (Way | Rotation.Vector()) <= 0.f);
		if (!OutOfReach && IsNamedIn(ProscribedPaths, Other, 0))
		{
			// Stays in the list so that one can see it in the editor.
			UReachSpec::Add(this, Other, R_PROSCRIBED, 0);
			continue;
		}
		const UBOOL Forced = IsNamedIn(ForcedPaths, Other, 1);
		if (!Forced && (OutOfReach || bDestinationOnly))
			continue;

		// Most points cannot be reached, so the path that is tried out is used again.
		if (Spare)
		{
			Spare->End = Other;
			PathList.AddItem(Spare);
		}
		else
			Spare = UReachSpec::Add(this, Other, 0, 0);
		if (Spare->Measure(Scout) || Forced)
		{
			if (Forced)
			{
				Spare->reachFlags = R_FORCED;
				Spare->Distance = DistanceBetween(this, Other);
				Spare->WidenToCommonSize();
				Other->AcceptForcedPath(Scout, Spare);
			}
			Spare = NULL;
		}
		else
			PathList.Pop();
	}
	delete Spare;
}

/*-----------------------------------------------------------------------------
	Removing paths that others can do for.
-----------------------------------------------------------------------------*/

// Whether one can go on from a point to the end of a path without a long way round, when so much of the way is done already.
// All of it has to lead forward and to be as easy as the path itself.
static UBOOL LeadsTo(ANavigationPoint* Node, const UReachSpec* Direct, INT Done)
{
	const FLOAT MaxDetour = 1.2f;
	const FVector Forward = Direct->End->Location - Direct->Start->Location;
	auto IsGood = [&](const UReachSpec* Path)
	{
		return Done + Path->Distance < MaxDetour * Direct->Distance && Path->IsAsEasyAs(Direct);
	};

	if ((Forward | (Direct->End->Location - Node->Location)) >= 0.f)
		for (INT Index = 0; Index < Node->PathList.Num(); ++Index)
			if (Node->PathList(Index)->End == Direct->End && !(Node->PathList(Index)->reachFlags & R_PRUNED))
				return IsGood(Node->PathList(Index));

	for (INT Index = 0; Index < Node->PathList.Num(); ++Index)
	{
		const UReachSpec* const Path = Node->PathList(Index);
		if (!(Path->reachFlags & R_PRUNED) && Path->Distance > 0 && Path->End != Direct->Start && IsGood(Path)
			&& (Forward | (Path->End->Location - Node->Location)) > 0.f && LeadsTo(Path->End, Direct, Done + Path->Distance))
			return 1;
	}
	return 0;
}

// What is between unchanged points was looked at before.
void ANavigationPoint::DropNeedlessPaths()
{
	for (INT Index = 0; Index < PathList.Num(); ++Index)
	{
		UReachSpec* const Direct = PathList(Index);
		if (!bPathsChanged && !Direct->End->bPathsChanged)
			continue;
		for (INT First = 0; First < PathList.Num(); ++First)
		{
			const UReachSpec* const Other = PathList(First);
			if (First != Index && !(Other->reachFlags & R_PRUNED) && Other->IsAsEasyAs(Direct) && LeadsTo(Other->End, Direct, Other->Distance))
			{
				Direct->reachFlags |= R_PRUNED;
				break;
			}
		}
	}
	for (INT Index = PathList.Num() - 1; Index >= 0; --Index)
		if (PathList(Index)->reachFlags & R_PRUNED)
			PathList.Remove(Index);
	PathList.Shrink();
}

/*-----------------------------------------------------------------------------
	Reviewing.
-----------------------------------------------------------------------------*/

// Whether a way leads to a point. What counts is how far it is to the last point before it.
static UBOOL HasWay(ANavigationPoint* From, const ANavigationPoint* To, FLOAT MaxLength, ANavigationPoint* Avoid = NULL)
{
	if (From == To)
		return 1;
	for (ANavigationPoint* Node = From->Level->NavigationPointList; Node; Node = Node->nextNavigationPoint)
		Node->visitedWeight = MAXINT;

	TArray<ANavigationPoint*> Changed;
	if (Avoid)
		Avoid->visitedWeight = 0;
	From->visitedWeight = 0;
	Changed.AddItem(From);
	for (INT Next = 0; Next < Changed.Num(); ++Next)
	{
		ANavigationPoint* const Node = Changed(Next);
		if (Node->visitedWeight >= MaxLength)
			continue;
		for (INT Index = 0; Index < Node->PathList.Num(); ++Index)
		{
			const UReachSpec* const Path = Node->PathList(Index);
			if (Path->reachFlags & R_PROSCRIBED || Path->Distance <= 1)
				continue;
			if (Path->End == To)
				return 1;
			const INT Length = Node->visitedWeight + Path->Distance;
			if (Length < Path->End->visitedWeight)
			{
				Path->End->visitedWeight = Length;
				Changed.AddItem(Path->End);
			}
		}
	}
	return 0;
}

static UBOOL HasOtherWay(ANavigationPoint* Node, const UReachSpec* Path)
{
	for (INT Index = 0; Index < Node->PathList.Num(); ++Index)
	{
		const UReachSpec* const First = Node->PathList(Index);
		if (First->Distance < 700 && HasWay(First->End, Path->End, Max(1.25f * (Path->Distance - First->Distance), 700.f), Node))
			return 1;
	}
	return 0;
}

void ANavigationPoint::ReviewPaths()
{
	if (bMustBeReachable)
		for (ANavigationPoint* Node = Level->NavigationPointList; Node; Node = Node->nextNavigationPoint)
			if (!HasWay(Node, this, 10000000.f))
				Report(MCTYPE_ERROR, Node, *FString::Printf(TEXT("No way leads from here to %s"), GetName()));

	for (INT Index = 0; Index < PathList.Num(); ++Index)
	{
		const UReachSpec* const Path = PathList(Index);
		if (!(Path->reachFlags & R_PROSCRIBED) && Path->Distance <= 1)
			Report(MCTYPE_ERROR, this, *FString::Printf(TEXT("The path to %s has no length"), Path->End->GetName()));

		const UBOOL IsWalk = !(Path->reachFlags & (R_PROSCRIBED | R_FORCED | R_JUMP));
		if (IsWalk && Path->Distance > 1000 && Abs(Location.Z - Path->End->Location.Z) < 500.f && !HasOtherWay(this, Path))
			Report(MCTYPE_WARNING, this, *FString::Printf(TEXT("It is far to %s, a PathNode in between would help"), Path->End->GetName()));
	}
}

// From where a bot can walk to a PathNode it should come back too, or else it needs to jump.
void APathNode::ReviewPaths()
{
	for (INT Index = 0; Index < PathList.Num(); ++Index)
	{
		APathNode* const Other = Cast<APathNode>(PathList(Index)->End);
		if (!Other || PathList(Index)->reachFlags & R_PROSCRIBED)
			continue;
		UBOOL Returns = 0;
		for (INT Back = 0; Back < Other->PathList.Num() && !Returns; ++Back)
			Returns = Other->PathList(Back)->End == this && !(Other->PathList(Back)->reachFlags & R_PROSCRIBED);
		if (!Returns && !HasWay(Other, this, 1.8f * (Location - Other->Location).Size()))
			Report(MCTYPE_ERROR, this, *FString::Printf(TEXT("There is no way back from %s, this should be a JumpDest"), Other->GetName()));
	}
	Super::ReviewPaths();
}

void AJumpDest::ReviewPaths()
{
	UBOOL HasForcedPath = bOptionalJumpDest;
	for (ANavigationPoint* Node = Level->NavigationPointList; Node && !HasForcedPath; Node = Node->nextNavigationPoint)
		for (INT Index = 0; Index < Node->PathList.Num() && !HasForcedPath; ++Index)
			HasForcedPath = Node != this && Node->PathList(Index)->End == this && Node->PathList(Index)->IsForced();
	if (!HasForcedPath)
		Report(MCTYPE_WARNING, this, TEXT("No forced path leads to this JumpDest"));
	Super::ReviewPaths();
}

/*-----------------------------------------------------------------------------
	Jumps.
-----------------------------------------------------------------------------*/

void AJumpDest::ClearPaths()
{
	Super::ClearPaths();
	NumUpstreamPaths = 0;
}

// Computes how to jump off at the other end.
void AJumpDest::AcceptForcedPath(AScout* Scout, UReachSpec* Path)
{
	const INT Slot = NumUpstreamPaths;
	if (Slot >= ARRAY_COUNT(UpstreamPaths))
	{
		Report(MCTYPE_ERROR, this, TEXT("A JumpDest can take 8 paths, here are more"));
		return;
	}
	++NumUpstreamPaths;
	UpstreamPaths[Slot] = Path;
	NeededJump[Slot] = FVector(0.f, 0.f, 1.1f * TESTJUMPZ);

	const FVector From = Path->Start->Location;
	Scout->SetCollisionSize(HUMANRADIUS, HUMANHEIGHT);
	Scout->GroundSpeed = TESTGROUNDSPEED;
	Scout->JumpZ = 10000.f;
	if (GetLevel()->FarMoveActor(Scout, From))
	{
		CalculatedGravityZ[Slot] = Scout->GetGravity().Z;
		NeededJump[Slot] = Scout->SuggestJumpVelocity(Location, TESTGROUNDSPEED, 0.f);
	}
	Scout->JumpZ = TESTJUMPZ;

	if (From.Z > Location.Z)
		Path->MaxLandingVelocity = appTrunc(appSqrt(2.f * Abs(GetGravity().Z) * (From.Z - Location.Z)));
}

// A flight can lead through items and points. They get paths too, because the pawn will be there.
static void AddPathsAlongFlight(AJumpPad* Pad, AScout* Scout)
{
	const FVector Gravity = Pad->GetGravity();
	const FLOAT EndZ = Pad->JumpTarget->Location.Z;
	FVector Place = Pad->Location, Speed = Pad->JumpVelocity;
	const FLOAT Rise = Abs(Speed.Z), Run = Speed.Size2D();
	const FLOAT Step = 2.f * (Rise > Run ? Scout->CollisionHeight / Rise : Scout->CollisionRadius / Run);
	if (Gravity.Z >= 0.f || Step <= 0.f)
		return;

	while (Speed.Z > 0.f || Place.Z > EndZ)
	{
		Place += Speed * Step;
		Speed += Gravity * Step;

		FMemMark Mark(GMem);
		FCheckResult* Hit = Pad->GetLevel()->Hash->ActorPointCheck(GMem, Place, Scout->GetCylinderExtent(), TRACE_AllColliding, 0, 0);
		for (; Hit; Hit = Hit->GetNext())
		{
			AActor* const Actor = Hit->Actor;
			if (!Actor || Actor == Pad || Actor->bBlockActors)
				continue;
			const APickup* const Item = Cast<APickup>(Actor);
			ANavigationPoint* const Node = Item ? Item->MyMarker : Cast<ANavigationPoint>(Actor);
			if (!Node || Pad->GetReachSpecTo(Node))
				continue;
			UReachSpec* const Path = UReachSpec::Add(Pad, Node, R_FORCED, DistanceBetween(Pad, Node));
			Path->WidenToCommonSize();
			Node->AcceptForcedPath(Scout, Path);
		}
		Mark.Pop();
	}
}

void AJumpPad::AddPaths(AScout* Scout, UBOOL OnlyChanged)
{
	Super::AddPaths(Scout, OnlyChanged);

	Scout->SetCollisionSize(HUMANRADIUS, HUMANHEIGHT);
	Scout->JumpZ = 10000.f;
	if (PathList.Num() && GetLevel()->FarMoveActor(Scout, Location))
	{
		// The time grows with the difference in height, and the speed follows from it.
		JumpTarget = PathList(0)->End;
		const FLOAT Gravity = GetGravity().Z;
		const FVector Way = JumpTarget->Location - Location;
		const FLOAT Time = 2.5f * JumpZModifier * appSqrt(Abs(Way.Z / Gravity));
		JumpVelocity = Way / Time;
		JumpVelocity.Z -= 0.5f * Gravity * Time;
		AddPathsAlongFlight(this, Scout);
	}
	else
	{
		Report(MCTYPE_ERROR, this, TEXT("This JumpPad needs a forced path to where it throws"));
		JumpVelocity = FVector(0.f, 0.f, 3.f * TESTJUMPZ);
	}
	Scout->JumpZ = TESTJUMPZ;
}

/*-----------------------------------------------------------------------------
	Teleporters and starts.
-----------------------------------------------------------------------------*/

void ATeleporter::AddPaths(AScout* Scout, UBOOL OnlyChanged)
{
	if (!OnlyChanged)
		bPathsChanged = 1;
	for (INT Index = 0; Index < GetLevel()->Actors.Num(); ++Index)
	{
		ATeleporter* const Other = Cast<ATeleporter>(GetLevel()->Actors(Index));
		if (Other && Other != this && Other->Tag != NAME_None && URL == *Other->Tag && (bPathsChanged || Other->bPathsChanged))
		{
			UReachSpec* const Path = UReachSpec::Add(this, Other, R_SPECIAL, 100);
			Path->CollisionRadius = Path->CollisionHeight = MAXCOMMONRADIUS;
			break;
		}
	}
	Super::AddPaths(Scout, OnlyChanged);
}

void APlayerStart::AddPaths(AScout* Scout, UBOOL OnlyChanged)
{
	Super::AddPaths(Scout, OnlyChanged);
	Scout->SetCollisionSize(HUMANRADIUS, HUMANHEIGHT);
	if (!GetLevel()->FarMoveActor(Scout, Location, 1))
		Report(MCTYPE_ERROR, this, TEXT("A player has no room at this PlayerStart"));
}

/*-----------------------------------------------------------------------------
	Lifts.
-----------------------------------------------------------------------------*/

void ALiftCenter::FindBase()
{
	if (!GIsEditor || LiftTag == NAME_None)
		return;

	MyLift = NULL;
	for (INT Index = 0; Index < GetLevel()->Actors.Num(); ++Index)
	{
		AMover* const Lift = Cast<AMover>(GetLevel()->Actors(Index));
		if (!Lift || Lift->Tag != LiftTag)
			continue;
		if (MyLift)
		{
			Report(MCTYPE_ERROR, MyLift, *FString::Printf(TEXT("%s has the same tag as this lift"), Lift->GetName()));
			Report(MCTYPE_ERROR, Lift, *FString::Printf(TEXT("%s has the same tag as this lift"), MyLift->GetName()));
			return;
		}
		MyLift = Lift;
		MyLift->myMarker = this;
		SetBase(MyLift);
		LiftOffset = Location - MyLift->Location;
	}
}

// The position of the lift from which one can step over to an exit, or -1.
INT ALiftCenter::KeyFrameOf(ALiftExit* Exit)
{
	INT Best = -1;
	FLOAT BestDistance = 1000000.f;
	for (INT Key = 0; Key < MyLift->NumKeys; ++Key)
	{
		const FVector Place = MyLift->Location + MyLift->KeyPos[Key] + LiftOffset;
		const FLOAT Distance = (Place - Exit->Location).Size2D();
		if (Abs(Place.Z - Exit->Location.Z) >= UCONST_MAXSTEPHEIGHT || Distance >= BestDistance)
			continue;
		FCheckResult Hit(1.f);
		GetLevel()->SingleLineCheck(Hit, Exit, Place, Exit->Location, TRACE_World, FVector(CollisionRadius, CollisionRadius, 1.f));
		if (Hit.Time == 1.f)
		{
			Best = Key;
			BestDistance = Distance;
		}
	}
	return Best;
}

void ALiftCenter::AddPaths(AScout* Scout, UBOOL OnlyChanged)
{
	const INT RideDistance = 500;

	if (!OnlyChanged)
		bPathsChanged = 1;
	FindBase();
	MyLift = Cast<AMover>(Base);
	if (!MyLift)
		Report(MCTYPE_WARNING, this, TEXT("This LiftCenter has no lift"));
	else
	{
		if (MyLift->Tag != LiftTag)
			Report(MCTYPE_WARNING, this, TEXT("LiftTag is not the tag of the lift below"));
		if (MyLift->InitialState == AMover::StaticClass()->GetDefaultActor()->InitialState)
			Report(MCTYPE_ERROR, this, TEXT("A lift for bots cannot be in the state BumpOpenTimed"));
	}

	INT NumExits = 0;
	for (INT Index = 0; Index < GetLevel()->Actors.Num(); ++Index)
	{
		ALiftExit* const Exit = Cast<ALiftExit>(GetLevel()->Actors(Index));
		if (!Exit || Exit->LiftTag != LiftTag)
			continue;
		++NumExits;
		if (!bPathsChanged && !Exit->bPathsChanged)
			continue;

		Exit->MyLift = MyLift;
		if (Exit->SuggestedKeyFrame != 255)
			Exit->KeyFrame = Exit->SuggestedKeyFrame;
		else if (MyLift)
		{
			const INT Key = KeyFrameOf(Exit);
			if (Key >= 0)
				Exit->KeyFrame = Key;
			else
				Report(MCTYPE_WARNING, Exit, TEXT("The lift comes to no place from where one can step over to this LiftExit"));
		}

		// The lift goes to the exit while the paths are tried out.
		const FVector Home = MyLift ? MyLift->Location : FVector(0.f, 0.f, 0.f);
		if (MyLift)
			GetLevel()->FarMoveActor(MyLift, Home + MyLift->KeyPos[Exit->KeyFrame], 0, 1, 1);
		UReachSpec* const Out = UReachSpec::Add(this, Exit, 0, 0);
		Out->Measure(Scout);
		UReachSpec* const In = UReachSpec::Add(Exit, this, 0, 0);
		const UBOOL CanEnter = In->Measure(Scout);
		if (MyLift)
			GetLevel()->FarMoveActor(MyLift, Home, 0, 1, 1);

		for (UReachSpec* Path : { Out, In })
		{
			Path->WidenToCommonSize();
			Path->reachFlags = R_SPECIAL;
			Path->Distance = RideDistance;
		}
		// Not everybody can come down to the lift from where one only gets by a jump off it.
		if (Exit->bLiftJumpExit && !CanEnter)
			Exit->PathList.Pop();
	}
	if (!NumExits)
		Report(MCTYPE_ERROR, this, TEXT("This LiftCenter has no LiftExits"));
}

/*-----------------------------------------------------------------------------
	Doors.
-----------------------------------------------------------------------------*/

// Finds the movers. The ones of a group move together, so all of them belong to the first one.
void ADoor::PreparePaths()
{
	if (DoorTag == NAME_None)
		return;

	MyDoor = NULL;
	for (INT Index = 0; Index < GetLevel()->Actors.Num(); ++Index)
	{
		AMover* const Mover = Cast<AMover>(GetLevel()->Actors(Index));
		const UBOOL SameGroup = Mover && MyDoor && MyDoor->ReturnGroup != NAME_None && Mover->ReturnGroup == MyDoor->ReturnGroup;
		if (!Mover || (Mover->Tag != DoorTag && !SameGroup))
			continue;

		Mover->myMarker = this;
		if (!MyDoor)
		{
			MyDoor = Mover;
			MyDoor->Leader = MyDoor;
			MyDoor->Follower = NULL;
			continue;
		}
		if (!SameGroup)
		{
			Report(MCTYPE_ERROR, MyDoor, *FString::Printf(TEXT("%s has the same tag as this door"), Mover->GetName()));
			Report(MCTYPE_ERROR, Mover, *FString::Printf(TEXT("%s has the same tag as this door"), MyDoor->GetName()));
		}
		Mover->Leader = MyDoor;
		Mover->Follower = MyDoor->Follower;
		MyDoor->Follower = Mover;
	}
	if (!MyDoor)
		Report(MCTYPE_WARNING, this, TEXT("No mover has the tag of this Door"));
}

void ADoor::PrePath()
{
	for (AMover* Mover = MyDoor; Mover; Mover = Mover->Follower)
		if (Mover->bCollideActors && Mover->bBlockActors)
		{
			Mover->SetCollision(0, Mover->bBlockActors, Mover->bBlockPlayers);
			bTempNoCollide = 1;
		}
}

void ADoor::PostPath()
{
	if (!bTempNoCollide)
		return;
	bTempNoCollide = 0;
	for (AMover* Mover = MyDoor; Mover; Mover = Mover->Follower)
		Mover->SetCollision(1, Mover->bBlockActors, Mover->bBlockPlayers);
}

void ADoor::FindBase()
{
	if (!GIsEditor)
		return;
	PrePath();
	Super::FindBase();
	PostPath();
}

// Bots have to know on which paths they need the door.
void ADoor::FinishPaths()
{
	for (INT Index = 0; Index < PathList.Num(); ++Index)
		PathList(Index)->reachFlags |= R_DOOR;
	for (ANavigationPoint* Node = Level->NavigationPointList; Node; Node = Node->nextNavigationPoint)
		for (INT Index = 0; Index < Node->PathList.Num(); ++Index)
			if (Node->PathList(Index)->End == this)
				Node->PathList(Index)->reachFlags |= R_DOOR;
}

AActor* AActor::AssociatedLevelGeometry()						{ return bWorldGeometry ? this : NULL; }
UBOOL AActor::HasAssociatedLevelGeometry(AActor* Other)			{ return bWorldGeometry && Other == this; }

AActor* ADoor::AssociatedLevelGeometry()						{ return MyDoor; }
UBOOL ADoor::HasAssociatedLevelGeometry(AActor* Other)
{
	AMover* Mover = MyDoor;
	while (Mover && Mover != Other)
		Mover = Mover->Follower;
	return Mover != NULL;
}

/*-----------------------------------------------------------------------------
	Markers: points for things that are none themselves. The editor makes and removes them.
-----------------------------------------------------------------------------*/

INT ANavigationPoint::AddMyMarker(AActor*)
{
	return 1;
}

INT APathNode::AddMyMarker(AActor*)
{
	Level->bHasPathNodes = 1;
	return 1;
}

template <class T> static T* AddMarker(AActor* Actor, AActor* Helper, UClass* Class)
{
	AScout* const Scout = Cast<AScout>(Helper);
	if (!Scout)
		return NULL;
	Scout->StandAt(Actor);
	return Cast<T>(Actor->GetLevel()->SpawnActor(Class, NAME_None, Scout->Location));
}

INT APickup::AddMyMarker(AActor* Helper)
{
	AInventorySpot* const Spot = AddMarker<AInventorySpot>(this, Helper, AInventorySpot::StaticClass());
	if (!Spot)
		return 0;
	Spot->markedItem = this;
	MyMarker = Spot;
	return 1;
}

INT AMover::AddMyMarker(AActor* Helper)
{
	ADoor* const Door = bAutoDoor ? AddMarker<ADoor>(this, Helper, FindObjectChecked<UClass>(ANY_PACKAGE, TEXT("AutoDoor"))) : NULL;
	if (!Door)
		return 0;
	Door->MyDoor = this;
	Door->DoorTag = Tag;
	myMarker = Door;
	return 1;
}

INT AAIScript::AddMyMarker(AActor* Helper)
{
	AAIMarker* const Marker = bNavigate ? AddMarker<AAIMarker>(this, Helper, AAIMarker::StaticClass()) : NULL;
	if (!Marker)
		return 0;
	Marker->markedScript = this;
	myMarker = Marker;
	return 1;
}

void APickup::ClearMarker()		{ MyMarker = NULL; }
void AMover::ClearMarker()		{ myMarker = NULL; }
void AAIScript::ClearMarker()	{ myMarker = NULL; }
