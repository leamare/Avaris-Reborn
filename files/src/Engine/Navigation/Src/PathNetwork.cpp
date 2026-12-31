// Builds the network of paths of a level for the editor.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) and
// OpenUT2k4 by GloriousEggroll and contributors (https://github.com/GloriousEggroll/OpenUT2k4, MIT License)
// were used as closest reference implementation.

#include "Engine.h"
#include "Navigation.h"

namespace
{
	// The window that shows how far the work is.
	struct FProgress
	{
		const TCHAR*	Text;
		INT				Total, Done;

		explicit FProgress(const TCHAR* InText, INT InTotal) : Text(InText), Total(InTotal), Done(0)	{ GWarn->BeginSlowTask(Text, 1); }
		~FProgress()																					{ GWarn->EndSlowTask(); }
		// The window takes longer to draw than most steps last, so it only sees whole parts of a hundred.
		void Step()
		{
			if (++Done * 100 / Total != (Done - 1) * 100 / Total)
				GWarn->StatusUpdatef(Done, Total, TEXT("%s"), Text);
		}
	};
}

static void Report(INT Type, AActor* Actor, const TCHAR* Text)
{
	GWarn->MapCheck_Add(Type, Actor, Text);
}

/*-----------------------------------------------------------------------------
	FScoutVisit.
-----------------------------------------------------------------------------*/

static UBOOL IsInTheWay(const AActor* Actor)
{
	return Actor->bBlockActors && Actor->bCollideActors && !Actor->bStatic && !Actor->bPathColliding;
}

FScoutVisit::FScoutVisit(ULevel* InLevel) : Scout(NULL), Level(InLevel)
{
	Scout = CastChecked<AScout>(Level->SpawnActor(AScout::StaticClass()));
	Scout->Controller = (AController*)Level->SpawnActor(AAIController::StaticClass());
	Scout->SetCollision(1, 1, 1);
	Scout->bCollideWorld = 1;
	Scout->SetZone(1, 1);
	Scout->PhysicsVolume = Level->GetLevelInfo()->GetDefaultPhysicsVolume();
	Scout->SetVolumes();
	Scout->ResetAbilities();

	for (INT Index = 0; Index < Level->Actors.Num(); ++Index)
		if (AActor* const Actor = Level->Actors(Index))
		{
			Actor->bPathTemp = !Actor->bDeleteMe && IsInTheWay(Actor);
			if (Actor->bPathTemp)
				Actor->SetCollision(0, Actor->bBlockActors, Actor->bBlockPlayers);
		}
}

FScoutVisit::~FScoutVisit()
{
	for (INT Index = 0; Index < Level->Actors.Num(); ++Index)
	{
		AActor* const Actor = Level->Actors(Index);
		if (Actor && Actor->bPathTemp)
		{
			Actor->bPathTemp = 0;
			Actor->SetCollision(1, Actor->bBlockActors, Actor->bBlockPlayers);
		}
	}
	Level->DestroyActor(Scout->Controller);
	Level->DestroyActor(Scout);
}

/*-----------------------------------------------------------------------------
	Building.
-----------------------------------------------------------------------------*/

#define FOR_EACH_NODE(Node) \
	for (ANavigationPoint* Node = Level->GetLevelInfo()->NavigationPointList; Node; Node = Node->nextNavigationPoint)

// The points that the editor makes for items and doors cannot be placed by hand.
static UBOOL IsMarker(const ANavigationPoint* Node)
{
	return !(Node->GetClass()->ClassFlags & CLASS_Placeable);
}

void FPathNetwork::Clear()
{
	ALevelInfo* const Info = Level->GetLevelInfo();
	Info->NavigationPointList = NULL;
	Info->bPathsRebuilt = 0;

	FProgress Progress(TEXT("Removing paths"), Level->Actors.Num());
	for (INT Index = 0; Index < Level->Actors.Num(); ++Index)
	{
		Progress.Step();
		AActor* const Actor = Level->Actors(Index);
		ANavigationPoint* const Node = Cast<ANavigationPoint>(Actor);
		if (Node && IsMarker(Node))
			Level->DestroyActor(Node);
		else if (Node)
			Node->ClearPaths();
		else if (Actor)
			Actor->ClearMarker();
	}
}

// Links all points of the level, the last one first.
void FPathNetwork::ListNodes()
{
	ANavigationPoint*& List = Level->GetLevelInfo()->NavigationPointList;
	List = NULL;
	for (INT Index = 0; Index < Level->Actors.Num(); ++Index)
	{
		ANavigationPoint* const Node = Cast<ANavigationPoint>(Level->Actors(Index));
		if (Node && !Node->bDeleteMe)
		{
			Node->nextNavigationPoint = List;
			List = Node;
		}
	}
}

// The part that is the same for all points and for the changed ones. The points know themselves whether they changed.
void FPathNetwork::Finish(AScout* Scout)
{
	INT NumNodes = 0;
	FOR_EACH_NODE(Node)
	{
		Node->PreparePaths();
		++NumNodes;
	}
	{
		FProgress Progress(TEXT("Trying out paths"), NumNodes);
		FOR_EACH_NODE(Node)
		{
			Progress.Step();
			Node->AddPaths(Scout, 1);
		}
	}
	FOR_EACH_NODE(Node)
		Node->FinishPaths();
	{
		FProgress Progress(TEXT("Removing needless paths"), NumNodes);
		FOR_EACH_NODE(Node)
		{
			Progress.Step();
			Node->DropNeedlessPaths();
		}
	}
	FOR_EACH_NODE(Node)
		Node->bPathsChanged = 0;
}

static void CheckActors(ULevel* Level)
{
	for (INT Index = 0; Index < Level->Actors.Num(); ++Index)
		if (Level->Actors(Index))
			Level->Actors(Index)->CheckForErrors();
	GWarn->MapCheck_ShowConditionally();
}

// Gives all points their place, but no paths yet.
void FPathNetwork::AddMarkers(AScout* Scout)
{
	Level->GetLevelInfo()->bHasPathNodes = 0;
	// The markers come to the end of the list and get their turn too.
	for (INT Index = 0; Index < Level->Actors.Num(); ++Index)
		if (Level->Actors(Index))
			Level->Actors(Index)->AddMyMarker(Scout);
	for (INT Index = 0; Index < Level->Actors.Num(); ++Index)
	{
		ANavigationPoint* const Node = Cast<ANavigationPoint>(Level->Actors(Index));
		if (Node && !Node->bDeleteMe)
		{
			Node->bPathsChanged = 1;
			Node->FindBase();
		}
	}
	ListNodes();
}

void FPathNetwork::Connect()
{
	Clear();
	GWarn->MapCheck_Clear();
	{
		FScoutVisit Visit(Level);
		AddMarkers(Visit.Scout);
		Finish(Visit.Scout);
	}
	Level->GetLevelInfo()->bPathsRebuilt = 1;
	CheckActors(Level);
}

// An item that is new or was moved needs a marker in the right place.
static void RenewMarker(ULevel* Level, AScout* Scout, AActor* Actor)
{
	APickup* const Item = Cast<APickup>(Actor);
	AAIScript* const Script = Cast<AAIScript>(Actor);
	AMover* const Mover = Cast<AMover>(Actor);
	ANavigationPoint* const Marker = Item ? Item->MyMarker : Script ? (ANavigationPoint*)Script->myMarker : Mover && Mover->bAutoDoor ? Mover->myMarker : NULL;
	if (Marker && !Marker->bDeleteMe)
	{
		if ((Marker->Location - Actor->Location).Size2D() < COMMONRADIUS || !IsMarker(Marker))
			return;
		Level->DestroyActor(Marker);
	}
	if (Item || Script || Mover)
		Actor->AddMyMarker(Scout);
}

void FPathNetwork::ConnectChanged()
{
	if (!Level->GetLevelInfo()->NavigationPointList)
	{
		Connect();
		return;
	}
	GWarn->MapCheck_Clear();
	{
		FScoutVisit Visit(Level);
		const INT NumActors = Level->Actors.Num();
		for (INT Index = 0; Index < NumActors; ++Index)
		{
			AActor* const Actor = Level->Actors(Index);
			if (Actor && !Actor->bDeleteMe && !Actor->IsA(ANavigationPoint::StaticClass()))
				RenewMarker(Level, Visit.Scout, Actor);
		}
		ListNodes();

		// Jumps are computed for both ends, so a forced path is always built again with all that hangs on it.
		for (UBOOL Again = 1; Again; )
		{
			Again = 0;
			FOR_EACH_NODE(Node)
				for (INT Index = 0; Index < Node->PathList.Num(); ++Index)
				{
					UReachSpec* const Path = Node->PathList(Index);
					if (Path && Path->End && Path->IsForced() && !Path->End->bPathsChanged != !Node->bPathsChanged)
						Path->End->bPathsChanged = Node->bPathsChanged = Again = 1;
				}
		}

		FOR_EACH_NODE(Node)
			if (!Node->bPathsChanged)
				for (INT Index = Node->PathList.Num() - 1; Index >= 0; --Index)
					if (!Node->PathList(Index) || !Node->PathList(Index)->End || Node->PathList(Index)->End->bPathsChanged)
						Node->PathList.Remove(Index);
		FOR_EACH_NODE(Node)
			if (Node->bPathsChanged)
			{
				ANavigationPoint* const Next = Node->nextNavigationPoint;
				Node->ClearPaths();
				Node->nextNavigationPoint = Next;
				Node->FindBase();
			}
		Finish(Visit.Scout);
	}
	Level->GetLevelInfo()->bPathsRebuilt = 1;
	CheckActors(Level);
}

INT FPathNetwork::RemovePlacedNodes()
{
	INT NumRemoved = 0;
	for (INT Index = 0; Index < Level->Actors.Num(); ++Index)
	{
		ANavigationPoint* const Node = Cast<ANavigationPoint>(Level->Actors(Index));
		if (Node && Node->bAutoBuilt && !Node->bDeleteMe)
		{
			Level->DestroyActor(Node);
			++NumRemoved;
		}
	}
	ListNodes();
	Level->GetLevelInfo()->bPathsRebuilt = 0;
	return NumRemoved;
}

/*-----------------------------------------------------------------------------
	Reviewing.
-----------------------------------------------------------------------------*/

static void ReviewMover(AMover* Mover)
{
	if (Mover->bNoAIRelevance)
		return;
	if (!Mover->myMarker)
	{
		Report(MCTYPE_ERROR, Mover, TEXT("Bots know nothing about this mover, it has no navigation point"));
		return;
	}
	ALiftCenter* const Center = Cast<ALiftCenter>(Mover->myMarker);
	if (Center && Center->LiftTag != Mover->Tag)
		Report(MCTYPE_ERROR, Center, TEXT("The lift below this LiftCenter has a tag that is not its LiftTag"));
	if (Center && Center->Base != Mover)
		Report(MCTYPE_ERROR, Center, TEXT("This LiftCenter does not stand on its lift"));
}

void FPathNetwork::Review()
{
	GWarn->MapCheck_Clear();
	if (!Level || !Level->GetLevelInfo() || !Level->GetLevelInfo()->NavigationPointList)
	{
		Report(MCTYPE_ERROR, NULL, TEXT("There are no paths to review. Build them first."));
		GWarn->MapCheck_ShowConditionally();
		return;
	}

	INT NumNodes = 0, NumStarts = 0;
	FOR_EACH_NODE(Node)
	{
		++NumNodes;
		NumStarts += Node->IsA(APlayerStart::StaticClass());
	}
	if (NumStarts < 16)
		Report(MCTYPE_ERROR, Level->GetLevelInfo()->NavigationPointList, *FString::Printf(TEXT("The level has %i PlayerStarts, a full match needs 16"), NumStarts));

	{
		FProgress Progress(TEXT("Reviewing paths"), NumNodes);
		FOR_EACH_NODE(Node)
		{
			Progress.Step();
			Node->ReviewPaths();
		}
	}
	for (INT Index = 0; Index < Level->Actors.Num(); ++Index)
	{
		AActor* const Actor = Level->Actors(Index);
		if (AMover* const Mover = Cast<AMover>(Actor))
			ReviewMover(Mover);
		else if (Actor && Actor->IsA(APickup::StaticClass()) && !(Actor->GetClass()->ClassFlags & CLASS_Placeable))
			Report(MCTYPE_WARNING, Actor, TEXT("An item of this class should come from a PickupBase"));
	}
	GWarn->MapCheck_ShowConditionally();
}
