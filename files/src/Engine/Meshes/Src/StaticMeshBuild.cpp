// Static meshes are built from loose triangles: equal corners become one vertex, triangles with the same material a section.
//
// OpenUT2k4 by GloriousEggroll and contributors (https://github.com/GloriousEggroll/OpenUT2k4, MIT License)
// was used as closest reference implementation.
#include "Engine.h"

static const FLOAT SamePlace = THRESH_POINTS_ARE_SAME * 4.f;
static const FLOAT SameNormal = THRESH_NORMALS_ARE_SAME * 4.f;
static const FLOAT SameUV = 1.f / 1024.f;

static UBOOL IsNear(const FVector& A, const FVector& B, FLOAT Tolerance)
{
	return Abs(A.X - B.X) <= Tolerance && Abs(A.Y - B.Y) <= Tolerance && Abs(A.Z - B.Z) <= Tolerance;
}

// The corners of all triangles, by number (three for each triangle), and which of them are at the same place.
class FMeshCorners
{
public:
	FMeshCorners(const TArray<FStaticMeshTriangle>& InTriangles) : Triangles(InTriangles)
	{
		const INT Num = Triangles.Num() * 3;
		Order.Add(Num);
		Rank.Add(Num);
		for (INT Corner = 0; Corner < Num; ++Corner)
			Order(Corner) = Corner;
		if (Num)
			Sort(&Order(0), Num, [this](INT A, INT B) { return Place(A).X > Place(B).X ? 1 : 0; });
		for (INT Index = 0; Index < Num; ++Index)
			Rank(Order(Index)) = Index;
	}

	const FVector& Place(INT Corner) const		{ return Triangles(Corner / 3).Vertices[Corner % 3]; }

	// In the order of their numbers, with the corner itself.
	void FindNear(INT Corner, TArray<INT>& Near) const
	{
		Near.Reset();
		for (INT Index = Rank(Corner); Index >= 0 && Collect(Corner, Order(Index), Near); --Index);
		for (INT Index = Rank(Corner) + 1; Index < Order.Num() && Collect(Corner, Order(Index), Near); ++Index);
		if (Near.Num())
			Sort(&Near(0), Near.Num(), [](INT A, INT B) { return A - B; });
	}

private:
	const TArray<FStaticMeshTriangle>&	Triangles;
	TArray<INT>							Order;		// Corners from the lowest X to the highest.
	TArray<INT>							Rank;		// Where a corner is in there.

	UBOOL Collect(INT Corner, INT Other, TArray<INT>& Near) const
	{
		if (IsNear(Place(Corner), Place(Other), SamePlace))
			Near.AddItem(Other);
		return Abs(Place(Corner).X - Place(Other).X) <= SamePlace;
	}
};

static UBOOL IsSameVertex(const UStaticMesh* Mesh, INT Vertex, const FVector& Normal, const FColor& Color, const FStaticMeshUV* UVs, INT NumUVs)
{
	if (!IsNear(Mesh->VertexStream.Vertices(Vertex).Normal, Normal, SameNormal) || FColor(Mesh->ColorStream.Colors(Vertex)) != Color)
		return 0;
	for (INT Set = 0; Set < NumUVs; ++Set)
	{
		const FStaticMeshUV& Other = Mesh->UVStreams(Set).UVs(Vertex);
		if (Abs(Other.U - UVs[Set].U) > SameUV || Abs(Other.V - UVs[Set].V) > SameUV)
			return 0;
	}
	return 1;
}

static INT AddVertex(UStaticMesh* Mesh, const FVector& Place, const FVector& Normal, const FColor& Color, const FStaticMeshUV* UVs, INT NumUVs)
{
	FStaticMeshVertex Vertex;
	Vertex.Position = Place;
	Vertex.Normal = Normal;
	Mesh->ColorStream.Colors.AddItem(Color);
	Mesh->AlphaStream.Colors.AddItem(FColor(255, 255, 255, Color.A));
	for (INT Set = 0; Set < Mesh->UVStreams.Num(); ++Set)
	{
		TArray<FStaticMeshUV>& Stream = Mesh->UVStreams(Set).UVs;
		const INT Index = Stream.AddZeroed();
		if (Set < NumUVs)
			Stream(Index) = UVs[Set];
	}
	return Mesh->VertexStream.Vertices.AddItem(Vertex);
}

void UStaticMesh::Build()
{
	guard(UStaticMesh::Build);
	GWarn->BeginSlowTask(*FString::Printf(TEXT("(%s) Building"), GetPathName()), 1);
	UObject* Package = this;
	while (Package->GetOuter())
		Package = Package->GetOuter();
	if (UPackage* const Changed = Cast<UPackage>(Package))
		Changed->bDirty = 1;

	if (!RawTriangles.Num())
		RawTriangles.Load();
	const TArray<FStaticMeshTriangle>& Triangles = RawTriangles;
	const INT NumTriangles = Triangles.Num();

	Sections.Empty();
	TArray<FRawIndexBuffer> Lists;			// The corners of each section.
	for (INT Index = 0; Index < Materials.Num(); ++Index)
	{
		new(Sections) FStaticMeshSection;
		new(Lists) FRawIndexBuffer;
	}
	VertexStream.Vertices.Empty();
	ColorStream.Colors.Empty();
	AlphaStream.Colors.Empty();
	UVStreams.Empty();
	TArray<FVector> Normals;
	Normals.Add(NumTriangles);
	for (INT Index = 0; Index < NumTriangles; ++Index)
	{
		const FStaticMeshTriangle& Triangle = Triangles(Index);
		Normals(Index) = FPlane(Triangle.Vertices[2], Triangle.Vertices[1], Triangle.Vertices[0]);
		while (UVStreams.Num() < Triangle.NumUVs)
		{
			const INT Set = UVStreams.Num();
			(new(UVStreams) FStaticMeshUVStream)->CoordinateIndex = Set;
		}
	}

	const FMeshCorners Corners(Triangles);
	TArray<INT> MadeVertex;					// The vertex that was made for a corner, if any.
	MadeVertex.Add(NumTriangles * 3);
	for (INT Corner = 0; Corner < MadeVertex.Num(); ++Corner)
		MadeVertex(Corner) = INDEX_NONE;
	TArray<INT> Near;
	TArray<_WORD> Lines;
	TArray<FCollisionTriangle> Solid;
	INT NumFlat = 0;
	for (INT Index = 0; Index < NumTriangles; ++Index)
	{
		if ((Index & 255) == 0)
			GWarn->StatusUpdatef(Index, NumTriangles, TEXT("(%s) Indexing vertices..."), GetPathName());
		const FStaticMeshTriangle& Triangle = Triangles(Index);
		const FVector* const V = Triangle.Vertices;
		if (IsNear(V[0], V[1], SamePlace) || IsNear(V[1], V[2], SamePlace) || IsNear(V[0], V[2], SamePlace))
		{
			++NumFlat;
			continue;
		}

		INT Vertices[3];
		for (INT Side = 0; Side < 3; ++Side)
		{
			const INT Corner = Index * 3 + Side;
			Corners.FindNear(Corner, Near);

			// The surface is round where triangles of the same group meet.
			FVector Normal(0, 0, 0);
			INT Last = INDEX_NONE;
			for (INT Other = 0; Other < Near.Num(); ++Other)
			{
				const INT Neighbour = Near(Other) / 3;
				if (Neighbour != Last && (Neighbour == Index || (Triangle.SmoothingMask & Triangles(Neighbour).SmoothingMask)))
					Normal += Normals(Neighbour);
				Last = Neighbour;
			}
			Normal.Normalize();

			INT& Vertex = Vertices[Side] = INDEX_NONE;
			for (INT Other = 0; Other < Near.Num() && Vertex == INDEX_NONE; ++Other)
			{
				const INT Made = MadeVertex(Near(Other));
				if (Made != INDEX_NONE && IsSameVertex(this, Made, Normal, Triangle.Colors[Side], Triangle.UVs[Side], Triangle.NumUVs))
					Vertex = Made;
			}
			if (Vertex == INDEX_NONE)
				Vertex = MadeVertex(Corner) = AddVertex(this, V[Side], Normal, Triangle.Colors[Side], Triangle.UVs[Side], Triangle.NumUVs);
		}
		if (Vertices[0] == Vertices[1] || Vertices[1] == Vertices[2] || Vertices[0] == Vertices[2])
			continue;

		FCollisionTriangle Face;
		Face.MaterialIndex = Triangle.MaterialIndex;
		for (INT Side = 0; Side < 3; ++Side)
		{
			Face.Corners[Side] = Vertices[Side];
			Lists(Triangle.MaterialIndex).Indices.AddItem(Vertices[Side]);
			Lines.AddItem(Vertices[Side]);
		}
		++Sections(Triangle.MaterialIndex).NumTriangles;
		if (Materials(Triangle.MaterialIndex).EnableCollision && !Normals(Index).IsZero())
			Solid.AddItem(Face);
	}
	if (NumFlat)
		debugf(TEXT("%s: %i triangles without an area"), GetPathName(), NumFlat);
	if (VertexStream.Vertices.Num() > 65536)
		debugf(NAME_Warning, TEXT("%s has %i vertices, more than 65536 can not be drawn"), GetPathName(), VertexStream.Vertices.Num());

	IndexBuffer.Indices.Empty();
	for (INT Index = 0; Index < Sections.Num(); ++Index)
	{
		FStaticMeshSection& Section = Sections(Index);
		TArray<_WORD>& List = Lists(Index).Indices;
		if (!List.Num())
			continue;
		Section.NumPrimitives = Lists(Index).Stripify(bCacheOptimize, UseTriStrips);
		Section.IsStrip = UseTriStrips;
		Section.FirstIndex = IndexBuffer.Indices.Num();
		Section.MinVertexIndex = Section.MaxVertexIndex = List(0);
		for (INT Corner = 0; Corner < List.Num(); ++Corner)
		{
			Section.MinVertexIndex = Min(Section.MinVertexIndex, List(Corner));
			Section.MaxVertexIndex = Max(Section.MaxVertexIndex, List(Corner));
			IndexBuffer.Indices.AddItem(List(Corner));
		}
	}
	MakeLines(Lines);

	BoundingBox = FBox(0);
	for (INT Vertex = 0; Vertex < VertexStream.Vertices.Num(); ++Vertex)
		BoundingBox += VertexStream.Vertices(Vertex).Position;
	BoundingSphere = FSphere(&BoundingBox.Min, 2);
	MeasurePacking();
	CollisionTree.Build(VertexStream.Vertices, Solid);

	++VertexStream.Revision;
	++ColorStream.Revision;
	++AlphaStream.Revision;
	++IndexBuffer.Revision;
	for (INT Set = 0; Set < UVStreams.Num(); ++Set)
		++UVStreams(Set).Revision;
	GWarn->EndSlowTask();
	unguard;
}

// The lines between the corners of triangles, each only once.
void UStaticMesh::MakeLines(const TArray<_WORD>& Corners)
{
	guard(UStaticMesh::MakeLines);
	TArray<DWORD> Lines;
	for (INT First = 0; First + 2 < Corners.Num(); First += 3)
		for (INT Side = 0; Side < 3; ++Side)
		{
			const DWORD A = Corners(First + Side), B = Corners(First + (Side + 1) % 3);
			Lines.AddItem(Min(A, B) << 16 | Max(A, B));
		}
	if (Lines.Num())
		Sort(&Lines(0), Lines.Num(), [](DWORD A, DWORD B) { return A > B ? 1 : 0; });
	WireframeIndexBuffer.Indices.Empty();
	for (INT Index = 0; Index < Lines.Num(); ++Index)
		if (!Index || Lines(Index) != Lines(Index - 1))
		{
			WireframeIndexBuffer.Indices.AddItem(Lines(Index) >> 16);
			WireframeIndexBuffer.Indices.AddItem(Lines(Index) & 0xffff);
		}
	++WireframeIndexBuffer.Revision;
	unguard;
}

// Which center and size put all vertices between -1 and 1. The size grows as long as the rounding leaves one outside.
void UStaticMesh::MeasurePacking()
{
	guard(UStaticMesh::MeasurePacking);
	CompressionOffset = BoundingBox.GetCenter();
	FVector Size = BoundingBox.GetExtent();
	for (UBOOL bOutside = 1; bOutside; Size *= 1.00001f)
	{
		bOutside = 0;
		CompressionScale = FVector(Max(Size.X, 0.000001f), Max(Size.Y, 0.000001f), Max(Size.Z, 0.000001f));
		CompressionInvScale = FVector(1.f / CompressionScale.X, 1.f / CompressionScale.Y, 1.f / CompressionScale.Z);
		for (INT Vertex = 0; Vertex < VertexStream.Vertices.Num() && !bOutside; ++Vertex)
		{
			const FVector Packed = (VertexStream.Vertices(Vertex).Position - CompressionOffset) * CompressionInvScale;
			bOutside = Abs(Packed.X) > 1.f || Abs(Packed.Y) > 1.f || Abs(Packed.Z) > 1.f;
		}
	}
	unguard;
}
