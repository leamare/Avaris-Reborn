// Skeletal meshes: parts that go with one bone and need no skinning, and sections for graphics chips with little room for bones.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "Engine.h"

// =====================================================================================================================
//  Rigid parts
// =====================================================================================================================

// A part has all triangles of one material that only one bone moves. Method is one of EMeshSectionMethod.
// Nothing changes if there are no such parts, or more than MaxParts.
void USkeletalMesh::ExtractRigidParts(INT Level, INT MinCorners, INT MaxParts, INT Method)
{
	guard(USkeletalMesh::ExtractRigidParts);
	if (!LODModels.IsValidIndex(Level))
		return;
	FStaticLODModel& Model = LODModels(Level);
	Model.Wedges.Load();
	Model.Faces.Load();
	Model.Points.Load();
	Model.Influences.Load();
	Model.RigidSections.Empty();
	Model.RigidIndexBuffer.Indices.Empty();
	Model.RigidVertexStream.Vertices.Empty();
	Model.RigidIndexBuffer.Revision = Max(Model.RigidIndexBuffer.Revision + 1, 1);
	Model.RigidVertexStream.Revision = Max(Model.RigidVertexStream.Revision + 1, 1);

	// The only bone of each point.
	enum { NoBone = -1, ManyBones = -2 };
	TArray<INT> BoneOf;
	for (INT Point = 0; Point < Model.Points.Num(); ++Point)
		BoneOf.AddItem(Method == MSM_SinglePiece ? 0 : NoBone);
	if (Method != MSM_SinglePiece)
		for (const FVertInfluence& Influence : Model.Influences)
			BoneOf(Influence.VertIndex) = BoneOf(Influence.VertIndex) == NoBone ? Influence.BoneIndex : ManyBones;

	struct FPart
	{
		INT			Bone, Material;
		TArray<INT>	Faces;
	};
	TArray<FPart> Parts;
	for (INT Index = 0; Index < Model.Faces.Num(); ++Index)
	{
		const FMeshFace& Face = Model.Faces(Index);
		const INT Bone = BoneOf(Model.Wedges(Face.iWedge[0]).iVertex);
		if (Bone < 0 || Bone != BoneOf(Model.Wedges(Face.iWedge[1]).iVertex) || Bone != BoneOf(Model.Wedges(Face.iWedge[2]).iVertex))
			continue;
		INT Part = 0;
		while (Part < Parts.Num() && (Parts(Part).Bone != Bone || Parts(Part).Material != Face.MeshMaterialIndex))
			++Part;
		if (Part == Parts.Num())
		{
			FPart* const New = new(Parts) FPart;
			New->Bone = Bone;
			New->Material = Face.MeshMaterialIndex;
		}
		Parts(Part).Faces.AddItem(Index);
	}
	for (INT Part = Parts.Num() - 1; Part >= 0; --Part)
		if (Parts(Part).Faces.Num() * 3 <= MinCorners)
			Parts.Remove(Part);
	if (!Parts.Num() || Parts.Num() > MaxParts)
		return;

	TArray<FVector> Normals;
	Model.CalculateNormals(Normals);
	for (const FMeshWedge& Wedge : Model.Wedges)
		Model.RigidVertexStream.Vertices.AddItem({ Model.Points(Wedge.iVertex), Normals(Wedge.iVertex).SafeNormal(), Wedge.TexUV.U, Wedge.TexUV.V });
	TArray<BYTE> IsRigid;
	IsRigid.AddZeroed(Model.Faces.Num());
	for (const FPart& Part : Parts)
	{
		FSkelMeshSection& Section = Model.RigidSections(Model.RigidSections.AddZeroed());
		Section.MaterialIndex = Part.Material;
		Section.MaxInfluences = Part.Bone;
		Section.FirstIndex = Model.RigidIndexBuffer.Indices.Num();
		Section.FirstFace = Section.FirstIndex / 3;
		Section.TotalFaces = Part.Faces.Num();
		Section.TotalVerts = Section.TotalFaces * 3;
		Section.MinIndex = Model.Wedges.Num();
		for (INT Face : Part.Faces)
		{
			IsRigid(Face) = 1;
			for (_WORD Corner : Model.Faces(Face).iWedge)
			{
				Model.RigidIndexBuffer.Indices.AddItem(Corner);
				Section.MinIndex = Min(Section.MinIndex, Corner);
				Section.MaxIndex = Max(Section.MaxIndex, Corner);
			}
		}
	}

	// What is left goes on as a smooth skin, if it is wanted. The model keeps all it was made of.
	Model.SkinningStream.Empty();
	Model.SmoothVerts.Empty();
	Model.SmoothSections.Empty();
	Model.SmoothIndexBuffer.Indices.Empty();
	Model.SmoothStreamWedges = Model.DupVertCount = 0;
	if (Method != MSM_Mixed)
		return;
	const TArray<FMeshFace> Faces = Model.Faces;
	const TArray<FMeshWedge> Wedges = Model.Wedges;
	const TArray<FVector> Points = Model.Points;
	const TArray<FVertInfluence> Influences = Model.Influences;
	Model.Faces.Empty();
	for (INT Index = 0; Index < Faces.Num(); ++Index)
		if (!IsRigid(Index))
			Model.Faces.AddItem(Faces(Index));
	if (Model.Faces.Num())
	{
		Model.SortFaces();
		Model.SortCorners();
		Model.MakeSkinningStream(RefSkeleton.Num());
	}
	(TArray<FMeshFace>&)Model.Faces = Faces;
	(TArray<FMeshWedge>&)Model.Wedges = Wedges;
	(TArray<FVector>&)Model.Points = Points;
	(TArray<FVertInfluence>&)Model.Influences = Influences;
	unguard;
}

// =====================================================================================================================
//  For the graphics chip
// =====================================================================================================================

// Cuts the sections of a model so that none needs more bones than the graphics chip can hold at once.
class FGPUStreamMaker
{
public:
	FGPUStreamMaker(FStaticLODModel& InModel, INT InNumBones, INT InMaxBones)
	:	Model(InModel), NumBones(InNumBones), MaxBones(InMaxBones)
	{
		FirstInfluence.AddZeroed(Model.Points.Num());
		NumInfluences.AddZeroed(Model.Points.Num());
		for (INT Index = Model.Influences.Num() - 1; Index >= 0; --Index)
		{
			const INT Point = Model.Influences(Index).VertIndex;
			FirstInfluence(Point) = Index;
			// The strongest ones come first.
			NumInfluences(Point) = Min(NumInfluences(Point) + 1, 4);
		}
	}

	void Make()
	{
		for (const FSkelMeshSection& Section : Model.SmoothSections)
		{
			TArray<INT> Left;
			for (INT Face = 0; Face < Section.TotalFaces; ++Face)
				Left.AddItem(Section.FirstFace + Face);
			// Neighbours stand near each other, so taking all that still fit gives few cuts.
			while (Left.Num())
			{
				TArray<INT> Taken, TooMuch, Bones;
				for (INT Face : Left)
					(NumBones <= MaxBones || TryBones(Face, Bones) || !Taken.Num() ? Taken : TooMuch).AddItem(Face);
				AddSection(Taken, Section.MaterialIndex);
				ExchangeArray(Left, TooMuch);
			}
		}
	}

private:
	FStaticLODModel&	Model;
	const INT			NumBones, MaxBones;
	TArray<INT>			FirstInfluence, NumInfluences;		// For each point.

	INT Bone(INT Influence) const		{ return Model.Influences(Influence).BoneIndex < NumBones ? Model.Influences(Influence).BoneIndex : 0; }

	// Adds the bones of a triangle, if there is room for them.
	UBOOL TryBones(INT Face, TArray<INT>& Bones) const
	{
		const INT Before = Bones.Num();
		for (_WORD Corner : Model.Faces(Face).iWedge)
		{
			const INT Point = Model.Wedges(Corner).iVertex;
			for (INT Index = 0; Index < NumInfluences(Point); ++Index)
				Bones.AddUniqueItem(Bone(FirstInfluence(Point) + Index));
		}
		if (Bones.Num() <= MaxBones)
			return 1;
		Bones.Remove(Before, Bones.Num() - Before);
		return 0;
	}

	void AddSection(const TArray<INT>& Faces, INT Material)
	{
		TArray<FSkinGPUVertex>& Vertices = Model.GPUVertexStream.Vertices;
		FGPUBoneChunk* const Chunk = new(Model.GPUBoneChunks) FGPUBoneChunk;
		Chunk->FirstBoneSlot = 0;
		FSkelMeshSection& Section = Model.GPUMultiBoneSections(Model.GPUMultiBoneSections.AddZeroed());
		Section.MaterialIndex = Section.ShaderIndex = Material;
		Section.FirstIndex = Model.GPUIndexBuffer.Indices.Num();
		Section.FirstFace = Section.FirstIndex / 3;
		Section.TotalFaces = Faces.Num();
		Section.MinIndex = Vertices.Num();
		Section.MaxInfluences = 4;

		TArray<INT> NewCorner;			// One more than the number of the vertex.
		NewCorner.AddZeroed(Model.Wedges.Num());
		for (INT Face : Faces)
			for (_WORD Corner : Model.Faces(Face).iWedge)
			{
				if (!NewCorner(Corner))
					NewCorner(Corner) = Vertices.AddItem(MakeVertex(Model.Wedges(Corner), Chunk->ChunkBoneIndices)) + 1;
				Model.GPUIndexBuffer.Indices.AddItem(NewCorner(Corner) - 1);
			}
		Section.MaxIndex = Vertices.Num() - 1;
		Section.TotalVerts = Section.TotalWedges = Vertices.Num() - Section.MinIndex;
	}

	FSkinGPUVertex MakeVertex(const FMeshWedge& Wedge, TArray<_WORD>& ChunkBones) const
	{
		const FSkinPoint& Point = Model.SmoothVerts(Wedge.iVertex);
		const INT First = FirstInfluence(Wedge.iVertex), Num = NumInfluences(Wedge.iVertex);
		FSkinGPUVertex Vertex = {};
		Vertex.Position = Point.Point;
		Vertex.Normal = FVector((INT)Point.Normal.X - 511, (INT)Point.Normal.Y - 511, (INT)Point.Normal.Z - 511).SafeNormal();
		Vertex.U = Wedge.TexUV.U;
		Vertex.V = Wedge.TexUV.V;
		FLOAT Total = 0.f;
		for (INT Index = 0; Index < Num; ++Index)
			Total += Model.Influences(First + Index).Weight;
		for (INT Index = 0; Index < Num; ++Index)
		{
			// A skeleton that fits as a whole keeps its numbers.
			const INT Slot = NumBones <= MaxBones ? Bone(First + Index) : ChunkBones.AddUniqueItem(Bone(First + Index));
			Vertex.Index[Index] = Slot * 3;
			Vertex.Weight[Index] = Model.Influences(First + Index).Weight / Total;
		}
		return Vertex;
	}
};

void FStaticLODModel::ConstructGPUStream(UMeshInstance* Instance, INT MaxBonesPerChunk)
{
	guard(FStaticLODModel::ConstructGPUStream);
	Influences.Load();
	Wedges.Load();
	Faces.Load();
	Points.Load();
	GPUMultiBoneSections.Empty();
	GPUIndexBuffer.Indices.Empty();
	GPUVertexStream.Vertices.Empty();
	GPUBoneChunks.Empty();
	GPUIndexBuffer.Revision = Max(GPUIndexBuffer.Revision + 1, 1);
	GPUVertexStream.Revision = Max(GPUVertexStream.Revision + 1, 1);
	// After rigid parts have been taken out, the rest is in an order of its own.
	if (!RigidSections.Num())
		FGPUStreamMaker(*this, ((USkeletalMesh*)Instance->GetMesh())->RefSkeleton.Num(), MaxBonesPerChunk).Make();
	unguard;
}
