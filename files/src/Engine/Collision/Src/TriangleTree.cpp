// The triangles of a mesh that can be hit, in a tree of boxes.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "Engine.h"

/*-----------------------------------------------------------------------------
	Building.
-----------------------------------------------------------------------------*/

void FTriangleTree::Build(const TArray<FStaticMeshVertex>& Vertices, const TArray<FCollisionTriangle>& InTriangles)
{
	guard(FTriangleTree::Build);
	Triangles = InTriangles;
	TArray<FVector> Centers(Triangles.Num());
	for (INT Index = 0; Index < Triangles.Num(); ++Index)
	{
		const _WORD* const Corners = Triangles(Index).Corners;
		Centers(Index) = (FVector(Vertices(Corners[0]).Position) + FVector(Vertices(Corners[1]).Position) + FVector(Vertices(Corners[2]).Position)) / 3.f;
	}
	Nodes.Empty(Triangles.Num() * 2);
	Nodes.AddZeroed();
	Split(0, 0, Triangles.Num(), Vertices, Centers);
	unguard;
}

void FTriangleTree::Split(INT Index, INT First, INT Num, const TArray<FStaticMeshVertex>& Vertices, TArray<FVector>& Centers)
{
	enum { MaxTriangles = 5 };

	FBox Box(0);
	for (INT Triangle = First; Triangle < First + Num; ++Triangle)
		for (_WORD Corner : Triangles(Triangle).Corners)
			Box += FVector(Vertices(Corner).Position);
	Nodes(Index).Min = Box.Min;
	Nodes(Index).Max = Box.Max;
	Nodes(Index).bIsLeaf = Num <= MaxTriangles;
	if (Num <= MaxTriangles)
	{
		Nodes(Index).NumTriangles = Num;
		Nodes(Index).FirstTriangle = First;
		return;
	}

	// Across the axis along which the triangles are spread the most.
	FVector Mean(0, 0, 0);
	FVector Spread(0, 0, 0);
	for (INT Triangle = First; Triangle < First + Num; ++Triangle)
		Mean += Centers(Triangle);
	Mean /= Num;
	for (INT Triangle = First; Triangle < First + Num; ++Triangle)
		Spread += (Centers(Triangle) - Mean) * (Centers(Triangle) - Mean);
	const INT Axis = Spread.Z >= Spread.X && Spread.Z >= Spread.Y ? 2 : Spread.Y >= Spread.X ? 1 : 0;

	INT Middle = First;
	for (INT Triangle = First; Triangle < First + Num; ++Triangle)
		if (Centers(Triangle).Component(Axis) < Mean.Component(Axis))
		{
			Exchange(Centers(Triangle), Centers(Middle));
			Exchange(Triangles(Triangle), Triangles(Middle));
			++Middle;
		}
	if (Middle == First || Middle == First + Num)		// All at the same place.
		Middle = First + Num / 2;

	const INT Child = Nodes.AddZeroed(2);
	Nodes(Index).Children[0] = Child;
	Nodes(Index).Children[1] = Child + 1;
	Split(Child, First, Middle - First, Vertices, Centers);
	Split(Child + 1, Middle, First + Num - Middle, Vertices, Centers);
}

/*-----------------------------------------------------------------------------
	Walking.
-----------------------------------------------------------------------------*/

FTriangleTrace::FTriangleTrace(const FMatrix& WorldToMesh, const FVector& InStart, const FVector& InEnd, const FVector& InExtent)
	: Start(WorldToMesh.TransformFVector(InStart)), End(WorldToMesh.TransformFVector(InEnd)), Way(End - Start), Extent(InExtent)
	, Time(3.402823466e+38f), Normal(0, 0, 0), MaterialIndex(INDEX_NONE), bStartsInside(0)
{
	for (INT Axis = 0; Axis < 3; ++Axis)
		OneOverWay.Component(Axis) = Way.Component(Axis) ? 1.f / Way.Component(Axis) : 0.f;
	if (Extent.IsZero())
		return;
	Bounds = FBox(-Extent, Extent).TransformBy(WorldToMesh).GetExtent();
	Axes[0] = WorldToMesh.TransformNormal(FVector(1, 0, 0));
	Axes[1] = WorldToMesh.TransformNormal(FVector(0, 1, 0));
	Axes[2] = WorldToMesh.TransformNormal(FVector(0, 0, 1));
}

namespace
{

typedef TArray<FStaticMeshVertex> FVertices;

// What all checks share. A check tells when it comes to a node, whether that is still worth it, and what it does with a triangle.
struct FTriangleCheck
{
	FTriangleTrace&		Trace;
	const FVertices&	Vertices;

	FTriangleCheck(FTriangleTrace& InTrace, const FVertices& InVertices) : Trace(InTrace), Vertices(InVertices) {}
	FVector Corner(const FCollisionTriangle& Triangle, INT Index) const
	{
		return Vertices(Triangle.Corners[Index]).Position;
	}
	UBOOL Hit(FLOAT Time, const FVector& Normal, INT MaterialIndex)
	{
		Trace.Time = Time;
		Trace.Normal = Normal;
		Trace.MaterialIndex = MaterialIndex;
		return 1;
	}
};

struct FLineCheck : public FTriangleCheck
{
	using FTriangleCheck::FTriangleCheck;

	UBOOL Enters(const FTriangleTreeNode& Node, FLOAT& Time) const
	{
		return FLineBoxIntersection(FBox(Node.Min, Node.Max), Trace.Start, Trace.Way, Trace.OneOverWay, Time);
	}
	UBOOL IsWorthIt(FLOAT Time, UBOOL bSecond, UBOOL bHit) const
	{
		return Trace.Time > Time;
	}
	UBOOL Test(const FCollisionTriangle& Triangle)
	{
		const FVector Corners[3] = {Corner(Triangle, 0), Corner(Triangle, 1), Corner(Triangle, 2)};
		const FVector Normal = ((Corners[1] - Corners[2]) ^ (Corners[0] - Corners[2])).SafeNormal();
		const FPlane Plane(Corners[0], Normal);
		const FLOAT From = Plane.PlaneDot(Trace.Start);
		const FLOAT To = Plane.PlaneDot(Trace.End);
		if ((From > -0.001f && To > -0.001f) || (From < 0.001f && To < 0.001f))
			return 0;
		const FLOAT Time = -From / (To - From);
		if (Time >= Trace.Time)
			return 0;
		const FVector Point = Trace.Start + Trace.Way * Time;
		for (INT Index = 0; Index < 3; ++Index)
		{
			const FVector Outwards = Normal ^ (Corners[(Index + 1) % 3] - Corners[Index]);
			if ((Outwards | Point) - (Outwards | Corners[Index]) >= 0.f)
				return 0;
		}
		return Hit(Time, Normal, Triangle.MaterialIndex);
	}
};

// Boxes and triangles do not touch if there is a direction in which one is completely in front of the other.
struct FBoxCheck : public FTriangleCheck
{
	using FTriangleCheck::FTriangleCheck;

	FBox Around(const FTriangleTreeNode& Node) const
	{
		return FBox(Node.Min - Trace.Bounds, Node.Max + Trace.Bounds);
	}
	FLOAT Reach(const FVector& Direction) const
	{
		return Trace.Extent.X * Abs(Direction | Trace.Axes[0]) + Trace.Extent.Y * Abs(Direction | Trace.Axes[1]) + Trace.Extent.Z * Abs(Direction | Trace.Axes[2]);
	}
	// Calls Try(Direction, Reach) for all directions that can part them, until it returns false.
	template <class T> UBOOL ForEachDirection(const FVector* Corners, T Try) const
	{
		for (INT Axis = 0; Axis < 3; ++Axis)
			if (!Try(Trace.Axes[Axis], Trace.Extent.Component(Axis) * Trace.Axes[Axis].SizeSquared(), 0))
				return 0;
		const FVector Edges[3] = {Corners[1] - Corners[0], Corners[2] - Corners[1], Corners[0] - Corners[2]};
		FVector Direction = Edges[0] ^ Edges[1];
		if (!Try(Direction, Reach(Direction), 1))
			return 0;
		for (const FVector& Axis : Trace.Axes)
			for (const FVector& Edge : Edges)
			{
				Direction = Axis ^ Edge;
				if (!Try(Direction, Reach(Direction), 1))
					return 0;
			}
		return 1;
	}
	// The triangle along a direction, larger by the box, so that this counts as a point.
	struct FShadow
	{
		FLOAT Low, High;
		FShadow(const FVector* Corners, const FVector& Direction, FLOAT Reach)
		{
			const FLOAT Places[3] = {Direction | Corners[0], Direction | Corners[1], Direction | Corners[2]};
			Low = Min(Places[0], Min(Places[1], Places[2])) - Reach;
			High = Max(Places[0], Max(Places[1], Places[2])) + Reach;
		}
	};
};

struct FMovingBoxCheck : public FBoxCheck
{
	using FBoxCheck::FBoxCheck;

	UBOOL Enters(const FTriangleTreeNode& Node, FLOAT& Time) const
	{
		return FLineBoxIntersection(Around(Node), Trace.Start, Trace.Way, Trace.OneOverWay, Time);
	}
	UBOOL IsWorthIt(FLOAT Time, UBOOL bSecond, UBOOL bHit) const
	{
		return !bSecond || !bHit || Trace.Time > Time;
	}
	UBOOL Test(const FCollisionTriangle& Triangle)
	{
		const FVector Corners[3] = {Corner(Triangle, 0), Corner(Triangle, 1), Corner(Triangle, 2)};
		FLOAT Enter = -1.f;
		FLOAT Leave = 1.f;
		FVector Normal(0, 0, 0);
		const UBOOL bTouches = ForEachDirection(Corners, [&](const FVector& Direction, FLOAT Reach, UBOOL bCanBeZero)
		{
			if (bCanBeZero && Direction.SizeSquared() < DELTA)
				return 1;
			const FShadow Shadow(Corners, Direction, Reach);
			const FLOAT From = Direction | Trace.Start;
			const FLOAT Way = (Direction | Trace.End) - From;
			const UBOOL bBefore = From < Shadow.Low;
			if (bBefore || From > Shadow.High)
			{
				if (bBefore ? Way < DELTA : Way > -DELTA)
					return 0;
				const FLOAT Time = ((bBefore ? Shadow.Low : Shadow.High) - From) / Way;
				if (Time > Enter)
				{
					Enter = Time;
					Normal = bBefore ? -Direction : Direction;
				}
				Leave = Min(Leave, ((bBefore ? Shadow.High : Shadow.Low) - From) / Way);
			}
			else if (Way > DELTA)
				Leave = Min(Leave, (Shadow.High - From) / Way);
			else if (Way < -DELTA)
				Leave = Min(Leave, (Shadow.Low - From) / Way);
			return INT(Leave >= Enter);
		});
		if (!bTouches)
			return 0;
		if (!(Enter >= 0.f))
		{
			Trace.bStartsInside = 1;
			return 0;
		}
		return Enter < Trace.Time && Hit(Enter, Normal, Triangle.MaterialIndex);
	}
};

struct FStandingBoxCheck : public FBoxCheck
{
	using FBoxCheck::FBoxCheck;

	UBOOL Enters(const FTriangleTreeNode& Node, FLOAT& Time) const
	{
		const FBox Box = Around(Node);
		const FVector& P = Trace.Start;
		Time = 0.f;
		return P.X >= Box.Min.X && P.X <= Box.Max.X && P.Y >= Box.Min.Y && P.Y <= Box.Max.Y && P.Z >= Box.Min.Z && P.Z <= Box.Max.Z;
	}
	UBOOL IsWorthIt(FLOAT Time, UBOOL bSecond, UBOOL bHit) const
	{
		return 1;
	}
	// The way out is along the direction in which it is the least deep inside.
	UBOOL Test(const FCollisionTriangle& Triangle)
	{
		const FVector Corners[3] = {Corner(Triangle, 0), Corner(Triangle, 1), Corner(Triangle, 2)};
		FLOAT Depth = Trace.Time;
		FVector Normal;
		const UBOOL bTouches = ForEachDirection(Corners, [&](const FVector& Direction, FLOAT Reach, UBOOL bCanBeZero)
		{
			const FShadow Shadow(Corners, Direction, Reach);
			const FLOAT Place = Direction | Trace.Start;
			if (!(Place >= Shadow.Low && Place <= Shadow.High))
				return 0;
			const FLOAT Size = Direction.Size();
			// The directions across two edges are turned around here. That counts if both ways are as long.
			const UBOOL bTurned = bCanBeZero;
			for (INT Side = 0; Side < 2; ++Side)
			{
				const UBOOL bUp = Side != bTurned;
				const FLOAT Way = bUp ? Shadow.High - Place : Place - Shadow.Low;
				if (Way < Depth * Size)
				{
					const FLOAT OneOverSize = 1.f / Size;
					Depth = Way * OneOverSize;
					Normal = (bUp ? Direction : -Direction) * OneOverSize;
				}
			}
			return 1;
		});
		return bTouches && Depth < Trace.Time && Hit(Depth, Normal, Triangle.MaterialIndex);
	}
};

}

template <class T> UBOOL FTriangleTree::Walk(T& Check, INT Index) const
{
	const FTriangleTreeNode& Node = Nodes(Index);
	UBOOL bHit = 0;
	if (Node.bIsLeaf)
	{
		for (INT Triangle = Node.FirstTriangle; Triangle < Node.FirstTriangle + Node.NumTriangles; ++Triangle)
			bHit |= Check.Test(Triangles(Triangle));
		return bHit;
	}

	FLOAT Times[2];
	const UBOOL bEnters[2] = {Check.Enters(Nodes(Node.Children[0]), Times[0]), Check.Enters(Nodes(Node.Children[1]), Times[1])};
	const INT Near = !bEnters[0] || (bEnters[1] && Times[1] < Times[0]);
	const INT Far = 1 - Near;
	if (bEnters[Near] && Check.IsWorthIt(Times[Near], 0, 0))
		bHit = Walk(Check, Node.Children[Near]);
	if (bEnters[0] && bEnters[1] && Check.IsWorthIt(Times[Far], 1, bHit))
		bHit |= Walk(Check, Node.Children[Far]);
	return bHit;
}

UBOOL FTriangleTree::TraceLine(FTriangleTrace& Trace, const TArray<FStaticMeshVertex>& Vertices) const
{
	guard(FTriangleTree::TraceLine);
	FLineCheck Check(Trace, Vertices);
	FLOAT Time;
	return Nodes.Num() && Check.Enters(Nodes(0), Time) && Walk(Check, 0);
	unguard;
}

UBOOL FTriangleTree::TraceBox(FTriangleTrace& Trace, const TArray<FStaticMeshVertex>& Vertices) const
{
	guard(FTriangleTree::TraceBox);
	FMovingBoxCheck Check(Trace, Vertices);
	FLOAT Time;
	return Nodes.Num() && Check.Enters(Nodes(0), Time) && Walk(Check, 0);
	unguard;
}

UBOOL FTriangleTree::TouchesBox(FTriangleTrace& Trace, const TArray<FStaticMeshVertex>& Vertices) const
{
	guard(FTriangleTree::TouchesBox);
	FStandingBoxCheck Check(Trace, Vertices);
	FLOAT Time;
	Trace.Time = 100000.f;
	return Nodes.Num() && Check.Enters(Nodes(0), Time) && Walk(Check, 0);
	unguard;
}

INT FTriangleTree::FindLeaves(const FPlane* Planes, INT NumPlanes, TArray<_WORD>& Leaves) const
{
	guard(FTriangleTree::FindLeaves);
	INT Found = 0;
	TArray<INT> Waiting;
	if (Nodes.Num())
		Waiting.AddItem(0);
	while (Waiting.Num())
	{
		const INT Index = Waiting.Pop();
		const FTriangleTreeNode& Node = Nodes(Index);
		if (Node.bIsLeaf)			// Too small to be worth a look.
		{
			Leaves.AddItem(Index);
			Found += Node.NumTriangles;
			continue;
		}
		const FVector Extent = (Node.Max - Node.Min) * 0.5f;
		INT Plane = 0;
		while (Plane < NumPlanes && !(Planes[Plane].PlaneDot(Node.Min + Extent) < -FBoxPushOut(Planes[Plane], Extent)))
			++Plane;
		if (Plane < NumPlanes)
			continue;
		Waiting.AddItem(Node.Children[1]);
		Waiting.AddItem(Node.Children[0]);
	}
	return Found;
	unguard;
}
