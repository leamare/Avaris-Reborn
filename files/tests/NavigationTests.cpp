// The network of paths of bots, without a level: what a path allows, which ones are needless, how far it is to an objective.
#include "Engine.h"
#include "FConfigCacheIni.h"
#include "Messages.h"
#include "Navigation.h"
#include "SystemFiles.h"

#include <stdio.h>

extern "C" { TCHAR GPackage[] = TEXT("NavigationTests"); }

static INT Failures = 0;
static void Expect(bool Condition, const char* What)
{
	if (Condition)
		return;
	++Failures;
	fprintf(stderr, "FAIL: %s\n", What);
}

static ANavigationPoint* MakeNode(FLOAT X, FLOAT Y)
{
	ANavigationPoint* const Node = (ANavigationPoint*)UObject::StaticConstructObject(ANavigationPoint::StaticClass());
	Node->Location = FVector(X, Y, 0.f);
	Node->bPathsChanged = 1;
	return Node;
}

static UReachSpec* Join(ANavigationPoint* From, ANavigationPoint* To, INT Radius = 120, INT Flags = R_WALK)
{
	UReachSpec* const Path = ConstructObject<UReachSpec>(UReachSpec::StaticClass());
	Path->Start = From;
	Path->End = To;
	Path->CollisionRadius = Path->CollisionHeight = Radius;
	Path->reachFlags = Flags;
	Path->Distance = appTrunc((To->Location - From->Location).Size());
	From->PathList.AddItem(Path);
	return Path;
}

static void TestPath()
{
	UReachSpec* const Path = Join(MakeNode(0, 0), MakeNode(100, 0), 40, R_WALK | R_JUMP);
	Path->MaxLandingVelocity = 900;
	Expect(Path->supports(40, 40, R_WALK | R_JUMP | R_SWIM, 900), "a pawn that just fits");
	Expect(!Path->supports(41, 40, R_WALK | R_JUMP, 900) && !Path->supports(40, 41, R_WALK | R_JUMP, 900), "a pawn that is too big");
	Expect(!Path->supports(40, 40, R_WALK, 900), "a pawn that cannot jump");
	Expect(!Path->supports(40, 40, R_WALK | R_JUMP, 899), "a pawn that cannot take the fall");
	Path->reachFlags |= R_FORCED;
	Expect(Path->IsForced() && Path->supports(40, 40, R_WALK | R_JUMP | R_FORCED, 0), "nobody asks how deep a forced path falls");
	Path->WidenToCommonSize();
	Expect(Path->CollisionRadius == COMMONRADIUS && Path->CollisionHeight == COMMONHEIGHT, "forced paths are wide enough");

	ANavigationPoint* const A = MakeNode(0, 0);
	ANavigationPoint* const B = MakeNode(100, 0);
	const UReachSpec* const Wide = Join(A, B);
	const UReachSpec* const Narrow = Join(A, B, 40);
	UReachSpec* const Jump = Join(A, B, 120, R_WALK | R_JUMP);
	Expect(Wide->IsAsEasyAs(Narrow) && !Narrow->IsAsEasyAs(Wide), "a narrow path is harder");
	Expect(Wide->IsAsEasyAs(Jump) && !Jump->IsAsEasyAs(Wide), "a jump is harder");
	Jump->reachFlags = R_WALK;
	Jump->MaxLandingVelocity = TESTSTANDARDFALLSPEED;
	Expect(Jump->IsAsEasyAs(Wide) != 0, "a small fall is not");
	++Jump->MaxLandingVelocity;
	Expect(!Jump->IsAsEasyAs(Wide), "a deep fall is");
}

static void TestNeedlessPaths()
{
	ANavigationPoint* const A = MakeNode(0, 0);
	ANavigationPoint* const B = MakeNode(500, 100);
	ANavigationPoint* const C = MakeNode(1000, 0);
	ANavigationPoint* const Far = MakeNode(500, 900);
	Join(A, C); Join(A, B); Join(B, C); Join(A, Far); Join(Far, C);
	A->bPathsChanged = C->bPathsChanged = 0;
	A->DropNeedlessPaths();
	Expect(A->PathList.Num() == 3, "what did not change stays");
	A->bPathsChanged = 1;
	A->DropNeedlessPaths();
	Expect(A->PathList.Num() == 2 && !A->GetReachSpecTo(C) && A->GetReachSpecTo(B) && A->GetReachSpecTo(Far), "a point on the way makes the straight path needless");

	ANavigationPoint* const D = MakeNode(0, 0);
	Join(D, C); Join(D, Far);
	D->DropNeedlessPaths();
	Expect(D->PathList.Num() == 2, "a long way round does not");

	ANavigationPoint* const E = MakeNode(0, 0);
	Join(E, C); Join(E, B, 40);
	E->DropNeedlessPaths();
	Expect(E->PathList.Num() == 2, "a narrow way does not");
}

static void TestObjective()
{
	ANavigationPoint* const A = MakeNode(0, 0);
	ANavigationPoint* const B = MakeNode(100, 0);
	ANavigationPoint* const C = MakeNode(100, 300);
	ANavigationPoint* const Lonely = MakeNode(0, 900);
	Join(A, B); Join(B, C); Join(B, A); Join(A, C); Join(A, Lonely, 120, R_PROSCRIBED);
	A->SetObjectiveDistance(1, 0.f);
	Expect(A->ObjectiveDist.Num() == 2 && A->ObjectiveDist(0) == 1000000.f && A->ObjectiveDist(1) == 0.f, "the objective itself");
	Expect(B->ObjectiveDist(1) == 100.f && C->ObjectiveDist(1) == 316.f, "the shortest way counts");
	Expect(Lonely->ObjectiveDist.Num() == 0, "a proscribed path is no way");
	C->SetObjectiveDistance(1, 0.f);
	Expect(C->ObjectiveDist(1) == 0.f && B->ObjectiveDist(1) == 100.f, "the nearest of two objectives counts");
}

static void TestNearest()
{
	ANavigationPoint* Nodes[40];
	FNearestNodes Nearest;
	for (INT Index = 0; Index < 40; ++Index)
	{
		Nodes[Index] = MakeNode(Index, 0);
		Nearest.Add(Nodes[Index], 1000 - (Index % 20) * 10);
	}
	Expect(Nearest.Count == FNearestNodes::MaxCount, "the list is full");
	bool Sorted = true;
	for (INT Index = 0; Index < Nearest.Count; ++Index)
		Sorted &= Nearest.Nodes[Index] == Nodes[(Index & 1 ? 19 : 39) - Index / 2];
	Expect(Sorted, "the nearest come first, and of two equal ones the later");
}

static void TestSearchState()
{
	ANavigationPoint* const Node = MakeNode(0, 0);
	Node->previousPath = Node;
	Node->ExtraCost = 50;
	Node->FearCost = 7;
	Node->bTransientEndPoint = 1;
	Node->ClearForPathFinding();
	Expect(!Node->previousPath && Node->visitedWeight == UCONST_INFINITE_PATH_COST && Node->cost == 57 && Node->bEndPoint, "ready for a search");
	Node->ClearForPathFinding();
	Expect(!Node->bEndPoint, "a goal is one for a single search");
}

int main()
{
	static FSystemFileManager Files;
	static FConsoleErrors Errors;
	static FConsoleMessages Messages;
	GIsStarted = 1;
	appInit(TEXT("Avaris"), TEXT("Test -NOHOMEDIR"), GNull, &Errors, &Messages, &Files, FConfigCacheIni::Factory, 0);

	TestPath();
	TestNeedlessPaths();
	TestObjective();
	TestNearest();
	TestSearchState();

	printf("%s\n", Failures ? "FAILED" : "PASS");
	fflush(NULL);
	_exit(Failures != 0);
}
