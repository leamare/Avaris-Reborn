// Puts navigation points on the floor of a level by itself. A pawn walks over the whole floor in a grid, then the points go
// to where they see the most of it.
//
// OpenUT2k4 by GloriousEggroll and contributors (https://github.com/GloriousEggroll/OpenUT2k4, MIT License)
// was used as closest reference implementation.

#include "Engine.h"
#include "Navigation.h"

#include <algorithm>
#include <map>
#include <tuple>

namespace
{
	// A place on the floor where a pawn can stand.
	struct FSpot
	{
		FVector				Place;
		INT					Next[8];		// Where one gets from here in each direction, or -1.
		INT					Openness;		// Steps to the nearest wall or ledge.
		INT					NumUncovered;	// Of the spots around, how many have no point yet.
		UBOOL				Covered;
	};

	class FFloor
	{
	public:
		explicit FFloor(ULevel* InLevel) : Scout(NULL), Level(InLevel) {}

		AScout*				Scout;			// Only there while a FScoutVisit lasts.

		void Explore();
		void ChoosePlaces();
		INT JoinParts();
		INT JoinByJumps();

	private:
		enum { StepSize = 128, MaxSpots = 60000, MaxOpenness = 4, MinUncovered = 6 };
		static constexpr FLOAT CoverRadius = 600.f;

		ULevel*				Level;
		TArray<FSpot>		Spots;
		TArray<ANavigationPoint*> Nodes;		// Their visitedWeight is the index here.
		TArray<INT>			Owners;				// Of each spot, the point from where one gets there first, or -1.
		std::map<std::tuple<INT, INT, INT>, INT> Cells;

		static INT CellOf(FLOAT Coordinate)			{ return appFloor(Coordinate / StepSize); }
		static FLOAT CentreOf(INT Cell)				{ return (Cell + 0.5f) * StepSize; }

		INT FindSpot(const FVector& Place) const;
		INT AddSpot(const FVector& Place);
		UBOOL WalkTo(FLOAT X, FLOAT Y);
		void MeasureOpenness();
		void DropTraps(INT NumStarts);
		template <class T> void ForSpotsAround(const FVector& Place, T Visit);
		UBOOL CanWalk(const FVector& From, const FVector& To);
		void Cover(const FVector& Place);
		UBOOL PlaceNode(const FVector& Place);
		ANavigationPoint* NodeNear(const FVector& Place) const;
		void ListNodes();
		void FindOwners();
	};
}

// Floors of different storeys lie further apart than half a body.
INT FFloor::FindSpot(const FVector& Place) const
{
	const INT X = CellOf(Place.X), Y = CellOf(Place.Y), Z = appFloor(Place.Z / HUMANHEIGHT);
	for (INT Storey : { Z, Z - 1, Z + 1 })
	{
		const auto Found = Cells.find(std::make_tuple(X, Y, Storey));
		if (Found != Cells.end() && Abs(Spots(Found->second).Place.Z - Place.Z) < HUMANHEIGHT)
			return Found->second;
	}
	return -1;
}

INT FFloor::AddSpot(const FVector& Place)
{
	const INT Known = FindSpot(Place);
	if (Known >= 0 || Spots.Num() >= MaxSpots)
		return Known;
	const INT Index = Spots.AddZeroed();
	Spots(Index).Place = Place;
	for (INT& Next : Spots(Index).Next)
		Next = -1;
	Cells[std::make_tuple(CellOf(Place.X), CellOf(Place.Y), appFloor(Place.Z / HUMANHEIGHT))] = Index;
	return Index;
}

// Walks in short steps. A ledge ends the walk, but the floor below it is a place too.
UBOOL FFloor::WalkTo(FLOAT X, FLOAT Y)
{
	const FLOAT Stride = 16.f;
	FCheckResult Hit(1.f);
	for (INT Step = 0; Step < 2 * StepSize / 16; ++Step)
	{
		const FVector Way(X - Scout->Location.X, Y - Scout->Location.Y, 0.f);
		const FLOAT Distance = Way.Size();
		if (Distance < 1.f)
			return 1;
		const ETestMoveResult Moved = Scout->walkMove(Way * (Min(Distance, Stride) / Distance), Hit, NULL, Min(Distance * 0.5f, MINMOVETHRESHOLD));
		if (Moved == TESTMOVE_Fell)
			return Scout->StandOnFloor(FVector(X, Y, Scout->Location.Z));
		if (Moved != TESTMOVE_Moved)
			return 0;
	}
	return 0;
}

// Everything that is there already is a start: players, items, points of the level designer.
void FFloor::Explore()
{
	Scout->ResetAbilities();
	Scout->SetCollisionSize(HUMANRADIUS, HUMANHEIGHT);
	for (ANavigationPoint* Node = Level->GetLevelInfo()->NavigationPointList; Node; Node = Node->nextNavigationPoint)
		if (!Node->IsA(ALiftCenter::StaticClass()) && Scout->StandAtNode(Node) && Scout->StandOnFloor(Scout->Location))
			AddSpot(Scout->Location);
	const INT NumStarts = Spots.Num();

	static const INT Directions[8][2] = { { 1, 0 }, { 1, 1 }, { 0, 1 }, { -1, 1 }, { -1, 0 }, { -1, -1 }, { 0, -1 }, { 1, -1 } };
	GWarn->BeginSlowTask(TEXT("Walking over the floor"), 1);
	for (INT Index = 0; Index < Spots.Num(); ++Index)
	{
		if (!(Index & 63))
			GWarn->StatusUpdatef(Index, Spots.Num(), TEXT("Walking over the floor"));
		const FVector From = Spots(Index).Place;
		for (INT Direction = 0; Direction < 8; ++Direction)
		{
			if (!Level->FarMoveActor(Scout, From))
				break;
			if (!WalkTo(CentreOf(CellOf(From.X) + Directions[Direction][0]), CentreOf(CellOf(From.Y) + Directions[Direction][1])))
				continue;
			const INT Next = AddSpot(Scout->Location);
			Spots(Index).Next[Direction] = Next == Index ? -1 : Next;
		}
	}
	GWarn->EndSlowTask();
	MeasureOpenness();
	DropTraps(NumStarts);
}

// Below a cliff there can be a lot of floor that belongs to the scenery. From there no way leads back to where players are,
// so it needs no points.
void FFloor::DropTraps(INT NumStarts)
{
	TArray<TArray<INT>> Previous;
	Previous.AddZeroed(Spots.Num());
	for (INT Index = 0; Index < Spots.Num(); ++Index)
	{
		Spots(Index).Covered = Index >= NumStarts;
		for (INT Next : Spots(Index).Next)
			if (Next >= 0)
				Previous(Next).AddItem(Index);
	}
	TArray<INT> Good;
	for (INT Index = 0; Index < NumStarts; ++Index)
		Good.AddItem(Index);
	for (INT Index = 0; Index < Good.Num(); ++Index)
		for (INT Before = 0; Before < Previous(Good(Index)).Num(); ++Before)
		{
			const INT Spot = Previous(Good(Index))(Before);
			if (Spots(Spot).Covered)
			{
				Spots(Spot).Covered = 0;
				Good.AddItem(Spot);
			}
		}
}

void FFloor::MeasureOpenness()
{
	for (INT Index = 0; Index < Spots.Num(); ++Index)
		Spots(Index).Openness = std::count(Spots(Index).Next, Spots(Index).Next + 8, -1) ? 0 : (INT)MaxOpenness;
	for (INT Pass = 1; Pass < MaxOpenness; ++Pass)
		for (INT Index = 0; Index < Spots.Num(); ++Index)
			if (Spots(Index).Openness == MaxOpenness)
				for (INT Next : Spots(Index).Next)
					if (Spots(Next).Openness == Pass - 1)
						Spots(Index).Openness = Pass;
}

template <class T> void FFloor::ForSpotsAround(const FVector& Place, T Visit)
{
	const FLOAT MaxHeight = 0.5f * CoverRadius;
	for (auto X = CellOf(Place.X - CoverRadius); X <= CellOf(Place.X + CoverRadius); ++X)
		for (auto Y = CellOf(Place.Y - CoverRadius); Y <= CellOf(Place.Y + CoverRadius); ++Y)
		{
			const INT Low = appFloor((Place.Z - MaxHeight) / HUMANHEIGHT), High = appFloor((Place.Z + MaxHeight) / HUMANHEIGHT);
			for (auto Cell = Cells.lower_bound(std::make_tuple(X, Y, Low)); Cell != Cells.end() && Cell->first <= std::make_tuple(X, Y, High); ++Cell)
				if ((Spots(Cell->second).Place - Place).SizeSquared() < Square(CoverRadius))
					Visit(Cell->second);
		}
}

UBOOL FFloor::CanWalk(const FVector& From, const FVector& To)
{
	Scout->Physics = PHYS_Walking;
	return Level->FarMoveActor(Scout, From) && Scout->pointReachable(To);
}

void FFloor::Cover(const FVector& Place)
{
	ForSpotsAround(Place, [&](INT Index)
	{
		if (Spots(Index).Covered || !CanWalk(Spots(Index).Place, Place))
			return;
		Spots(Index).Covered = 1;
		ForSpotsAround(Spots(Index).Place, [&](INT Other) { --Spots(Other).NumUncovered; });
	});
}

UBOOL FFloor::PlaceNode(const FVector& Place)
{
	const FLOAT Height = APathNode::StaticClass()->GetDefaultActor()->CollisionHeight;
	AActor* const Node = Level->SpawnActor(APathNode::StaticClass(), NAME_None, Place + FVector(0.f, 0.f, Height - HUMANHEIGHT), FRotator(0, 0, 0), NULL, IGNORE_SPAWN_Collision);
	if (Node)
		((ANavigationPoint*)Node)->bAutoBuilt = 1;
	return Node != NULL;
}

// The next point always goes to where the most floor has none, away from walls when there is a choice.
void FFloor::ChoosePlaces()
{
	for (INT Index = 0; Index < Spots.Num(); ++Index)
		ForSpotsAround(Spots(Index).Place, [&](INT Other) { Spots(Index).NumUncovered += !Spots(Other).Covered; });
	for (ANavigationPoint* Node = Level->GetLevelInfo()->NavigationPointList; Node; Node = Node->nextNavigationPoint)
		Cover(Node->Location + FVector(0.f, 0.f, HUMANHEIGHT - Node->CollisionHeight));

	GWarn->BeginSlowTask(TEXT("Placing navigation points"), 1);
	for (INT NumLeft = Spots.Num(); NumLeft > 0; )
	{
		INT Best = -1;
		FLOAT BestScore = 0.f;
		NumLeft = 0;
		for (INT Index = 0; Index < Spots.Num(); ++Index)
		{
			const FSpot& Spot = Spots(Index);
			const FLOAT Score = Spot.NumUncovered * (1.f + 0.5f * Spot.Openness);
			if (Spot.Covered || Spot.NumUncovered < MinUncovered)
				continue;
			++NumLeft;
			if (Score > BestScore)
			{
				Best = Index;
				BestScore = Score;
			}
		}
		if (Best < 0)
			break;
		GWarn->StatusUpdatef(Spots.Num() - NumLeft, Spots.Num(), TEXT("Placing navigation points"));

		const FVector Place = Spots(Best).Place;
		PlaceNode(Place);
		Cover(Place);
		if (!Spots(Best).Covered)
		{
			Spots(Best).Covered = 1;
			ForSpotsAround(Place, [&](INT Other) { --Spots(Other).NumUncovered; });
		}
	}
	GWarn->EndSlowTask();
}

void FFloor::ListNodes()
{
	Nodes.Empty();
	for (ANavigationPoint* Node = Level->GetLevelInfo()->NavigationPointList; Node; Node = Node->nextNavigationPoint)
	{
		Node->visitedWeight = Nodes.Num();
		Nodes.AddItem(Node);
	}
}

// All points spread over the floor at the same speed until they meet.
void FFloor::FindOwners()
{
	TArray<INT> Wave;
	Owners.Empty();
	for (INT Index = 0; Index < Spots.Num(); ++Index)
		Owners.AddItem(-1);
	auto Take = [&](INT Spot, INT Node)
	{
		if (Spot < 0 || Owners(Spot) >= 0)
			return;
		Owners(Spot) = Node;
		Wave.AddItem(Spot);
	};
	for (INT Index = 0; Index < Nodes.Num(); ++Index)
		Take(FindSpot(Nodes(Index)->Location + FVector(0.f, 0.f, HUMANHEIGHT - Nodes(Index)->CollisionHeight)), Index);
	for (INT Index = 0; Index < Wave.Num(); ++Index)
		for (INT Next : Spots(Wave(Index)).Next)
			Take(Next, Owners(Wave(Index)));
}

// Where the floor leads from one part of the network to another but no path does, a point goes halfway between them.
INT FFloor::JoinParts()
{
	ListNodes();
	FindOwners();

	// Points that are joined by paths get the same number.
	TArray<INT> Parents;
	for (INT Index = 0; Index < Nodes.Num(); ++Index)
		Parents.AddItem(Index);
	auto PartOf = [&](INT Index)
	{
		while (Parents(Index) != Index)
			Index = Parents(Index) = Parents(Parents(Index));
		return Index;
	};
	for (INT Index = 0; Index < Nodes.Num(); ++Index)
		for (INT Path = 0; Path < Nodes(Index)->PathList.Num(); ++Path)
			if (!(Nodes(Index)->PathList(Path)->reachFlags & R_PROSCRIBED))
				Parents(PartOf(Index)) = PartOf(Nodes(Index)->PathList(Path)->End->visitedWeight);

	INT NumPlaced = 0;
	for (INT Spot = 0; Spot < Spots.Num(); ++Spot)
		for (INT Next : Spots(Spot).Next)
			if (Next >= 0 && Owners(Spot) >= 0 && Owners(Next) >= 0 && PartOf(Owners(Next)) != PartOf(Owners(Spot)))
			{
				Parents(PartOf(Owners(Next))) = PartOf(Owners(Spot));
				NumPlaced += PlaceNode(Spots(Next).Place);
			}
	return NumPlaced;
}

ANavigationPoint* FFloor::NodeNear(const FVector& Place) const
{
	for (INT Index = 0; Index < Nodes.Num(); ++Index)
		if ((Nodes(Index)->Location - Place).SizeSquared() < Square(1.5f * COMMONRADIUS))
			return Nodes(Index);
	return NULL;
}

// The floor ends at gaps and ledges that a bot can jump over. Where no way leads across, both sides get a point.
INT FFloor::JoinByJumps()
{
	ListNodes();
	FindOwners();

	const INT NumNodes = Nodes.Num();
	TArray<BYTE> Reached;
	Reached.AddZeroed(NumNodes * NumNodes);
	for (INT From = 0; From < NumNodes; ++From)
	{
		TArray<INT> Found;
		auto Reach = [&](INT Node)
		{
			if (!Reached(From * NumNodes + Node))
			{
				Reached(From * NumNodes + Node) = 1;
				Found.AddItem(Node);
			}
		};
		Reach(From);
		for (INT Index = 0; Index < Found.Num(); ++Index)
		{
			const ANavigationPoint* const Node = Nodes(Found(Index));
			for (INT Path = 0; Path < Node->PathList.Num(); ++Path)
				if (!(Node->PathList(Path)->reachFlags & R_PROSCRIBED))
					Reach(Node->PathList(Path)->End->visitedWeight);
		}
	}

	Scout->ResetAbilities();
	Scout->SetCollisionSize(HUMANRADIUS, HUMANHEIGHT);
	INT NumPlaced = 0;
	for (INT Spot = 0; Spot < Spots.Num(); ++Spot)
	{
		const INT From = Owners(Spot);
		if (From < 0 || Spots(Spot).Openness > 0)
			continue;
		ForSpotsAround(Spots(Spot).Place, [&](INT Other)
		{
			const INT To = Owners(Other);
			if (To < 0 || Spots(Other).Openness > 0 || Reached(From * NumNodes + To) || !CanWalk(Spots(Spot).Place, Spots(Other).Place))
				return;
			for (INT Side : { Spot, Other })
				if (!NodeNear(Spots(Side).Place))
					NumPlaced += PlaceNode(Spots(Side).Place);
			for (INT Before = 0; Before < NumNodes; ++Before)
				if (Reached(Before * NumNodes + From))
					for (INT After = 0; After < NumNodes; ++After)
						Reached(Before * NumNodes + After) |= Reached(To * NumNodes + After);
		});
	}
	return NumPlaced;
}

INT FPathNetwork::PlaceNodes()
{
	RemovePlacedNodes();
	Clear();

	FFloor Floor(Level);
	{
		FScoutVisit Visit(Level);
		Floor.Scout = Visit.Scout;
		AddMarkers(Visit.Scout);
		Floor.Explore();
		Floor.ChoosePlaces();
	}
	Connect();
	// Every round halves the gaps that are left. In between it is enough to connect the new points.
	UBOOL HasNewNodes = 0;
	for (INT Round = 0; Round < 4 && Floor.JoinParts(); ++Round)
	{
		ConnectChanged();
		HasNewNodes = 1;
	}
	for (INT Round = 0; Round < 3; ++Round)
	{
		INT NumPlaced;
		{
			FScoutVisit Visit(Level);
			Floor.Scout = Visit.Scout;
			NumPlaced = Floor.JoinByJumps();
		}
		if (!NumPlaced)
			break;
		ConnectChanged();
		HasNewNodes = 1;
	}
	if (HasNewNodes)
		Connect();

	INT NumPlaced = 0;
	for (ANavigationPoint* Node = Level->GetLevelInfo()->NavigationPointList; Node; Node = Node->nextNavigationPoint)
		NumPlaced += Node->bAutoBuilt;
	return NumPlaced;
}
