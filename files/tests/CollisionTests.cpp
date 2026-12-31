// The tree of the actors against trying every actor, the triangles of a mesh, solids of a model, and the cutting of polygons.
#include "Engine.h"
#include "FConfigCacheIni.h"
#include "Messages.h"
#include "SystemFiles.h"

#include <stdio.h>
#include <unistd.h>

extern "C" { TCHAR GPackage[] = TEXT("CollisionTests"); }

static INT Failures = 0;
static void Expect(bool Condition, const char* What)
{
	if (Condition)
		return;
	++Failures;
	fprintf(stderr, "FAIL: %s\n", What);
}

template<class T> static T* Make(UObject* Outer = UObject::GetTransientPackage())
{
	return (T*)UObject::StaticConstructObject(T::StaticClass(), Outer);
}

static bool Near(FLOAT A, FLOAT B, FLOAT Tolerance = 0.01f)			{ return Abs(A - B) < Tolerance; }
static bool Near(const FVector& A, const FVector& B, FLOAT T = 0.01f)	{ return Near(A.X, B.X, T) && Near(A.Y, B.Y, T) && Near(A.Z, B.Z, T); }

static FLOAT Random(FLOAT Low, FLOAT High)							{ return Low + (High - Low) * appSRand(); }
static FVector RandomPoint(FLOAT Size)								{ return FVector(Random(-Size, Size), Random(-Size, Size), Random(-Size, Size)); }

/*-----------------------------------------------------------------------------
	Actors.
-----------------------------------------------------------------------------*/

static const DWORD All = TRACE_AllColliding;
static ALevelInfo* Info;
static ULevel* Level;

static AActor* MakeActor(const FVector& Location, FLOAT Radius, FLOAT Height)
{
	AActor* const Actor = Make<AActor>();
	Actor->Level = Info;
	Actor->XLevel = Level;
	Actor->DrawScale = 1;
	Actor->DrawScale3D = FVector(1, 1, 1);
	Actor->Location = Location;
	Actor->CollisionRadius = Radius;
	Actor->CollisionHeight = Height;
	Actor->bBlockZeroExtentTraces = Actor->bBlockNonZeroExtentTraces = 1;
	Actor->bCollideActors = 1;
	return Actor;
}

static INT Count(FCheckResult* Hits)
{
	INT Result = 0;
	for (; Hits; Hits = Hits->GetNext())
		++Result;
	return Result;
}

// Before the match begins actors are put into all small cubes that they touch, later into the one that holds them.
static void TestActorTree(UBOOL bBegunPlay)
{
	Info->bBegunPlay = bBegunPlay;
	appSRandInit(5);
	FCollisionHashBase* const Tree = GNewCollisionHash();
	TArray<AActor*> Actors;
	for (INT Index = 0; Index < 400; ++Index)
	{
		AActor* const Actor = MakeActor(RandomPoint(3000), Random(5, 200), Random(5, 200));
		Tree->AddActor(Actor);
		Actors.AddItem(Actor);
	}
	// Some move, some go.
	for (INT Index = 0; Index < 400; Index += 3)
	{
		Tree->RemoveActor(Actors(Index));
		Actors(Index)->Location = RandomPoint(3000);
		Tree->AddActor(Actors(Index));
	}
	for (INT Index = 399; Index > 0; Index -= 7)
	{
		Tree->RemoveActor(Actors(Index));
		Expect(!Actors(Index)->OctreeNodes.Num(), "a removed actor is in no node");
		Actors.Remove(Index);
	}

	INT Wrong = 0, Found = 0;
	for (INT Try = 0; Try < 3000; ++Try)
	{
		FMemMark Mark(GMem);
		FVector Start = RandomPoint(3500), End = RandomPoint(3500);
		if (Try % 5 == 0)							// Along the axes, where a line is parallel to the sides of the cubes.
			End = Start + FVector(Try % 3 == 0, Try % 3 == 1, Try % 3 == 2) * Random(-4000, 4000);
		const FVector Extent = Try % 2 ? FVector(Random(1, 60), 0, Random(1, 60)) : FVector(0, 0, 0);
		const FVector Box(Extent.X, Extent.X, Extent.Z);

		INT Hits = 0;
		FLOAT Nearest = 2.f;
		INT Inside = 0;
		INT Close = 0;
		for (AActor* Actor : Actors)
		{
			FCheckResult Hit(1.f);
			if (!Actor->GetPrimitive()->LineCheck(Hit, Actor, NULL, End, Start, Box, 0, All))
			{
				++Hits;
				Nearest = Min(Nearest, Hit.Time);
			}
			Inside += !Actor->GetPrimitive()->PointCheck(Hit, Actor, Start, Box, 0);
			Close += (Actor->Location - Start).SizeSquared() < Square(700.f);
		}
		Found += Hits;
		Wrong += Count(Tree->ActorLineCheck(GMem, End, Start, Box, All, 0, NULL)) != Hits;
		FCheckResult* const Single = Tree->ActorLineCheck(GMem, End, Start, Box, All | TRACE_SingleResult, 0, NULL);
		Wrong += Hits ? Count(Single) != 1 || Single->Time != Nearest : Single != NULL;
		Wrong += Count(Tree->ActorLineCheck(GMem, End, Start, Box, All | TRACE_StopAtFirstHit, 0, NULL)) != Min(Hits, 1);
		Wrong += Count(Tree->ActorPointCheck(GMem, Start, Box, All, 0)) != Inside;
		Wrong += Count(Tree->ActorPointCheck(GMem, Start, Box, All, 0, 1)) != Min(Inside, 1);
		Wrong += Count(Tree->ActorRadiusCheck(GMem, Start, 700, 0)) != Close;
		Mark.Pop();
	}
	Expect(Found > 500, "the lines hit something");
	Expect(Wrong == 0, "the tree finds what trying every actor finds");
	if (Wrong)
		fprintf(stderr, "%i of 18000\n", Wrong);

	delete Tree;
	INT Left = 0;
	for (AActor* Actor : Actors)
		Left += Actor->OctreeNodes.Num();
	Expect(!Left, "no actor thinks that it is in a tree that is gone");
}

static void TestActorTreeRules()
{
	FMemMark Mark(GMem);
	FCollisionHashBase* const Tree = GNewCollisionHash();
	AActor* const First = MakeActor(FVector(100, 0, 0), 20, 20);
	AActor* const Second = MakeActor(FVector(300, 0, 0), 20, 20);
	Tree->AddActor(First);
	Tree->AddActor(Second);
	const FVector Start(0, 0, 0), End(1000, 0, 0), Thin(0, 0, 0), Thick(5, 5, 5);

	First->bBlockZeroExtentTraces = 0;
	FCheckResult* Hit = Tree->ActorLineCheck(GMem, End, Start, Thin, All | TRACE_SingleResult, 0, NULL);
	Expect(Hit && Hit->Actor == Second, "a thin line passes what does not stop thin lines");
	Hit = Tree->ActorLineCheck(GMem, End, Start, Thick, All | TRACE_SingleResult, 0, NULL);
	Expect(Hit && Hit->Actor == First, "but a thick one does not");
	Hit = Tree->ActorLineCheck(GMem, End, Start, Thick, All | TRACE_SingleResult, 0, First);
	Expect(Hit && Hit->Actor == Second, "nobody hits himself");

	Tree->AddActor(First);
	Expect(Count(Tree->ActorLineCheck(GMem, End, Start, Thick, All, 0, NULL)) == 2, "added twice is there once");
	AActor* const Lost = MakeActor(FVector(1.e7f, 0, 0), 20, 20);
	Tree->AddActor(Lost);
	Expect(!Lost->OctreeNodes.Num(), "nothing outside of the world");
	Tree->RemoveActor(Lost);
	Tree->RemoveActor(NULL);

	Expect(Count(Tree->ActorPointCheck(GMem, FVector(100, 0, 0), Thin, All, 0)) == 1, "a point between the cubes is in one of them");
	Expect(Count(Tree->ActorPointCheck(GMem, FVector(0, 0, 0), Thin, All, 0)) == 0, "nothing there");

	Second->Location = FVector(5000, 0, 0);
	Hit = Tree->ActorEncroachmentCheck(GMem, Second, FVector(110, 0, 0), FRotator(0, 0, 0), All, 0);
	Expect(Second->Location == FVector(5000, 0, 0), "only a question about another place");
	delete Tree;
	Mark.Pop();
}

static void TestCylinder()
{
	AActor* const Actor = MakeActor(FVector(0, 0, 0), 30, 50);
	UPrimitive* const Shape = Actor->GetPrimitive();
	const FVector Size(10, 10, 10);
	FCheckResult Hit(1.f);

	Expect(!Shape->LineCheck(Hit, Actor, NULL, FVector(100, 0, 0), FVector(-100, 0, 0), Size, 0, All), "a cylinder stops a box");
	Expect(Near(Hit.Location, FVector(-40, 0, 0), 0.3f) && Near(Hit.Normal, FVector(-1, 0, 0)), "at its side");
	Expect(!Shape->LineCheck(Hit, Actor, NULL, FVector(0, 0, -100), FVector(0, 0, 100), Size, 0, All), "from above");
	Expect(Near(Hit.Location, FVector(0, 0, 60), 0.3f) && Near(Hit.Normal, FVector(0, 0, 1)), "on its top");
	Expect(Shape->LineCheck(Hit, Actor, NULL, FVector(38, 100, 0), FVector(38, -100, 0), FVector(0, 0, 0), 0, All), "a thin line beside it");
	Expect(Shape->LineCheck(Hit, Actor, NULL, FVector(100, 0, 0), FVector(10, 0, 0), Size, 0, All), "the way out is free");
	Expect(!Shape->LineCheck(Hit, Actor, NULL, FVector(-100, 0, 0), FVector(10, 0, 0), Size, 0, All) && Hit.Time == 0.f, "but not the way further in");
	Expect(!Shape->PointCheck(Hit, Actor, FVector(35, 0, 0), Size, 0) && Shape->PointCheck(Hit, Actor, FVector(45, 0, 0), Size, 0), "points");
}

/*-----------------------------------------------------------------------------
	Meshes.
-----------------------------------------------------------------------------*/

struct FHill
{
	TArray<FStaticMeshVertex>	Vertices;
	TArray<FCollisionTriangle>	Triangles;

	FHill(INT Size, FLOAT Height)
	{
		for (INT Y = 0; Y <= Size; ++Y)
			for (INT X = 0; X <= Size; ++X)
				Vertices(Vertices.AddZeroed()).Position = FVector(X * 100, Y * 100, Random(0, Height));
		for (INT Y = 0; Y < Size; ++Y)
			for (INT X = 0; X < Size; ++X)
			{
				const _WORD Corner = Y * (Size + 1) + X, Up = Corner + Size + 1;
				const FCollisionTriangle Pair[2] = {{{Corner, Up, _WORD(Corner + 1)}, 1}, {{_WORD(Corner + 1), Up, _WORD(Up + 1)}, 2}};
				Triangles.AddItem(Pair[0]);
				Triangles.AddItem(Pair[1]);
			}
	}
};

static void TestTriangles()
{
	appSRandInit(9);
	FHill Hill(20, 80);
	FTriangleTree Tree;
	Tree.Build(Hill.Vertices, Hill.Triangles);
	Expect(Tree.Triangles.Num() == Hill.Triangles.Num(), "every triangle is in the tree");
	INT InLeaves = 0;
	for (const FTriangleTreeNode& Node : Tree.Nodes)
		InLeaves += Node.bIsLeaf ? Node.NumTriangles : 0;
	Expect(InLeaves == Hill.Triangles.Num(), "every triangle is in one leaf");

	// The same with all triangles in a single leaf.
	FTriangleTree List;
	List.Triangles = Hill.Triangles;
	FTriangleTreeNode Root = Tree.Nodes(0);
	Root.bIsLeaf = 1;
	Root.NumTriangles = List.Triangles.Num();
	Root.FirstTriangle = 0;
	List.Nodes.AddItem(Root);

	INT Wrong = 0, Hits = 0;
	for (INT Try = 0; Try < 3000; ++Try)
	{
		const FVector Start(Random(-200, 2200), Random(-200, 2200), Random(-100, 300));
		const FVector End(Random(-200, 2200), Random(-200, 2200), Random(-100, 300));
		const FVector Extent = Try % 2 ? FVector(Random(1, 40), Random(1, 40), Random(1, 40)) : FVector(0, 0, 0);
		const FMatrix Turn = FRotationMatrix(FRotator(Try % 3 ? 0 : 5000, Try % 5 ? 0 : 9000, 0));
		FTriangleTrace A(Turn, Start, End, Extent), B(Turn, Start, End, Extent);
		const UBOOL bA = Try % 2 ? Tree.TraceBox(A, Hill.Vertices) : Tree.TraceLine(A, Hill.Vertices);
		const UBOOL bB = Try % 2 ? List.TraceBox(B, Hill.Vertices) : List.TraceLine(B, Hill.Vertices);
		Hits += bB;
		Wrong += !bA != !bB || (bA && !Near(A.Time, B.Time, 0.0001f));
		if (Try % 2)
		{
			FTriangleTrace C(Turn, Start, Start, Extent), D(Turn, Start, Start, Extent);
			const UBOOL bC = Tree.TouchesBox(C, Hill.Vertices), bD = List.TouchesBox(D, Hill.Vertices);
			Wrong += !bC != !bD || (bC && !Near(C.Time, D.Time, 0.001f));
		}
	}
	Expect(Hits > 500, "lines and boxes hit the hill");
	Expect(Wrong == 0, "the tree of triangles finds what trying every triangle finds");

	const FPlane Half(FVector(1000, 0, 0), FVector(1, 0, 0));
	TArray<_WORD> Leaves;
	const INT Found = Tree.FindLeaves(&Half, 1, Leaves);
	Expect(Found >= 400 && Found < 600, "leaves in front of a plane");
}

/*-----------------------------------------------------------------------------
	Models.
-----------------------------------------------------------------------------*/

// Solid below 0, as six planes of one leaf: a block of 200 x 200 x 100 in an empty world.
static UModel* MakeBlock()
{
	UModel* const Model = new(UObject::GetTransientPackage()) UModel(NULL, 1);
	Model->BoundingBox = FBox(FVector(-100, -100, -100), FVector(100, 100, 0));
	const FVector Normals[6] = {FVector(0, 0, 1), FVector(0, 0, -1), FVector(1, 0, 0), FVector(-1, 0, 0), FVector(0, 1, 0), FVector(0, -1, 0)};
	const FLOAT Distances[6] = {0, 100, 100, 100, 100, 100};
	for (INT Index = 0; Index < 6; ++Index)
	{
		const FVector& N = Normals[Index];
		const FVector U = Abs(N.Z) > 0.5f ? FVector(1, 0, 0) : FVector(0, 0, 1), V = N ^ U;
		FBspSurf& Surf = Model->Surfs(Model->Surfs.AddZeroed());
		Surf.Plane = FPlane(N.X, N.Y, N.Z, Distances[Index]);
		Surf.vNormal = Model->Vectors.AddItem(N);
		FBspNode& Node = Model->Nodes(Model->Nodes.AddZeroed());
		Node.Plane = Surf.Plane;
		Node.iSurf = Index;
		Node.iVertPool = Model->Verts.Num();
		Node.NumVertices = 4;
		for (const FVector& Point : {U + V, V - U, -U - V, U - V})
		{
			FVert Vert = {Model->Points.AddItem(N * Distances[Index] + Point * 100), INDEX_NONE};
			Model->Verts.AddItem(Vert);
		}
		Node.iFront = Node.iPlane = Node.iRenderBound = INDEX_NONE;
		Node.iBack = Index < 5 ? Index + 1 : INDEX_NONE;
		Node.iCollisionBound = 0;
		Node.iLeaf[0] = Node.iLeaf[1] = INDEX_NONE;
	}
	for (INT Index = 0; Index < 6; ++Index)
		Model->LeafHulls.AddItem(Index);
	Model->LeafHulls.AddItem(INDEX_NONE);
	for (FLOAT Bound : {-100.f, -100.f, -100.f, 100.f, 100.f, 0.f})
		Model->LeafHulls.AddItem(*(INT*)&Bound);
	return Model;
}

static void TestModel()
{
	UModel* const Model = MakeBlock();
	Model->RootOutside = 1;
	const FVector Size(10, 10, 10), None(0, 0, 0);
	FCheckResult Hit(1.f);

	Expect(!Model->LineCheck(Hit, NULL, NULL, FVector(5, 5, -50), FVector(5, 5, 150), None, 0, 0), "a line hits the block");
	Expect(Near(Hit.Location, FVector(5, 5, 0), 0.6f) && Near(Hit.Normal, FVector(0, 0, 1)) && Hit.Item == 0, "on its top");
	Expect(Model->LineCheck(Hit, NULL, NULL, FVector(150, -200, 0), FVector(150, 200, 0), None, 0, 0), "a line beside the block");
	Expect(!Model->LineCheck(Hit, NULL, NULL, FVector(5, 5, -50), FVector(5, 5, 150), Size, 0, 0), "a box hits the block");
	Expect(Hit.Location.Z >= 10.f && Hit.Location.Z < 14.1f && Near(Hit.Normal, FVector(0, 0, 1)), "with its lower side, and stops a little above");
	Expect(!Model->LineCheck(Hit, NULL, NULL, FVector(105, 200, -50), FVector(105, -200, -50), Size, 0, 0), "a box that brushes the side");
	Expect(Model->LineCheck(Hit, NULL, NULL, FVector(115, 200, -50), FVector(115, -200, -50), Size, 0, 0), "a box beside the block");
	Expect(!Model->PointCheck(Hit, NULL, FVector(0, 0, -50), None, 0) && Model->PointCheck(Hit, NULL, FVector(0, 0, 50), None, 0), "points");
	Expect(!Model->PointCheck(Hit, NULL, FVector(0, 0, 5), Size, 0), "a box that stands in the block");
	Expect(Near(Hit.Normal, FVector(0, 0, 1)) && Hit.Location.Z >= 10.f && Hit.Location.Z < 10.5f, "is pushed out over the nearest side");
	Expect(Model->PointCheck(Hit, NULL, FVector(0, 0, 15), Size, 0), "a box above it");
	Expect(Model->FastLineCheck(FVector(200, 0, 50), FVector(-200, 0, 50)) && !Model->FastLineCheck(FVector(0, 0, -50), FVector(0, 0, 50)), "light");

	FVector Corner;
	INT pVertex = INDEX_NONE;
	const FLOAT Distance = Model->FindNearestVertex(FVector(110, 100, 0), Corner, 50, pVertex);
	Expect(Near(Distance, 10) && Near(Corner, FVector(100, 100, 0)), "the nearest corner");
	Expect(Model->FindNearestVertex(FVector(0, 0, 0), Corner, 50, pVertex) == -1.f, "no corner that near");

	// The same block on its side.
	AActor* const Actor = MakeActor(FVector(1000, 0, 0), 1, 1);
	Actor->Rotation = FRotator(0, 16384, 0);
	Expect(!Model->LineCheck(Hit, Actor, NULL, FVector(1000, 0, 0), FVector(1300, 0, -50), Size, 0, 0), "a block that an actor carries");
	Expect(Near(Hit.Normal, FVector(1, 0, 0)) || Near(Hit.Normal, FVector(0, 0, 1)), "has turned sides");
}

/*-----------------------------------------------------------------------------
	Polygons.
-----------------------------------------------------------------------------*/

static FPoly MakeSquare()
{
	FPoly Poly;
	Poly.Init();
	for (const FVector& Point : {FVector(-10, -10, 0), FVector(10, -10, 0), FVector(10, 10, 0), FVector(-10, 10, 0)})
		Poly.Vertex[Poly.NumVertices++] = Point;
	Poly.Finalize(0);
	return Poly;
}

static void TestPolygons()
{
	const FPoly Square = MakeSquare();
	const FVector X(1, 0, 0), Origin(0, 0, 0);
	Expect(Near(Square.Normal, FVector(0, 0, 1)) && Near(Square.Area(), 800), "a square");
	Expect(Near(Square.TextureU | Square.Normal, 0) && Near(Square.TextureU.Size(), 1) && Near(Square.TextureU | Square.TextureV, 0), "has a texture");

	FPoly Front, Back;
	Expect(Square.SplitWithPlane(FVector(4, 0, 0), X, &Front, &Back, 0) == SP_Split, "is cut");
	Expect(Near(Front.Area(), 240) && Near(Back.Area(), 560) && Front.NumVertices == 4 && Back.NumVertices == 4, "into two parts");
	Expect((Front.PolyFlags & PF_EdCut) && (Back.PolyFlags & PF_EdCut), "that know that they are parts");
	Expect(Square.SplitWithPlane(FVector(4, 0, 0), X, NULL, NULL, 0) == SP_Split, "a question only");
	Expect(Square.SplitWithPlane(FVector(-10.1f, 0, 0), X, &Front, &Back, 0) == SP_Front, "in front");
	Expect(Square.SplitWithPlane(FVector(9.9f, 0, 0), X, &Front, &Back, 0) == SP_Back, "nearly behind");
	Expect(Square.SplitWithPlane(FVector(9.9f, 0, 0), X, &Front, &Back, 1) == SP_Split, "precisely");
	Expect(Square.SplitWithPlane(Origin, FVector(0, 0, 1), &Front, &Back, 0) == SP_Coplanar, "in the plane");

	// Through two corners no new vertex is needed.
	Expect(Square.SplitWithPlane(Origin, FVector(1, -1, 0).SafeNormal(), &Front, &Back, 0) == SP_Split, "along the diagonal");
	Expect(Front.NumVertices == 3 && Back.NumVertices == 3 && Near(Front.Area(), 400), "into triangles");

	FPoly Rest = Square;
	Expect(Rest.Split(X, FVector(5, 0, 0)) == 4 && Near(Rest.Area(), 200), "only the front stays");
	Expect(Rest.Split(X, FVector(50, 0, 0)) == 0, "nothing stays");
	Expect(Square.SplitWithPlaneFast(FPlane(FVector(0, 0, 0), X), &Front, &Back) == SP_Split && Near(Front.Area(), 400), "the fast way");

	FPoly Many = Square;
	Many.InsertVertex(1, FVector(0, -10, 0));
	Many.InsertVertex(1, FVector(-10, -10, 0));
	Expect(Many.NumVertices == 6 && Many.Fix() == 5, "a double vertex goes");
	Expect(Many.RemoveColinears() && Many.NumVertices == 4, "and one on a straight edge");
	Expect(Many == Square || Near(Many.Area(), 800), "and the square is left");
	Many = Square;
	Many.InsertVertex(1, FVector(0, 0, 0));
	Expect(!Many.RemoveColinears(), "a dent is not convex");
	Many = Square;
	Many.SplitInHalf(&Rest);
	Expect(Near(Many.Area() + Rest.Area(), 800) && Many.NumVertices == 3 && Rest.NumVertices == 3, "in half");

	Many = Square;
	Many.Reverse();
	Expect(Many.Normal.Z == -1 && Many.Vertex[0] == Square.Vertex[3] && Many != Square, "from behind");
	Many.NumVertices = 2;
	Expect(Many.Finalize(1) == -1, "two vertices are no polygon");

	FVector Crossing;
	Expect(Square.DoesLineIntersect(FVector(3, 3, 5), FVector(3, 3, -5), &Crossing) && Near(Crossing, FVector(3, 3, 0)), "a line through it");
	Expect(!Square.DoesLineIntersect(FVector(13, 3, 5), FVector(13, 3, -5)) && !Square.DoesLineIntersect(FVector(3, 3, 5), FVector(3, 3, 1)), "lines that miss");
	Expect(Square.OnPoly(FVector(10, 10, 0)) && !Square.OnPoly(FVector(10.5f, 0, 0)), "points of its plane");
	Expect(Square.GetTextureSize() == FVector(256, 256, 0), "without a texture");
}

int main()
{
	static FSystemFileManager Files;
	static FConsoleErrors Errors;
	static FConsoleMessages Messages;
	GIsStarted = 1;
	appInit(TEXT("Avaris"), TEXT("Test -NOHOMEDIR"), GNull, &Errors, &Messages, &Files, FConfigCacheIni::Factory, 0);
	GIsScriptable = 0;
	GEngineStats.Init();
	GMem.Init(65536);
	Level = Make<ULevel>();
	Level->Model = new(Level) UModel(NULL, 1);
	Level->Engine = Make<UGameEngine>();
	Level->Engine->Cylinder = Make<UPrimitive>();
	Info = Make<ALevelInfo>();
	Info->Level = Info;
	Info->XLevel = Level;
	Level->Actors.AddItem(Info);

	TestActorTree(0);
	TestActorTree(1);
	TestActorTreeRules();
	TestCylinder();
	TestTriangles();
	TestModel();
	TestPolygons();

	printf("%s\n", Failures ? "FAILED" : "PASS");
	fflush(NULL);
	_exit(Failures != 0);
}
