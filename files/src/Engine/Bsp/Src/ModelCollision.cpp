// Points, lines and boxes against models: the walls of the level, movers, volumes.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "Engine.h"

/*-----------------------------------------------------------------------------
	Size.
-----------------------------------------------------------------------------*/

UBOOL UModel::UseCylinderCollision(const AActor* Owner)
{
	return 0;
}

FBox UModel::GetCollisionBoundingBox(const AActor* Owner) const
{
	guard(UModel::GetCollisionBoundingBox);
	return Owner ? BoundingBox.TransformBy(Owner->LocalToWorld()) : BoundingBox;
	unguard;
}

FBox UModel::GetRenderBoundingBox(const AActor* Owner)
{
	return BoundingBox;
}

FVector UModel::GetEncroachExtent(AActor* Owner)
{
	return GetCollisionBoundingBox(Owner).GetExtent();
}

FVector UModel::GetEncroachCenter(AActor* Owner)
{
	return GetCollisionBoundingBox(Owner).GetCenter();
}

namespace
{

// A model where its actor stands. The level itself stands where it is.
struct FPlacedModel
{
	UModel&			Model;
	AActor* const	Owner;
	FMatrix			Matrix;
	FMatrix			Adjoint;
	FLOAT			Determinant;

	FPlacedModel(UModel& InModel, AActor* InOwner) : Model(InModel), Owner(InOwner)
	{
		if (!Owner)
			return;
		Matrix = Owner->LocalToWorld();
		Adjoint = Matrix.TransposeAdjoint();
		Determinant = Matrix.Determinant();
	}
	FPlane Place(const FPlane& Plane) const
	{
		return Owner ? Plane.TransformByUsingAdjointT(Matrix, Determinant, Adjoint) : Plane;
	}
};

/*-----------------------------------------------------------------------------
	Boxes against the solid parts.
-----------------------------------------------------------------------------*/

const FVector Axes[3] = {FVector(1, 0, 0), FVector(0, 1, 0), FVector(0, 0, 1)};

// One solid leaf of the tree: the planes around it, and the box around them.
class FSolid
{
public:
	FSolid(const FPlacedModel& InPlaced, INT iCollisionBound) : Placed(InPlaced), Nodes(&InPlaced.Model.LeafHulls(iCollisionBound))
	{
		for (Num = 0; Nodes[Num] != INDEX_NONE && Num < MaxPlanes; ++Num)
		{
			FPlane& Plane = Planes[Num];
			Plane = Placed.Place(Placed.Model.Nodes(Nodes[Num] & ~Flipped).Plane);
			if (Nodes[Num] & Flipped)
				Plane = Plane.Flip();
			Up[Num] = Down[Num] = 0;
			for (INT Axis = 0; Axis < 3; ++Axis)
			{
				Up[Num] |= (Plane.Component(Axis) > 0.f) << Axis;
				Down[Num] |= (Plane.Component(Axis) < 0.f) << Axis;
			}
		}
		const FLOAT* const Bounds = (const FLOAT*)&Nodes[Num + 1];
		Min = FVector(Bounds[0], Bounds[1], Bounds[2]);
		Max = FVector(Bounds[3], Bounds[4], Bounds[5]);
	}

	// Calls Clip(Plane, Node) for all sides. The box that is checked counts as a point, and the solid as larger by its
	// size: that needs additional sides at the edges. False as soon as Clip says that the box is outside.
	template <class T> UBOOL ClipBy(T& Clip) const
	{
		for (INT Index = 0; Index < Num; ++Index)
			if (!Clip.ClipTo(Planes[Index], Nodes[Index] & ~Flipped))
				return 0;

		// A little off, so that a flat wall is hit by its own plane.
		const FPlane Sides[6] =
		{
			FPlane(0, 0, -1, 0.1 - Min.Z), FPlane(0, 0, 1, Max.Z + 0.1),
			FPlane(-1, 0, 0, 0.1 - Min.X), FPlane(1, 0, 0, Max.X - 0.1),
			FPlane(0, -1, 0, 0.1 - Min.Y), FPlane(0, 1, 0, Max.Y - 0.1),
		};
		for (const FPlane& Side : Sides)
			if (!Clip.ClipTo(Placed.Place(Side), INDEX_NONE))
				return 0;

		for (INT First = 1; First < Num; ++First)
			for (INT Second = 0; Second < First; ++Second)
			{
				const INT Edges = (Up[First] | Up[Second]) & (Down[First] | Down[Second]);
				for (INT Axis = 0; Edges && Axis < 3; ++Axis)
					if ((Edges & (1 << Axis)) && !ClipByEdge(Clip, Planes[First], Planes[Second], Axes[Axis]))
						return 0;
			}
		return 1;
	}

private:
	enum { MaxPlanes = 64, Flipped = 0x40000000 };

	const FPlacedModel&	Placed;
	const INT* const	Nodes;
	INT					Num;
	FPlane				Planes[MaxPlanes];
	BYTE				Up[MaxPlanes], Down[MaxPlanes];		// Bits of the axes along which a plane looks.
	FVector				Min, Max;

	// Two planes that look up and down an axis meet in an edge that an edge of the box can touch.
	template <class T> static UBOOL ClipByEdge(T& Clip, const FPlane& First, const FPlane& Second, const FVector& Axis)
	{
		if (!(((Axis ^ First) | (Axis ^ Second)) > 0.001f))
			return 1;
		FVector Point, Direction;
		FIntersectPlanes2(Point, Direction, First, Second);
		FVector Normal = (Axis ^ Direction).UnsafeNormal();
		if ((First | Normal) < 0.f)
			Normal *= -1.f;
		return Clip.ClipTo(FPlane(Point, Normal), INDEX_NONE);
	}
};

// A box that stands still. Hit says how to push it out over the nearest side.
struct FBoxInModel
{
	const FPlacedModel	Placed;
	FCheckResult&		Hit;
	const FVector&		Point;
	const FVector&		Extent;
	const DWORD			ExtraNodeFlags;
	FLOAT				Nearest = 100000.f;

	FBoxInModel(UModel& Model, AActor* Owner, FCheckResult& InHit, const FVector& InPoint, const FVector& InExtent, DWORD InExtraNodeFlags)
		: Placed(Model, Owner), Hit(InHit), Point(InPoint), Extent(InExtent), ExtraNodeFlags(InExtraNodeFlags) {}

	UBOOL ClipTo(const FPlane& Side, INT Node)
	{
		const FLOAT Reach = FBoxPushOut(Side, Extent);
		const FLOAT Distance = Side.PlaneDot(Point);
		if (Distance > 0.f && Distance < Nearest && Distance < Reach)
		{
			Nearest = Distance;
			Hit.Location = Point + 1.02f * Side * (Reach - Distance);
			Hit.Normal = Side;
			Hit.Item = Node;
		}
		return Distance < Reach;
	}

	UBOOL Touches(INT iParent, INT iNode, UBOOL Outside)
	{
		UBOOL Result = 0;
		while (iNode != INDEX_NONE)
		{
			const FBspNode& Node = Placed.Model.Nodes(iNode);
			const FPlane Plane = Placed.Place(Node.Plane);
			const FLOAT Reach = FBoxPushOut(Plane, Extent * 1.1f);
			const FLOAT Distance = Plane.PlaneDot(Point);
			if (Distance > -Reach && Touches(iNode, Node.iFront, Node.ChildOutside(1, Outside, ExtraNodeFlags)))
				Result = 1;
			if (Distance > Reach)
				return Result;
			Outside = Node.ChildOutside(0, Outside, ExtraNodeFlags);
			iParent = iNode;
			iNode = Node.iBack;
		}
		const INT iCollisionBound = Placed.Model.Nodes(iParent).iCollisionBound;
		if (Outside || iCollisionBound == INDEX_NONE)
			return Result;
		return FSolid(Placed, iCollisionBound).ClipBy(*this) || Result;
	}
};

// A box that moves.
struct FBoxThroughModel
{
	const FPlacedModel	Placed;
	const FVector&		Start;
	const FVector&		End;
	const FVector&		Extent;
	FLOAT				Time = 2.f;				// of the first hit
	FVector				Normal;
	UBOOL				bHit = 0;

	FBoxThroughModel(UModel& Model, AActor* Owner, const FVector& InStart, const FVector& InEnd, const FVector& InExtent)
		: Placed(Model, Owner), Start(InStart), End(InEnd), Extent(InExtent) {}

	// The time in which the box is inside of all sides so far.
	FLOAT	Enter, Leave;
	FVector	EnterNormal;

	UBOOL ClipTo(const FPlane& Side, INT Node)
	{
		const FLOAT Reach = FBoxPushOut(Side, Extent);
		const FLOAT From = Side.PlaneDot(Start);
		const FLOAT To = Side.PlaneDot(End);
		const FLOAT Nearer = From - To;
		FLOAT Way = From - Reach;
		if (From > To && Way >= -Reach && Way < 0.f)		// It touches already and goes on into it.
			Way = 0.f;
		if (Nearer < -0.00001f)
			Leave = Min(Leave, Way / Nearer);
		else if (Nearer > 0.00001f)
		{
			if (Way / Nearer > Enter)
			{
				Enter = Way / Nearer;
				EnterNormal = Side;
			}
		}
		else if (From > Reach && To > Reach)
			return 0;
		return Enter < Leave;
	}

	void Trace(INT iParent, INT iNode, UBOOL Outside)
	{
		while (iNode != INDEX_NONE)
		{
			const FBspNode& Node = Placed.Model.Nodes(iNode);
			const FPlane Plane = Placed.Place(Node.Plane);
			const FLOAT From = Plane.PlaneDot(Start);
			const FLOAT To = Plane.PlaneDot(End);
			const FLOAT Reach = FBoxPushOut(Plane, Extent * 1.1f);
			const UBOOL Touches[2] = {From <= Reach || To <= Reach, From >= -Reach || To >= -Reach};
			const INT Near = From >= To;
			if (Touches[Near])
				Trace(iNode, Node.iChild[Near], Node.ChildOutside(Near, Outside));
			if (!Touches[1 - Near])
				return;
			Outside = Node.ChildOutside(1 - Near, Outside);
			iParent = iNode;
			iNode = Node.iChild[1 - Near];
		}
		const INT iCollisionBound = Placed.Model.Nodes(iParent).iCollisionBound;
		if (Outside || iCollisionBound == INDEX_NONE)
			return;
		Enter = -1.f;
		Leave = Time;
		EnterNormal = FVector(0, 0, 0);
		if (FSolid(Placed, iCollisionBound).ClipBy(*this) && Enter > -1.f && Enter < Leave && Leave > 0.f)
		{
			Time = Enter;
			Normal = EnterNormal;
			bHit = 1;
		}
	}
};

/*-----------------------------------------------------------------------------
	Thin lines.
-----------------------------------------------------------------------------*/

struct FLineThroughModel
{
	const FPlacedModel	Placed;
	const DWORD			ExtraNodeFlags;
	FVector				Location;				// of the hit
	INT					iHit = 0;
	UBOOL				bWasOutside = 0;

	FLineThroughModel(UModel& Model, AActor* Owner, DWORD InExtraNodeFlags) : Placed(Model, Owner), ExtraNodeFlags(InExtraNodeFlags) {}

	// Walks through the empty leaves from the start on. False at the first solid one. iWall is the node that was crossed last.
	UBOOL IsFree(INT iNode, INT iWall, FVector Start, const FVector& End, UBOOL Outside)
	{
		const DWORD NodeFlags = ExtraNodeFlags & ~NF_BrightCorners;
		while (iNode != INDEX_NONE)
		{
			const FBspNode& Node = Placed.Model.Nodes(iNode);
			const FPlane Plane = Placed.Place(Node.Plane);
			const FLOAT From = Plane.PlaneDot(Start);
			const FLOAT To = Plane.PlaneDot(End);
			const UBOOL bFront = From > -0.001f && To > -0.001f;
			if (bFront || (From < 0.001f && To < 0.001f))
			{
				Outside = Node.ChildOutside(bFront, Outside, NodeFlags);
				iNode = Node.iChild[bFront];
				continue;
			}
			const FVector Middle = Start + (Start - End) * (From / (To - From));
			const INT Near = From > 0.f;
			if (!IsFree(Node.iChild[Near], iWall, Start, Middle, Node.ChildOutside(Near, Outside, ExtraNodeFlags)))
				return 0;
			Outside = Node.ChildOutside(1 - Near, Outside, ExtraNodeFlags);
			iWall = iNode;
			iNode = Node.iChild[1 - Near];
			Start = Middle;
		}
		if (Outside)
			return bWasOutside = 1;
		// Light may start inside of a corner.
		if ((ExtraNodeFlags & NF_BrightCorners) && !bWasOutside)
			return 1;
		Location = Start;
		iHit = iWall;
		return 0;
	}
};

// The polygon at a place of a wall, from all those in the plane of a node.
INT FindPolygon(const UModel& Model, INT iNode, const FVector& Location)
{
	for (; iNode != INDEX_NONE; iNode = Model.Nodes(iNode).iPlane)
	{
		const FBspNode& Node = Model.Nodes(iNode);
		const FVector Normal = Model.Surfs(Node.iSurf).Plane;
		const auto Corner = [&](INT Index) { return Model.Points(Model.Verts(Node.iVertPool + Index).pVertex); };
		FVector Last = Corner(Node.NumVertices - 1);
		FLOAT LastSide = 0.f;
		UBOOL bInside = 1;
		for (INT Index = 0; Index < Node.NumVertices && bInside; ++Index)
		{
			const FVector Next = Corner(Index);
			const FLOAT Side = FPlane(Next, Normal ^ (Next - Last)).PlaneDot(Location);
			bInside = !((Side < 0.f && LastSide > 0.f) || (Side > 0.f && LastSide < 0.f));
			Last = Next;
			LastSide = Side;
		}
		if (bInside)
			return iNode;
	}
	return INDEX_NONE;
}

}

/*-----------------------------------------------------------------------------
	Interface of the primitives.
-----------------------------------------------------------------------------*/

UBOOL UModel::PointCheck(FCheckResult& Hit, AActor* Owner, const FVector& Location, const FVector& Extent, DWORD ExtraNodeFlags)
{
	guard(UModel::PointCheck);
	FUNC_CLOCK(PC, GStats.DWORDStats(GEngineStats.STATS_BSP_CollisionCycles));
	Hit.Location = Location;
	Hit.Normal = FVector(0, 0, 0);
	Hit.Primitive = this;
	Hit.Actor = Owner;
	Hit.Time = 0.f;
	if (!Nodes.Num())
		return RootOutside;
	if (Extent != FVector(0, 0, 0))
		return !FBoxInModel(*this, Owner, Hit, Location, Extent, ExtraNodeFlags).Touches(0, 0, RootOutside);

	const FPlacedModel Placed(*this, Owner);
	UBOOL Outside = RootOutside;
	for (INT iNode = 0; iNode != INDEX_NONE;)
	{
		const FBspNode& Node = Nodes(iNode);
		const UBOOL bFront = Placed.Place(Node.Plane).PlaneDot(Location) > 0.f;
		Outside = Node.ChildOutside(bFront, Outside);
		Hit.Item = iNode * 2 + bFront;
		iNode = Node.iChild[bFront];
	}
	return Outside;
	unguard;
}

// The start has to be outside of the walls.
UBOOL UModel::LineCheck(FCheckResult& Hit, AActor* Owner, AActor* Source, const FVector& End, const FVector& Start,
	const FVector& Extent, DWORD ExtraNodeFlags, DWORD TraceFlags)
{
	guard(UModel::LineCheck);
	FUNC_CLOCK(PC, GStats.DWORDStats(GEngineStats.STATS_BSP_CollisionCycles));
	const FVector Way = End - Start;
	if (!Nodes.Num())
	{
		// Without any room all is solid, and the line ends where it starts.
		Hit.Time = 0.f;
		Hit.Location = Start;
		Hit.Normal = -Way.SafeNormal();
		Hit.Actor = Owner;
		Hit.Primitive = this;
		Hit.Item = INDEX_NONE;
		return RootOutside;
	}
	if (Extent != FVector(0, 0, 0))
	{
		FBoxThroughModel Box(*this, Owner, Start, End, Extent);
		Box.Trace(0, 0, RootOutside);
		Hit.Time = 1.f;
		if (!Box.bHit)
			return 1;
		Hit.Time = FStopBefore(Box.Time, Way.Size());
		Hit.Location = Start + Way * Hit.Time;
		Hit.Normal = Box.Normal;
		Hit.Actor = Owner;
		Hit.Primitive = this;
		return Hit.Time == 1.f;
	}

	FLineThroughModel Line(*this, Owner, ExtraNodeFlags);
	if (Line.IsFree(0, 0, Start, End, RootOutside))
		return 1;
	Hit.Time = Clamp(((Line.Location - Start) | Way) / (Way | Way) - 0.5f / Way.Size(), 0.f, 1.f);
	Hit.Location = Start + Way * Hit.Time;
	Hit.Actor = Owner;
	Hit.Primitive = this;
	Hit.Item = Line.iHit;
	if (TraceFlags & TRACE_Material)
	{
		Hit.Item = FindPolygon(*this, Line.iHit, Hit.Location);
		Hit.Material = Hit.Item == INDEX_NONE ? NULL : Surfs(Nodes(Hit.Item).iSurf).Material;
	}
	Hit.Normal = Nodes(Line.iHit).Plane;
	if (Owner)
	{
		Hit.Normal = Line.Placed.Adjoint.TransformNormal(Hit.Normal);
		if (Owner->DrawScale != 1.f || Owner->DrawScale3D != FVector(1, 1, 1))
			Hit.Normal.Normalize();
	}
	if ((Way | Hit.Normal) > 0.f)		// A wall is always hit from its front.
		Hit.Normal = -Hit.Normal;
	return 0;
	unguard;
}

/*-----------------------------------------------------------------------------
	Questions about the tree.
-----------------------------------------------------------------------------*/

// Whether a line comes from its start to its end. Without a place, for the light of the editor.
static UBOOL IsLineFree(const TArray<FBspNode>& Nodes, INT iNode, const FVector& Start, FVector End, UBOOL Outside)
{
	while (iNode != INDEX_NONE)
	{
		const FBspNode& Node = Nodes(iNode);
		const UBOOL bSplits = !(Node.NodeFlags & NF_NotCsg);
		const FLOAT From = Node.Plane.PlaneDot(Start);
		const FLOAT To = Node.Plane.PlaneDot(End);
		const INT Near = From >= 0.f;
		const INT Far = To >= 0.f;
		if (Near != Far)
		{
			const FVector Middle = Start + (End - Start) * (From / (From - To));
			if (!IsLineFree(Nodes, Node.iChild[Far], End, Middle, bSplits ? Far : Outside))
				return 0;
			End = Middle;
		}
		Outside = bSplits ? Near : Outside;
		iNode = Node.iChild[Near];
	}
	return Outside;
}

BYTE UModel::FastLineCheck(const FVector& End, const FVector& Start)
{
	guard(UModel::FastLineCheck);
	return IsLineFree(Nodes, Nodes.Num() ? 0 : INDEX_NONE, Start, End, RootOutside);
	unguard;
}

// The leaf and the zone of a point. Zone is that of the level, for places without one.
FPointRegion UModel::PointRegion(AZoneInfo* Zone, FVector Location) const
{
	guard(UModel::PointRegion);
	check(Zone);
	FPointRegion Result(Zone);
	INT iParent = INDEX_NONE;
	UBOOL bFront = 0;
	for (INT iNode = Nodes.Num() ? 0 : INDEX_NONE; iNode != INDEX_NONE; iNode = Nodes(iNode).iChild[bFront])
	{
		bFront = Nodes(iNode).Plane.PlaneDot(Location) >= 0.f;
		iParent = iNode;
	}
	if (iParent == INDEX_NONE)
		return Result;
	Result.iLeaf = Nodes(iParent).iLeaf[bFront];
	Result.ZoneNumber = NumZones ? Nodes(iParent).iZone[bFront] : 0;
	if (Zones[Result.ZoneNumber].ZoneActor)
		Result.Zone = Zones[Result.ZoneNumber].ZoneActor;
	return Result;
	unguard;
}

// Looks for a corner that is nearer than Radius, which shrinks with each one.
static void FindNearestCorner(const UModel& Model, INT iNode, const FVector& Source, FLOAT& Radius, INT& pNearest)
{
	const auto Try = [&](INT pVertex)
	{
		const FLOAT Distance = FDistSquared(Source, Model.Points(pVertex));
		if (Distance < Square(Radius))
		{
			Radius = appSqrt(Distance);
			pNearest = pVertex;
		}
	};
	while (iNode != INDEX_NONE)
	{
		const FBspNode& Node = Model.Nodes(iNode);
		const FLOAT Distance = Node.Plane.PlaneDot(Source);
		if (Distance >= -Radius)
			FindNearestCorner(Model, Node.iFront, Source, Radius, pNearest);
		if (Distance > -Radius && Distance <= Radius)
			for (INT iPolygon = iNode; iPolygon != INDEX_NONE; iPolygon = Model.Nodes(iPolygon).iPlane)
			{
				const FBspNode& Polygon = Model.Nodes(iPolygon);
				Try(Model.Surfs(Polygon.iSurf).pBase);
				for (INT Index = 0; Index < Polygon.NumVertices; ++Index)
					Try(Model.Verts(Polygon.iVertPool + Index).pVertex);
			}
		if (Distance > Radius)
			return;
		iNode = Node.iBack;
	}
}

// The distance to the nearest corner, -1 if there is none within a radius.
FLOAT UModel::FindNearestVertex(const FVector& SourcePoint, FVector& DestPoint, FLOAT MinRadius, INT& pVertex) const
{
	guard(UModel::FindNearestVertex);
	INT pNearest = INDEX_NONE;
	if (Nodes.Num())
		FindNearestCorner(*this, 0, SourcePoint, MinRadius, pNearest);
	if (pNearest == INDEX_NONE)
		return -1.f;
	pVertex = pNearest;
	DestPoint = Points(pNearest);
	return MinRadius;
	unguard;
}

// All polygons that look against a direction and are partly inside of a convex volume.
INT UModel::ConvexVolumeMultiCheck(FBox& Box, FPlane* Planes, INT NumPlanes, const FVector& Normal, TArray<INT>& Result)
{
	guard(UModel::ConvexVolumeMultiCheck);
	Result.Empty();
	const FVector Center = Box.GetCenter();
	const FVector Extent = Box.GetExtent() * 1.1f;

	const auto IsInside = [&](const FBspNode& Node)
	{
		if (Surfs(Node.iSurf).PolyFlags & PF_Invisible)
			return 1;
		for (INT Plane = 0; Plane < NumPlanes; ++Plane)
		{
			INT Corner = 0;
			while (Corner < Node.NumVertices && !(Planes[Plane].PlaneDot(Points(Verts(Node.iVertPool + Corner).pVertex)) > 0.f))
				++Corner;
			if (Corner == Node.NumVertices)
				return 0;
		}
		return 1;
	};

	TArray<INT> Waiting;
	if (Nodes.Num())
		Waiting.AddItem(0);
	while (Waiting.Num())
	{
		const INT iNode = Waiting.Pop();
		const FBspNode& Node = Nodes(iNode);
		const FLOAT Reach = FBoxPushOut(Node.Plane, Extent);
		const FLOAT Distance = Node.Plane.PlaneDot(Center);
		if (!(Distance > Reach) && Node.iBack != INDEX_NONE)
			Waiting.AddItem(Node.iBack);
		if (!(Distance < -Reach) && Node.iFront != INDEX_NONE)
			Waiting.AddItem(Node.iFront);
		if (Distance > Reach || Distance < -Reach)
			continue;
		for (INT iPolygon = iNode; iPolygon != INDEX_NONE; iPolygon = Nodes(iPolygon).iPlane)
			if ((FVector(Nodes(iPolygon).Plane) | Normal) < -KINDA_SMALL_NUMBER && IsInside(Nodes(iPolygon)))
				Result.AddItem(iPolygon);
	}
	return Result.Num();
	unguard;
}
