// Skeletal meshes: the vertices where the bones are now.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "Engine.h"
#include "SkinningStream.h"

INT FSkinnedVertexStream::GetComponents(FVertexComponent* Components)
{
	Components[0] = {CT_Float3, FVF_Position};
	Components[1] = {CT_Float3, FVF_Normal};
	Components[2] = {CT_Float2, FVF_TexCoord0};
	return 3;
}

INT FSkinnedVertexStream::GetSize()
{
	return Instance->SkelMesh()->LODModels(Instance->CurrentLODLevel).SmoothStreamWedges * sizeof(FAnimMeshVertex);
}

void FSkinnedVertexStream::GetStreamData(void* Dest)
{
	Instance->SkinVertices(Instance->CurrentLODLevel, (FAnimMeshVertex*)Dest);
}

// From where a vertex is in the pose of the mesh to where its bone takes it.
void USkeletalMeshInstance::GetFinalBones(TArray<FCoords>& Bones)
{
	const TArray<FCoords>& Inverse = SkelMesh()->GetRefBasesInverse();
	Bones.Empty(SpaceBases.Num());
	Bones.Add(SpaceBases.Num());
	for (INT Bone = 0; Bone < SpaceBases.Num(); ++Bone)
		SpaceBases(Bone).ApplyBase(Bones(Bone), Inverse(Bone));
}

void USkeletalMeshInstance::SkinVertices(INT Level, FAnimMeshVertex* Dest)
{
	guard(USkeletalMeshInstance::SkinVertices);
	FUNC_CLOCK(SkinCyc, GStats.DWORDStats(GEngineStats.STATS_Mesh_SkinCycles));
	const FStaticLODModel& Model = SkelMesh()->LODModels(Level);
	if (!Model.SkinningStream.Num() || !Model.SmoothVerts.Num())
		return;

	struct FPlace { FVector Position, Normal; };
	TArray<FCoords> Bones;
	GetFinalBones(Bones);
	TArray<FPlace> Kept;
	Kept.Add(Model.DupVertCount);
	FPlace* Free = Kept.GetData();

	const FSkinPoint* Point = Model.SmoothVerts.GetData();
	for (const DWORD* Word = Model.SkinningStream.GetData(); *Word != SKIN_End; ++Dest)
	{
		FPlace Place;
		if (*Word >= SKIN_Again)
			Place = Kept((*Word++ & ~SKIN_Again) / 6);
		else
		{
			const DWORD First = *Word;
			const FVector P = Point->Point;
			const FVector N((INT)Point->Normal.X - 511, (INT)Point->Normal.Y - 511, (INT)Point->Normal.Z - 511);
			const INT Num = SkinInfluences(First);
			++Point;
			const FCoords& Bone = Bones(SkinBone(First));
			Place.Position = P.PivotTransform(Bone);
			Place.Normal = N.TransformVectorBy(Bone);
			if (Num > 1)
			{
				const FLOAT Weight = SkinWeight(First);
				Place.Position *= Weight;
				Place.Normal *= Weight;
				for (INT Index = 1; Index < Num; ++Index)
				{
					const FCoords& Other = Bones(SkinBone(Word[Index]));
					const FLOAT OtherWeight = SkinWeight(Word[Index]);
					Place.Position += P.PivotTransform(Other) * OtherWeight;
					Place.Normal += N.TransformVectorBy(Other) * OtherWeight;
				}
			}
			Word += Num;
			if (First & SKIN_Keep)
				*Free++ = Place;
		}
		Dest->Position = Place.Position;
		Dest->Normal = Place.Normal;
		Dest->U = *(const FLOAT*)Word++;
		Dest->V = *(const FLOAT*)Word++;
	}
	unguard;
}

void USkeletalMeshInstance::GetMeshVerts(AActor* Owner, FVector* Result, INT Size, INT& NumVertices)
{
	guard(USkeletalMeshInstance::GetMeshVerts);
	if (!SkelMesh()->LODModels.Num())
	{
		debugf(TEXT("%s has no models to take vertices from"), OurMesh->GetFullName());
		NumVertices = 0;
		return;
	}
	TArray<FAnimMeshVertex> Vertices;
	Vertices.AddZeroed(SkelMesh()->LODModels(0).SmoothStreamWedges);
	INT Unused = 0;
	GetFrame(Owner, NULL, NULL, 0, Unused, GF_RawVerts);
	SkinVertices(0, Vertices.GetData());
	NumVertices = Min(NumVertices, Vertices.Num());
	BYTE* Dest = (BYTE*)Result;
	for (INT Vertex = 0; Vertex < NumVertices; ++Vertex, Dest += Size)
		*(FVector*)Dest = Vertices(Vertex).Position;
	unguard;
}
