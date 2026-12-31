// Static meshes in packages. Those of the disc keep most of the data in the resource files beside them.
//
// OpenUT2k4 by GloriousEggroll and contributors (https://github.com/GloriousEggroll/OpenUT2k4, MIT License)
// was used as closest reference implementation.
#include "Engine.h"

FArchive& operator<<(FArchive& Ar, FStaticMeshVertexStream& S)
{
	if (IsXboxPackage(Ar))
		S.bInXPR = SerializeXboxItems(Ar, S.Vertices);
	else
		Ar << S.Vertices;
	return Ar << S.Revision;
}

FArchive& operator<<(FArchive& Ar, FStaticMeshUVStream& S)
{
	if (IsXboxPackage(Ar))
		S.bInXPR = SerializeXboxItems(Ar, S.UVs);
	else
		Ar << S.UVs;
	return Ar << S.CoordinateIndex << S.Revision;
}

FArchive& operator<<(FArchive& Ar, FStaticMeshTriangle& T)
{
	for (FVector& Vertex : T.Vertices)
		Ar << Vertex;
	Ar << T.NumUVs;
	if (T.NumUVs < 0 || T.NumUVs > FStaticMeshTriangle::MaxUVs)
		appThrowf(TEXT("A triangle of a mesh has %i texture coordinates"), T.NumUVs);
	for (INT Set = 0; Set < T.NumUVs; ++Set)
		for (FStaticMeshUV* Corner : T.UVs)
			Ar << Corner[Set];
	for (FColor& Color : T.Colors)
		Ar << Color;
	if (Ar.IsLoading())
	{
		T.LegacyMaterial = NULL;
		T.LegacyPolyFlags = 0;
	}
	return Ar << T.MaterialIndex << T.SmoothingMask;
}

void UStaticMesh::Serialize(FArchive& Ar)
{
	guard(UStaticMesh::Serialize);
	Super::Serialize(Ar);
	const UBOOL bFile = Ar.IsLoading() || Ar.IsSaving();
	if (bFile && Ar.Ver() < 112)
		appThrowf(TEXT("%s is from a version of the engine that is too old"), GetPathName());
	const UBOOL bDisc = Ar.LicenseeVer() == XBOX_PACKAGE_FORMAT;

	Ar << Sections << BoundingBox;
	if (Ar.Ver() >= 135)
		Ar << CompressionScale << CompressionInvScale << UseTriStrips << BuiltAsStrips << bCacheOptimize << bBuiltForCache;
	else
	{
		CompressionScale = CompressionInvScale = FVector(1, 1, 1);
		CompressionOffset = FVector(0, 0, 0);
	}
	if (Ar.Ver() >= 137)
		Ar << CompressionOffset;

	FPackedPosition::SetCompressionVectors(&CompressionScale, &CompressionInvScale, &CompressionOffset);
	Ar << VertexStream << ColorStream << AlphaStream << UVStreams << IndexBuffer;
	if (!bDisc)
		Ar << WireframeIndexBuffer;
	Ar << CollisionModel << CollisionTree;
	if (Ar.Ver() < 114)
		Ar << UseSimpleLineCollision << UseSimpleBoxCollision << UseVertexColor;
	if (!bDisc)
	{
		const UBOOL bWasLazy = GLazyLoad;
		GLazyLoad = 1;
		Ar << RawTriangles;
		GLazyLoad = bWasLazy;
	}
	if (Ar.IsSaving())
		InternalVersion = STATICMESH_VERSION;
	if (bFile)
		Ar << InternalVersion;
	Ar << AuthenticationKey;

	if (IsXboxPackage(Ar))
		ReadDisc();
	FPackedPosition::ClearCompressionVectors();
	unguard;
}

void UStaticMesh::PostLoad()
{
	guard(UStaticMesh::PostLoad);
	Super::PostLoad();
	if (InternalVersion < STATICMESH_VERSION)
		Build();
	unguard;
}

void UStaticMeshInstance::Serialize(FArchive& Ar)
{
	guard(UStaticMeshInstance::Serialize);
	Super::Serialize(Ar);
	Ar << ColorStream;
	if (Ar.LicenseeVer() != XBOX_PACKAGE_FORMAT)
		Ar << Lights;
	else if (Ar.IsLoading() && ColorStream.bInXPR)
		LoadXboxItems(this, *FString::Printf(TEXT("%s_CS"), GetName()), ColorStream.Colors);
	unguard;
}

// =====================================================================================================================
//  The disc
// =====================================================================================================================

void UStaticMesh::ReadDisc()
{
	guard(UStaticMesh::ReadDisc);
	if (VertexStream.bInXPR)
		LoadXboxItems(this, *FString::Printf(TEXT("%s_VS"), GetName()), VertexStream.Vertices);
	if (ColorStream.bInXPR)
		LoadXboxItems(this, *FString::Printf(TEXT("%s_CS"), GetName()), ColorStream.Colors);
	if (AlphaStream.bInXPR)
		LoadXboxItems(this, *FString::Printf(TEXT("%s_AS"), GetName()), AlphaStream.Colors);
	for (INT Set = 0; Set < UVStreams.Num(); ++Set)
		if (UVStreams(Set).bInXPR)
			LoadXboxItems(this, *FString::Printf(TEXT("%s_UV%d"), GetName(), Set), UVStreams(Set).UVs);

	// Each section has a list of commands for the graphics chip, and the indices are in there.
	TArray<_WORD>& Indices = IndexBuffer.Indices;
	const UBOOL bInCommands = !Indices.Num();
	for (INT Index = 0; Index < Sections.Num() && bInCommands; ++Index)
	{
		const FStaticMeshSection& Section = Sections(Index);
		if (!Section.NumPrimitives)
			continue;
		const INT Num = Section.IsStrip ? Section.NumPrimitives + 2 : Section.NumPrimitives * 3;
		if (Section.FirstIndex + Num > Indices.Num())
			Indices.AddZeroed(Section.FirstIndex + Num - Indices.Num());
		LoadXboxIndices(this, *FString::Printf(TEXT("%s_%d_pb"), GetName(), Index), &Indices(Section.FirstIndex), Num);
	}

	// What no map of the disc shows is not on it, although the shared packages name it. Other maps can still use such a
	// mesh. Then there is nothing to see and nothing to collide with.
	INT NumNeeded = 0;
	for (INT Index = 0; Index < Indices.Num(); ++Index)
		NumNeeded = Max<INT>(NumNeeded, Indices(Index) + 1);
	for (INT Index = 0; Index < CollisionTree.Triangles.Num(); ++Index)
		for (const _WORD Corner : CollisionTree.Triangles(Index).Corners)
			NumNeeded = Max<INT>(NumNeeded, Corner + 1);
	if (VertexStream.Vertices.Num() < NumNeeded)
	{
		for (INT Index = 0; Index < Sections.Num(); ++Index)
			Sections(Index).NumTriangles = Sections(Index).NumPrimitives = 0;
		Indices.Empty();
		CollisionTree.Nodes.Empty();
		CollisionTree.Triangles.Empty();
	}
	if (GIsEditor)
		MakeTriangles();
	unguard;
}

// The disc has only what is drawn. The editor also wants the lines and the triangles that a mesh is built from.
void UStaticMesh::MakeTriangles()
{
	guard(UStaticMesh::MakeTriangles);
	const TArray<_WORD>& Indices = IndexBuffer.Indices;
	const TArray<FStaticMeshVertex>& Vertices = VertexStream.Vertices;
	TArray<_WORD> Corners;
	RawTriangles.Empty();
	for (INT Index = 0; Index < Sections.Num(); ++Index)
	{
		const FStaticMeshSection& Section = Sections(Index);
		for (INT Primitive = 0; Primitive < Section.NumPrimitives; ++Primitive)
		{
			// Every second triangle of a strip is turned over.
			const INT First = Section.FirstIndex + Primitive * (Section.IsStrip ? 1 : 3);
			const INT Turn = Section.IsStrip && (Primitive & 1);
			if (First + 2 >= Indices.Num())
				break;
			const _WORD V[3] = { Indices(First + Turn), Indices(First + 1 - Turn), Indices(First + 2) };
			if (V[0] == V[1] || V[1] == V[2] || V[0] == V[2])
				continue;

			FStaticMeshTriangle& Triangle = RawTriangles(RawTriangles.AddZeroed());
			Triangle.MaterialIndex = Index;
			Triangle.NumUVs = Min<INT>(UVStreams.Num(), FStaticMeshTriangle::MaxUVs);
			for (INT Corner = 0; Corner < 3; ++Corner)
			{
				const INT Vertex = V[Corner];
				Corners.AddItem(V[Corner]);
				Triangle.Vertices[Corner] = Vertices(Vertex).Position;
				FColor& Color = Triangle.Colors[Corner];
				Color = ColorStream.Colors.IsValidIndex(Vertex) ? ColorStream.Colors(Vertex) : FColor(255, 255, 255, 255);
				if (AlphaStream.Colors.IsValidIndex(Vertex))
					Color.A = AlphaStream.Colors(Vertex).A;
				for (INT Set = 0; Set < Triangle.NumUVs; ++Set)
					if (UVStreams(Set).UVs.IsValidIndex(Vertex))
						Triangle.UVs[Corner][Set] = UVStreams(Set).UVs(Vertex);
			}

			// Which triangles were smooth together is not known, only which are flat.
			const FVector Normal = ((Triangle.Vertices[2] - Triangle.Vertices[0]) ^ (Triangle.Vertices[1] - Triangle.Vertices[0])).SafeNormal();
			for (const _WORD Vertex : V)
				if ((Vertices(Vertex).Normal.SafeNormal() | Normal) < 0.99f)
					Triangle.SmoothingMask = 1;
		}
	}
	MakeLines(Corners);
	unguard;
}
