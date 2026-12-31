// Skeletal meshes: from the skin as an importer reads it to models for drawing, each with fewer triangles than the one before.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "Engine.h"
#include "SkinningStream.h"
#include <set>
#include <tuple>

enum
{
	MAX_LEVEL		= 8,
	MAX_INFLUENCES	= 7,		// The stream has three bits for them.
};
static const FLOAT SMALLEST_WEIGHT = 0.01f;

static void Renew(INT& Revision)		{ Revision = Max(Revision + 1, 1); }

// =====================================================================================================================
//  Order
// =====================================================================================================================

// Puts triangles with the same corners behind each other, so the graphics card can use its results again.
// The next one has the most corners in common with the last one, or else with all before it. Others follow as they were.
void FStaticLODModel::SortFaces()
{
	guard(FStaticLODModel::SortFaces);
	const INT NumFaces = Faces.Num();
	if (NumFaces < 3)
		return;

	// Which triangles have a corner: Uses from First(Wedge) to First(Wedge + 1).
	TArray<INT> First, Uses;
	First.AddZeroed(Wedges.Num() + 2);
	Uses.AddZeroed(NumFaces * 3);
	for (INT Face = 0; Face < NumFaces; ++Face)
		for (INT Corner = 0; Corner < 3; ++Corner)
			++First(Faces(Face).iWedge[Corner] + 2);
	for (INT Wedge = 2; Wedge < First.Num(); ++Wedge)
		First(Wedge) += First(Wedge - 1);
	for (INT Face = 0; Face < NumFaces; ++Face)
		for (INT Corner = 0; Corner < 3; ++Corner)
			Uses(First(Faces(Face).iWedge[Corner] + 1)++) = Face;

	TArray<BYTE> IsPlaced, IsKnown;		// Triangles, and corners that a placed one has.
	TArray<INT> NumKnown;				// How many of the corners of a triangle are known.
	IsPlaced.AddZeroed(NumFaces);
	NumKnown.AddZeroed(NumFaces);
	IsKnown.AddZeroed(Wedges.Num());
	std::set<std::tuple<INT, INT, INT>> Touched;	// Material, how many corners are not known, triangle.

	TArray<FMeshFace> Sorted;
	Sorted.Empty(NumFaces);
	INT Next = 0, FirstLeft = 0;
	for (;;)
	{
		const FMeshFace Last = Faces(Next);
		Sorted.AddItem(Last);
		if (Sorted.Num() == NumFaces)
			break;
		IsPlaced(Next) = 1;
		Touched.erase({ Last.MeshMaterialIndex, 3 - NumKnown(Next), Next });
		for (_WORD Wedge : Last.iWedge)
		{
			if (IsKnown(Wedge))
				continue;
			IsKnown(Wedge) = 1;
			for (INT Use = First(Wedge); Use < First(Wedge + 1); ++Use)
			{
				const INT Face = Uses(Use);
				const INT Material = Faces(Face).MeshMaterialIndex;
				if (!IsPlaced(Face))
				{
					Touched.erase({ Material, 3 - NumKnown(Face), Face });
					Touched.insert({ Material, 3 - NumKnown(Face) - 1, Face });
				}
				++NumKnown(Face);
			}
		}

		INT Best = INDEX_NONE, BestCount = 0;
		for (_WORD Wedge : Last.iWedge)
			for (INT Use = First(Wedge); Use < First(Wedge + 1); ++Use)
			{
				const INT Face = Uses(Use);
				if (IsPlaced(Face) || Faces(Face).MeshMaterialIndex != Last.MeshMaterialIndex)
					continue;
				INT Common = 0;
				for (_WORD Other : Faces(Face).iWedge)
					Common += (Other == Last.iWedge[0]) + (Other == Last.iWedge[1]) + (Other == Last.iWedge[2]);
				const INT Count = Common * 16 + NumKnown(Face) * 3;
				if (Count > BestCount || (Count == BestCount && Face < Best))
				{
					Best = Face;
					BestCount = Count;
				}
			}
		if (Best == INDEX_NONE)
		{
			const auto Found = Touched.lower_bound({ Last.MeshMaterialIndex, 0, 0 });
			if (Found != Touched.end() && std::get<0>(*Found) == Last.MeshMaterialIndex)
				Best = std::get<2>(*Found);
			else
			{
				while (IsPlaced(FirstLeft))
					++FirstLeft;
				Best = FirstLeft;
			}
		}
		Next = Best;
	}
	(TArray<FMeshFace>&)Faces = Sorted;
	unguard;
}

// Corners and points in the order in which the triangles need them, without those that none needs.
// The bones of a point follow each other, the strongest first, and together have the weight 1.
void FStaticLODModel::SortCorners()
{
	guard(FStaticLODModel::SortCorners);
	TArray<INT> NewWedge, NewPoint;
	NewWedge.AddZeroed(Wedges.Num());		// One more than the number, 0 if there is none yet.
	NewPoint.AddZeroed(Points.Num());
	TArray<FMeshWedge> UsedWedges;
	TArray<FVector> UsedPoints;
	for (FMeshFace& Face : Faces)
		for (_WORD& Corner : Face.iWedge)
		{
			INT& Number = NewWedge(Corner);
			if (!Number)
			{
				FMeshWedge Wedge = Wedges(Corner);
				INT& Point = NewPoint(Wedge.iVertex);
				if (!Point)
					Point = UsedPoints.AddItem(Points(Wedge.iVertex)) + 1;
				Wedge.iVertex = Point - 1;
				Number = UsedWedges.AddItem(Wedge) + 1;
			}
			Corner = Number - 1;
		}
	(TArray<FMeshWedge>&)Wedges = UsedWedges;
	(TArray<FVector>&)Points = UsedPoints;

	TArray<FVertInfluence> Used;
	for (FVertInfluence Influence : Influences)
		if (NewPoint.IsValidIndex(Influence.VertIndex) && NewPoint(Influence.VertIndex))
		{
			Influence.VertIndex = NewPoint(Influence.VertIndex) - 1;
			Used.AddItem(Influence);
		}
	Sort(Used.GetData(), Used.Num(), [](const FVertInfluence& A, const FVertInfluence& B)
	{
		if (A.VertIndex != B.VertIndex)
			return A.VertIndex - B.VertIndex;
		if (A.Weight != B.Weight)
			return A.Weight < B.Weight ? 1 : -1;
		return A.BoneIndex - B.BoneIndex;
	});

	Influences.Empty(Used.Num());
	for (INT Begin = 0, End; Begin < Used.Num(); Begin = End)
	{
		const INT FirstOfPoint = Influences.Num();
		FLOAT Total = 0.f;
		for (End = Begin; End < Used.Num() && Used(End).VertIndex == Used(Begin).VertIndex; ++End)
			if (End - Begin < MaxInfluences && Used(End).Weight >= SMALLEST_WEIGHT)
			{
				Total += Used(End).Weight;
				Influences.AddItem(Used(End));
			}
		if (Total != 1.f)
			for (INT Index = FirstOfPoint; Index < Influences.Num(); ++Index)
				Influences(Index).Weight *= 1.f / Total;
	}
	unguard;
}

// =====================================================================================================================
//  For the processor
// =====================================================================================================================

// Larger triangles count more.
void FStaticLODModel::CalculateNormals(TArray<FVector>& Normals)
{
	Normals.Empty();
	Normals.AddZeroed(Points.Num());
	for (const FMeshFace& Face : Faces)
	{
		const INT A = Wedges(Face.iWedge[0]).iVertex, B = Wedges(Face.iWedge[1]).iVertex, C = Wedges(Face.iWedge[2]).iVertex;
		const FVector Normal = (Points(A) - Points(B)) ^ (Points(C) - Points(A));
		Normals(A) += Normal;
		Normals(B) += Normal;
		Normals(C) += Normal;
	}
	for (FVector& Normal : Normals)
		Normal = Normal / appSqrt(Normal.SizeSquared() + 0.0001f);
}

// The points must stand in the order in which the corners need them. See SkinningStream.h for the numbers.
void FStaticLODModel::MakeSkinningStream(INT NumBones)
{
	guard(FStaticLODModel::MakeSkinningStream);
	TArray<FVector> Normals;
	CalculateNormals(Normals);
	SmoothVerts.Empty(Points.Num());
	for (INT Point = 0; Point < Points.Num(); ++Point)
	{
		const FVector& Normal = Normals(Point);
		SmoothVerts.AddItem({ Points(Point), FMeshNorm(appRound(511.f + Normal.X * 511.f), appRound(511.f + Normal.Y * 511.f), appRound(511.f + Normal.Z * 511.f)) });
	}

	TArray<INT> NumUses, KeptAs;		// KeptAs is one more than the number of the result.
	NumUses.AddZeroed(Points.Num());
	KeptAs.AddZeroed(Points.Num());
	for (const FMeshWedge& Wedge : Wedges)
		++NumUses(Wedge.iVertex);

	SkinningStream.Empty();
	DupVertCount = 0;
	INT Next = 0;
	for (const FMeshWedge& Wedge : Wedges)
	{
		const INT Point = Wedge.iVertex;
		if (KeptAs(Point))
			SkinningStream.AddItem(SKIN_Again | (KeptAs(Point) - 1) * 6);
		else
		{
			DWORD Flags = 0;
			if (NumUses(Point) > 1)
			{
				Flags = SKIN_Keep;
				KeptAs(Point) = ++DupVertCount;
			}
			while (Next < Influences.Num() && Influences(Next).VertIndex < Point)
				++Next;
			INT Num = 0;
			while (Num < MAX_INFLUENCES && Next + Num < Influences.Num() && Influences(Next + Num).VertIndex == Point)
				++Num;
			if (Num)
				Flags |= (Num - 1) << 28;
			else
				SkinningStream.AddItem(Flags | 65535 << 12);	// The root has it.
			for (INT Index = 0; Index < Num; ++Index)
			{
				const FVertInfluence& Influence = Influences(Next + Index);
				const DWORD Bone = Influence.BoneIndex < NumBones ? Influence.BoneIndex : 0;
				SkinningStream.AddItem(Flags | (DWORD)(Influence.Weight * 65535.f) << 12 | Bone * 6);
				Flags = 0;
			}
		}
		SkinningStream.AddItem(*(const DWORD*)&Wedge.TexUV.U);
		SkinningStream.AddItem(*(const DWORD*)&Wedge.TexUV.V);
	}
	SkinningStream.AddItem(SKIN_End);
	SmoothStreamWedges = Wedges.Num();

	SmoothSections.Empty();
	SmoothIndexBuffer.Indices.Empty(Faces.Num() * 3);
	Renew(SmoothIndexBuffer.Revision);
	for (INT Index = 0; Index < Faces.Num(); ++Index)
	{
		const FMeshFace& Face = Faces(Index);
		if (!SmoothSections.Num() || SmoothSections.Last().MaterialIndex != Face.MeshMaterialIndex)
		{
			FSkelMeshSection& New = SmoothSections(SmoothSections.AddZeroed());
			New.MaterialIndex = Face.MeshMaterialIndex;
			New.FirstIndex = Index * 3;
			New.FirstFace = Index;
			New.MinIndex = Wedges.Num();
		}
		FSkelMeshSection& Section = SmoothSections.Last();
		++Section.TotalFaces;
		for (_WORD Corner : Face.iWedge)
		{
			SmoothIndexBuffer.Indices.AddItem(Corner);
			Section.MinIndex = Min(Section.MinIndex, Corner);
			Section.MaxIndex = Max(Section.MaxIndex, Corner);
		}
		Section.TotalVerts = Section.MaxIndex - Section.MinIndex + 1;
	}
	unguard;
}

// What a model of the disc was made of, out of the vertices and triangles for the graphics chip.
void FStaticLODModel::ReadGPUStream(UBOOL bStrips)
{
	const TArray<FSkinGPUVertex>& Vertices = GPUVertexStream.Vertices;
	const TArray<_WORD>& Indices = GPUIndexBuffer.Indices;
	Influences.Empty();
	Wedges.Empty(Vertices.Num());
	Faces.Empty();
	Points.Empty(Vertices.Num());

	TArray<INT> SectionOf;
	SectionOf.AddZeroed(Vertices.Num());
	for (INT Index = 0; Index < GPUMultiBoneSections.Num(); ++Index)
	{
		const FSkelMeshSection& Section = GPUMultiBoneSections(Index);
		for (INT Vertex = Section.MinIndex; Vertex <= Section.MaxIndex && Vertex < Vertices.Num(); ++Vertex)
			SectionOf(Vertex) = Index;
		for (INT Face = 0; Face < Section.TotalFaces; ++Face)
		{
			const INT First = Section.FirstIndex + Face * (bStrips ? 1 : 3);
			if (First + 2 >= Indices.Num())
				break;
			// In a strip each second triangle is turned around, and those with a corner twice only connect others.
			const INT Turn = bStrips && (Face & 1);
			const _WORD A = Indices(First), B = Indices(First + 1 + Turn), C = Indices(First + 2 - Turn);
			if (A != B && B != C && A != C && Max3(A, B, C) < Vertices.Num())
				Faces.AddItem({ { A, B, C }, Section.MaterialIndex });
		}
	}

	for (INT Index = 0; Index < Vertices.Num(); ++Index)
	{
		const FSkinGPUVertex& Vertex = Vertices(Index);
		Points.AddItem(Vertex.Position);
		FMeshWedge& Wedge = Wedges(Wedges.AddZeroed());
		Wedge.iVertex = Index;
		Wedge.TexUV.U = Vertex.U;
		Wedge.TexUV.V = Vertex.V;
		const TArray<_WORD>* const Bones = GPUBoneChunks.IsValidIndex(SectionOf(Index)) ? &GPUBoneChunks(SectionOf(Index)).ChunkBoneIndices : NULL;
		const FLOAT Total = Vertex.Weight[0] + Vertex.Weight[1] + Vertex.Weight[2] + Vertex.Weight[3];
		for (INT Slot = 0; Slot < 4; ++Slot)
		{
			if (Vertex.Weight[Slot] <= 0.f)
				continue;
			INT Bone = appRound(Vertex.Index[Slot] / 3.f);
			if (Bones && Bones->Num())
				Bone = Bones->IsValidIndex(Bone) ? (*Bones)(Bone) : 0;
			Influences.AddItem({ Vertex.Weight[Slot] / Total, (_WORD)Index, (_WORD)Bone });
		}
	}
}

void FStaticLODModel::RestoreSkinningStream(USkeletalMesh* Mesh)
{
	guard(FStaticLODModel::RestoreSkinningStream);
	Influences.Load();
	Wedges.Load();
	Faces.Load();
	Points.Load();
	if (Influences.Num() && Wedges.Num() && Faces.Num() && Points.Num())
	{
		MakeSkinningStream(Mesh->RefSkeleton.Num());
		Influences.Unload();
		Wedges.Unload();
		Faces.Unload();
		Points.Unload();
		return;
	}

	// Meshes inside of a map have only what the graphics chip needs.
	const TArray<FSkinGPUVertex>& Vertices = GPUVertexStream.Vertices;
	if (!Vertices.Num() || !GPUIndexBuffer.Indices.Num())
		return;
	ReadGPUStream(Mesh->bIsTristripped);
	MakeSkinningStream(Mesh->RefSkeleton.Num());
	// Points on seams are not shared here, so the normals of the triangles would show them.
	for (INT Index = 0; Index < Vertices.Num(); ++Index)
	{
		const FVector Normal = Vertices(Index).Normal.SafeNormal() * 511.f;
		SmoothVerts(Index).Normal = FMeshNorm(511 + appRound(Normal.X), 511 + appRound(Normal.Y), 511 + appRound(Normal.Z));
	}
	Influences.Empty();
	Wedges.Empty();
	Faces.Empty();
	Points.Empty();
	unguard;
}

// =====================================================================================================================
//  Models with fewer triangles
// =====================================================================================================================

void USkeletalMesh::LoadRaw()
{
	RawVerts.Load();
	RawNormals.Load();
	RawWedges.Load();
	RawFaces.Load();
	RawInfluences.Load();
	RawCollapseWedges.Load();
	RawFaceLevel.Load();
}

// An empty model at a level. The ones before it are made if they are missing.
FStaticLODModel& USkeletalMesh::NewLodModel(INT Level)
{
	while (LODModels.Num() <= Level)
		new(LODModels) FStaticLODModel;
	FStaticLODModel& Model = LODModels(Level);
	// What still waits in the package must not come back later.
	Model.Influences.Load();
	Model.Wedges.Load();
	Model.Faces.Load();
	Model.Points.Load();
	Model.Faces.Empty();
	Model.SkinningStream.Empty();
	Model.SmoothVerts.Empty();
	Model.SmoothStreamWedges = 0;
	Model.SmoothSections.Empty();
	Model.SmoothIndexBuffer.Indices.Empty();
	Model.RigidSections.Empty();
	Model.RigidIndexBuffer.Indices.Empty();
	Model.RigidVertexStream.Vertices.Empty();
	Model.GPUMultiBoneSections.Empty();
	Model.GPUIndexBuffer.Indices.Empty();
	Model.GPUVertexStream.Vertices.Empty();
	Model.GPUBoneChunks.Empty();
	Model.ActiveBoneIndices.Empty();
	Model.DisplayFactor = Model.LODHysteresis = 0.f;
	Model.DupVertCount = 0;
	Model.bUniqueSubset = Model.bUseSmoothing = 0;
	return Model;
}

void USkeletalMesh::GenerateLodModel(INT Level, FLOAT Part, FLOAT DistanceFactor, INT MaxInfluences, UBOOL bSortFaces)
{
	guard(USkeletalMesh::GenerateLodModel);
	if (Level < 0 || Level > MAX_LEVEL)
		return;
	if (Part == 0.f)
	{
		if (Level == LODModels.Num() - 1)
			LODModels.Remove(Level);
		return;
	}
	LoadRaw();
	RawNormals.Empty();

	FStaticLODModel& Model = NewLodModel(Level);
	Model.DisplayFactor = DistanceFactor;
	Model.LODHysteresis = 0.02f;
	Model.MaxInfluences = Clamp<INT>(MaxInfluences, 1, MAX_INFLUENCES);
	const UBOOL bReduce = Part != 1.f && RawCollapseWedges.Num() == RawWedges.Num() && RawFaceLevel.Num() == RawFaces.Num();
	const INT NumLeft = Min(appRound(Max((FLOAT)LODMinVerts, RawVerts.Num() * Part)), RawVerts.Num());
	Model.Faces.Empty(RawFaces.Num());
	for (INT Index = 0; Index < RawFaces.Num(); ++Index)
	{
		const VTriangle& Raw = RawFaces(Index);
		FMeshFace Face = { { Raw.WedgeIndex[0], Raw.WedgeIndex[1], Raw.WedgeIndex[2] }, Raw.MatIndex };
		if (bReduce)
		{
			if (RawFaceLevel(Index) > NumLeft)
				continue;
			// Each corner goes to another one until it is at a point that is left.
			for (_WORD& Corner : Face.iWedge)
				for (INT Step = 0; Corner && RawWedges(Corner).iVertex >= NumLeft; ++Step)
					Corner = Step < RawWedges.Num() && RawCollapseWedges(Corner) < RawWedges.Num() ? RawCollapseWedges(Corner) : 0;
			if (Face.iWedge[0] == Face.iWedge[1] || Face.iWedge[0] == Face.iWedge[2])
				continue;
		}
		Model.Faces.AddItem(Face);
	}
	(TArray<FMeshWedge>&)Model.Wedges = RawWedges;
	(TArray<FVector>&)Model.Points = RawVerts;
	(TArray<FVertInfluence>&)Model.Influences = RawInfluences;

	if (bSortFaces)
		Model.SortFaces();
	Model.SortCorners();
	Model.MakeSkinningStream(RefSkeleton.Num());
	unguard;
}

// Uses another mesh for a level. It must have the same bones and materials.
void USkeletalMesh::InsertLodModel(INT Level, USkeletalMesh* Source, FLOAT DistanceFactor, UBOOL bSortFaces)
{
	guard(USkeletalMesh::InsertLodModel);
	if (Level < 0 || Level > MAX_LEVEL)
		return;
	Source->LoadRaw();
	if (!Source->RawVerts.Num() || !Source->RawFaces.Num() || !Source->RawWedges.Num() || !Source->RawInfluences.Num())
	{
		debugf(TEXT("%s has nothing to make a model for %s of"), Source->GetFullName(), GetName());
		return;
	}
	FStaticLODModel& Model = NewLodModel(Level);
	Model.DisplayFactor = DistanceFactor;
	Model.MaxInfluences = MAX_INFLUENCES;
	Model.bUniqueSubset = 1;
	for (const VTriangle& Raw : Source->RawFaces)
	{
		Model.Faces.AddItem({ { Raw.WedgeIndex[0], Raw.WedgeIndex[1], Raw.WedgeIndex[2] }, Raw.MatIndex });
		if (MeshMaterials.Num() <= Raw.MatIndex)
			MeshMaterials.AddZeroed(Raw.MatIndex + 1 - MeshMaterials.Num());
	}
	(TArray<FMeshWedge>&)Model.Wedges = Source->RawWedges;
	(TArray<FVector>&)Model.Points = Source->RawVerts;
	(TArray<FVertInfluence>&)Model.Influences = Source->RawInfluences;
	if (bSortFaces)
		Model.SortFaces();
	Model.SortCorners();
	Model.MakeSkinningStream(RefSkeleton.Num());
	unguard;
}

// =====================================================================================================================
//  For importers
// =====================================================================================================================

// Takes the skin over from the arrays of the first version, which importers still fill.
void USkeletalMesh::ReconstructRawMesh()
{
	guard(USkeletalMesh::ReconstructRawMesh);
	LoadRaw();
	RawInfluences.Empty();
	// The first list has the points with one bone, the second one those with two, and so on.
	for (INT List = 0; List < MultiBlends.Num() && List < MAX_INFLUENCES; ++List)
	{
		INT Next = MultiBlends(List).WeightBase;
		for (_WORD Point : MultiBlends(List).PointIndices)
			for (INT Index = 0; Index <= List; ++Index, ++Next)
			{
				const VBoneInfluence& Weight = Weights(Next);
				if (Weight.BoneIndex < RefSkeleton.Num())
					RawInfluences.AddItem({ List ? Weight.BoneWeight * (1.f / 65535.f) : 1.f, Point, Weight.BoneIndex });
				else
				{
					debugf(TEXT("%s: point %i goes with the bone %i, which is not there"), GetName(), Point, Weight.BoneIndex);
					RawInfluences.AddItem({ 0.f, Point, 0 });
				}
			}
	}
	RawFaces.Empty(Faces.Num());
	for (const FMeshFace& Face : Faces)
		RawFaces.AddItem({ { Face.iWedge[0], Face.iWedge[1], Face.iWedge[2] }, (BYTE)Face.MeshMaterialIndex, 0, 1 });
	(TArray<FMeshWedge>&)RawWedges = Wedges;
	(TArray<FVector>&)RawVerts = Points;
	(TArray<_WORD>&)RawCollapseWedges = CollapseWedgeThus;
	(TArray<_WORD>&)RawFaceLevel = FaceLevel;

	Faces.Empty();
	Wedges.Empty();
	Points.Empty();
	CollapseWedgeThus.Empty();
	FaceLevel.Empty();
	MultiBlends.Empty();
	Weights.Empty();
	InfluenceIndex.Empty();
	unguard;
}

void USkeletalMesh::FlipFaces()
{
	for (FMeshFace& Face : Faces)
		Exchange(Face.iWedge[0], Face.iWedge[1]);
}

// Nobody knows which movements the mesh will get, so there is some room around its pose. Little goes below the feet.
void USkeletalMeshInstance::MeshBuildBounds()
{
	guard(USkeletalMeshInstance::MeshBuildBounds);
	USkeletalMesh* const Mesh = SkelMesh();
	Mesh->RawVerts.Load();
	if (!Mesh->RawVerts.Num())
		return;
	const FBox Pose(Mesh->RawVerts.GetData(), Mesh->RawVerts.Num());
	const FVector Middle = 0.5f * (Pose.Min + Pose.Max);
	FBox& Box = Mesh->BoundingBox;
	Box = Pose;
	Box.Min += Pose.Min - Middle;
	Box.Max += Pose.Max - Middle;
	Box.Min.Z = Pose.Min.Z + 0.1f * (Pose.Min.Z - Middle.Z);
	Mesh->BoundingSphere = FSphere(Mesh->RawVerts.GetData(), Mesh->RawVerts.Num());
	Mesh->BoundingSphere.W *= 1.4f;
	unguard;
}

// =====================================================================================================================
//  Memory
// =====================================================================================================================

template <class T> static INT BytesOf(const TArray<T>& Array)					{ return Array.Num() * sizeof(T); }
template <class T> static INT BytesOf(TLazyArray<T>& Array)
{
	Array.Load();
	return Array.Num() * sizeof(T);
}

INT USkeletalMesh::MemFootprint(UBOOL bOnlyDrawn)
{
	guard(USkeletalMesh::MemFootprint);
	INT Bytes = sizeof(*this) + BytesOf(FaceLevel) + BytesOf(RefSkeleton) + BytesOf(RefBasesInverse) + BytesOf(TagAliases) + BytesOf(TagNames)
		+ BytesOf(TagCoords);
	if (!bOnlyDrawn)
		Bytes += BytesOf(RawVerts) + BytesOf(RawNormals) + BytesOf(RawWedges) + BytesOf(RawFaces) + BytesOf(RawInfluences)
			+ BytesOf(RawCollapseWedges) + BytesOf(RawFaceLevel);
	for (INT Level = 0; Level < LODModels.Num(); ++Level)
		Bytes += LODFootprint(Level, bOnlyDrawn);
	return Bytes;
	unguard;
}

INT USkeletalMesh::LODFootprint(INT Level, UBOOL bOnlyDrawn)
{
	guard(USkeletalMesh::LODFootprint);
	if (!LODModels.IsValidIndex(Level))
		return 0;
	FStaticLODModel& Model = LODModels(Level);
	INT Bytes = sizeof(Model) + BytesOf(Model.SkinningStream) + BytesOf(Model.SmoothVerts) + BytesOf(Model.SmoothSections)
		+ BytesOf(Model.SmoothIndexBuffer.Indices) + BytesOf(Model.RigidSections) + BytesOf(Model.RigidIndexBuffer.Indices)
		+ BytesOf(Model.RigidVertexStream.Vertices) + BytesOf(Model.GPUMultiBoneSections) + BytesOf(Model.GPUIndexBuffer.Indices)
		+ BytesOf(Model.GPUVertexStream.Vertices) + BytesOf(Model.GPUBoneChunks) + BytesOf(Model.ActiveBoneIndices);
	if (!bOnlyDrawn)
		Bytes += BytesOf(Model.Influences) + BytesOf(Model.Wedges) + BytesOf(Model.Faces) + BytesOf(Model.Points);
	return Bytes;
	unguard;
}
