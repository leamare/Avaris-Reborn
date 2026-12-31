// Vertex meshes: the points between two frames, and the picture.
//
// SurrealEngine by Magnus Norddahl, Lupert Everett and contributors
// (https://github.com/dpjudas/SurrealEngine, zlib License) was used as closest reference implementation.
#include "Engine.h"
#include "UnRender.h"

INT UVertMesh::RenderPreProcess()
{
	guard(UVertMesh::RenderPreProcess);
	TArray<FLODMeshSection>& Sections = LODChunks[0].Sections;
	if (Sections.Num())
		return 0;
	VertexStream.Vertices.Empty();
	VertexStream.Vertices.AddZeroed(Wedges.Num());
	++VertexStream.Revision;
	for (INT Index = 0; Index < Wedges.Num(); ++Index)
	{
		VertexStream.Vertices(Index).U = Wedges(Index).TexUV.U;
		VertexStream.Vertices(Index).V = Wedges(Index).TexUV.V;
	}
	for (INT Index = 0; Index < Faces.Num(); ++Index)
	{
		const _WORD Material = Faces(Index).MeshMaterialIndex;
		if (!Sections.Num() || Sections.Last().MaterialIndex != Material)
		{
			FLODMeshSection& New = Sections(Sections.AddZeroed());
			New.MaterialIndex = Material;
			New.FirstFace = Index;
			New.MaxIndex = Wedges.Num() - 1;
		}
		++Sections.Last().TotalFaces;
	}
	return 1;
	unguard;
}

UMaterial* UVertMeshInstance::GetMaterial(INT Index, AActor* Owner)
{
	const TArray<UMaterial*>& Own = OurMesh->Materials;
	if (UMaterial* const Skin = Owner ? Owner->GetSkin(Index) : NULL)
		return Skin;
	if (Index > 0 && Index < Own.Num())
		return Own(Index);
	if (Owner && Owner->Skins.Num())
		return Owner->Skins(0);
	return Own.Num() ? Own(0) : NULL;
}

// =====================================================================================================================
//  Points
// =====================================================================================================================

void UVertMeshInstance::ShowFrame(const FMeshAnimSeq* Sequence)
{
	const UVertMesh* const Mesh = VertMesh();
	const INT Num = Mesh->ModelVerts;
	INT First = 0, Second = 0;
	FLOAT Part = 0;
	if (Sequence && Sequence->NumFrames > 0)
	{
		const FLOAT Frame = Max(BaseChannel.AnimFrame, 0.f) * Sequence->NumFrames;
		const INT Whole = appFloor(Frame);
		Part = Frame - Whole;
		First = (Sequence->StartFrame + Whole % Sequence->NumFrames) * Num;
		Second = (Sequence->StartFrame + (Whole + 1) % Sequence->NumFrames) * Num;
	}
	for (INT Vertex = 0; Vertex < Num; ++Vertex)
	{
		const FVector Point = Mesh->Verts(First + Vertex).Vector(), Normal = Mesh->AnimNormals(First + Vertex).Vector();
		Points(Vertex) = Point + (Mesh->Verts(Second + Vertex).Vector() - Point) * Part;
		Normals(Vertex) = Normal + (Mesh->AnimNormals(Second + Vertex).Vector() - Normal) * Part;
	}
}

// From where the points are to the first frame of a movement. AnimFrame counts up to 0 meanwhile.
void UVertMeshInstance::ApproachFrame(const FMeshAnimSeq* Sequence)
{
	FLOAT Part = 1.f - BaseChannel.AnimFrame / PointsFrame;
	if (PointsSequence != BaseChannel.AnimSequence)
		Arrived = 0;
	if (PointsSequence != BaseChannel.AnimSequence || !(Part >= 0.f && Part <= 1.f))
	{
		PointsSequence = BaseChannel.AnimSequence;
		Part = 0;
	}
	PointsFrame = BaseChannel.AnimFrame;
	Arrived += (1.f - Arrived) * Part;
	if (Part <= 0.f || Arrived > 0.97f)
		return;
	const UVertMesh* const Mesh = VertMesh();
	const INT First = Sequence ? Sequence->StartFrame * Mesh->ModelVerts : 0;
	for (INT Vertex = 0; Vertex < Points.Num(); ++Vertex)
	{
		Points(Vertex) += (Mesh->Verts(First + Vertex).Vector() - Points(Vertex)) * Part;
		Normals(Vertex) += (Mesh->AnimNormals(First + Vertex).Vector() - Normals(Vertex)) * Part;
	}
}

void UVertMeshInstance::GetFrame(AActor* Owner, FLevelSceneNode* SceneNode, FVector* Result, INT Size, INT& NumVertices, DWORD Task)
{
	guard(UVertMeshInstance::GetFrame);
	const UVertMesh* const Mesh = VertMesh();
	const FMeshAnimSeq* const Sequence = GetAnimSeq(BaseChannel.AnimSequence);
	NumVertices = Min(NumVertices, Mesh->ModelVerts);

	const UBOOL bNew = PointsMesh != Mesh || Points.Num() != Mesh->ModelVerts;
	if (bNew)
	{
		Points.Empty();
		Points.Add(Mesh->ModelVerts);
		Normals.Empty();
		Normals.Add(Mesh->ModelVerts);
		PointsMesh = VertMesh();
		PointsSequence = NAME_None;
		PointsFrame = 0;
		Arrived = 1;
	}
	if (bNew || BaseChannel.AnimFrame >= 0.f)
		ShowFrame(Sequence);
	else
		ApproachFrame(Sequence);

	BYTE* Dest = (BYTE*)Result;
	if (Task == GF_RawVerts)
	{
		for (INT Vertex = 0; Vertex < NumVertices; ++Vertex, Dest += Size)
			*(FVector*)Dest = Points(Vertex);
		return;
	}
	for (INT Wedge = 0; Wedge < Mesh->Wedges.Num(); ++Wedge, Dest += Size)
	{
		const INT Vertex = Mesh->Wedges(Wedge).iVertex;
		if (Vertex >= NumVertices)
			continue;
		((FVector*)Dest)[0] = Points(Vertex);
		((FVector*)Dest)[1] = Normals(Vertex);
	}
	unguard;
}

void UVertMeshInstance::GetMeshVerts(AActor* Owner, FVector* Result, INT Size, INT& NumVertices)
{
	guard(UVertMeshInstance::GetMeshVerts);
	GetFrame(Owner, NULL, Result, Size, NumVertices, GF_RawVerts);
	const ULodMesh* const Mesh = OurMesh;
	FCoords ToWorld = GMath.UnitCoords * (Owner->Location + Owner->PrePivot) * Owner->Rotation * Mesh->RotOrigin
		* FScale(Mesh->Scale * Owner->DrawScale3D * Owner->DrawScale, 0.f, SHEER_None);
	ToWorld.Origin += Mesh->Origin;
	BYTE* Dest = (BYTE*)Result;
	for (INT Vertex = 0; Vertex < NumVertices; ++Vertex, Dest += Size)
		*(FVector*)Dest = ((FVector*)Dest)->TransformPointBy(ToWorld);
	unguard;
}

FMatrix UVertMeshInstance::MeshToWorld()
{
	return FTranslationMatrix(-OurMesh->Origin)
		* FScaleMatrix(OurActor->DrawScale3D * OurActor->DrawScale * OurMesh->Scale)
		* FRotationMatrix(OurMesh->RotOrigin)
		* FRotationMatrix(OurActor->Rotation)
		* FTranslationMatrix(OurActor->Location + OurActor->PrePivot);
}

// =====================================================================================================================
//  The picture
// =====================================================================================================================

// How many vertices are worth it at this distance.
INT UVertMeshInstance::VerticesFor(FDynamicActor* Owner, FLevelSceneNode* SceneNode)
{
	const AActor* const Actor = Owner->Actor;
	const UViewport* const Viewport = SceneNode->Viewport;
	const INT Num = OurMesh->ModelVerts;
	const FLOAT Zoom = appTan(Viewport->Actor->FovAngle * (PI / 360.f));
	const FLOAT Distance = Max(1.f, SceneNode->Project(Actor->Location).W - OurMesh->LODZDisplace);
	const FLOAT Detail = 0.25f + 0.75f * Num / 250.f;
	const FLOAT Resolution = 0.3f + 0.7f * Viewport->SizeX / 640.f;
	const FLOAT Size = Actor->DrawScale3D.GetAbsMax() * Abs(Actor->DrawScale) * OurMesh->MeshScaleMax;
	const FLOAT Part = 530.f * Resolution * Size / (OurMesh->LODStrength * Zoom * Distance * Detail);
	return Part < 1.f ? Min(appRound(Max<FLOAT>(OurMesh->LODMinVerts, Num * Part)), Num) : Num;
}

void UVertMeshInstance::Render(FDynamicActor* Owner, FLevelSceneNode* SceneNode, TList<FDynamicLight*>* Lights,
	TList<FProjectorRenderInfo*>* Projectors, FRenderInterface* RI)
{
	guard(UVertMeshInstance::Render);
	AActor* const Actor = Owner->Actor;
	UVertMesh* const Mesh = VertMesh();
	UViewport* const Viewport = SceneNode->Viewport;
	const UBOOL bWire = Viewport->IsWire();
	const UBOOL bLightOnly = Viewport->Actor->RendMap == REN_LightingOnly;
	const UBOOL bMarked = Actor->bSelected && (Viewport->Actor->ShowFlags & SHOW_SelectionHighlight);
	Mesh->RenderPreProcess();
	TArray<FLODMeshSection>& Sections = Mesh->LODChunks[0].Sections;
	if (!Sections.Num())
		return;

	INT NumVertices = VerticesFor(Owner, SceneNode);
	GetFrame(Actor, SceneNode, &Mesh->VertexStream.Vertices(0).Position, sizeof(FAnimMeshVertex), NumVertices, GF_FullSkin);

	// Corners of vertices that are left out go to others.
	FRawIndexBuffer Indices;
	TArray<INT> NumDrawn;
	for (INT Index = 0; Index < Sections.Num(); ++Index)
	{
		FLODMeshSection& Section = Sections(Index);
		Section.FirstIndex = Indices.Indices.Num();
		for (INT Face = Section.FirstFace; Face < Section.FirstFace + Section.TotalFaces; ++Face)
		{
			if (Mesh->FaceLevel(Face) > NumVertices)
				continue;
			for (INT Corner = 2; Corner >= 0; --Corner)
			{
				_WORD Wedge = Mesh->Faces(Face).iWedge[Corner];
				while (Mesh->Wedges(Wedge).iVertex >= NumVertices)
					Wedge = Mesh->CollapseWedgeThus(Wedge);
				Indices.Indices.AddItem(Wedge);
			}
		}
		NumDrawn.AddItem((Indices.Indices.Num() - Section.FirstIndex) / 3);
	}
	if (!Indices.Indices.Num())
		return;

	RI->SetTransform(TT_LocalToWorld, MeshToWorld());
	if (bWire)
	{
		RI->EnableLighting(1, 0, 0, NULL, bLightOnly, Owner->BoundingSphere);
		RI->SetAmbientLight(bMarked ? FColor(120, 255, 75, 255) : FColor(Viewport->GetOuterUClient()->Engine->C_AnimMesh.Plane()));
	}
	else if (bMarked)
	{
		RI->EnableLighting(1, 0, 0, NULL, 1);
		RI->SetAmbientLight(FColor(128, 255, 128, 255));
	}
	else if (Actor->GetAmbientLightingActor()->bUnlit || !Viewport->IsLit())
		RI->SetAmbientLight(FColor(255, 255, 255, 255));
	else
	{
		RI->EnableLighting(1, 0, 1, NULL, bLightOnly, Owner->BoundingSphere);
		INT NumLights = 0;
		for (; Lights && NumLights < Actor->MaxLights; Lights = Lights->Next)
			RI->SetLight(NumLights++, Lights->Element);
		RI->SetAmbientLight(Owner->AmbientColor);
	}

	const INT BaseVertex = RI->SetDynamicStream(VS_FixedFunction, &Mesh->VertexStream);
	const INT BaseIndex = RI->SetDynamicIndexBuffer(&Indices, BaseVertex);
	DECLARE_STATIC_UOBJECT(UShader, WireShader, { WireShader->Wireframe = 1; });
	DECLARE_STATIC_UOBJECT(UShader, PlainShader, {});
	for (INT Index = 0; Index < Sections.Num(); ++Index)
	{
		const FLODMeshSection& Section = Sections(Index);
		if (!NumDrawn(Index))
			continue;
		if (bWire || bForceWireframe)
			RI->SetMaterial(WireShader);
		else if (bLightOnly)
			RI->SetMaterial(PlainShader);
		else if (Section.MaterialIndex < Actor->Skins.Num())
			RI->SetMaterial(Actor->GetSkin(Section.MaterialIndex));
		else
			RI->SetMaterial(GetMaterial(Mesh->MeshMaterials(Section.MaterialIndex).MaterialIndex, Actor));
		RI->DrawPrimitive(PT_TriangleList, BaseIndex + Section.FirstIndex, NumDrawn(Index), Section.MinIndex, Section.MaxIndex);
	}

	if (Viewport->bShowBounds)
	{
		RI->SetTransform(TT_LocalToWorld, FMatrix::Identity);
		FLineBatcher Lines(RI);
		Lines.DrawBox(Owner->BoundingBox, FColor(72, 90, 255));
	}
	unguard;
}
