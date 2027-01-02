// Skeletal meshes: what is in the packages, the names of bones, and actors that hang on them.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "Engine.h"

IMPLEMENT_CLASS(USkeletalMesh)

// =====================================================================================================================
//  Streams
// =====================================================================================================================

FArchive& operator<<(FArchive& Ar, FSkinGPUVertex& V)
{
	Ar << V.Position << V.Normal << V.U << V.V;
	for (FLOAT& Index : V.Index)
		Ar << Index;
	for (FLOAT& Weight : V.Weight)
		Ar << Weight;
	return Ar;
}

FArchive& operator<<(FArchive& Ar, FSkinGPUVertexStream& S)
{
	Ar << S.Revision << S.Reserved[0] << S.Reserved[1];
	if (IsXboxPackage(Ar))
		S.bInXPR = SerializeXboxItems(Ar, S.Vertices);
	else
		Ar << S.Vertices;
	return Ar;
}

INT FSkinVertexStream::GetComponents(FVertexComponent* Components)
{
	Components[0] = {CT_Float3, FVF_Position};
	Components[1] = {CT_Float3, FVF_Normal};
	Components[2] = {CT_Float2, FVF_TexCoord0};
	return 3;
}

INT FSkinGPUVertexStream::GetComponents(FVertexComponent* Components)
{
	Components[0] = {CT_Float3, FVF_Position};
	Components[1] = {CT_Float3, FVF_Normal};
	Components[2] = {CT_Float2, FVF_TexCoord0};
	Components[3] = {CT_Color, FVF_BoneIndices};
	Components[4] = {CT_Color, FVF_BlendWeights};
	return 5;
}

// =====================================================================================================================
//  Package
// =====================================================================================================================

FArchive& operator<<(FArchive& Ar, FStaticLODModel& M)
{
	Ar << M.SkinningStream << M.SmoothVerts << M.SmoothStreamWedges << M.SmoothSections << M.RigidSections;
	Ar << M.SmoothIndexBuffer << M.RigidIndexBuffer << M.RigidVertexStream;
	Ar << M.Influences << M.Wedges << M.Faces << M.Points;
	Ar << M.DisplayFactor << M.LODHysteresis << M.DupVertCount << M.MaxInfluences << M.bUniqueSubset << M.bUseSmoothing;
	if (!Ar.IsPersistent())
		Ar << M.ActiveBoneIndices;

	// Positions of the disc are packed.
	Ar << M.CompressionScale << M.CompressionInvScale << M.CompressionOffset;
	FPackedPosition::SetCompressionVectors(&M.CompressionScale, &M.CompressionInvScale, &M.CompressionOffset);
	Ar << M.GPUMultiBoneSections << M.GPUIndexBuffer << M.GPUVertexStream << M.GPUBoneChunks;
	FPackedPosition::ClearCompressionVectors();
	return Ar;
}

void USkeletalMesh::Serialize(FArchive& Ar)
{
	guard(USkeletalMesh::Serialize);
	Super::Serialize(Ar);
	if (Ar.Ver() < 140)
		appErrorf(TEXT("%s: skeletal meshes of packages before version 140 cannot be read"), GetFullName());

	Ar << Points << RefSkeleton << DefaultAnim << SkeletalDepth << MultiBlends << Weights << TagAliases << TagNames << TagCoords;

	// What the mesh was made of can be large. It stays in the package until somebody asks for it.
	const UBOOL bWasLazy = GLazyLoad;
	GLazyLoad = 1;
	Ar << bIsTristripped;
	if (Ar.IsSaving())
	{
		ComputeCompressionScales();
		if (!bIsTristripped)
			ConvertMeshToStrips();
	}
	Ar << LODModels;
	if (IsXboxPackage(Ar))
		ReadDisc();
	Ar << DefaultRefMesh << RawVerts << RawWedges << RawFaces << RawInfluences << RawCollapseWedges << RawFaceLevel;
	GLazyLoad = bWasLazy;

	if (!Ar.IsPersistent())
	{
		InfluenceIndex.CountBytes(Ar);
		Ar << RefBasesInverse;
	}
	Ar << AuthenticationKey << BoneCollisionSpheres << BoneCollisionBoxes << BoneCollisionBoxModels;
	unguardobj;
}

// On the disc the vertices and triangles of many meshes are not in the package, but in the files for the graphics chip.
void USkeletalMesh::ReadDisc()
{
	guard(USkeletalMesh::ReadDisc);
	for (INT Level = 0; Level < LODModels.Num(); ++Level)
	{
		FStaticLODModel& Model = LODModels(Level);
		if (Model.GPUVertexStream.bInXPR)
		{
			FPackedPosition::SetCompressionVectors(&Model.CompressionScale, &Model.CompressionInvScale, &Model.CompressionOffset);
			LoadXboxItems(this, *FString::Printf(SKELMESH_VS_PF, GetName(), Level), Model.GPUVertexStream.Vertices);
			FPackedPosition::ClearCompressionVectors();
		}
		TArray<_WORD>& Indices = Model.GPUIndexBuffer.Indices;
		if (Indices.Num())
			continue;
		for (INT Index = 0; Index < Model.GPUMultiBoneSections.Num(); ++Index)
		{
			const FSkelMeshSection& Section = Model.GPUMultiBoneSections(Index);
			if (!Section.TotalFaces)
				continue;
			const INT Count = bIsTristripped ? Section.TotalFaces + 2 : Section.TotalFaces * 3;
			const INT Missing = Section.FirstIndex + Count - Indices.Num();
			if (Missing > 0)
				Indices.AddZeroed(Missing);
			LoadXboxIndices(this, *FString::Printf(SKELMESH_PB_PF, GetName(), Level, Index), &Indices(Section.FirstIndex), Count);
		}
	}
	unguard;
}

void USkeletalMesh::PostLoad()
{
	guard(USkeletalMesh::PostLoad);
	Super::PostLoad();
	for (FStaticLODModel& Model : LODModels)
		if (!Model.SkinningStream.Num() && Model.GPUMultiBoneSections.Num())
			Model.RestoreSkinningStream(this);
	if (!LODModels.Num())
	{
		debugf(TEXT("%s has no models for drawing, making them"), GetFullName());
		GenerateLodModel(0, 1.f, 1.f, 4, 0);
		GenerateLodModel(1, 0.7f, 0.5f, 1, 0);
		GenerateLodModel(2, 0.35f, 0.3f, 1, 0);
		GenerateLodModel(3, 0.1f, 0.17f, 1, 0);
	}
	unguardobj;
}

void USkeletalMesh::Destroy()
{
	guard(USkeletalMesh::Destroy);
	if (!GIsGarbageCollecting)
	{
		for (UModel* Model : BoneCollisionBoxModels)
			delete Model;
		BoneCollisionBoxModels.Empty();
	}
	Super::Destroy();
	unguardobj;
}

UClass* USkeletalMesh::MeshGetInstanceClass()		{ return USkeletalMeshInstance::StaticClass(); }

// =====================================================================================================================
//  For saving
// =====================================================================================================================

// Which center and size put all vertices between -1 and 1. The size grows as long as the rounding leaves one outside.
void USkeletalMesh::ComputeCompressionScales()
{
	guard(USkeletalMesh::ComputeCompressionScales);
	FBox Bounds(0);
	for (FStaticLODModel& Model : LODModels)
	{
		const TArray<FSkinGPUVertex>& Vertices = Model.GPUVertexStream.Vertices;
		for (INT Index = 0; Index < Vertices.Num(); ++Index)
			Bounds += Vertices(Index).Position;
		Model.CompressionOffset = Bounds.GetCenter();
		FVector Size = Bounds.GetExtent();
		for (UBOOL bOutside = 1; bOutside; Size *= 1.00001f)
		{
			bOutside = 0;
			const FVector Scale(Max(Size.X, 0.000001f), Max(Size.Y, 0.000001f), Max(Size.Z, 0.000001f));
			Model.CompressionScale = Scale;
			Model.CompressionInvScale = FVector(1.f / Scale.X, 1.f / Scale.Y, 1.f / Scale.Z);
			for (INT Index = 0; Index < Vertices.Num() && !bOutside; ++Index)
				bOutside = ((Vertices(Index).Position - Model.CompressionOffset) * Model.CompressionInvScale).GetAbsMax() > 1.f;
		}
	}
	unguard;
}

// Strips need fewer numbers than single triangles.
void USkeletalMesh::ConvertMeshToStrips()
{
	guard(USkeletalMesh::ConvertMeshToStrips);
	for (FStaticLODModel& Model : LODModels)
	{
		TArray<_WORD> All;
		for (FSkelMeshSection& Section : Model.GPUMultiBoneSections)
		{
			if (!Section.TotalFaces)
				continue;
			FRawIndexBuffer Strip;
			for (INT Index = 0; Index < Section.TotalFaces * 3; ++Index)
				Strip.Indices.AddItem(Model.GPUIndexBuffer.Indices(Section.FirstIndex + Index));
			Section.TotalFaces = Strip.Stripify(0, 1);
			Section.FirstIndex = All.Num();
			if (!Section.TotalFaces)			// None of them had an area.
				continue;
			Section.MinIndex = Section.MaxIndex = Strip.Indices(0);
			for (INT Index = 0; Index < Strip.Indices.Num(); ++Index)
			{
				const _WORD Vertex = Strip.Indices(Index);
				Section.MinIndex = Min(Section.MinIndex, Vertex);
				Section.MaxIndex = Max(Section.MaxIndex, Vertex);
				All.AddItem(Vertex);
			}
			bIsTristripped = 1;
		}
		ExchangeArray(Model.GPUIndexBuffer.Indices, All);
	}
	unguard;
}

// =====================================================================================================================
//  Bones
// =====================================================================================================================

INT USkeletalMesh::MatchRefBone(FName Name) const
{
	if (Name == NAME_None)
		return INDEX_NONE;
	const INT Tag = TagAliases.FindItemIndex(Name);
	if (TagNames.IsValidIndex(Tag))
		Name = TagNames(Tag);
	for (INT Bone = 0; Bone < RefSkeleton.Num(); ++Bone)
		if (RefSkeleton(Bone).Name == Name)
			return Bone;
	return INDEX_NONE;
}

const TArray<FCoords>& USkeletalMesh::GetRefBasesInverse()
{
	if (RefBasesInverse.Num() != RefSkeleton.Num())
	{
		TArray<FCoords> Bases;
		RefBasesInverse.Empty();
		for (INT Bone = 0; Bone < RefSkeleton.Num(); ++Bone)
		{
			const VJointPos& Place = RefSkeleton(Bone).BonePos;
			FCoords Base = FQuaternionCoords(Place.Orientation, Place.Position);
			if (Bone)
				Base = Base.ApplyPivot(Bases(RefSkeleton(Bone).ParentIndex));
			Bases.AddItem(Base);
			RefBasesInverse.AddItem(Base.PivotInverse());
		}
	}
	return RefBasesInverse;
}

UBOOL USkeletalMesh::SetAttachAlias(FName Alias, FName BoneName, FCoords& Coords)
{
	if (Alias == NAME_None || BoneName == NAME_None)
		return 0;
	const INT Index = TagAliases.FindItemIndex(Alias);
	if (Index == INDEX_NONE)
	{
		TagAliases.AddItem(Alias);
		TagNames.AddItem(BoneName);
		TagCoords.AddItem(Coords);
	}
	else if (TagNames.IsValidIndex(Index) && TagCoords.IsValidIndex(Index))
	{
		TagNames(Index) = BoneName;
		TagCoords(Index) = Coords;
	}
	return 1;
}

UBOOL USkeletalMesh::ConformSkeletonTo(USkeletalMesh* Source)
{
	guard(USkeletalMesh::ConformSkeletonTo);
	debugf(TEXT("Bones of %s in %s:"), GetName(), Source->GetName());
	for (INT Bone = 0; Bone < RefSkeleton.Num(); ++Bone)
	{
		const FName Name = RefSkeleton(Bone).Name;
		INT Found = Source->RefSkeleton.Num() - 1;
		while (Found >= 0 && Source->RefSkeleton(Found).Name != Name)
			--Found;
		if (Found >= 0)
			debugf(TEXT(" %i %s is there as %i"), Bone, *Name, Found);
		else
			debugf(TEXT(" %i %s is missing"), Bone, *Name);
	}
	return 1;
	unguard;
}

// Puts an actor to the bone it is fastened to.
UBOOL USkeletalMesh::SetAttachmentLocation(AActor* Actor, AActor* Attached)
{
	guard(USkeletalMesh::SetAttachmentLocation);
	const FName Name = Attached->AttachmentBone;
	const INT Tag = Name == NAME_None ? INDEX_NONE : TagAliases.FindItemIndex(Name);
	const INT Bone = MatchRefBone(Name);
	USkeletalMeshInstance* const Instance = (USkeletalMeshInstance*)MeshGetInstance(Actor);
	if (Bone >= 0 && !Instance->SpaceBases.Num())
		Instance->ForceBoneRefresh();
	if (Bone < 0 || Bone >= Instance->SpaceBases.Num())
	{
		debugf(TEXT("%s cannot be attached to %s: there is no bone %s"), Attached->GetName(), Actor->GetName(), *Name);
		return 0;
	}

	FCoords Place = Instance->SpaceBases(Bone);
	if (TagCoords.IsValidIndex(Tag))
		Place = TagCoords(Tag).ApplyPivot(Place);
	Place.Origin += Attached->RelativeLocation.TransformVectorBy(Place);
	const FVector Location = (Place * Instance->CachedMeshTrafo).Origin;
	Place *= GMath.UnitCoords / Attached->RelativeRotation;
	const FRotator Rotation = (Place.Transpose() * Instance->CachedMeshTrafo).OrthoRotation();

	FCollisionHashBase* const Hash = Attached->bCollideActors ? Attached->GetLevel()->Hash : NULL;
	if (Hash)
		Hash->RemoveActor(Attached);
	Attached->Location = Location;
	Attached->Rotation = Rotation;
	if (Hash)
		Hash->AddActor(Attached);
	return 1;
	unguard;
}
