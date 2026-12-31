// The triangles of a mesh that can be hit, in a tree of boxes.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#pragma once

struct FCollisionTriangle
{
	_WORD	Corners[3];			// vertices of the mesh
	_WORD	MaterialIndex;

	friend FArchive& operator<<(FArchive& Ar, FCollisionTriangle& T)
	{
		return Ar << T.Corners[0] << T.Corners[1] << T.Corners[2] << T.MaterialIndex;
	}
};

struct FTriangleTreeNode
{
	FVector	Min, Max;
	UBOOL	bIsLeaf;
	union
	{
		_WORD	Children[2];
		struct { _WORD NumTriangles, FirstTriangle; };		// of a leaf
	};

	friend FArchive& operator<<(FArchive& Ar, FTriangleTreeNode& N)
	{
		return Ar << N.Min << N.Max << N.bIsLeaf << N.Children[0] << N.Children[1];
	}
};

// A point or a box on its way through a mesh, in the space of the mesh, and the first triangle that it hits.
struct ENGINE_API FTriangleTrace
{
	FVector	Start, End;
	FVector	Way, OneOverWay;
	FVector	Extent;				// of the box in the world, along
	FVector	Axes[3];			// these directions of the mesh.
	FVector	Bounds;				// Half of the size of a box around it along the axes of the mesh.

	FLOAT	Time;				// For a box that stands still: how deep it is in the triangle.
	FVector	Normal;
	INT		MaterialIndex;
	UBOOL	bStartsInside;		// of a triangle, which then counts as not hit.

	FTriangleTrace(const FMatrix& WorldToMesh, const FVector& InStart, const FVector& InEnd, const FVector& InExtent);
};

class ENGINE_API FTriangleTree
{
public:
	TArray<FTriangleTreeNode>	Nodes;			// The first one holds all the others.
	TArray<FCollisionTriangle>	Triangles;		// in the order of the leaves

	void Build(const TArray<FStaticMeshVertex>& Vertices, const TArray<FCollisionTriangle>& InTriangles);

	// These return 1 for a hit.
	UBOOL TraceLine(FTriangleTrace& Trace, const TArray<FStaticMeshVertex>& Vertices) const;
	UBOOL TraceBox(FTriangleTrace& Trace, const TArray<FStaticMeshVertex>& Vertices) const;
	UBOOL TouchesBox(FTriangleTrace& Trace, const TArray<FStaticMeshVertex>& Vertices) const;

	// Collects the leaves that are partly in front of all planes, and returns how many triangles they have.
	INT FindLeaves(const FPlane* Planes, INT NumPlanes, TArray<_WORD>& Leaves) const;

	friend FArchive& operator<<(FArchive& Ar, FTriangleTree& T)
	{
		return Ar << T.Nodes << T.Triangles;
	}

private:
	void Split(INT Index, INT First, INT Num, const TArray<FStaticMeshVertex>& Vertices, TArray<FVector>& Centers);
	template <class T> UBOOL Walk(T& Check, INT Index) const;
};
